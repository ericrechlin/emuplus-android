// Host regression checks for the production Win32 layer. GPL-2.0-or-later.
#include <assert.h>
#include <unistd.h>
#include "core/pch.h"

int jniDetachCurrentThread(void) { return 0; }
int closeFileFromContentResolver(int fd) { return close(fd); }
int closeSerialPort(int id) { abort(); }
BOOL securityExceptionOccured;
enum ChooseKmlMode chooseCurrentKmlMode;
int openSerialPort(const TCHAR *port) { return -1; }
TCHAR szEmuDirectory[MAX_PATH];
int openFileFromContentResolver(const TCHAR *url, int access) { return -1; }
int openFileInFolderFromContentResolver(const TCHAR *name, const TCHAR *folder, int access) { return -1; }

static void test_events(void) {
	HANDLE automatic = CreateEvent(NULL, FALSE, TRUE, NULL);
	assert(automatic);
	assert(WaitForSingleObject(automatic, 0) == WAIT_OBJECT_0);
	assert(WaitForSingleObject(automatic, 1) == WAIT_TIMEOUT);
	assert(SetEvent(automatic));
	assert(WaitForSingleObject(automatic, 0) == WAIT_OBJECT_0);
	assert(CloseHandle(automatic));

	HANDLE manual = CreateEvent(NULL, TRUE, FALSE, NULL);
	assert(manual && SetEvent(manual));
	assert(WaitForSingleObject(manual, 0) == WAIT_OBJECT_0);
	assert(WaitForSingleObject(manual, 0) == WAIT_OBJECT_0);
	assert(ResetEvent(manual));
	assert(WaitForSingleObject(manual, 0) == WAIT_TIMEOUT);
	assert(CloseHandle(manual));
}

static DWORD message_worker(LPVOID done) {
	MSG message;
	assert(GetMessage(&message, NULL, 0, 0));
	assert(message.message == MM_WOM_DONE && message.wParam == 42);
	assert(!GetMessage(&message, NULL, 0, 0));
	if (done) assert(SetEvent(done));
	return 0;
}

static void test_message_thread(void) {
	DWORD id;
	HANDLE worker = CreateThread(NULL, 0, message_worker, NULL, 0, &id);
	assert(worker);
	assert(WaitForSingleObject(worker, 1) == WAIT_TIMEOUT);
	assert(PostThreadMessage(id, MM_WOM_DONE, 42, 0));
	assert(PostThreadMessage(id, WM_QUIT, 0, 0));
	assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
	assert(WaitForSingleObject(worker, 0) == WAIT_OBJECT_0);
	assert(CloseHandle(worker));

	// Closing a handle does not stop its worker or discard its queue.
	HANDLE done = CreateEvent(NULL, FALSE, FALSE, NULL);
	worker = CreateThread(NULL, 0, message_worker, done, 0, &id);
	assert(worker && CloseHandle(worker));
	assert(PostThreadMessage(id, MM_WOM_DONE, 42, 0));
	assert(PostThreadMessage(id, WM_QUIT, 0, 0));
	assert(WaitForSingleObject(done, 5000) == WAIT_OBJECT_0);
	assert(CloseHandle(done));
}

static void test_file_size(void) {
	FILE *temp = tmpfile();
	assert(temp);
	struct _HANDLE file = { .handleType = HANDLE_TYPE_FILE, .fileDescriptor = fileno(temp) };
	assert(ftruncate64(file.fileDescriptor, (1LL << 32) + 7) == 0);
	assert(lseek(file.fileDescriptor, 3, SEEK_SET) == 3);
	DWORD high;
	assert(GetFileSize(&file, &high) == 7 && high == 1);
	assert(lseek(file.fileDescriptor, 0, SEEK_CUR) == 3);
	fclose(temp);
	file.fileDescriptor = -1;
	assert(GetFileSize(&file, &high) == INVALID_FILE_SIZE && high == 0);
}

static void test_mappings(void) {
	FILE *temp = tmpfile();
	assert(temp);
	int fd = fileno(temp);
	assert(write(fd, "abcdef", 6) == 6);
	struct _HANDLE file = { .handleType = HANDLE_TYPE_FILE, .fileDescriptor = fd };
	HANDLE mapping = CreateFileMapping(&file, NULL, PAGE_READWRITE, 0, 0, NULL);
	assert(mapping);
	BYTE *view = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, 2);
	assert(view);
	view[0] = 'A';
	// A save of the first two bytes must leave later edits on disk alone.
	assert(pwrite(fd, "z", 1, 3) == 1);
	assert(SaveMapViewToFile(view));
	view[1] = 'B';
	assert(UnmapViewOfFile(view)); // No implicit save.
	assert(CloseHandle(mapping));

	// Two independently backed ranges of a content URI, one to EOF.
	HANDLE content = calloc(1, sizeof(*content));
	assert(content);
	content->handleType = HANDLE_TYPE_FILE;
	content->fileDescriptor = dup(fd);
	content->fileOpenFileFromContentResolver = TRUE;
	mapping = CreateFileMapping(content, NULL, PAGE_READWRITE, 0, 0, NULL);
	assert(mapping);
	assert(CloseHandle(content));
	assert(!MapViewOfFile(mapping, FILE_MAP_READ, 0, 4, 3));
	assert(!MapViewOfFile(mapping, FILE_MAP_READ, 1, 0, 0));
	BYTE *middle = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 2, 2);
	BYTE *tail = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 4, 0);
	assert(middle && tail && !memcmp(middle, "cz", 2) && !memcmp(tail, "ef", 2));
	assert(CloseHandle(mapping));
	middle[0] = 'C';
	tail[1] = 'F';
	assert(SaveMapViewToFile(tail) && UnmapViewOfFile(tail));
	assert(SaveMapViewToFile(middle) && UnmapViewOfFile(middle));
	assert(lseek(fd, 0, SEEK_CUR) == 6);
	char bytes[6];
	assert(pread(fd, bytes, 6, 0) == 6 && !memcmp(bytes, "AbCzeF", 6));

	file.fileOpenFileFromContentResolver = TRUE;
	mapping = CreateFileMapping(&file, NULL, PAGE_READONLY, 0, 0, NULL);
	assert(mapping && ftruncate(fd, 3) == 0);
	assert(!MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
	assert(CloseHandle(mapping));
	fclose(temp);
}

static void test_indexed_pixels(void) {
	BYTE packed[] = { 0x12, 0x34, 0, 0 };
	BITMAPINFOHEADER header = { .biWidth = 4, .biHeight = 1, .biBitCount = 4 };
	_HGDIOBJ bitmap = { .bitmapInfoHeader = &header, .bitmapBits = packed };
	struct _HDC dc = { .selectedBitmap = &bitmap };
	for (int x = 0; x < 4; ++x)
		assert((GetPixel(&dc, x, 0) & 255) == x + 1);

	DWORD dest[8] = { 0 };
	for (int width = 4; width <= 8; width += 4) {
		StretchBltInternal(0, 0, width, 1, dest, 32, sizeof(dest), width, 1,
		                   0, 0, 4, 1, packed, 4, sizeof(packed), 4, 1,
		                   SRCCOPY, TRUE, TRUE, NULL, 0, 0, NULL);
		for (int x = 0; x < width; ++x)
			assert((dest[x] & 255) == 1 + x * 4 / width);
	}
}

BOOL serialPortSlowDown;
int readSerialPort(int id, LPBYTE buffer, int size) { return -1; }
int writeSerialPort(int id, LPBYTE buffer, int size) { return -1; }

static void test_transfers(void) {
	struct _HANDLE file = { .handleType = HANDLE_TYPE_FILE, .fileDescriptor = -1 };
	BYTE input[] = "xy";
	BYTE bytes[4];
	DWORD count;
	const int types[] = { HANDLE_TYPE_FILE, HANDLE_TYPE_COM };
	for (size_t i = 0; i < sizeof types / sizeof types[0]; ++i) {
		file.handleType = types[i];
		count = 123;
		assert(!ReadFile(&file, bytes, sizeof(bytes), &count, NULL) && count == 0);
		count = 123;
		assert(!WriteFile(&file, input, 1, &count, NULL) && count == 0);
	}

	FILE *temp = tmpfile();
	assert(temp);
	file.handleType = HANDLE_TYPE_FILE;
	file.fileDescriptor = fileno(temp);
	assert(WriteFile(&file, input, 2, &count, NULL) && count == 2);
	assert(lseek(file.fileDescriptor, 0, SEEK_SET) == 0);
	assert(ReadFile(&file, bytes, sizeof(bytes), &count, NULL) && count == 2);
	assert(!memcmp(bytes, "xy", count));
	assert(ReadFile(&file, bytes, sizeof(bytes), &count, NULL) && count == 0);
	fclose(temp);
}

static void test_rle_bitmap(void) {
	// A two-pixel run followed by the end marker. Keep padding past the
	// declared end so a decoder ignoring that end would accept the image.
	struct {
		BITMAPINFO info;
		BYTE stream[4];
	} dib = {
		.info.bmiHeader = { .biWidth = 2, .biHeight = 1, .biBitCount = 8,
		                    .biCompression = BI_RLE8, .biClrUsed = 1, .biSizeImage = 2 },
		.stream = { 2, 0, 0, 1 }
	};
	assert(!CreateDIBitmap(NULL, &dib.info.bmiHeader, CBM_INIT, dib.stream, &dib.info, DIB_RGB_COLORS));

	FILE *temp = tmpfile();
	assert(temp);
	struct _HANDLE file = { .handleType = HANDLE_TYPE_FILE, .fileDescriptor = fileno(temp),
	                        .fileOpenFileFromContentResolver = TRUE };
	assert(write(file.fileDescriptor, dib.stream, 4) == 4);
	HANDLE mapping = CreateFileMapping(&file, NULL, PAGE_READONLY, 0, 0, NULL);
	assert(mapping);
	void *bits = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
	assert(bits);
	dib.info.bmiHeader.biSizeImage = 5;
	assert(!CreateDIBitmap(NULL, &dib.info.bmiHeader, CBM_INIT, bits, &dib.info, DIB_RGB_COLORS));
	dib.info.bmiHeader.biSizeImage = 0;
	HBITMAP bitmap = CreateDIBitmap(NULL, &dib.info.bmiHeader, CBM_INIT, bits, &dib.info, DIB_RGB_COLORS);
	assert(bitmap && bitmap->bitmapBits && bitmap->bitmapInfoHeader->biSizeImage == 4);
	assert(DeleteObject(bitmap));
	assert(UnmapViewOfFile(bits) && CloseHandle(mapping));
	fclose(temp);
}

static void test_open_always(void) {
	win32Init();
	char name[] = "/tmp/win32-open-always-XXXXXX";
	int fd = mkstemp(name);
	assert(fd >= 0);
	close(fd);
	unlink(name);
	// OPEN_ALWAYS makes a missing file (Save As to a new name) and keeps what an existing one holds
	HANDLE file = CreateFile(name, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
	assert(file != INVALID_HANDLE_VALUE);
	DWORD written;
	assert(WriteFile(file, "abc", 3, &written, NULL) && written == 3);
	CloseHandle(file);
	file = CreateFile(name, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
	assert(file != INVALID_HANDLE_VALUE);
	assert(GetFileSize(file, NULL) == 3);
	CloseHandle(file);
	// OPEN_EXISTING still fails for a missing file
	unlink(name);
	file = CreateFile(name, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	assert(file == INVALID_HANDLE_VALUE);
}

static void test_destroy_window_without_window(void) {
	// the app's stop() runs DestroyWindow on the calculator's window, which does not exist yet when the
	// activity is closed right after it started
	assert(DestroyWindow(NULL));
}

int main(void) {
	test_destroy_window_without_window();
	test_open_always();
	test_rle_bitmap();
	test_transfers();
	test_indexed_pixels();
	test_mappings();
	test_file_size();
	test_events();
	test_message_thread();
	puts("win32-layer: all tests passed");
	return 0;
}
