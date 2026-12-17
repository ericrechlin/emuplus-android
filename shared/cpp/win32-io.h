// Convert a POSIX or serial byte count at the Win32 boundary.
// A short operation (including EOF) succeeds. Only errors are negative.
#pragma once
#include <sys/types.h>
#include "win32-layer.h"

static inline BOOL win32TransferResult(ssize_t count, LPDWORD transferred) {
	if (transferred) *transferred = count < 0 ? 0 : (DWORD)count;
	return count >= 0;
}
