// Emu42+ switches for the shared Android layer (common/, see common/docs/CONFIG.md).
#pragma once

#define COMMON_APP_NAME "Emu42+"
#define COMMON_SAF_PATHS COMMON_SAF_PATHS_MARKER
#define COMMON_SAF_MARKER "/__emu42_saf__/"
#define COMMON_ASSET_ROOT_ALIASES 1
#define COMMON_SCREEN_READBACK_BITBLT 1
#define COMMON_GDIFLUSH_SKIP() ScaleIsActive() // the face renderer repaints after scaling
#define COMMON_APP_WIN32_EXTRA "win32-plus.h"
