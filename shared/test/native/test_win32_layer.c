// Host regression checks for the production Win32 layer. GPL-2.0-or-later.
#include <assert.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include "core/pch.h"

int jniDetachCurrentThread(void) { return 0; }
int closeFileFromContentResolver(int fd) { return close(fd); }
int closeSerialPort(int id) { abort(); }
BOOL securityExceptionOccured;
enum ChooseKmlMode chooseCurrentKmlMode;
int openSerialPort(const TCHAR *port) { return -1; }
TCHAR szEmuDirectory[MAX_PATH];
// A document provider with one document, kept in the local file providerFile. Android opens a
// document for writing with "w" or "rw", and neither shortens the file (since Android 10).
static const char *providerFile;
#define PROVIDER_DOCUMENT "content://test/document"
int openFileFromContentResolver(const TCHAR *url, int access) {
	if (!providerFile || strcmp(url, PROVIDER_DOCUMENT) != 0) return -1;
	return open(providerFile, access == GENERIC_READ ? O_RDONLY : (access & GENERIC_READ) ? O_RDWR : O_WRONLY);
}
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

static void test_create_always_on_a_provider(void) {
	// after test_open_always, which starts the layer
	char name[] = "/tmp/win32-provider-XXXXXX";
	int fd = mkstemp(name);
	assert(fd >= 0 && write(fd, "0123456789", 10) == 10);
	close(fd);
	providerFile = name;
	// A macro, an object or a program saved over a longer file of the user: nothing of the old file stays
	HANDLE file = CreateFile(PROVIDER_DOCUMENT, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
	assert(file != INVALID_HANDLE_VALUE);
	DWORD written;
	assert(WriteFile(file, "abc", 3, &written, NULL) && written == 3);
	CloseHandle(file);
	file = CreateFile(PROVIDER_DOCUMENT, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	assert(file != INVALID_HANDLE_VALUE);
	assert(GetFileSize(file, NULL) == 3);
	CloseHandle(file);
	// opening it to change it in place keeps it
	file = CreateFile(PROVIDER_DOCUMENT, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	assert(file != INVALID_HANDLE_VALUE);
	assert(GetFileSize(file, NULL) == 3);
	CloseHandle(file);
	providerFile = NULL;
	unlink(name);
}

// What the dialog code of the layer needs from an app.
enum DialogBoxMode currentDialogBoxMode;
TCHAR szCurrentKml[MAX_PATH], szChosenCurrentKml[MAX_PATH];
BOOL kmlFileNotFound;
#include "emu.h"
__typeof__(Chipset) Chipset;
BOOL getFirstKMLFilenameForType(BYTE chipsetType) { return FALSE; }
void setKMLIcon(int imageWidth, int imageHeight, LPBYTE buffer, int bufferSize) {}
#ifndef IDD_USERCODE
#define IDD_USERCODE 121
#endif

// As the program list of the HP-32S: every label is built in the same buffer.
static INT_PTR CALLBACK program_list(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
	if (message == WM_INITDIALOG) {
		TCHAR buffer[40];
		for (int i = 0; i < 3; ++i) {
			snprintf(buffer, sizeof buffer, "LBL  \"%c\"", 'A' + i);
			assert(SendMessage(NULL, LB_ADDSTRING, 0, (LPARAM) buffer) == i);
		}
		memset(buffer, '?', sizeof buffer - 1);
	}
	return TRUE;
}

static INT_PTR CALLBACK long_list(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
	if (message == WM_INITDIALOG) {
		TCHAR label[200];
		memset(label, 'x', sizeof label - 1);
		label[sizeof label - 1] = 0;
		for (int i = 0; i < 2 * MAX_ITEMDATA; ++i) SendMessage(NULL, LB_ADDSTRING, 0, (LPARAM) label);
	}
	return TRUE;
}

static void test_program_list_labels(void) {
	currentDialogBoxMode = DialogBoxMode_GET_USRPRG32;
	DialogBoxParam(NULL, MAKEINTRESOURCE(IDD_USERCODE), NULL, program_list, 0);
	assert(strcmp(labels, "LBL  \"A\"\tLBL  \"B\"\tLBL  \"C\"\t") == 0);
	// more and longer labels than the list holds stay inside it
	DialogBoxParam(NULL, MAKEINTRESOURCE(IDD_USERCODE), NULL, long_list, 0);
	assert(strlen(labels) < MAX_LABEL_SIZE);
	currentDialogBoxMode = DialogBoxMode_UNKNOWN;
}

static void test_destroy_window_without_window(void) {
	// the app's stop() runs DestroyWindow on the calculator's window, which does not exist yet when the
	// activity is closed right after it started
	assert(DestroyWindow(NULL));
}


// ---- the finished picture: the view takes it without the emulator's drawing lock ----
CRITICAL_SECTION csGDILock;
static int copies, copiedFrom, copiedTo, notified;
static PictureRect copiedRect;
static void on_copy(int from, int to, const PictureRect *r) { copies++; copiedFrom = from; copiedTo = to; copiedRect = *r; }
static void on_notify(void) { notified++; }

static int acquire_result;
static void *view_thread(void *arg) { acquire_result = AndroidPictureAcquire(); return NULL; }

static void test_picture_without_drawing_lock(void) {
	InitializeCriticalSection(&csGDILock);
	AndroidPicturesStart(100, 80, on_copy, on_notify);
	assert(AndroidPictureAcquire() == -1);			// nothing finished yet
	int painting = AndroidPictureBack();
	assert(painting == 0);

	// a repaint of two nested lock holds: the picture is finished when the outer one is let go
	EnterCriticalSection(&csGDILock);
	EnterCriticalSection(&csGDILock);
	AndroidPictureDamage(10, 10, 30, 20);
	LeaveCriticalSection(&csGDILock);
	assert(notified == 0 && AndroidPictureAcquire() == -1);	// still inside the repaint
	AndroidPictureDamage(50, 40, 60, 70);
	LeaveCriticalSection(&csGDILock);
	assert(notified == 1);
	assert(copies == 1 && copiedFrom == 0 && copiedTo != 0);
	assert(AndroidPictureBack() == copiedTo);
	// a buffer never painted misses the whole picture: the first catch-up copies all of it, once
	assert(copiedRect.left == 0 && copiedRect.top == 0 && copiedRect.right == 100 && copiedRect.bottom == 80);

	// the emulator holds the drawing lock for a long repaint (this thread keeps it) ...
	EnterCriticalSection(&csGDILock);
	// ... and the view, on another thread, still takes the finished picture: it would block on the lock if it
	// needed it, and this test would fail
	pthread_t viewer;
	acquire_result = -2;
	pthread_create(&viewer, NULL, view_thread, NULL);
	int joined = 0;
	for (int i = 0; i < 250 && !joined; i++) {
		usleep(20 * 1000);
		joined = pthread_tryjoin_np(viewer, NULL) == 0;
	}
	assert(joined && "the view waited for the emulator's drawing lock");
	assert(acquire_result == 0);					// the picture the emulator finished, buffer 0
	LeaveCriticalSection(&csGDILock);

	// many repaints: the emulator never paints the latest picture, nor the two the view drew last
	int viewing = 0, prior = -1;
	for (int n = 0; n < 40; n++) {
		EnterCriticalSection(&csGDILock);
		AndroidPictureDamage(n, n, n + 5, n + 5);
		LeaveCriticalSection(&csGDILock);
		int back = AndroidPictureBack();
		assert(back >= 0 && back < PICTURE_COUNT);
		if (n % 3 != 2) {							// the view draws two of three pictures
			int latest = AndroidPictureAcquire();
			assert(latest >= 0 && latest != back);
			if (latest != viewing) { prior = viewing; viewing = latest; }
		}
		assert(back != viewing && back != prior);
		if (n >= 10) {								// every buffer was filled: a catch-up is only the painted area
			assert(copiedRect.right - copiedRect.left < 100 && copiedRect.bottom - copiedRect.top < 80);
			assert(copiedRect.right - copiedRect.left <= 3 * 5 + 5);
		}
	}

	// no new repaint: nothing to publish, the back buffer stays
	int back = AndroidPictureBack(), before = notified;
	EnterCriticalSection(&csGDILock);
	LeaveCriticalSection(&csGDILock);
	assert(notified == before && AndroidPictureBack() == back);

	AndroidPicturesStop();
	assert(AndroidPictureAcquire() == -1);
}

int main(void) {
	test_picture_without_drawing_lock();
	test_destroy_window_without_window();
	test_open_always();
	test_create_always_on_a_provider();
	test_program_list_labels();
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
