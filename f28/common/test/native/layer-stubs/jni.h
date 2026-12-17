// Only for compiling the Android bitmap calls, discarded at link time.
// The debugger tests use the JDK's real jni.h.
#pragma once
typedef void *jobject;
typedef int jint;
typedef void JNIEnv;
typedef const struct HostVM *JavaVM;
struct HostVM {
	jint (*GetEnv)(JavaVM *, void **, jint);
	jint (*AttachCurrentThread)(JavaVM *, JNIEnv **, void *);
};
enum { JNI_OK = 0, JNI_EDETACHED = -2, JNI_VERSION_1_6 = 0x10006 };
