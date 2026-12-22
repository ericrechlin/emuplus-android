/* Host platform shim for the real Emu71 display.c (tests/native/test_lcd_zoomxy.c).
 *
 * Supplies the Win32/GDI subset display.c touches: types, no-op drawing,
 * and a CreateDIBSection that allocates the LCD mask with guard zones the
 * test checks for out-of-bounds writes. No rendering is substituted: the
 * mask buffer pbyMask the emulator fills IS the rendered LCD.
 */
#ifndef ZOOMXY_SHIM_H
#define ZOOMXY_SHIM_H

#define WINAPI

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int INT, BOOL;
#define _T(x) x
#define TRUE 1
#define FALSE 0
#define NEAR
#define FAR
#define CONST const
#define ARRAYSIZEOF(a) (sizeof(a) / sizeof(a[0]))
#define ZeroMemory(p, n) memset((p), 0, (n))
#define CopyMemory(d, s, n) memcpy((d), (s), (n))
#define _ASSERT(x) assert(x)
#define VERIFY(f) ((VOID)(f))
typedef unsigned UINT;
typedef unsigned char BYTE, *LPBYTE;
typedef unsigned short WORD;
typedef uint32_t DWORD;
typedef void VOID;
typedef const char *LPCTSTR;
typedef char *LPTSTR;
typedef char TCHAR, CHAR;
typedef CHAR *LPSTR;
typedef DWORD COLORREF;
typedef uintptr_t DWORD_PTR, ULONG_PTR, LONG_PTR;
typedef int32_t LONG;
typedef short SHORT;
typedef VOID *HANDLE;
typedef HANDLE HINSTANCE, HRGN, HCURSOR, HICON, HHOOK;
typedef LONG LRESULT;
typedef UINT WPARAM;
typedef LONG LPARAM;
#define MAX_PATH 260
typedef union { struct { DWORD LowPart; LONG HighPart; }; uint64_t QuadPart; } LARGE_INTEGER;
#define MB_OK 0
#define MB_YESNO 4
#define MB_APPLMODAL 0
#define MB_SETFOREGROUND 0
#define MB_ICONINFORMATION 0
#define MB_ICONSTOP 0
#define MB_ICONEXCLAMATION 0
#define MB_YESNOCANCEL 3
#define PATCOPY 0
#define DIB_RGB_COLORS 0
typedef DWORD *LPDWORD;
typedef WORD *LPWORD;

/* The real Emu71 headers come after the GDI surface below (Emu71.h uses
 * HDC and CRITICAL_SECTION in its externs). */

typedef struct { int unused; } *HDC, *HBITMAP, *HBRUSH, *HPALETTE, *HWND, *HMENU, *HGDIOBJ;
typedef VOID *LPVOID;
typedef LONG *LPLONG;
typedef struct { LONG left, top, right, bottom; } RECT, *LPRECT;

typedef struct __attribute__((packed)) { BYTE b, g, r, e; } RGBQUAD;
typedef struct __attribute__((packed)) {
    DWORD biSize;
    LONG biWidth, biHeight;
    WORD biPlanes, biBitCount;
    DWORD biCompression, biSizeImage;
    LONG biXPelsPerMeter, biYPelsPerMeter;
    DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER, *LPBITMAPINFOHEADER;
typedef struct __attribute__((packed)) { BITMAPINFOHEADER bmiHeader; RGBQUAD bmiColors[1]; } BITMAPINFO, *LPBITMAPINFO;
#define BI_RGB 0

typedef struct { int lock; } CRITICAL_SECTION;

/* display.c (included after this shim by the test) includes the real
 * types.h/Emu71.h/ops.h/io.h/kml.h itself, in its original order, so the
 * display constants and the CHIPSET layout stay genuine. */

/* The externs display.c uses that the platform normally owns. */
CRITICAL_SECTION csGDILock;
HDC hWindowDC;
HPALETTE hPalette;
static VOID InitializeCriticalSection(CRITICAL_SECTION *cs) { cs->lock = 0; }
static VOID EnterCriticalSection(CRITICAL_SECTION *cs) { assert(!cs->lock); cs->lock = 1; }
static VOID LeaveCriticalSection(CRITICAL_SECTION *cs) { assert(cs->lock); cs->lock = 0; }
static VOID DeleteCriticalSection(CRITICAL_SECTION *cs) { cs->lock = 0; }

#define SRCCOPY 0x00CC0020
typedef VOID (*LPTIMECALLBACK)(UINT, UINT, DWORD_PTR, DWORD_PTR, DWORD_PTR);
#define TIME_PERIODIC 1
#define TIME_ONESHOT 0
static UINT timeSetEvent(UINT delay, UINT res, LPTIMECALLBACK cb, DWORD_PTR user, UINT type) { return 0; }
static UINT timeKillEvent(UINT id) { return 0; }
typedef struct { int unused; } *HWND_Z;

/* The mask DIB the test inspects: allocated with guard zones. */
#define ZOOMXY_GUARD 64
BYTE *zoomxy_mask;                     /* the buffer handed out (after the front guard) */
BYTE *zoomxy_mask_alloc;               /* the whole allocation (both guards) */
LONG zoomxy_mask_bytes;

static HDC CreateCompatibleDC(HDC hdc) { return (HDC)malloc(sizeof(int)); }
static HBITMAP CreateCompatibleBitmap(HDC hdc, INT w, INT h) { return (HBITMAP)malloc(sizeof(int)); }
static HGDIOBJ SelectObject(HDC hdc, HGDIOBJ o) { return o; }
static BOOL DeleteDC(HDC hdc) { free(hdc); return TRUE; }
static BOOL DeleteObject(HGDIOBJ o) { free(o); return TRUE; }
static HBRUSH CreateSolidBrush(COLORREF c) { return (HBRUSH)malloc(sizeof(int)); }
static HPALETTE CreateHalftonePalette(HDC hdc) { return (HPALETTE)malloc(sizeof(int)); }
static HPALETTE SelectPalette(HDC hdc, HPALETTE p, BOOL b) { return p; }
static UINT RealizePalette(HDC hdc) { return 0; }
static BOOL BitBlt(HDC d, INT x, INT y, INT w, INT h, HDC s, INT x2, INT y2, DWORD rop) { return TRUE; }
static BOOL GdiFlush(VOID) { return TRUE; }
static COLORREF GetPixel(HDC hdc, INT x, INT y) { return 0; }
static COLORREF SetPixel(HDC hdc, INT x, INT y, COLORREF c) { return 0; }
static BOOL FillRect(HDC hdc, const RECT *r, HBRUSH b) { return TRUE; }
static BOOL SetWindowOrgEx(HDC hdc, INT x, INT y, LPLONG p) { return TRUE; }
static BOOL InvalidateRect(HWND h, const RECT *r, BOOL b) { return TRUE; }
static BOOL GetClientRect(HWND h, LPRECT r) { return TRUE; }
static HMENU GetMenu(HWND h) { return NULL; }
static LONG_PTR GetWindowLongPtr(HWND h, INT i) { return 0; }
static BOOL SetWindowPos(HWND h, HWND a, INT x, INT y, INT cx, INT cy, UINT f) { return TRUE; }
static INT MulDiv(INT n, INT m, INT d) { return d ? (INT)(((LONG)n * m) / d) : 0; }

static HBITMAP CreateDIBSection(HDC hdc, const BITMAPINFO *bmi, UINT usage, LPVOID *bits, VOID *sec, DWORD off)
{
    LONG bytes = bmi->bmiHeader.biWidth * (-bmi->bmiHeader.biHeight);
    free(zoomxy_mask_alloc);            /* DestroyLcdBitmap precedes every new one */
    assert(bytes > 0);
    zoomxy_mask_alloc = malloc(bytes + 2 * ZOOMXY_GUARD);
    memset(zoomxy_mask_alloc, 0xA5, bytes + 2 * ZOOMXY_GUARD);
    zoomxy_mask = zoomxy_mask_alloc + ZOOMXY_GUARD;
    zoomxy_mask_bytes = bytes;
    *(BYTE **)bits = zoomxy_mask;
    return (HBITMAP)malloc(sizeof(int));
}


/* Window/timer surface for display.c's tail (StartDisplay/ResizeWindow). */
#define CALLBACK
#define GWL_STYLE 0
#define HWND_TOPMOST ((HWND)1)
#define HWND_NOTOPMOST ((HWND)2)
#define SWP_NOMOVE 0
#define SWP_NOZORDER 0
#define SWP_NOSIZE 0
#define SWP_NOACTIVATE 0
#define UNREFERENCED_PARAMETER(p) ((void)(p))
static int MessageBox(HWND h, LPCTSTR m, LPCTSTR t, UINT f) { return 0; }
#define lstrlen(s) strlen(s)
#define lstrcpy(d, s) strcpy((d), (s))
static BOOL PatBlt(HDC hdc, INT x, INT y, INT w, INT h, DWORD rop) { return TRUE; }
static BOOL AdjustWindowRect(LPRECT r, DWORD style, BOOL menu) { return TRUE; }
static BOOL IsRectEmpty(const RECT *r) { return (r->right <= r->left) || (r->bottom <= r->top); }


#define max(a,b) ((a) > (b) ? (a) : (b))
#define min(a,b) ((a) < (b) ? (a) : (b))
#define SetRectEmpty(r) memset((r), 0, sizeof *(r))
#define SetRect(r,x,y,xx,yy) (*(r) = (RECT){(x),(y),(xx),(yy)})
#endif /* ZOOMXY_SHIM_H */
