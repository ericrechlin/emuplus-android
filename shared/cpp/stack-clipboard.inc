// SPDX-License-Identifier: GPL-2.0-or-later
// Stack clipboard for the HP-28, HP-42 and HP-48 emulator families.
#include <limits.h>
#include "HPPASTE.H"
#include "paste-number.h"

static unsigned int clipboardModel(void)
{
#if EMUXX == 42
    if (cCurrentRomType == 'O') return 28;   // HP-28S
#endif
    return EMUXX;
}

void clipboardCopyText(const TCHAR *text)
{
    JNIEnv *env = getJNIEnvironment();
    if (!env || !mainActivity || !text) return;
    size_t n = _tcslen(text);
    if (n > INT_MAX || n > SIZE_MAX / sizeof(jchar)) return;
    jchar *units = malloc((n ? n : 1) * sizeof(*units));
    if (!units) return;
    unsigned int model = clipboardModel();
    for (size_t i = 0; i < n; ++i)
        units[i] = (jchar) HpCopyPoint(model, (unsigned char) text[i]);
    jstring value = (*env)->NewString(env, units, (jsize) n);
    free(units);
    if (!value) return;

    jclass activity = (*env)->GetObjectClass(env, mainActivity);
    if (activity) {
        jmethodID copy = (*env)->GetMethodID(env, activity, "clipboardCopyText", "(Ljava/lang/String;)V");
        if (copy) (*env)->CallVoidMethod(env, mainActivity, copy, value);
        (*env)->DeleteLocalRef(env, activity);
    }
    (*env)->DeleteLocalRef(env, value);
}

// Both clipboard calls in OnStackPaste borrow this selection. The Android
// global memory functions use ordinary pointers, including for GlobalLock.
static __thread TCHAR *stackSelection;

// The engine rejects an object without a word, but each one it takes makes the stack one level deeper.
// Both ends of its work with the clipboard are seen here, while the processor stands still.
extern __thread void (*AndroidClipboardClosed)(void);
extern __thread unsigned int beepsAndMessages[2];
static __thread UINT depthBefore;
static __thread BOOL stackGrew;

static BOOL hasRplStack(void)
{
#if EMUXX == 42
    return cCurrentRomType == 'O';          // the others have registers, and that engine beeps
#else
    return TRUE;
#endif
}

static void stackPasteEnds(void)
{
    stackGrew = hasRplStack() && RPL_Depth() == depthBefore + 1;
}

HANDLE AndroidClipboardData(UINT format)
{
    if (nState == SM_SLEEP && hasRplStack()) depthBefore = RPL_Depth();
    return format == CF_TEXT ? (HANDLE) stackSelection : NULL;
}

// A paste can be made: the processor rests, or the engine handles the state itself, as with an open debugger.
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_isResting(JNIEnv *env, jobject thisz)
{
    return nState != SM_RUN || Chipset.Shutdn || nDbgState != 0 /* DBG_OFF */;
}

// 1: pasted; 0: the engine could not take it; -1: it has told the user itself that it is busy
static jint pasteStack(JNIEnv *env, jstring value)
{
    if (!value || stackSelection) return 0;
    unsigned int beeps = beepsAndMessages[0], messages = beepsAndMessages[1];
    jsize n = (*env)->GetStringLength(env, value);
    TCHAR *text = malloc((size_t) n + 1);
    const jchar *units = text ? (*env)->GetStringChars(env, value, NULL) : NULL;
    if (units) {
        unsigned int model = clipboardModel();
        BOOL detect = bDetectClpObject, symbol = FALSE;
        size_t length = 0;
        for (jsize i = 0; i < n; ++i) {
            unsigned long c = units[i];
            if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n &&
                    units[i+1] >= 0xDC00 && units[i+1] <= 0xDFFF)
                c = 0x10000 + ((c - 0xD800) << 10) + (units[++i] - 0xDC00);
            // A zero would end the string. Some HP-42S symbols (e.g. ≤)
            // have codes that the number reader trims as whitespace.
            if (!c || (c > 255 && c != 0x2212)) symbol = TRUE;
            text[length++] = c ? (TCHAR) HpPasteByte(model, c) : '?';
        }
        text[length] = 0;
        (*env)->ReleaseStringChars(env, value, units);
        stackSelection = text;
        if (symbol || !ReadsAsNumber(text)) bDetectClpObject = FALSE;
        stackGrew = FALSE;
        AndroidClipboardClosed = stackPasteEnds;
        OnStackPaste();
        AndroidClipboardClosed = NULL;
        bDetectClpObject = detect;
        stackSelection = NULL;
    }
    free(text);
    if (beepsAndMessages[1] != messages) return -1;
    return units && (hasRplStack() ? stackGrew : beepsAndMessages[0] == beeps);
}
