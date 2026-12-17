/* Exercise the app-side decisions with the same core types as Android. */
#include <assert.h>
#include "emu-jni.c"

TCHAR szCurrentKml[MAX_PATH], szEmuDirectory[MAX_PATH];

BOOL InitKML(LPCTSTR name, BOOL noLog) {
    if (!strcmp(name, "good.kml") && !strcmp(szEmuDirectory, "content://original")) {
        strcpy(szKmlLog, "loaded");
        return TRUE;
    }
    strcpy(szKmlLog, name);
    return FALSE;
}

static void testChangeKml(void) {
    assert(changeKml("good.kml", "content://original") == KML_APPLIED);
    assert(changeKml("bad.kml", "assets/calculators/") == KML_RESTORED);
    assert(!strcmp(szCurrentKml, "good.kml"));
    assert(!strcmp(szEmuDirectory, "content://original"));
    assert(!strcmp(szKmlLog, "bad.kml"));

    strcpy(szEmuDirectory, "content://removed");
    assert(changeKml("missing.kml", "assets/calculators/") == KML_FAILED);
    assert(!strcmp(szKmlLog, "missing.kml"));
}

BYTE cCurrentRomType;

static void testModelCapabilities(void) {
    // Cover every supported model, an unknown code and the terminating zero (no calculator).
    static const BYTE models[] = MODELS_BERT MODELS_SACA MODELS_LEWIS "Z";
    for (size_t i = 0; i < sizeof(models); ++i) {
        BYTE model = models[i];
        cCurrentRomType = model;
        jint flags = Java_org_emulator_calculator_NativeLib_getModelCapabilities(NULL, NULL);
        assert(!!(flags & 1) == isObjectEn(model));
        assert(!!(flags & 2) == isStackCEn(model));
        assert(!!(flags & 4) == isStackPEn(model));
    }
}

BOOL OpenDocument(LPCTSTR filename) {
    if (!strcmp(filename, "denied")) securityExceptionOccured = TRUE;
    if (!strcmp(filename, "missing")) kmlFileNotFound = TRUE;
    return !strcmp(filename, "valid");
}

static void testOpenErrors(void) {
    securityExceptionOccured = TRUE; // A previous Save As was denied.
    assert(openStateFile("valid") == TRUE);
    assert(openStateFile("denied") == -2);
    assert(openStateFile("missing") == -3);
    assert(openStateFile("other") == FALSE);
}

static void testPathLength(void) {
    char path[MAX_PATH + 1], out[MAX_PATH + 1] = "unchanged";
    memset(path, 'x', MAX_PATH);
    path[MAX_PATH] = 0;
    assert(!copyPath(out, path));
    assert(!strcmp(out, "unchanged"));
    // Neither half of a rejected faceplate change may replace the active pair.
    assert(changeKml("good.kml", "content://original") == KML_APPLIED);
    assert(changeKml("other.kml", path) == KML_RESTORED);
    assert(changeKml(path, "assets/calculators/") == KML_RESTORED);
    assert(!strcmp(szCurrentKml, "good.kml"));
    assert(!strcmp(szEmuDirectory, "content://original"));
    path[MAX_PATH - 1] = 0;
    assert(copyPath(out, path));
    assert(!strcmp(out, path));
}

int main(void) {
    testPathLength();
    testOpenErrors();
    testModelCapabilities();
    testChangeKml();
    puts("App JNI tests passed");
    return 0;
}
