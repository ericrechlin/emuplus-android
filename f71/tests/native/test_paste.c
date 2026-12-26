// SPDX-License-Identifier: GPL-2.0-or-later
// Paste must own the same text throughout validation and the subsequent wait for the cursor.
#include <jni.h>
#include <stdlib.h>
#include <string.h>
#include "pch.h"
#include "Emu71.h"
#include "LOADPROG.H"

BOOL bDocumentAvail = TRUE;
static int live, failures, calls;
static jchar selected[4];

static jsize length(JNIEnv *env, jstring text) { return 3; }
static const jchar *chars(JNIEnv *env, jstring text, jboolean *copy) { return (const jchar *)text; }
static void release(JNIEnv *env, jstring text, const jchar *p) {}
static const struct JNINativeInterface_ ops = {
    .GetStringLength=length, .GetStringChars=chars, .ReleaseStringChars=release
};

HGLOBAL GlobalAlloc(UINT flags, SIZE_T bytes) {
    ++live;
    return (HGLOBAL)malloc(bytes);
}
HGLOBAL GlobalFree(HGLOBAL block) {
    if (block) --live;
    free(block);
    return NULL;
}

// The core reads wide text first, then narrow text for a plain single line.
LRESULT OnEditPaste(void) {
    const WCHAR *wide = (const WCHAR *)AndroidClipboardData(CF_UNICODETEXT);
    ++calls;
    if (!wide || wide[0]!='1' || wide[1]!='2' || wide[2]!=selected[2] || wide[3]) ++failures;
    if (selected[2]==0x2033) return 0;  // refused
    selected[0]='9';                   // the source has changed by the time the cursor is ready
    const char *line = (const char *)AndroidClipboardData(CF_TEXT);
    if (!line || strcmp(line,"123")) ++failures;
    return 0;
}

extern void Java_org_emulator_calculator_LargeScreen_paste(JNIEnv *, jclass, jstring);

int main(void) {
    JNIEnv env = &ops;
    for (int i=0; i<2; ++i) {
        selected[0]='1'; selected[1]='2'; selected[2]=i ? 0x2033 : '3';
        Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)selected);
        if (live || AndroidClipboardData(CF_TEXT) || AndroidClipboardData(CF_UNICODETEXT)) ++failures;
    }
    printf("Paste: %d calls, %d failures, %d allocations left\n",calls,failures,live);
    return calls!=2 || failures!=0;
}
