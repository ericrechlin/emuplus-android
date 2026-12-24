// Emu48+ switches for the shared Android layer (common/, see common/docs/CONFIG.md).
#pragma once

#define COMMON_APP_NAME "Emu48+"
#define COMMON_SAF_PATHS COMMON_SAF_PATHS_CHILD_SETDIR
#define COMMON_GETLASTERROR_ERRNO 1         // SDCARD.C pairs it with SetLastError (plus-windows.h)
#define COMMON_FACE_NATIVE_BGRX 1
#define COMMON_DIB_COLOR_TABLE_UPDATES_DIB 1 // LCD contrast on a cold start
#define COMMON_WCHAR_16BIT 1
#define COMMON_APP_WINDOWS_H "plus-windows.h"
extern int AndroidPictureHold(void);
extern void AndroidPictureHeld(void);
#define COMMON_PICTURE_HOLD() AndroidPictureHold() // HP 38G: a display blank for a moment (lcd-hold38.h)
#define COMMON_PICTURE_HELD() AndroidPictureHeld()
