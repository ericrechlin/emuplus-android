#pragma once
/* Host stand-in: there are no APK assets on the host, so opening one fails. */
#include <stddef.h>
#include <sys/types.h>
typedef struct AAsset AAsset;
typedef struct AAssetManager AAssetManager;
enum { AASSET_MODE_UNKNOWN = 0, AASSET_MODE_RANDOM = 1, AASSET_MODE_STREAMING = 2, AASSET_MODE_BUFFER = 3 };
static inline AAsset *AAssetManager_open(AAssetManager *mgr, const char *filename, int mode) {
    (void) mgr; (void) filename; (void) mode; return NULL;
}
static inline int AAsset_read(AAsset *asset, void *buf, size_t count) { (void) asset; (void) buf; (void) count; return -1; }
static inline off64_t AAsset_seek64(AAsset *asset, off64_t offset, int whence) { (void) asset; (void) offset; (void) whence; return -1; }
static inline off64_t AAsset_getLength64(AAsset *asset) { (void) asset; return 0; }
static inline off_t AAsset_getLength(AAsset *asset) { (void) asset; return 0; }
static inline const void *AAsset_getBuffer(AAsset *asset) { (void) asset; return NULL; }
static inline void AAsset_close(AAsset *asset) { (void) asset; }
