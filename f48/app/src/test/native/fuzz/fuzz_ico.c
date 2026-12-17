// libFuzzer target for the .ico loader in win32-layer.c (LoadImage,
// DecodeBMPIcon, DecodePNGIcon). Icons come from KML folders the user picks.
// GPL-2.0-or-later.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "core/pch.h"
#include "win32-layer.h"

// Defined by the Windows-only SCALEWIN.C, which the Android build doesn't compile.
__attribute__((weak)) BOOL bLockOrientation, bSnapToInteger, bScaleScreenSmoothly,
	bLockProportions, bAllowScreenPixelStretching;
__attribute__((weak)) HCURSOR ScaleZoneCursor(INT x, INT y, HCURSOR hCursor) { (void) x; (void) y; return hCursor; }

static char path[] = "/tmp/fuzz-ico-XXXXXX.ico";
static void removeInput(void) { unlink(path); }
extern void win32Init(void);

int LLVMFuzzerInitialize(int *argc, char ***argv) {
	(void) argc; (void) argv;
	int fd = mkstemps(path, 4);
	if (fd < 0) abort();
	close(fd);
	atexit(removeInput);
	win32Init();	// as the app does at startup: sets the path prefixes CreateFile checks
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	FILE *f = fopen(path, "wb");
	if (!f) return 0;
	fwrite(data, 1, size, f);
	fclose(f);
	HANDLE icon = LoadImage(NULL, path, IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_LOADFROMFILE | LR_SHARED);
	if (icon) {
		HBITMAP bitmap = icon->icon;
		if (bitmap) {
			free(bitmap->bitmapBits);
			free(bitmap->bitmapInfo);
			free(bitmap);
		}
		free(icon);
	}
	return 0;
}
