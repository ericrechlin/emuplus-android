#pragma once
#include <stdint.h>
#include <limits.h>
typedef struct { uint32_t width, height, stride; int32_t format; uint32_t flags; } AndroidBitmapInfo;
#include <jni.h>
/* Host stand-in: there are no Java bitmaps on the host, so locking one fails. */
#define ANDROID_BITMAP_RESULT_SUCCESS 0
#define ANDROID_BITMAP_RESULT_BAD_PARAMETER -1
#define ANDROID_BITMAP_FORMAT_RGBA_8888 1
static inline int AndroidBitmap_getInfo(JNIEnv *env, jobject bitmap, AndroidBitmapInfo *info) {
    (void) env; (void) bitmap; (void) info; return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
}
static inline int AndroidBitmap_lockPixels(JNIEnv *env, jobject bitmap, void **addr) {
    (void) env; (void) bitmap; if (addr) *addr = NULL; return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
}
static inline int AndroidBitmap_unlockPixels(JNIEnv *env, jobject bitmap) {
    (void) env; (void) bitmap; return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
}
