#pragma once
#include <jni.h>
#include <android/asset_manager.h>
static inline AAssetManager *AAssetManager_fromJava(JNIEnv *env, jobject assetManager) {
    (void) env; (void) assetManager; return NULL;
}
