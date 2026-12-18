/* Host regression for the KML Zoomxy port: the REAL display.c renders the
 * LCD mask (the bitmap UpdateMainDisplay blits to the screen), driven here
 * with the real CreateLcdBitmap()/UpdateMainDisplay() over the real pixel
 * writers. tools/test_lcd_zoomxy.py builds display.c with its platform
 * includes swapped for tests/native/zoomxy_shim.h and #includes the result
 * below, so every code path but the window blit is the shipped one.
 *
 * Checks (issue: KML Zoomxy x y, Emu71 1.19 patch ported):
 *  - Zoom n with y unset (every skin today): dots exactly n wide and n tall,
 *    the mask byte-identical to Zoomxy n n — square Zoom is bit-identical.
 *  - Zoomxy 2 3: each lit LCD dot is exactly 2 wide and 3 tall, on the
 *    2/3 pixel grid; the LCD bitmap is 132*x by 8*y.
 *  - Zoomxy defaults and the KillKML reset leave Zoom-only skins square.
 *  - No lit dot writes outside the mask (guard zones untouched).
 */
#include "zoomxy_shim.h"

/* The engine symbol display.c calls that the harness never reaches: loading
 * skin bitmaps (no skin here — the mask is the rendered output). */
static HBITMAP LoadBitmapFile_shim(LPCTSTR szFilename, BOOL bPalette) { return NULL; }
static VOID DrawAnnunciator_shim(UINT nId, BOOL bSet, BOOL bLit, DWORD dwColor) { }
#define LoadBitmapFile LoadBitmapFile_shim
#define DrawAnnunciator DrawAnnunciator_shim

/* Large Screen hooks display.c calls since Emu71+ 1.20.18: the harness always
 * shows the LCD dots, and there is no HP-IL video device to notify. */
BOOL ScaleLcdShown(void) { return TRUE; }
void HpilVideoLcdChanged(void) { }
/* The resizable window of the Windows program (SCALEWIN.C); the Android app has none either. */
BOOL ScaleIsActive(void) { return FALSE; }
void ScaleResizeWindow(void) { }
void AdjustScaleWindowRect(LPRECT rect, DWORD style, BOOL menu) { }
void ScaleUpdateWindowStyle(void) { }
BOOL ScaleRefreshMaximized(void) { return FALSE; }
BOOL IntersectRect(RECT *out, const RECT *a, const RECT *b) { *out = *a; return TRUE; }

#include "display_gen.c"                /* the real display.c, shimmed */

/* Definitions for the externs the real display.c expects from the platform
 * and its siblings; nothing here substitutes rendering. */
CHIPSET Chipset;
CRITICAL_SECTION csLcdLock;
HWND hWnd;
BOOL bAlwaysOnTop;

static int failures = 0;

static void check(int ok, const char *what)
{
    if (!ok)
    {
        printf("FAIL %s\n", what);
        failures++;
    }
}

/* The dd[] chips of the real CHIPSET (types.h), addressed as display.c does. */
#define MASTER_IORAM Chipset.dd[MASTER].IORam
#define SLAVE1_IORAM Chipset.dd[SLAVE1].IORam

static void rows_on(UINT chip)                   /* the 8 LCD row masks */
{
    for (UINT i = 0; i < ARRAYSIZEOF(byRowTable); ++i)
        Chipset.dd[chip].IORam[byRowTable[i]] = 0xFF;
}

static void reset_chipset(void)
{
    ZeroMemory(&Chipset, sizeof(Chipset));
    /* display on, not blinking; contrast 0 (the preset KML palette) */
    MASTER_IORAM[DD1CTL & 0xFF] = DON;
    MASTER_IORAM[DCONTR & 0xFF] = 0;
}

/* One lit dot only: bit 0 of the first MASTER display word, and only the
 * first row's mask register open (the mask gates every row of the column). */
static void single_dot(void)
{
    reset_chipset();
    MASTER_IORAM[byRowTable[0]] = 0xFF;
    *(WORD *)&MASTER_IORAM[DD1ST & 0xFF] = 0x0001;
}

/* Every dot on: all display words of all three scan areas. */
static void all_dots(void)
{
    DWORD d;
    reset_chipset();
    rows_on(SLAVE1);
    rows_on(SLAVE2);
    rows_on(MASTER);
    for (d = (DD3ST & 0xFF); d < (DD3END & 0xFF); d += 2)
        *(WORD *)&SLAVE1_IORAM[d] = 0xFFFF;
    for (d = (DD2ST & 0xFF); d < (DD2END & 0xFF); d += 2)
        *(WORD *)&Chipset.dd[SLAVE2].IORam[d] = 0xFFFF;
    for (d = (DD1ST & 0xFF); d < (DD1END & 0xFF); d += 2)
        *(WORD *)&MASTER_IORAM[d] = 0xFFFF;
}

/* Render with the zoom pair (y = -1: Zoom x only, y unset) and return a
 * copy of the mask together with its geometry. */
static BYTE *render(UINT xzoom, UINT yzoom, INT *width, INT *height)
{
    BYTE *copy;
    DestroyLcdBitmap();
    nLcdZoom = xzoom;
    nLcdyZoom = yzoom;
    CreateLcdBitmap();
    UpdateMainDisplay();
    *width = (INT)bmiLcd.Lcd_bmih.biWidth;
    *height = (INT)(-bmiLcd.Lcd_bmih.biHeight);
    copy = malloc(zoomxy_mask_bytes);
    memcpy(copy, zoomxy_mask, zoomxy_mask_bytes);
    return copy;
}

/* The bounding box and ink weight of the non-zero mask bytes. */
static void mask_bbox(const BYTE *mask, INT width, INT height, INT *x0, INT *y0, INT *x1, INT *y1, INT *ink)
{
    *x0 = *y0 = INT_MAX;
    *x1 = *y1 = -1;
    *ink = 0;
    for (INT y = 0; y < height; ++y)
        for (INT x = 0; x < width; ++x)
            if (mask[y * width + x])
            {
                if (x < *x0) *x0 = x;
                if (x > *x1) *x1 = x;
                if (y < *y0) *y0 = y;
                if (y > *y1) *y1 = y;
                ++*ink;
            }
}

static void guards_untouched(const char *what)
{
    for (INT i = 0; i < ZOOMXY_GUARD; ++i)
        if (zoomxy_mask_alloc[i] != 0xA5 || zoomxy_mask_alloc[ZOOMXY_GUARD + zoomxy_mask_bytes + i] != 0xA5)
        {
            check(FALSE, what);
            return;
        }
}

int main(void)
{
    hPalette = (HPALETTE)CreateCompatibleBitmap(NULL, 1, 1);  /* assert-only */
    hMainDC = CreateCompatibleDC(NULL);   /* background, only blitted */
    hWindowDC = CreateCompatibleDC(NULL);
    InitializeCriticalSection(&csGDILock);
    InitializeCriticalSection(&csLcdLock);

    INT w, h, x0, y0, x1, y1, ink;
    BYTE *a, *b;

    /* --- Zoom n (y unset): square dots, bit-identical to Zoomxy n n ------ */
    for (UINT n = 1; n <= 4; ++n)
    {
        all_dots();
        a = render(n, (UINT)-1, &w, &h);
        check(w == (INT)(132 * n) && h == (INT)(8 * n), "Zoom n: mask is 132n x 8n");
        check(nLcdyZoom == n, "Zoom n: y zoom resolves to n");
        mask_bbox(a, w, h, &x0, &y0, &x1, &y1, &ink);
        check(ink == (INT)(132 * 8 * n * n), "Zoom n: every dot lit n x n");
        guards_untouched("Zoom n: no write outside the mask");
        all_dots();
        b = render(n, n, &w, &h);
        check(memcmp(a, b, zoomxy_mask_bytes) == 0, "Zoom n: mask identical to Zoomxy n n");
        free(a);
        free(b);
    }

    /* --- Zoomxy 2 3: dots exactly 2 wide, 3 tall ------------------------- */
    single_dot();
    a = render(2, 3, &w, &h);
    check(w == 264 && h == 24, "Zoomxy 2 3: mask is 264 x 24");
    mask_bbox(a, w, h, &x0, &y0, &x1, &y1, &ink);
    check(x1 - x0 + 1 == 2 && y1 - y0 + 1 == 3, "Zoomxy 2 3: one dot is 2 wide, 3 tall");
    check(ink == 2 * 3, "Zoomxy 2 3: the dot is exactly 2 x 3 pixels");
    check(x0 % 2 == 0 && y0 % 3 == 0, "Zoomxy 2 3: the dot sits on the 2/3 grid");
    guards_untouched("Zoomxy 2 3: no write outside the mask");
    free(a);

    all_dots();
    a = render(2, 3, &w, &h);
    mask_bbox(a, w, h, &x0, &y0, &x1, &y1, &ink);
    check(ink == 132 * 8 * 2 * 3, "Zoomxy 2 3: full display is 132*2 x 8*3 lit");
    check(x0 == 0 && y0 == 0 && x1 == w - 1 && y1 == h - 1, "Zoomxy 2 3: full display coverage");
    guards_untouched("Zoomxy 2 3 (all): no write outside the mask");
    free(a);

    /* --- the KillKML reset path: y back to unset after a Zoomxy skin ----- */
    nLcdyZoom = 3;                       /* a Zoomxy skin was loaded */
    nLcdyZoom = (UINT)-1;                /* KillKML resets it (kml.c) */
    all_dots();
    a = render(2, (UINT)-1, &w, &h);     /* next skin says only Zoom 2 */
    check(nLcdyZoom == 2 && h == 16, "after KillKML, Zoom-only skin stays square");
    free(a);

    /* --- every zoom pair 1..10 x 1..10 stays inside the mask ------------- */
    for (UINT x = 1; x <= 10; ++x)
        for (UINT y = 1; y <= 10; ++y)
        {
            all_dots();
            a = render(x, y, &w, &h);
            INT want_ink = 132 * 8 * x * y;
            mask_bbox(a, w, h, &x0, &y0, &x1, &y1, &ink);
            check(ink == want_ink, "zoom pair lights exactly x*y per dot");
            guards_untouched("zoom pair stays inside the mask");
            free(a);
            if (failures)
            {
                printf("      (at Zoomxy %u %u)\n", x, y);
                return 1;
            }
        }

    free(zoomxy_mask_alloc);            /* the last mask, for LeakSanitizer */
    printf(failures ? "%d failures\n" : "lcd zoomxy: all checks passed\n", failures);
    return failures != 0;
}
