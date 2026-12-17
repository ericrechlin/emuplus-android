/*
 *   win32-string.c
 *
 *   Bounded Win32 string helpers used by the win32 layer.
 *
 *   SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <string.h>
#include "win32-string.h"

char *win32_lstrcpyn(char *pszDest, const char *pszSrc, int nMax) {
	size_t n = 0;
	if (nMax <= 0)
		return pszDest;
	// Never read pszSrc past the bound: callers pass unterminated text (KML lexer).
	while (n < (size_t) nMax - 1 && pszSrc[n] != 0)
		++n;
	memcpy(pszDest, pszSrc, n);
	pszDest[n] = 0;
	return pszDest;
}

unsigned long win32_full_path(const char *pszFile, unsigned long nBuffer, char *pszBuffer,
                              char **ppszFilePart, char cSeparator) {
	size_t n = strlen(pszFile);
	if (pszBuffer == NULL || n >= nBuffer)
		return (unsigned long) n + 1;
	memcpy(pszBuffer, pszFile, n + 1);
	if (ppszFilePart != NULL) {
		*ppszFilePart = strrchr(pszBuffer, cSeparator);
		if (*ppszFilePart != NULL)
			(*ppszFilePart)++;
	}
	return (unsigned long) n;
}
