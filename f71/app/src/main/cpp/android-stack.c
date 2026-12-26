// SPDX-License-Identifier: GPL-2.0-or-later
// STACK.C with a door to its wait for the line with the cursor. The wait takes up
// to 1.5 s, twice that when it switches the calculator on: too long for the UI
// thread. So the app waits here first, on a thread of its own, and calls
// OnStackPaste() on the UI thread when the line is there: it finds it at once.
#include "STACK.C"

#include <jni.h>

JNIEXPORT jboolean JNICALL Java_org_emulator_seventy_one_MainActivity_waitForPasteLine(JNIEnv *env, jclass cls)
{
	BOOL line;

	(void) env; (void) cls;
	SuspendDebugger();						// as OnStackPaste() waits
	bDbgAutoStateCtrl = FALSE;
	line = WaitForLine();
	bDbgAutoStateCtrl = TRUE;
	ResumeDebugger();
	return line ? JNI_TRUE : JNI_FALSE;
}
