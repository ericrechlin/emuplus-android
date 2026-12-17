// Exercise the real JNI switch with a failing custom folder and a working old face.
#include <assert.h>
#include <string.h>
#include <jni.h>
#include "core/pch.h"
#include "emu.h"
#include "core/kml.h"
#include "win32-layer.h"

extern JavaVM *java_machine;
extern TCHAR szKmlLog[];
extern jint Java_org_emulator_calculator_NativeLib_onViewScript(JNIEnv *, jobject, jstring, jstring);
TCHAR szEmuDirectory[MAX_PATH], szCurrentKml[MAX_PATH];
UINT nBackgroundW, nBackgroundH;
WORD wRomCrc;
CHIPSET Chipset;
static BYTE rom;
LPBYTE pbyRom = &rom;
static unsigned resets, attempts, state;

UINT SwitchToState(UINT next) { state = next; return 0; }
void CpuReset(void) { assert(0); }
void ResetDocument(void) { resets++; }
void SetWindowTitle(LPCTSTR title) {}
void draw(void) {}
BOOL InitKML(LPCTSTR file, BOOL noLog) {
    attempts++;
    if (!strcmp(file, "broken.kml")) assert(!strcmp(szEmuDirectory, "new"));
    BOOL ok = !strcmp(szEmuDirectory, "old") && !strcmp(file, "working.kml");
    strcpy(szKmlLog, ok ? "loaded" : "missing face");
    return ok;
}

static const char *chars(JNIEnv *env, jstring s, jboolean *copy) { return (const char *)s; }
static void release(JNIEnv *env, jstring s, const char *text) {}
static jint getEnv(JavaVM *vm, void **result, jint version) { *result = NULL; return JNI_EDETACHED; }

int main(void) {
    const struct JNINativeInterface_ jni = { .GetStringUTFChars = chars, .ReleaseStringUTFChars = release };
    JNIEnv env = &jni;
    const struct JNIInvokeInterface_ invoke = { .GetEnv = getEnv };
    JavaVM vm = &invoke;
    java_machine = &vm;
    strcpy(szCurrentKml, "working.kml");
    strcpy(szEmuDirectory, "old");

    int result = Java_org_emulator_calculator_NativeLib_onViewScript(
            &env, NULL, (jstring)"broken.kml", (jstring)"new");
    assert(attempts == 2);
    assert(resets == 0 && state == SM_RUN);
    assert(!strcmp(szEmuDirectory, "old") && !strcmp(szCurrentKml, "working.kml"));
    assert(result == 0); // The requested change failed, even though rollback succeeded.
    assert(!strcmp(szKmlLog, "missing face")); // Report the original error after rollback.
    result = Java_org_emulator_calculator_NativeLib_onViewScript(
            &env, NULL, (jstring)"working.kml", (jstring)"old");
    assert(result == 1 && attempts == 3 && resets == 0 && state == SM_RUN);

    strcpy(szEmuDirectory, "no-longer-available");
    result = Java_org_emulator_calculator_NativeLib_onViewScript(
            &env, NULL, (jstring)"broken.kml", (jstring)"new");
    assert(result < 0 && attempts == 5 && resets == 1);
    return 0;
}
