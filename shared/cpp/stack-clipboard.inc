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

// Has the engine taken the object? The Emu42+ beeps when it has not. The others say nothing: their stack is compared
// at both ends of the work with the clipboard, while the processor stands still and no program or key can change it.
extern __thread void (*AndroidClipboardClosed)(void);
extern __thread unsigned int beepsAndMessages[2];

#if EMUXX != 42
typedef struct { UINT depth; BYTE object[21]; } StackTop;    // 21: a real number, and the start of others
static __thread StackTop before;
static __thread BOOL isRead, isSame;

static void readStackTop(StackTop *top)
{
    memset(top, 0, sizeof(*top));
    top->depth = RPL_Depth();
    DWORD address = RPL_Pick(1);
    // a garbage collection moves objects: the contents count, not the place
    if (address) Npeek(top->object, address, sizeof(top->object));
}

static void stackPasteEnds(void)
{
    StackTop after;
    if (!isRead) return;
    readStackTop(&after);
    isSame = !memcmp(&before, &after, sizeof(after));
}
#endif

HANDLE AndroidClipboardData(UINT format)
{
#if EMUXX != 42
    if (nState == SM_SLEEP) {
        readStackTop(&before);
        isRead = TRUE;
    }
#endif
    return format == CF_TEXT ? (HANDLE) stackSelection : NULL;
}

// A paste can be made: the processor rests, or the engine handles the state itself, as with an open debugger.
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_isResting(JNIEnv *env, jobject thisz)
{
    return nState != SM_RUN || Chipset.Shutdn || nDbgState != 0 /* DBG_OFF */;
}

#if EMUXX == 42
// The engine writes a number into X of the calculators with registers. For a complex number, and for any on a calculator
// it does not list, it goes on with the memory management of the HP-28S, whatever the ROM: the HP-32SII then hangs.
static BOOL takesPaste(const TCHAR *text)
{
    while (SpaceByte(*text)) ++text;
    switch (cCurrentRomType) {
    case 'D':                                   // HP-42S
    case 'O':                                   // HP-28S
        return TRUE;
    case 'A':                                   // HP-22S
    case 'C':                                   // HP-21S
    case 'E':                                   // HP-10B
    case 'F':                                   // HP-20S
    case 'L':                                   // HP-32S
    case 'N':                                   // HP-32SII
        return *text != '(';
    default:
        return FALSE;
    }
}
#endif

#if EMUXX == 28
extern BOOL TakeNoRoom(VOID);                   // memory-28c.c
#endif

// 1: pasted, or not known; 0: the engine has not taken it; -1: it has told the user itself that it is busy;
// -2: only the HP-28C, there is not enough free memory before it collects its garbage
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
#if EMUXX == 42
        if (!takesPaste(text)) {
            free(text);
            return 0;
        }
#endif
        stackSelection = text;
        if (symbol || !ReadsAsNumber(text)) bDetectClpObject = FALSE;
#if EMUXX != 42
        isRead = isSame = FALSE;
        AndroidClipboardClosed = stackPasteEnds;
#endif
#if EMUXX == 28
        TakeNoRoom();
#endif
        OnStackPaste();
        AndroidClipboardClosed = NULL;
        bDetectClpObject = detect;
        stackSelection = NULL;
    }
    free(text);
#if EMUXX == 28
    if (TakeNoRoom()) return -2;
#endif
    if (beepsAndMessages[1] != messages) return -1;
    if (!units || beepsAndMessages[0] != beeps) return 0;
#if EMUXX != 42
    if (isSame) return 0;
#endif
    return 1;
}
