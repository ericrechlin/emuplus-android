// SPDX-License-Identifier: GPL-2.0-or-later
// The four calculators read an adaptive face and the fonts beside it with fopen() (np_face.c). A faceplate in a
// folder of the user is behind Android's document provider, where fopen() finds nothing: CMakeLists.txt of each
// calculator gives np_face.c this function in its place.
#define _BSD_SOURCE
#include "core/pch.h"
#include <limits.h>
#include <stdint.h>

extern TCHAR szEmuDirectory[MAX_PATH];
extern TCHAR szCurrentDirectory[MAX_PATH];

static int readFace(void *file, char *buf, int len) {
    DWORD got = 0;
    return ReadFile(file, buf, len, &got, NULL) ? (int)got : -1;
}

static off_t seekFace(void *file, off_t offset, int origin) {
    if (offset > INT32_MAX || offset < INT32_MIN) return -1;
    // FILE_BEGIN of this layer is 1, SEEK_SET of the C library 0
    DWORD from = origin == SEEK_SET ? FILE_BEGIN : origin == SEEK_CUR ? FILE_CURRENT : FILE_END;
    DWORD result = SetFilePointer(file, (LONG)offset, NULL, from);
    return result == INVALID_SET_FILE_POINTER ? -1 : (off_t)result;
}

static int closeFace(void *file) {
    return CloseHandle(file) ? 0 : -1;
}

// Route the Windows face parser's stdio reads through the same asset/SAF
// resolver as its KML. The renderer opens relative fonts beside the face.
FILE *android_face_open(const char *path, const char *mode) {
    if (strcmp(mode, "rb")) return NULL;
    SetCurrentDirectory(szEmuDirectory);
    HANDLE file = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                             OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    SetCurrentDirectory(szCurrentDirectory);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    FILE *stream = funopen(file, readFace, NULL, seekFace, closeFace);
    if (!stream) CloseHandle(file);
    return stream;
}

