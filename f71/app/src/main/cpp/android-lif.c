/* HP-71 MAIN file-chain snapshot and LIF interchange.
 * Copyright (C) 2026 the Nonpareil+ authors. GPL-2.0-or-later; see COPYING.TXT.
 * MAINST/MAINEN: HP-71 mainframe system assignments (2F558/2F571).
 * The chain ends with a two-nibble zero name, included in MAINEN.
 * Export only: Android has no Import LIF; Edit, Load Program loads LIF files.
 */
#include <jni.h>
#include <android/log.h>
#define LIFLOG(...) __android_log_print(ANDROID_LOG_INFO,"Emu71LifNative",__VA_ARGS__)
#include <stdlib.h>
#include <string.h>
#include "core/pch.h"
#include "emu.h"
#include "core/ops.h"
#include "core/Opcodes.h"
#include "core/io.h"
#include "core/debugger.h"
#include "lif71.h"

#define MAINST 0x2f558
#define MAINEN 0x2f571

static lif71_file files[LIF71_MAX_FILES];
static unsigned file_count;

void lif71_clear_snapshot(void) {
    for (unsigned i=0; i<file_count; ++i) free(files[i].data);
    memset(files, 0, sizeof files);
    file_count = 0;
}

/* SwitchToState(SM_RUN) resumes asynchronously. Serialize consecutive JNI
 * operations with a bounded wait, including the worker acknowledgement. */
static BOOL resume_cpu(void) {
    SwitchToState(SM_RUN);
    DWORD started=timeGetTime();
    while (nState!=SM_RUN && timeGetTime()-started<1500) Sleep(1);
    return nState==SM_RUN;
}

static BOOL stop_idle_cpu(void) {
    if (!bDocumentAvail || nDbgState!=DBG_OFF) return FALSE;
    DWORD started=timeGetTime();
    while (nState!=SM_RUN && nNextState==SM_RUN && timeGetTime()-started<1500) Sleep(1);
    if (nState!=SM_RUN) return FALSE;
    while (!Chipset.Shutdn && timeGetTime()-started<1500) Sleep(1);
    if (!Chipset.Shutdn) return FALSE;
    nNextState=SM_SLEEP;
    bInterrupt=TRUE;
    SetEvent(hEventShutdn);
    while (nState!=SM_SLEEP && timeGetTime()-started<1500) Sleep(1);
    if (nState!=SM_SLEEP) {
        nNextState=SM_RUN;
        SetEvent(hEventShutdn);
        return FALSE;
    }
    bInterrupt=FALSE;
    ResetEvent(hEventDebug);
    ResetEvent(hEventShutdn);
    return TRUE;
}

static BOOL snapshot_main(void) {
    lif71_clear_snapshot();
    if (!stop_idle_cpu()) return FALSE;
    BOOL ok = FALSE;
    DWORD start = Read5(MAINST), end = Read5(MAINEN), pos = start;
    if (start < 0x2f800 || end < start + 2 || end > 0xfffff) goto done;
    while (pos < end-2) {
        BYTE raw[37]; lif71_file_header header;
        if (file_count == LIF71_MAX_FILES || end-2-pos < sizeof raw) goto done;
        Npeek(raw, pos, sizeof raw);
        if (lif71_decode_file_header(raw, &header)) goto done;
        for (unsigned j=0; j<8; ++j)
            if ((unsigned char)header.name[j] < 32 || (unsigned char)header.name[j] > 126) goto done;
        DWORD span = lif71_file_span(&header);
        if (span < sizeof raw || span > end-2-pos) goto done;
        // These formats have an exact nibble length on LIF media. Other
        // types require separate record/EOF translation, not block padding.
        if (header.type!=LIF71_TYPE_BASIC71 && header.type!=LIF71_TYPE_LEX71 &&
            header.type!=LIF71_TYPE_BIN71 && header.type!=LIF71_TYPE_KEY71 &&
            header.type!=LIF71_TYPE_FORTH71) { pos+=span; continue; }
        lif71_file *file = &files[file_count];
        file->header = header;
        file->length = span - sizeof raw;
        file->data = malloc(file->length ? file->length : 1);
        if (!file->data) goto done;
        ++file_count;
        if (file->length) Npeek(file->data, pos + sizeof raw, file->length);
        // BASIC's variable/cache pointers are invalidated on media. The
        // remaining subheader and token stream are part of the LIF payload.
        if (header.type == LIF71_TYPE_BASIC71) {
            if (file->length < 12) goto done;
            memset(file->data, 15, 10);
        }
        pos += span;
    }
    BYTE terminator[2];
    Npeek(terminator, pos, sizeof terminator);
    ok = pos == end-2 && terminator[0] == 0 && terminator[1] == 0;
done:
    if (!resume_cpu()) ok=FALSE;
    if (!ok) { LIFLOG("snapshot rejected start=%05X end=%05X pos=%05X",start,end,pos); lif71_clear_snapshot(); }
    return ok;
}

JNIEXPORT jobjectArray JNICALL Java_org_emulator_calculator_NativeLib_getObjectsToSave(
        JNIEnv *env, jobject self) {
    snapshot_main();
    jclass stringClass = (*env)->FindClass(env, "java/lang/String");
    if (!stringClass) return NULL;
    jobjectArray result = (*env)->NewObjectArray(env, file_count, stringClass, NULL);
    (*env)->DeleteLocalRef(env, stringClass);
    if (!result) return NULL;
    for (unsigned i=0; i<file_count; ++i) {
        char label[32];
        snprintf(label, sizeof label, "%.8s (%04X)", files[i].header.name, files[i].header.type);
        jstring name = (*env)->NewStringUTF(env, label);
        if (!name) return result;
        (*env)->SetObjectArrayElement(env, result, i, name);
        (*env)->DeleteLocalRef(env, name);
    }
    return result;
}

JNIEXPORT jint JNICALL Java_org_emulator_calculator_NativeLib_onObjectSave(
        JNIEnv *env, jobject self, jstring filename, jbooleanArray selection) {
    if (!filename || !selection || !file_count ||
            (*env)->GetArrayLength(env, selection) != file_count) return FALSE;
    jboolean chosen[LIF71_MAX_FILES];
    (*env)->GetBooleanArrayRegion(env, selection, 0, file_count, chosen);
    if ((*env)->ExceptionCheck(env)) return FALSE;
    size_t size;
    BYTE *image = lif71_build_image(files, chosen, file_count, &size);
    if (!image) return FALSE;
    BOOL ok = FALSE;
    const char *path = (*env)->GetStringUTFChars(env, filename, NULL);
    if (!path) goto done;
    HANDLE h = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    (*env)->ReleaseStringUTFChars(env, filename, path);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD written=0;
        ok = WriteFile(h, image, size, &written, NULL) && written == size;
        if (ok) ok = SetEndOfFile(h);
        if (!CloseHandle(h)) ok = FALSE;
    }
done:
    free(image);
    return ok;
}
