// A face and its font in a folder that the user picked: read through the document provider, with each of the three
// ways in which the calculators name a file in such a folder. GPL-2.0-or-later.
#include <assert.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "core/pch.h"

#define FOLDER "content://test/tree/folder"
#if COMMON_SAF_PATHS == COMMON_SAF_PATHS_CHILD_DIRECT       // Emu28+
#define IN_FOLDER FOLDER "\\"
#elif COMMON_SAF_PATHS == COMMON_SAF_PATHS_CHILD_SETDIR     // Emu48+, Emu71+
#define IN_FOLDER FOLDER "/"
#else                                                       // Emu42+
#define IN_FOLDER COMMON_SAF_MARKER
#endif

int jniDetachCurrentThread(void) { return 0; }
int closeFileFromContentResolver(int fd) { return close(fd); }
int closeSerialPort(int id) { abort(); }
int openSerialPort(const TCHAR *port) { return -1; }
BOOL serialPortSlowDown;
int readSerialPort(int id, LPBYTE buffer, int size) { return -1; }
int writeSerialPort(int id, LPBYTE buffer, int size) { return -1; }
BOOL securityExceptionOccured;
enum ChooseKmlMode chooseCurrentKmlMode;
TCHAR szEmuDirectory[MAX_PATH];
TCHAR szCurrentDirectory[MAX_PATH];
int openFileFromContentResolver(const TCHAR *url, int access) { return -1; }

static char documents[2][64];       // the face and the font, on the disk of the host
int openFileInFolderFromContentResolver(const TCHAR *name, const TCHAR *folder, int access) {
	assert(access == GENERIC_READ);
	if (strcmp(folder, FOLDER) != 0) return -1;
	if (!strcmp(name, "own.face")) return open(documents[0], O_RDONLY);
	if (!strcmp(name, "own.ttf")) return open(documents[1], O_RDONLY);
	return -1;
}

// funopen() of Android, made of fopencookie() of the host
struct stream {
	void *file;
	int (*read)(void *, char *, int);
	off_t (*seek)(void *, off_t, int);
	int (*close)(void *);
};
static ssize_t cookie_read(void *c, char *buf, size_t n) {
	struct stream *s = c;
	return s->read(s->file, buf, (int) n);
}
static int cookie_seek(void *c, off64_t *offset, int origin) {
	struct stream *s = c;
	off_t at = s->seek(s->file, *offset, origin);
	if (at < 0) return -1;
	*offset = at;
	return 0;
}
static int cookie_close(void *c) {
	struct stream *s = c;
	int result = s->close(s->file);
	free(s);
	return result;
}
FILE *funopen(void *file, int (*read)(void *, char *, int), int (*write)(void *, const char *, int),
              off_t (*seek)(void *, off_t, int), int (*close)(void *)) {
	struct stream *s = malloc(sizeof(*s));
	assert(s);
	*s = (struct stream) { file, read, seek, close };
	return fopencookie(s, "rb", (cookie_io_functions_t) { .read = cookie_read, .seek = cookie_seek, .close = cookie_close });
}

FILE *android_face_open(const char *path, const char *mode);

static void make(int which, size_t size) {
	strcpy(documents[which], "/tmp/face-folder-XXXXXX");
	int fd = mkstemp(documents[which]);
	assert(fd >= 0);
	for (size_t i = 0; i < size; ++i) {
		char c = (char) (i * 7 + which);
		assert(write(fd, &c, 1) == 1);
	}
	close(fd);
}

static void whole(const char *path, int which, size_t size) {
	FILE *in = android_face_open(path, "rb");
	if (!in) fprintf(stderr, "cannot open %s (emulator folder %s)\n", path, szEmuDirectory);
	assert(in);
	size_t n = 0;
	for (int c; (c = fgetc(in)) != EOF; ++n) assert((char) c == (char) (n * 7 + which));
	assert(n == size && !ferror(in));
	assert(fseek(in, 0, SEEK_END) == 0 && ftell(in) == (long) size);    // np_face.c asks for the length this way
	assert(fseek(in, 0, SEEK_SET) == 0);
	assert((char) fgetc(in) == (char) which);
	assert(fclose(in) == 0);
}

int main(void) {
	win32Init();
	make(0, 11065);
	make(1, 5000);
	strcpy(szEmuDirectory, FOLDER);
	assert(!fopen(IN_FOLDER "own.face", "rb"));     // what np_face.c did before
	whole(IN_FOLDER "own.face", 0, 11065);
	whole(IN_FOLDER "own.ttf", 1, 5000);
	assert(!android_face_open(IN_FOLDER "missing.face", "rb"));
	assert(!android_face_open(IN_FOLDER "own.face", "wb"));

	// A bundled face is an ordinary file in the app's own folder.
	strcpy(szEmuDirectory, "/tmp/");
	whole(documents[0], 0, 11065);
	unlink(documents[0]);
	unlink(documents[1]);
	return 0;
}
