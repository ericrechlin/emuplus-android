/* The Stack and Registers text of Emu42+ for the Android screen (RegistersFragment).
   registers.c is built with REGISTERS_HOST: it formats the text, and the window of the Windows version is
   left out. */
#include "core/pch.h"
#include "core/Emu42.h"
#include "core/io.h"
#include "core/registers.h"
#include "core/rpl.h"
#include <jni.h>

// the Windows menu command and the window's close: the Android screen is a dialog of its own
LRESULT OnToolRegisters(VOID) { return 0; }
VOID RegistersClose(VOID) { }

// registers.c, built with REGISTERS_HOST, reads the CPU's R3 (HP 32SII fraction entry) at a fake address
#define REG_CPU_R3	(0x100000 + 3 * 16)

static VOID RegPeek(BYTE *pbyDest, DWORD dwAddress, UINT nCount)
{
	if (dwAddress == REG_CPU_R3 && nCount <= sizeof(Chipset.R3))
	{
		CopyMemory(pbyDest, Chipset.R3, nCount);
		return;
	}
	Npeek(pbyDest, dwAddress, nCount);
}

static VOID RegPoke(BYTE CONST *pbySrc, DWORD dwAddress, UINT nCount)
{
	Nwrite((BYTE *) pbySrc, dwAddress, nCount);
}

static VOID WaitShutdn(VOID)
{
	DWORD dwRefTime = timeGetTime();

	while (!Chipset.Shutdn && timeGetTime() - dwRefTime < 1500L) Sleep(1);
}

// X is also what the display shows: have the calculator draw it again, with the key that Paste Stack
// uses (as the Windows window does). The business models have no such key; their display catches up
// with the next key.
static VOID Redisplay(VOID)
{
	BYTE  byDisplayOn, byFlag = 0;
	DWORD dwFlag = 0;

	byDisplayOn = isModelBert(cCurrentRomType) ? Chipset.b.IORam[BCONTRAST] : Chipset.IORam[DSPCTL];
	if ((byDisplayOn & DON) == 0) return;

	switch (cCurrentRomType)
	{
	case 'A': case 'C': case 'E': case 'F':
		KeyboardEvent(TRUE, 1, 1);			// <=
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE, 1, 1);
		break;
	case 'L': case 'N':
		dwFlag = cCurrentRomType == 'L' ? L_SysFlags + 1 : N_SysFlags + 3;
		Npeek(&byFlag, dwFlag, 1);			// stack lift, to be kept
		KeyboardEvent(TRUE, 0, 0x8000);		// <ON><C>
		KeyboardEvent(TRUE, 3, 64);
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE, 3, 64);
		KeyboardEvent(FALSE, 0, 0x8000);
		break;
	case 'D':
		KeyboardEvent(TRUE, 0, 0x8000);		// <ON>
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE, 0, 0x8000);
		break;
	default:
		return;
	}
	WaitShutdn();
	if (dwFlag && Chipset.Shutdn) Nwrite(&byFlag, dwFlag, 1);
}

// The text twice, taken only when both reads agree (the calculator keeps running). Returns null when there
// is no calculator or it is not running, or when no two reads agreed; the screen then keeps its last text.
JNIEXPORT jstring JNICALL Java_org_emulator_calculator_RegistersNative_text(JNIEnv *env, jclass clazz)
{
	static TCHAR c1[REGISTERS_SIZE], c2[REGISTERS_SIZE];   // the 42S with a large SIZE has hundreds of lines
	int attempt;

	(void) clazz;
	if (nState != SM_RUN || !bDocumentAvail) return NULL;
	for (attempt = 0; attempt < 3; ++attempt)
	{
		INT n1 = RegistersFormat(cCurrentRomType, wRomCrc, RegPeek, c1, ARRAYSIZEOF(c1));
		INT n2 = RegistersFormat(cCurrentRomType, wRomCrc, RegPeek, c2, ARRAYSIZEOF(c2));
		if (n1 > 0 && n1 == n2 && lstrcmp(c1, c2) == 0) return (*env)->NewStringUTF(env, c1);
	}
	return NULL;
}

// Edit Mode: whether the stack level or register called szLabel holds a number that can be changed now.
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_RegistersNative_canWrite(JNIEnv *env, jclass clazz,
		jboolean bStack, jstring label)
{
	const char *sz;
	BOOL bCan;

	(void) clazz;
	if (nState != SM_RUN || !bDocumentAvail || label == NULL) return JNI_FALSE;
	sz = (*env)->GetStringUTFChars(env, label, NULL);
	if (sz == NULL) return JNI_FALSE;
	bCan = RegistersCanWrite(cCurrentRomType, wRomCrc, RegPeek, bStack != JNI_FALSE, sz);
	(*env)->ReleaseStringUTFChars(env, label, sz);
	return bCan ? JNI_TRUE : JNI_FALSE;
}

// Edit Mode: write a value. Returns null, or why not. The value is only written while the CPU waits for a
// key and the emulation thread is asleep; otherwise the calculator is busy (as the Windows window).
JNIEXPORT jstring JNICALL Java_org_emulator_calculator_RegistersNative_write(JNIEnv *env, jclass clazz,
		jboolean bStack, jstring label, jstring value)
{
	static CONST TCHAR szBusy[] = _T("The calculator is busy. Try again when it has stopped.");
	const char *szLabel, *szValue;
	LPCTSTR szError;
	jstring result = NULL;
	BOOL bX;

	(void) clazz;
	if (!bDocumentAvail || nState != SM_RUN) return (*env)->NewStringUTF(env, "No calculator is running.");
	if (label == NULL || value == NULL) return (*env)->NewStringUTF(env, "This value cannot be changed.");
	szLabel = (*env)->GetStringUTFChars(env, label, NULL);
	szValue = (*env)->GetStringUTFChars(env, value, NULL);
	if (szLabel == NULL || szValue == NULL)
	{
		if (szLabel) (*env)->ReleaseStringUTFChars(env, label, szLabel);
		if (szValue) (*env)->ReleaseStringUTFChars(env, value, szValue);
		return (*env)->NewStringUTF(env, "This value cannot be changed.");
	}
	bX = bStack != JNI_FALSE && lstrcmp(szLabel, _T("X")) == 0;

	if (WaitForSleepState())				// wait for cpu SHUTDN then sleep state
	{
		szError = szBusy;
	}
	else
	{
		szError = RegistersWrite(cCurrentRomType, wRomCrc, RegPeek, RegPoke, RPL_CreateTemp,
								 bStack != JNI_FALSE, szLabel, szValue);
		SwitchToState(SM_RUN);
		while (nState != nNextState) Sleep(0);
		if (szError == NULL && bX) Redisplay();
		ResumeDebugger();
	}
	if (szError != NULL) result = (*env)->NewStringUTF(env, szError);
	(*env)->ReleaseStringUTFChars(env, label, szLabel);
	(*env)->ReleaseStringUTFChars(env, value, szValue);
	return result;
}
