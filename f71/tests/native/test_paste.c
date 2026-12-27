// SPDX-License-Identifier: GPL-2.0-or-later
// The text of a Paste (paste-text.h), and when a line may go in (android-loadprog.c).
#include <jni.h>
#include <stdlib.h>
#include <string.h>
#include "pch.h"
#include "Emu71.h"
#include "io.h"
#include "LOADPROG.H"
#include "paste-text.h"

static int failures;
#define CHECK(c) do { if (!(c)) { ++failures; printf("line %d: %s\n", __LINE__, #c); } } while (0)

BOOL bDocumentAvail = TRUE;
HWND hWnd;
LPTSTR szTitle;
CHIPSET Chipset;
UINT nState = SM_RUN;
DWORD dwWakeupDelay = 200;
static DWORD now;
static int presses, calls;
static BOOL wakes;
BYTE Read2(DWORD address) { return *IRAM(address); }
DWORD GetTickCount(void) { return now; }
void Sleep(int ms) { now += ms; }
static void rest(BOOL asleep, BOOL cursor) {
    Chipset.Shutdn = asleep;
    Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] = cursor ? DON | WKE : 0;
}
void KeyboardEvent(BOOL press, UINT out, UINT in) {
    if (press) ++presses;
    else if (wakes) rest(TRUE, TRUE);
}
// The core asks whether there is text, then reads it.
LRESULT OnStackPaste(void) {
    const char *line = (const char *)AndroidClipboardData(CF_TEXT);
    ++calls;
    CHECK(line && !strcmp(line, "123") && AndroidClipboardData(CF_TEXT) == (HANDLE)line);
    return 0;
}
extern BOOL ReadyForPaste(VOID);
extern VOID PasteOneLine(LPCSTR);

static char why[256];
#define READ(units) PasteRead(units, sizeof(units) / sizeof(*units) - 1, &paste, why, sizeof(why))
static PASTETEXT paste;
static void refused(int result, const char *expected) {
    CHECK(!result && !paste.text && !strcmp(why, expected));
    if (strcmp(why, expected)) printf("%s\n", why);
}

static void text(void) {
    CHECK(READ(u"\xFEFF" u"10 A=1\r\n\r\n \t\r20\tB\xA0=2\n30 END") && paste.lines == 3);
    CHECK(!strcmp(paste.line[0], "10 A=1") && !strcmp(paste.line[1], "20 B =2") && !strcmp(paste.line[2], "30 END"));
    CHECK(paste.row[0] == 1 && paste.row[1] == 4 && paste.row[2] == 5);
    PasteFree(&paste);
    CHECK(READ(u"DISP 6*7\r\n") && paste.lines == 1 && !strcmp(paste.line[0], "DISP 6*7"));
    PasteFree(&paste);
    CHECK(READ(u"") && paste.lines == 0);
    PasteFree(&paste);
    CHECK(READ(u"\n\n \r") && paste.lines == 0);
    PasteFree(&paste);
    refused(READ(u"12\0X"), "The text has a character that the HP-71B does not take (U+0000). Nothing was pasted.");
    refused(READ(u"A\rB\0"  u"C"), "Line 2 of the text has a character that the HP-71B does not take (U+0000). Nothing was pasted.");
    refused(READ(u"10 A\r\n20 \u201cB\u201d"), "Line 2 of the text has a character that the HP-71B does not take: \"\u201c\" (U+201C). Nothing was pasted.");
    refused(READ(u"\u00e9"), "The text has a character that the HP-71B does not take: \"\u00e9\" (U+00E9). Nothing was pasted.");
    // two surrogates, as NewStringUTF() reads them
    refused(READ(u"\U0001F600"), "The text has a character that the HP-71B does not take: \"\xED\xA0\xBD\xED\xB8\x80\" (U+1F600). Nothing was pasted.");
}

int main(void) {
    text();
    rest(TRUE, TRUE);
    CHECK(ReadyForPaste() && !presses);
    PasteOneLine("123");
    CHECK(calls == 1 && !AndroidClipboardData(CF_TEXT));
    // A running program is left alone, and the wait has an end. A calculator that is off is switched on.
    rest(FALSE, FALSE);
    now = 0;
    CHECK(!ReadyForPaste() && !presses && now <= 2000);
    rest(TRUE, FALSE);
    now = 0;
    CHECK(!ReadyForPaste() && presses == 1 && now <= 4000);
    // WAIT rests between its steps with the display on and no cursor
    rest(TRUE, TRUE);
    *IRAM(0x2F479) = 1 << 2;
    CHECK(!ReadyForPaste() && presses == 1);
    *IRAM(0x2F479) = 0;
    wakes = TRUE;
    rest(TRUE, FALSE);
    CHECK(ReadyForPaste() && presses == 2);
    printf("Paste: %d failures\n", failures);
    return failures != 0;
}
