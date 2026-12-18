// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

// The HP-IL devices inside Emu71+ on Android: the adapters of
// HPILVID.H, HPILDISK.H and the DOSLINK device for the Android build. The
// portable engines are the ones of the Windows program (vendor/emu71plus:
// ilvideo/, ilper/, LIF.C, IMGFILE.C); these adapters own their lifetime and
// keep the media in the files of the app.

#ifndef ANDROID_HPIL_H
#define ANDROID_HPIL_H

#include "HPILDISK.H"
#include "HPILVID.H"
#include "android-doslink.h"

//#### the HP-IL video device: HPILVID.H, implemented by android-hpilvid.c

VOID AndroidGlassInvalidateAt(const char *who);	// android-terminal.c: the glass changed: have the view paint it
#define AndroidGlassInvalidate() AndroidGlassInvalidateAt(__func__)	// counted by caller (LargeScreen.counters())
BOOL HpilVideoStale(void);					// android-hpilvid.c: the view missed a change of the screen
VOID ScaleVideoChanged(void);					// android-hpilvid.c: the screen of the device changed, from the thread of the calculator

//#### the view of the Large Screen (android-terminal.c) ######################

struct FaceFrame;
BOOL AndroidTerminalStart(VOID);				// InitKML() of a script with a Terminal command
BOOL AndroidTerminalLayout(struct FaceFrame *ff, int w, int h);
VOID AndroidTerminalSkinChanged(VOID);			// the picture of the skin is installed
VOID AndroidTerminalStop(VOID);
BOOL AndroidTerminalPaint(HDC target, INT dx, INT dy);	// TRUE: the glass is the screen of the video device
VOID AndroidTerminalReleaseKeys(VOID);
BOOL AndroidTerminalDosKeyboard(VOID);
BOOL AndroidTerminalHintDown(int hint);
BOOL AndroidTerminalHintUp(VOID);
BOOL AndroidTerminalHintHeld(VOID);
INT AndroidTerminalScale(VOID);					// facewin-plus.c: the scale of the picture

#endif // ANDROID_HPIL_H

// The Large Screen entry points of SCALEWIN.H that the Windows build only declares under _WIN32
#ifndef _WIN32
extern int ScaleTerminalHintAt(int x, int y);		// 1..12 over a key hint of the strip, else 0
extern void ScaleTerminalHintPress(int hint);		// 0: no hint is pressed
extern HBITMAP ScaleTerminalCopyBitmap(void);
extern UINT ScaleTerminalText(LPSTR szText, UINT nSize);
#endif
