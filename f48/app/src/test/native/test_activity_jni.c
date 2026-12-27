// Host checks for the Android activity bridge. Only the exercised functions are linked.
#include <assert.h>
#include <stdarg.h>
#include <string.h>
#include "../../main/cpp/emu-jni.c"

TCHAR szCurrentKml[MAX_PATH], szEmuDirectory[MAX_PATH], szRomDirectory[MAX_PATH];
UINT nBackgroundW, nBackgroundH;
CHIPSET Chipset;
BYTE cCurrentRomType;
WORD wRomCrc;
LPBYTE pbyRom;
static int resets;

// setConfiguration handles all settings in one JNI entry point. Only the two
// card slots should be touched by these calls.
BOOL bGrayscale, bInterrupt, bRealSpeed, bPort2Writeable, bMacroRealSpeed;
BOOL bAutoSave, bAutoSaveOnExit, bLoadObjectWarning, bAlwaysDisplayLog;
UINT nState, nNextState, uWaveDevId;
WORD wPort2Crc;
DWORD dwWaveVol;
INT nMacroTimeout;
TCHAR szSerialWire[16], szSerialIr[16], szPort2Filename[MAX_PATH];
void SetSpeed(BOOL adjust) { assert(0); }
void SetLcdMode(BOOL mode) { assert(0); }
BOOL SoundOpen(UINT device) { assert(0); return FALSE; }
void SoundClose(void) { assert(0); }
BOOL CommOpen(LPTSTR wire, LPTSTR ir) { assert(0); return FALSE; }
BOOL CommIsOpen(void) { assert(0); return FALSE; }
void Sleep(int ms) { assert(0); }
static int interrupts;
void IOBit(DWORD d, BYTE bit, BOOL set) {
    assert(d == SRQ2 && bit == NINT && !set);
    ++interrupts;
}
LPBYTE pbyPort2;
DWORD dwPort2Size;
static BYTE card, stored;
static BOOL refuse;
BOOL SaveMapViewToFile(LPCVOID address) {
    assert(address == &card && bPort2Writeable);
    if (refuse) return FALSE;
    stored = card;
    return TRUE;
}
void UnmapPort2(void) {
    pbyPort2 = NULL;
    bPort2Writeable = FALSE;
}
BOOL MapPort2(LPCTSTR path) {
    if (!path[0]) return FALSE;
    pbyPort2 = &card;
    card = stored;
    bPort2Writeable = settingsPort2wr;
    return TRUE;
}

UINT SwitchToState(UINT state) { nState = nNextState = state; return SM_RUN; }
BOOL bDocumentAvail;
static DWORD now;
static BOOL clockShown, wakeAtStop;
DWORD timeGetTime(void) { return now; }
BOOL RPL_GetSystemFlag(INT flag) { assert(flag == 40); return clockShown; }
BOOL WaitForSleepState(void) {
    assert(nState == SM_RUN && Chipset.Shutdn && !Chipset.SoftInt && !Chipset.bShutdnWake);
    SwitchToState(SM_SLEEP);
    if (wakeAtStop) Chipset.bShutdnWake = TRUE;
    return FALSE;
}
int TryPort2(LPCTSTR path, BOOL writable, BOOL ask, DWORD cycles, BOOL *interrupt) {
    assert(nState == SM_SLEEP && CardStillAsleep(cycles));
    return -1; // a replacement that cannot be opened
}
void draw(void) {}
BOOL CrcRom(WORD *crc) {
    assert(romHeld && pbyRom);
    *crc = *pbyRom;
    return TRUE;
}
void CpuReset(void) { assert(0); }
void ResetDocument(void) { ++resets; }
void SetWindowTitle(LPCTSTR title) {}
LPSTR lstrcpyn(LPSTR dest, LPCSTR source, int n) {
    assert(strlen(source) < n);
    return strcpy(dest, source);
}

BOOL InitKML(LPCTSTR script, BOOL noLog) {
    if (romHeld) wRomCrc = *pbyRom;
    strcpy(szKmlLog, script);
    if (!strcmp(script, "new.kml")) return TRUE;
    return !strcmp(script, "old.kml") && !strcmp(szEmuDirectory, "old/")
           && !strcmp(szRomDirectory, "rom/");
}

static const char *getChars(JNIEnv *env, jstring s, jboolean *copy) { return (const char *)s; }
static void releaseChars(JNIEnv *env, jstring s, const char *chars) {}
static jclass activityClass(JNIEnv *env, jobject activity) { return (jclass)activity; }
static jmethodID findPurge(JNIEnv *env, jclass cls, const char *name, const char *signature) {
    assert(!strcmp(name, "serialPortPurgeComm") && !strcmp(signature, "(II)I"));
    return (jmethodID)cls;
}
static jint capturePurgeFlags(JNIEnv *env, jobject activity, jmethodID method, ...) {
    va_list args;
    va_start(args, method);
    jint port = va_arg(args, jint);
    jint flags = va_arg(args, jint);
    va_end(args);
    assert(port == 17);
    return flags;
}
static void deleteRef(JNIEnv *env, jobject ref) {}

static const struct JNINativeInterface_ methods = {
    .GetObjectClass = activityClass, .GetMethodID = findPurge,
    .CallIntMethod = capturePurgeFlags, .DeleteLocalRef = deleteRef,
    .GetStringUTFChars = getChars, .ReleaseStringUTFChars = releaseChars
};
static JNIEnv env = &methods;
static jint getEnv(JavaVM *vm, void **out, jint version) {
    *out = &env;
    return JNI_OK;
}
static const struct JNIInvokeInterface_ vmMethods = { .GetEnv = getEnv };
static JavaVM vm = &vmMethods;

static void changeFace(void) {
    strcpy(szCurrentKml, "old.kml");
    strcpy(szEmuDirectory, "old/");
    strcpy(szRomDirectory, "rom/");
    jint result = Java_org_emulator_calculator_NativeLib_onViewScript(
        &env, NULL, (jstring)"missing.kml", (jstring)"new/");
    assert(resets == 0 && result < 0);
    assert(!strcmp(szCurrentKml, "old.kml") && !strcmp(szEmuDirectory, "old/"));
    assert(!strcmp(szRomDirectory, "rom/"));
    assert(!strcmp(szKmlLog, "missing.kml")); // Preserve the original error.

    char folder[MAX_PATH + 1];
    memset(folder, 'a', MAX_PATH);
    folder[MAX_PATH] = 0;
    result = Java_org_emulator_calculator_NativeLib_onViewScript(
        &env, NULL, (jstring)"new.kml", (jstring)folder);
    assert(result < 0 && !strcmp(szCurrentKml, "old.kml"));
    assert(!strcmp(szEmuDirectory, "old/") && !strcmp(szRomDirectory, "rom/"));

    result = Java_org_emulator_calculator_NativeLib_onViewScript(
        &env, NULL, (jstring)"new.kml", (jstring)"new/");
    assert(result > 0 && !strcmp(szCurrentKml, "new.kml"));
    assert(!strcmp(szEmuDirectory, "new/") && !strcmp(szRomDirectory, "new/"));
    result = Java_org_emulator_calculator_NativeLib_onViewScript(
        &env, NULL, (jstring)"missing.kml", (jstring)"new/");
    assert(result < 0 && !strcmp(szCurrentKml, "new.kml") && resets == 0);

    // The first switch after a Port 2 edit must not call CpuReset.
    BYTE flash = 34;
    Chipset.wRomCrc = 12;
    pbyRom = &flash;
    externalFlash = TRUE;
    result = Java_org_emulator_calculator_NativeLib_onViewScript(
        &env, NULL, (jstring)"new.kml", (jstring)"new/");
    assert(result > 0 && Chipset.wRomCrc == 34 && !romHeld);
    externalFlash = FALSE;
    pbyRom = NULL;

    strcpy(szCurrentKml, "unavailable.kml");
    result = Java_org_emulator_calculator_NativeLib_onViewScript(
        &env, NULL, (jstring)"missing.kml", (jstring)"new/");
    assert(result == 0 && resets == 1);
}

static void removablePorts(void) {
    const BYTE models[] = {0, 'S', 'G', 'X', '2', 'Q', 'E', '6'};
    for (size_t i = 0; i < sizeof(models); ++i) {
        cCurrentRomType = models[i];
        BOOL allowed = i < 3;
        assert(Java_org_emulator_calculator_NativeLib_isPortExtensionPossible(&env, NULL) == allowed);
        Chipset.Port1Size = 1;
        Chipset.cards_status = 0;
        szPort2Filename[0] = 0;
        Java_org_emulator_calculator_NativeLib_setConfiguration(
            &env, NULL, (jstring)"settings_port1", 1, 1, 1, NULL);
        Java_org_emulator_calculator_NativeLib_setConfiguration(
            &env, NULL, (jstring)"settings_port2", 1, 1, 0, (jstring)"card.bin");
        assert(Chipset.cards_status == (allowed ? PORT1_PRESENT | PORT1_WRITE : 0));
        assert(!strcmp(szPort2Filename, allowed ? "card.bin" : ""));
    }
    cCurrentRomType = 'G';
    Chipset.Port1Size = 0;
    Chipset.cards_status = 0;
    Java_org_emulator_calculator_NativeLib_setConfiguration(
        &env, NULL, (jstring)"settings_port1", 1, 1, 1, NULL);
    assert(Chipset.cards_status == 0);
}

static void setCard(BOOL plugged, BOOL writable, const char *path) {
    Java_org_emulator_calculator_NativeLib_setConfiguration(
        &env, NULL, (jstring)"settings_port2", 1, plugged, writable, (jstring)path);
}

static void keepCardChanges(void) {
    cCurrentRomType = 'G';
    stored = 5;
    setCard(TRUE, TRUE, "ram.bin");
    assert(pbyPort2 && bPort2Writeable && card == 5);
    card = 9;
    setCard(TRUE, FALSE, "ram.bin");
    assert(pbyPort2 && !bPort2Writeable && card == 9 && stored == 9);
    setCard(TRUE, TRUE, "ram.bin");
    card = 7;
    refuse = TRUE;
    setCard(TRUE, FALSE, "ram.bin");
    assert(pbyPort2 && bPort2Writeable && settingsPort2wr && card == 7);
    setCard(TRUE, TRUE, "other.bin");
    assert(pbyPort2 && !strcmp(szPort2Filename, "ram.bin") && card == 7);
    setCard(FALSE, FALSE, "");
    assert(pbyPort2 && settingsPort2en && settingsPort2wr && card == 7 && stored == 9);
    refuse = FALSE;
    setCard(FALSE, FALSE, "");
    assert(!pbyPort2 && stored == 7);
}

static void waitForCards(void) {
    cCurrentRomType = 'G';
    bDocumentAvail = TRUE;
    Chipset.Port0Size = 32;
    assert(!supportsRemovablePorts());
    Chipset.Port0Size = Chipset.Port1Size = 128;
    Chipset.IORam[CARDCTL] = ECDT;
    Chipset.IORam[TIMER2_CTRL] = RUN;
    Chipset.cards_status = PORT1_PRESENT | PORT1_WRITE;
    Chipset.Shutdn = TRUE;
    SwitchToState(SM_RUN);
    assert(changeCards(3, -1, "", FALSE, TRUE) == 0);
    assert(changeCards(-1, 1, "blank", FALSE, TRUE) == 1);
    assert(changeCards(1, -1, "", FALSE, TRUE) == 1);
    assert(changeCards(1, -1, "", TRUE, TRUE) == -2);
    now = 900;
    ++Chipset.cycles; // a brief sleep in the middle of the restart
    assert(changeCards(1, -1, "", TRUE, FALSE) == -2);
    now = 1899;
    assert(changeCards(1, -1, "", TRUE, FALSE) == -2);
    now = 1900;
    wakeAtStop = TRUE;
    assert(changeCards(1, -1, "", TRUE, FALSE) == -2);
    assert(nState == SM_RUN && !interrupts);
    wakeAtStop = Chipset.bShutdnWake = FALSE;
    Chipset.SoftInt = TRUE;
    assert(changeCards(1, -1, "", TRUE, FALSE) == -2);
    Chipset.SoftInt = FALSE;
    assert(changeCards(1, 1, "missing", TRUE, TRUE) == -2);
    now += 1000;
    assert(changeCards(1, 1, "missing", TRUE, FALSE) == -1);
    assert(nState == SM_RUN && (Chipset.cards_status & PORT1_WRITE) && !interrupts);
    Chipset.IORam[BITOFFSET] = DON;
    clockShown = TRUE;
    assert(changeCards(1, -1, "", TRUE, TRUE) == -2);
    now += 499;
    assert(changeCards(1, -1, "", TRUE, FALSE) == -2);
    ++now;
    assert(changeCards(1, -1, "", TRUE, FALSE) == 0);
    assert(nState == SM_RUN && !(Chipset.cards_status & PORT1_WRITE) && interrupts == 1);
}

int main(void) {
    java_machine = &vm;
    changeFace();
    removablePorts();
    keepCardChanges();
    waitForCards();
    mainActivity = (jobject)&env;
    assert(serialPortPurgeComm(17, 4) == 4); // PURGE_TXCLEAR
    assert(serialPortPurgeComm(17, 8) == 8); // PURGE_RXCLEAR
    return 0;
}
