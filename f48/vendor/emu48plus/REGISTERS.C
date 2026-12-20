/*
 *   registers.c
 *
 *   This file is part of Emu48
 *
 *   Plus: the stack of the RPL calculators, all levels, in a window.
 *
 *   The stack pointers are the ones Copy Stack uses (see RPL.C).
 *
 */
#include "pch.h"
#include "Emu48.h"
#include "io.h"
#include "REGISTERS.H"
#if !defined REGISTERS_HOST
#include "REGWIN.H"

extern BOOL RPL_Metakernel(VOID);		// RPL.C
#endif

typedef struct
{
	BYTE  cType;							// calculator
	LPCTSTR szName;
	DWORD dwDskTop;							// stack pointer
	DWORD dwEditLine;						// end of the stack
	DWORD dwFlags;							// system flags
	INT   nRadixFlag;						// flag of the decimal comma
	INT   nKind;							// see RPLVIEW.H
} MODEL;

static CONST MODEL aModel[] =
{
	{ 'S', _T("HP 48SX"), 0x70579, 0x7057E, 0x706C5, 51, RPL_48 },
	{ 'G', _T("HP 48GX"), 0x806F8, 0x806FD, 0x80843, 51, RPL_48 },
	{ 'X', _T("HP 49G"), 0x806F8, 0x806FD, 0x80F02, 51, RPL_48 },
	{ '2', _T("HP 48gII"), 0x806F8, 0x806FD, 0x80F02, 51, RPL_48 },
	{ 'Q', _T("HP 49g+ / 50g"), 0x806F8, 0x806FD, 0x80F02, 51, RPL_48 }
};

BOOL RegistersFormat(BYTE cType,REGPEEK pPeek,BOOL bSkipLevel,LPTSTR cp,INT nSize)
{
	CONST MODEL *pm = NULL;
	BYTE  by[5],byFlag;
	DWORD dwTop,dwEnd;
	LPCTSTR sz;
	INT   nPos = 0,i;

	for (i = 0; i < (INT) (sizeof(aModel) / sizeof(aModel[0])); ++i)
		if (aModel[i].cType == cType) pm = &aModel[i];

	sz = pm ? pm->szName : _T("This calculator has no RPL stack.");
	while (*sz && nPos + 3 < nSize) cp[nPos++] = *sz++;
	for (sz = pm ? _T("\r\n\r\n") : _T("\r\n"); *sz && nPos + 1 < nSize; ) cp[nPos++] = *sz++;
	cp[nPos] = 0;
	if (pm == NULL) return TRUE;

	pPeek(by,pm->dwDskTop,5);
	dwTop = (DWORD) by[0] | ((DWORD) by[1] << 4) | ((DWORD) by[2] << 8) | ((DWORD) by[3] << 12) | ((DWORD) by[4] << 16);
	pPeek(by,pm->dwEditLine,5);
	dwEnd = (DWORD) by[0] | ((DWORD) by[1] << 4) | ((DWORD) by[2] << 8) | ((DWORD) by[3] << 12) | ((DWORD) by[4] << 16);
	if (bSkipLevel && dwEnd >= dwTop + 10) dwTop += 5;	// an extra object on level 1

	// HP49 family in algebraic mode (flag -95): the levels hold the history, entry and result
	if (cType == 'X' || cType == '2' || cType == 'Q')
	{
		pPeek(&byFlag,pm->dwFlags + (95 - 1) / 4,1);
		if (byFlag & (1 << ((95 - 1) & 3)))
		{
			sz = _T("Algebraic mode: each entry and its\r\nresult take a level.\r\n");
			while (*sz && nPos + 1 < nSize) cp[nPos++] = *sz++;
			cp[nPos] = 0;
		}
	}

	pPeek(&byFlag,pm->dwFlags + (DWORD) (pm->nRadixFlag - 1) / 4,1);
	return RplStack(pPeek,pm->nKind,(TCHAR) ((byFlag & (1 << ((pm->nRadixFlag - 1) & 3))) ? _T(',') : _T('.')),
					pm->dwFlags,dwTop,dwEnd,cp,nSize,nPos) >= 0;
}

#if !defined REGISTERS_HOST
static VOID RegPeek(BYTE *pbyDest,DWORD dwAddress,UINT nCount)
{
	Npeek(pbyDest,dwAddress,nCount);
}

static BOOL RegText(LPTSTR cp,INT nSize)
{
	if (!bDocumentAvail)
	{
		lstrcpyn(cp,_T("No calculator is open.\r\n"),nSize);
		return TRUE;
	}
	// the Metakernel keeps an object of its own on level 1
	return RegistersFormat(cCurrentRomType,RegPeek,RPL_Metakernel(),cp,nSize);
}

LRESULT OnToolRegisters(VOID)
{
	RegWinOpen(hApp,hWnd,_T("Emu48Stack"),_T("Stack"),RegText);
	return 0;
}
#endif
