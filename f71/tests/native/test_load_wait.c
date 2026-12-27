// SPDX-License-Identifier: GPL-2.0-or-later
#include "android-paste.c"

static int failures;
#define CHECK(c) do { if (!(c)) { ++failures; printf("line %d: %s\n", __LINE__, #c); } } while (0)

BOOL bDocumentAvail = TRUE, bDbgAutoStateCtrl;
HWND hWnd;
LPTSTR szTitle;
CHIPSET Chipset;
UINT nState = SM_SLEEP, nNextState = SM_SLEEP;
INT nDbgState;
DWORD dwWakeupDelay = 200;
static DWORD now, scanAt, cancelAt, abandonAt;
volatile DWORD dwKeyscnEntries;
DWORD dwKeyDownEntries;
BOOL bKeyDownLast;
static BYTE saved[14];
static int presses, releases, scans, down;
static UINT row, col;

DWORD GetTickCount(void) { return now; }
BOOL KeyscnRom(void) { return TRUE; }
BOOL KeyscnBusy(void) { return FALSE; }
BOOL OnWouldBreak(void) { return FALSE; }
BOOL CalculatorSleeps(void) { return Chipset.Shutdn; }
void Npeek(BYTE *p, DWORD address, UINT n) {
    if (n == 1 && address <= 0x2f46f && address > 0x2f46f - 14) *p = saved[0x2f46f - address];
    else memset(p, 0, n);
}
void Sleep(int ms) {
    while (ms-- > 0) {
        ++now;
        if (now == cancelAt) AndroidLoadCancel();
        if (now == abandonAt) AndroidLoadAbandon(TRUE);
        if (now == scanAt && down) {
            ++scans;
            ++dwKeyscnEntries;
            for (int i = 0; i < 14; ++i) saved[i] = col & (1u << i) ? 1u << row : 0;
        }
    }
}
void KeyboardEvent(BOOL press, UINT out, UINT in) {
    if (press) {
        ++presses;
        row = out;
        col = in;
        dwKeyDownEntries = dwKeyscnEntries;
        bKeyDownLast = TRUE;
        Chipset.IR15X = in & 0x8000;
        Chipset.Keyboard_Row[row] = in;
        Chipset.cycles += 40000;   // enough cycles for a tap, but the ROM has not scanned it
    } else {
        ++releases;
        Chipset.Keyboard_Row[out] = 0;
        Chipset.IR15X = 0;
    }
    down = press;
}
static void tap(UINT r, UINT c, DWORD delay, DWORD cancel, DWORD abandon) {
    nState = nNextState = SM_RUN;
    Chipset.Shutdn = TRUE;
    now = presses = releases = scans = 0;
    AndroidLoadAbandon(FALSE);
    scanAt = delay;
    cancelAt = cancel;
    abandonAt = abandon;
    HoldKey(TRUE, r, c);
    HoldKey(FALSE, r, c);
    CHECK(!down && presses == 1 && releases == 1);
    CHECK(now < 2000);
}
static DWORD busyUntil;
static BOOL cursor = TRUE;

BOOL CursorBlinks(void) { return cursor || now >= busyUntil; }
BYTE Read2(DWORD address) { return address == A_DSPBFS ? '>' : 7; }
BOOL WaitForSleepState(void) { return FALSE; }
BOOL PeekMessage(LPMSG m, HWND w, UINT lo, UINT hi, UINT remove) { return FALSE; }

static void rests(void) {
    nState = nNextState = SM_RUN;
    bAbandonLoad = bCancelLoad = FALSE;
    Chipset.Shutdn = TRUE;
    Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] = DON | WKE;
    cancelAt = abandonAt = 0;
    cursor = FALSE;
    now = 0;
    busyUntil = 800;
    CHECK(WaitIdle() && now >= busyUntil && now < 1000);
    now = 0;
    busyUntil = 20000;
    CHECK(!WaitIdle() && now >= LOAD_TIMEOUT && now < LOAD_TIMEOUT + 200);
    now = 0;
    abandonAt = 150;
    CHECK(!WaitIdle() && now < 250);
    abandonAt = bAbandonLoad = bCancelLoad = 0;
    cursor = TRUE;
    now = 0;
    CHECK(WaitIdle() && now < 200);
}
int main(void) {
    rests();
    tap(ROW_ENDLINE,COL_ENDLINE,100,0,0);
    CHECK(scans == 1);
    tap(ROW_ENDLINE,COL_ENDLINE,470,0,0); // KEYSAV still shows the previous END LINE
    CHECK(scans == 1);
    tap(ROW_ATTN,COL_ATTN,180,0,0);
    CHECK(scans == 1);
    tap(ROW_ENDLINE,COL_ENDLINE,3000,0,0);
    CHECK(scans == 0);
    // Cancel finishes this line. The next Load may press ATTN before ProgressBegin clears Cancel.
    tap(ROW_ENDLINE,COL_ENDLINE,180,50,0);
    CHECK(bCancelLoad && scans == 1);
    tap(ROW_ATTN,COL_ATTN,230,0,0);
    CHECK(bCancelLoad && scans == 1);
    tap(ROW_ENDLINE,COL_ENDLINE,3000,0,50);
    CHECK(scans == 0 && now < 200);
    tap(ROW_ON,COL_ON,400,0,0);
    CHECK(now < 200);
    if (!failures) puts("load and paste keyboard scan: ok");
    return failures != 0;
}
