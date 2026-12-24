// Only the Win32 declarations and C library headers used by the shared layer.
#include <ctype.h>
#include <stdlib.h>
#include <limits.h>
#include <signal.h>
#include "win32-layer.h"
// A stream of Android's C library, which the host does not have; the test supplies it.
FILE *funopen(void *file, int (*read)(void *, char *, int), int (*write)(void *, const char *, int),
              off_t (*seek)(void *, off_t, int), int (*close)(void *));
