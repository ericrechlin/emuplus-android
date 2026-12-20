/* The Stack and Registers text of Emu42+ for the Android screen (RegistersFragment).
   registers.c is built with REGISTERS_HOST: it formats the text, and the window of the Windows version is
   left out. */
#include "core/pch.h"
#include "core/Emu42.h"
#include "core/registers.h"
#include <jni.h>

// the Windows menu command and the window's close: the Android screen is a dialog of its own
LRESULT OnToolRegisters(VOID) { return 0; }
VOID RegistersClose(VOID) { }

static VOID RegPeek(BYTE *pbyDest, DWORD dwAddress, UINT nCount)
{
	Npeek(pbyDest, dwAddress, nCount);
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
