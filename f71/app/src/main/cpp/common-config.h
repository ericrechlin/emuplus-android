// Emu71+ switches for the shared Android layer (common/, see common/docs/CONFIG.md).
#pragma once

#define COMMON_APP_NAME "Emu71+"
#define COMMON_PHOTO_ASSET_MANAGER 1
#define COMMON_ANDROID_DIALOGS 1
// The core joins KML paths before opening them, like the Emu48+ core: children of a chosen SAF tree
#define COMMON_SAF_PATHS COMMON_SAF_PATHS_CHILD_SETDIR
// GdiFlush() repaints: counted by thread for the Large Screen's repaint counters
// (android-terminal.c, LargeScreen.counters()); it never skips one
int AndroidGdiFlushSeen(void);
#define COMMON_GDIFLUSH_SKIP() AndroidGdiFlushSeen()
#define COMMON_APP_WIN32_EXTRA "win32-plus.h"
