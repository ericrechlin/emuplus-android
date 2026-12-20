/*
 *   registers.c
 *
 *   This file is part of Emu28
 *
 *   Plus: the stack of the RPL calculators, all levels, in a window.
 *
 *   The stack pointers are the ones Copy Stack uses (see RPL.C).
 *
 */
#include "pch.h"
#include "Emu28.h"
#include "io.h"
#include "registers.h"
#if !defined REGISTERS_HOST
#include "REGWIN.H"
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
	{ 'P', _T("HP-28C"), 0x4F064, 0x4F069, 0x4F10B, 48, RPL_28C }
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
	return RegistersFormat(cCurrentRomType,RegPeek,FALSE,cp,nSize);
}

LRESULT OnToolRegisters(VOID)
{
	RegWinOpen(hApp,hWnd,_T("Emu28Stack"),_T("Stack"),RegText);
	return 0;
}
#endif
