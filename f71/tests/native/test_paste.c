// SPDX-License-Identifier: GPL-2.0-or-later
// Paste must own the same text until the core has read it, and a character of another alphabet is one question mark.
#include <jni.h>
#include <stdlib.h>
#include <string.h>
#include "pch.h"
#include "Emu71.h"
#include "io.h"
#include "LOADPROG.H"

BOOL bDocumentAvail = TRUE;
static int live, failures, calls;
static jchar selected[4];
static int count = 3, messages;
static const char *expected;
HWND hWnd;
LPTSTR szTitle;
CHIPSET Chipset;
UINT nState = SM_RUN;
DWORD dwWakeupDelay = 200;
static DWORD now;
static int presses;
static BOOL wakes, hidden;
BYTE Read2(DWORD address) { return hidden && address == 0x2F479 ? 1 << 2 : 0; }
DWORD GetTickCount(void) { return now; }
void Sleep(int ms) { now += ms; }
static void rest(BOOL asleep, BOOL cursor) {
    Chipset.Shutdn = asleep;
    Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] = cursor ? DON | WKE : 0;
}
void KeyboardEvent(BOOL press, UINT out, UINT in) {
    if (press) ++presses;
    else if (wakes) rest(TRUE, TRUE);
}

static jstring told(JNIEnv *env, const char *text) {
    ++messages;
    if (!expected || !strstr(text, expected)) ++failures;
    return (jstring)text;
}

static jsize length(JNIEnv *env, jstring text) { return count; }
static const jchar *chars(JNIEnv *env, jstring text, jboolean *copy) { return (const jchar *)text; }
static void release(JNIEnv *env, jstring text, const jchar *p) {}
static const struct JNINativeInterface_ ops = {
    .GetStringLength=length, .GetStringChars=chars, .ReleaseStringChars=release, .NewStringUTF=told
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

// The core asks whether there is text, then reads it.
LRESULT OnStackPaste(void) {
    const char *line = (const char *)AndroidClipboardData(CF_TEXT);
    ++calls;
    if (expected || AndroidClipboardData(CF_UNICODETEXT)) ++failures;
    if (!line || strcmp(line, selected[2]=='3' ? "123" : "12?")) ++failures;
    selected[0]='9';                   // the source changes in between
    if (AndroidClipboardData(CF_TEXT) != (HANDLE)line || line[0]!='1') ++failures;
    return 0;
}

extern jstring Java_org_emulator_calculator_LargeScreen_paste(JNIEnv *, jclass, jstring);

int main(void) {
    JNIEnv env = &ops;
    rest(TRUE, TRUE);
    for (int i=0; i<2; ++i) {
        selected[0]='1'; selected[1]='2'; selected[2]=i ? 0x2033 : '3';
        Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)selected);
        if (live || AndroidClipboardData(CF_TEXT) || AndroidClipboardData(CF_UNICODETEXT)) ++failures;
    }
    // A C string would end too soon, silently accepting the prefix.
    jchar one[] = {'1','2',0,'3'};
    jchar two[] = {'1','0',' ','A','=','1','\n','2','0',' ','B','=','2',0,'X'};
    jchar blanks[] = {'A','\r','\n',' ','\r','B',0};
    expected = "The text has";
    count = sizeof(one)/sizeof(one[0]);
    Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)one);
    expected = "Line 2 of the text";
    count = sizeof(two)/sizeof(two[0]);
    Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)two);
    expected = "Line 3 of the text";
    count = sizeof(blanks)/sizeof(blanks[0]);
    Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)blanks);
    printf("Embedded NUL: %d warnings, %d unexpected calls to the core\n", messages, calls-2);
    if (messages!=3 || live) ++failures;
    // A running program is left alone, and the wait has an end. A calculator that is off is switched on.
    jchar plain[] = {'1','2','3'};
    memcpy(selected, plain, sizeof(plain));
    count = 3;
    messages = calls = 0;
    expected = "nothing was pasted";
    rest(FALSE, FALSE);
    now = 0;
    Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)selected);
    if (messages != 1 || calls || presses || now > 2000) ++failures;
    rest(TRUE, FALSE);
    now = 0;
    Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)selected);
    if (messages != 2 || calls || presses != 1 || now > 4000) ++failures;
    // WAIT rests between its steps with the display on and no cursor
    rest(TRUE, TRUE);
    hidden = TRUE;
    Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)selected);
    if (messages != 3 || calls || presses != 1) ++failures;
    hidden = FALSE;
    expected = NULL;
    wakes = TRUE;
    rest(TRUE, FALSE);
    Java_org_emulator_calculator_LargeScreen_paste(&env,NULL,(jstring)selected);
    if (messages != 3 || calls != 1 || presses != 2 || live) ++failures;
    printf("Paste: %d calls, %d failures, %d allocations left\n",calls,failures,live);
    return calls!=1 || failures!=0;
}
