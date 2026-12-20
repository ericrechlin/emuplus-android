/* The Stack text of Emu48+ for the Android screen (RegistersFragment).
   registers.c is built with REGISTERS_HOST: it formats the text, and the window of the Windows version is
   left out. */
#include "core/pch.h"
#include "core/Emu48.h"
#include "core/registers.h"
#include <jni.h>

extern BOOL RPL_Metakernel(VOID);		// RPL.C: the Metakernel keeps an object of its own on level 1

// the Windows menu command: the Android screen is a dialog of its own
LRESULT OnToolRegisters(VOID) { return 0; }

static VOID RegPeek(BYTE *pbyDest, DWORD dwAddress, UINT nCount)
{
	Npeek(pbyDest, dwAddress, nCount);
}

// The text twice, taken only when both reads agree (the calculator keeps running). Returns null when there
// is no calculator or it is not running, or when no two reads agreed; the screen then keeps its last text.
JNIEXPORT jstring JNICALL Java_org_emulator_calculator_RegistersNative_text(JNIEnv *env, jclass clazz)
{
	static TCHAR c1[65536], c2[65536];
	int attempt;

	(void) clazz;
	if (nState != SM_RUN || !bDocumentAvail) return NULL;
	for (attempt = 0; attempt < 3; ++attempt)
	{
		BOOL b1 = RegistersFormat(cCurrentRomType, RegPeek, RPL_Metakernel(), c1, ARRAYSIZEOF(c1));
		BOOL b2 = RegistersFormat(cCurrentRomType, RegPeek, RPL_Metakernel(), c2, ARRAYSIZEOF(c2));
		if (b1 && b2 && lstrcmp(c1, c2) == 0) return (*env)->NewStringUTF(env, c1);
	}
	return NULL;
}
