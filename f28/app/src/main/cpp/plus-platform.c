#include "core/pch.h"
#include "core/Emu28.h"
#include "core/scalewin.h"
#include "core/FACE.H"
#include <sys/stat.h>

DWORD GetFileAttributes(LPCTSTR path) {
    struct stat info;
    if (stat(path, &info)) return INVALID_FILE_ATTRIBUTES;
    return S_ISDIR(info.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}
DWORD GetModuleFileName(HINSTANCE instance, LPTSTR path, DWORD size) {
    return 0; /* Bundled ROMs live beside the installed scripts. */
}
DWORD GetEnvironmentVariable(LPCTSTR name, LPTSTR dest, DWORD size) {
    const char *value = getenv(name);
    if (!value) return 0;
    return strlcpy(dest, value, size);
}
BOOL IntersectRect(RECT *out, const RECT *a, const RECT *b) {
    RECT intersection = {max(a->left,b->left), max(a->top,b->top),
                         min(a->right,b->right), min(a->bottom,b->bottom)};
    if (intersection.left >= intersection.right || intersection.top >= intersection.bottom) {
        memset(out,0,sizeof *out);
        return FALSE;
    }
    *out = intersection;
    return TRUE;
}
BOOL EqualRect(const RECT *a, const RECT *b) {
    return !memcmp(a,b,sizeof *a);
}

/* MainScreenView owns Android zoom, pan and touch coordinates. Use the
   desktop core's fixed-surface drawing path for its backing bitmap. */
/* A face DIB is BGRX with the case's coverage in the X byte, inverted (0 is opaque, as a Windows
   DIB has it). The Android canvas takes premultiplied RGBA: the pixels outside the case stay
   transparent, so the theme shows through the rounded corners. */
static unsigned FaceDibToRgba(unsigned bgrx) {
    unsigned a = 255 - (bgrx >> 24), r = (bgrx >> 16) & 255, g = (bgrx >> 8) & 255, b = bgrx & 255;
    if (a == 0) return 0;
    if (a < 255) { r = (r * a + 127) / 255; g = (g * a + 127) / 255; b = (b * a + 127) / 255; }
    return (a << 24) | (b << 16) | (g << 8) | r;
}
BOOL bAllowScaling = FALSE;
BOOL ScaleIsActive(void) { return FALSE; }
BOOL ScaleKmlStart(LPCTSTR name, INT mul, INT div) {
    if (FaceSkinActive() && hMainDC && hMainDC->selectedBitmap) {
        HBITMAP bitmap = hMainDC->selectedBitmap;
        DWORD *pixels = (DWORD *)bitmap->bitmapBits;
        size_t count = (size_t)bitmap->bitmapInfoHeader->biWidth * bitmap->bitmapInfoHeader->biHeight;
        for (size_t i=0; i<count; i++) {
            pixels[i] = FaceDibToRgba(pixels[i]);
        }
    }
    return FALSE;
}
VOID ScaleKmlStop(void) {}
VOID ScaleDrawButton(UINT button, BOOL down) {}
VOID ScaleDrawAnnunciator(UINT id, BOOL set, BOOL lit, DWORD color) {}
BOOL ScaleHitKmlButton(UINT id, UINT x, UINT y) { return FALSE; }
VOID ScaleLcdChanged(void) {}
VOID ScaleLcdChangedRect(const RECT *rect) {}
VOID ScaleResizeWindow(void) {}
VOID ScaleUpdateWindowStyle(void) {}
HCURSOR ScaleZoneCursor(INT x,INT y,HCURSOR cursor) { return cursor; }
VOID ScaleSkinSettingsKey(LPCTSTR filename, LPTSTR key) {
    DWORD hash = 2166136261u;
    for (; *filename; ++filename) {
        unsigned char ch = (unsigned char)*filename;
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        hash = (hash ^ ch) * 16777619u;
    }
    snprintf(key, 16, "Zoom_%08X", hash);
}
BOOL bAllowScreenPixelStretching, bLockOrientation, bLockProportions, bScaleScreenSmoothly, bSnapToInteger;
BOOL ScaleRefreshMaximized(void) { return FALSE; }
VOID AdjustScaleWindowRect(LPRECT rect, DWORD style, BOOL menu) { AdjustWindowRect(rect,style,menu); }
