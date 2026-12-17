/*
 *   win32-string.h
 *
 *   Bounded Win32 string helpers used by the win32 layer.
 *
 *   Kept free of Android and Win32 headers so they can be compiled and
 *   unit-tested on a plain POSIX host (see test/native/test_win32_string.c).
 *
 *   SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef WIN32_STRING_H
#define WIN32_STRING_H

#include <stddef.h>

// lstrcpyn semantics: copy at most nMax - 1 characters and always terminate.
// Nothing is written when nMax <= 0. Returns pszDest.
char *win32_lstrcpyn(char *pszDest, const char *pszSrc, int nMax);

// GetFullPathName semantics for a path that is already absolute: on success
// returns the length copied, excluding the terminator. When the buffer is too
// small, returns the size needed (length + 1) and leaves the buffer untouched.
// *ppszFilePart, if given, points after the last separator, or is NULL.
unsigned long win32_full_path(const char *pszFile, unsigned long nBuffer, char *pszBuffer,
                              char **ppszFilePart, char cSeparator);

#endif
