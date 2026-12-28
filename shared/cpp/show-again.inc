#if EMUXX == 71
#include "android-hpil.h"
#endif

/* A new window has started the engine again while a calculator is open: it goes on, with the faceplate that is still
   loaded. Nothing is read, because the files of the faceplate can be gone by now. */
JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_showOpenCalculator(JNIEnv *env, jclass type) {
    if (!bDocumentAvail || !pbyRom || !hMainDC) return JNI_FALSE;
    ResizeWindow();                         // the new window has no origin yet
    mainViewResizeCallback(nBackgroundW, nBackgroundH);
#if EMUXX == 42
    AndroidRepaintFace();                   // the new window has an empty picture of the old size
#elif EMUXX == 71
    AndroidGlassInvalidate();               // the Large Screen too, not only what changes on it
#endif
    CalculatorOpened();
    SwitchToState(SM_RUN);
    draw();
    return JNI_TRUE;
}
