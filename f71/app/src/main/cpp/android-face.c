#define _BSD_SOURCE
#include "core/pch.h"
#include "core/Emu71.h"
#include <android/log.h>
#include <limits.h>

static int readFace(void *file, char *buf, int len) {
    DWORD got = 0;
    return ReadFile(file, buf, len, &got, NULL) ? (int)got : -1;
}

static fpos_t seekFace(void *file, fpos_t offset, int origin) {
    if (offset > INT32_MAX || offset < INT32_MIN) return -1;
    DWORD result = SetFilePointer(file, (LONG)offset, NULL, origin);
    return result == INVALID_SET_FILE_POINTER ? -1 : (fpos_t)result;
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

void KmlTrace(const char *stage) {
    __android_log_print(ANDROID_LOG_DEBUG, "Emu71+", "%s", stage);
}

void ScaleSkinSettingsKey(LPCTSTR filename, LPTSTR key) {
    unsigned hash = 2166136261u;
    while (*filename) hash = (hash ^ (unsigned char)*filename++) * 16777619u;
    snprintf(key, 16, "%08x", hash);
}
