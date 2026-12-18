/* Emu71+ HP-IL video device. GPL-2.0-or-later. */
#ifndef _HPILVID_H
#define _HPILVID_H

#include "TERMINAL.H"

#if defined _WIN32 || defined EMUPLUS_PORT
enum { HPIL_VIDEO_OFF, HPIL_VIDEO_FIRST, HPIL_VIDEO_LAST };
void HpilVideoInit(void);
void HpilVideoDetach(void);
BOOL HpilVideoSize(int cols, int rows);	// the screen of the window, with the row of the internal screen
BOOL HpilVideoInternalScreen(void);			// View, Show Internal Screen is on
void HpilVideoShowInternalScreen(BOOL on);
void HpilVideoSnapshot(Terminal *snapshot);	// the screen of the window, the row of the internal screen in it
void HpilVideoOrder(int order);
int HpilVideoGetOrder(void);
WORD HpilVideoFrame(WORD frame);
void HpilVideoLock(void);
void HpilVideoUnlock(void);
void HpilVideoMessage(void);
void HpilVideoLcdChanged(void);			// the display of the calculator changed (HPILVID.C)
void HpilVideoTimer(void);					// the timer of the terminal: a loop display the ROM gave up
const Terminal *HpilVideoScreen(void);
DWORD HpilVideoStateSize(void);				// the screen in a saved calculator (FILES.C)
DWORD HpilVideoSaveState(BYTE *pbyData, DWORD dwSize);
BOOL HpilVideoLoadState(const BYTE *pbyData, DWORD dwSize);
#endif

#endif
