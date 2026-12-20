/*
 *   registers.c
 *
 *   This file is part of Emu42
 *
 *   Plus: the stack and the registers of the models, in a window.
 *
 *   Where each model keeps its stack and its registers was found by storing known
 *   values in the real ROM and reading them back from the RAM, and each address was
 *   checked by writing a value to it and watching the calculator use it. That holds
 *   for the ROM images listed in aRom (the fingerprint is the one of the ROM that
 *   is loaded). Any other ROM shows no values: its addresses have not been checked.
 *
 */
#include "pch.h"
#include "Emu42.h"
#include "io.h"
#include "rpl.h"
#include "registers.h"

#define NIBREAL		16						// a real register: exponent (3), mantissa (12), sign (1)

typedef struct
{
	BYTE  cType;							// calculator
	WORD  wCrc;								// fingerprint of the ROM the addresses belong to
	LPCTSTR szName;
	DWORD dwX;								// address of X (the register, or for pointer stacks the pointer)
	INT   nStep;							// address of the next level up from X: dwX + nStep
	INT   nLevels;							// levels of the stack kept as registers
	DWORD dwLast;							// LAST X (register or pointer), 0 if unknown
	DWORD dwMode;							// nibble that is 0 in RPN mode (business models), 0 if none
	DWORD dwReg;							// storage register 0, the others follow every 16 nibbles
	INT   nRegs;
	BOOL  bPtr;								// the stack holds pointers to objects (HP-42S)
} MODEL;

static CONST MODEL aModel[] =
{
	{ 'L', 0x7DDE, _T("HP-32S"),     0x200D4, -16, 4, 0x20094, 0,       0,       0,  FALSE },
	{ 'N', 0x5C5B, _T("HP 32SII"),   0x200D6, -16, 4, 0x20096, 0,       0,       0,  FALSE },
	{ 'D', 0x5DD5, _T("HP-42S"),     0x500F4,  -5, 4, 0x500F9, 0,       0,       0,  TRUE  },
	{ 'U', 0xD4F7, _T("HP 17BII"),   0x501F5,  16, 4, 0x50688, 0x5001F, 0x50448, 10, FALSE },
	{ 'Y', 0xEF9F, _T("HP 19BII"),   0xC419D,  16, 4, 0xC418D, 0xC4824, 0xC448A, 10, FALSE },
	{ 'M', 0x2BC1, _T("HP-27S"),     0x501F1,  16, 1, 0,       0,       0,       0,  FALSE },
	{ 'T', 0x84EC, _T("HP-17B"),     0x501F4,  16, 1, 0,       0,       0x50447, 10, FALSE },
	{ 'E', 0x14FC, _T("HP-10B"),     0x08016,  16, 1, 0,       0,       0,       0,  FALSE },
	{ 'I', 0xCC7B, _T("HP-14B"),     0x20355,  16, 1, 0,       0,       0,       0,  FALSE },
	{ 'F', 0xE66D, _T("HP-20S"),     0x08187,  16, 1, 0,       0,       0,       0,  FALSE },
	{ 'C', 0x230B, _T("HP-21S"),     0x08187,  16, 1, 0,       0,       0,       0,  FALSE },
	{ 'A', 0x0773, _T("HP-22S"),     0,        16, 1, 0,       0,       0,       0,  FALSE },
	{ 'O', 0x598B, _T("HP-28S"),     0,         0, 0, 0,       0,       0,       0,  FALSE }
};

#define O_DSKTOP_	0xC0064					// HP-28S: stack pointer
#define O_EDITLINE_	0xC0069					// HP-28S: end of the stack
#define OBJ_REAL	0x02933					// prolog of a real object (HP-42S, HP-28S)
#define OBJ_NONE	(~(DWORD) 0)

static REGPEEK pPeek;

static DWORD Rd5(DWORD dwAddress)
{
	BYTE by[5];
	pPeek(by,dwAddress,5);
	return (DWORD) by[0] | ((DWORD) by[1] << 4) | ((DWORD) by[2] << 8) | ((DWORD) by[3] << 12) | ((DWORD) by[4] << 16);
}

// text of a real register of 16 nibbles; the same rules as the copy of X
static INT RegBcd(BYTE CONST *pbyNum,LPTSTR cp,INT nSize)
{
	INT  nMantLen = 12, nExpLen = 3;
	BYTE byNib;
	LONG v,lExp;
	BOOL bPflag,bExpflag;
	INT  i;
	TCHAR cDec = _T('.');

	lExp = 0;
	for (v = 1; nExpLen--; v *= 10)			// exponent
	{
		lExp += (LONG) *pbyNum++ * v;
	}
	if (lExp > v / 2) lExp -= v;			// negative exponent
	lExp -= nMantLen - 1;					// decimal point at the end of the mantissa

	i = 0;
	bPflag = FALSE;
	bExpflag = FALSE;

	for (v = (LONG) nMantLen - 1; v >= 0 || bPflag; v--)
	{
		if (v >= 0L) byNib = *pbyNum++;
		else         byNib = 0;

		if (!i)								// still delete zeros at the end
		{
			if (byNib == 0 && lExp && v > 0)
			{
				lExp++;
				continue;
			}
			bExpflag = v + lExp >= nMantLen || lExp < -nMantLen;
			bPflag = !bExpflag && v < -lExp;
		}

		if ((bExpflag && v == 0) || (!lExp && i))
		{
			if (i >= nSize) return 0;
			cp[i++] = cDec;
			if (v < 0)
			{
				if (i >= nSize) return 0;
				cp[i++] = _T('0');
			}
			bPflag = FALSE;
		}

		if (v >= 0 || bPflag)
		{
			if (i >= nSize) return 0;
			cp[i++] = (TCHAR) (byNib + _T('0'));
		}
		lExp++;
	}

	if (*pbyNum == 9)						// negative number
	{
		if (i >= nSize) return 0;
		cp[i++] = _T('-');
	}
	if (i >= nSize) return 0;
	cp[i] = 0;

	for (v = 0; v < (i / 2); v++)			// reverse the string
	{
		TCHAR cNib = cp[v];
		cp[v] = cp[i-v-1];
		cp[i-v-1] = cNib;
	}

	if (bExpflag)							// number with exponent
	{
		LONG lE = lExp - 1;
		TCHAR cDig[12];
		INT   n = 0;

		if (i + 12 >= nSize) return 0;
		cp[i++] = _T('E');
		if (lE < 0) { cp[i++] = _T('-'); lE = -lE; }
		do { cDig[n++] = (TCHAR) (_T('0') + lE % 10); lE /= 10; } while (lE);
		while (n) cp[i++] = cDig[--n];
		cp[i] = 0;
	}
	return i;
}

// a real number at dwAddress; for an object, with its prolog check
static INT RealAt(DWORD dwAddress,BOOL bObject,LPTSTR cp,INT nSize)
{
	BYTE byNum[NIBREAL];
	INT  i;

	if (bObject)
	{
		if (Rd5(dwAddress) != OBJ_REAL) return 0;
		dwAddress += 5;
	}
	pPeek(byNum,dwAddress,NIBREAL);
	for (i = 0; i < NIBREAL - 1; ++i)
		if (byNum[i] > 9) return 0;				// not a number (an unused level holds F)
	if (byNum[NIBREAL - 1] != 0 && byNum[NIBREAL - 1] != 9) return 0;
	return RegBcd(byNum,cp,nSize);
}

static INT Put(LPTSTR cp,INT nSize,INT nPos,LPCTSTR sz)
{
	while (*sz)
	{
		if (nPos + 1 >= nSize) return -1;
		cp[nPos++] = *sz++;
	}
	cp[nPos] = 0;
	return nPos;
}

static INT PutNum(LPTSTR cp,INT nSize,INT nPos,UINT u)
{
	TCHAR c[12];
	INT n = 0;
	do { c[n++] = (TCHAR) (_T('0') + u % 10); u /= 10; } while (u);
	if (nPos + n + 1 >= nSize) return -1;
	while (n) cp[nPos++] = c[--n];
	cp[nPos] = 0;
	return nPos;
}

// "label  value" line
static INT Line(LPTSTR cp,INT nSize,INT nPos,LPCTSTR szLabel,LPCTSTR szValue)
{
	if (nPos < 0) return -1;
	nPos = Put(cp,nSize,nPos,szLabel);
	if (nPos < 0) return -1;
	nPos = Put(cp,nSize,nPos,szValue);
	if (nPos < 0) return -1;
	return Put(cp,nSize,nPos,_T("\r\n"));
}

INT RegistersFormat(BYTE cType,WORD wCrc,REGPEEK pPeekFn,LPTSTR cp,INT nSize)
{
	CONST MODEL *pm = NULL;
	INT  nPos = 0,i;
	TCHAR cNum[40];
	TCHAR cLab[16];
	BYTE byNib;
	BOOL bRpn = TRUE;

	pPeek = pPeekFn;
	cp[0] = 0;
	for (i = 0; i < (INT) ARRAYSIZEOF(aModel); ++i)
		if (aModel[i].cType == cType) pm = &aModel[i];
	if (pm == NULL) return Put(cp,nSize,0,_T("No stack or registers for this calculator.")) ;

	nPos = Put(cp,nSize,nPos,pm->szName);
	nPos = Put(cp,nSize,nPos,_T("\r\n\r\n"));
	if (pm->wCrc != wCrc)
	{
		nPos = Put(cp,nSize,nPos,_T("This ROM revision has not been checked,\r\nso its registers are not shown."));
		return nPos;
	}

	if (pm->dwMode)							// business models: Y, Z and T only in RPN mode
	{
		pPeek(&byNib,pm->dwMode,1);
		bRpn = (byNib & 0xF) == 0;
		nPos = Put(cp,nSize,nPos,bRpn ? _T("RPN mode\r\n") : _T("ALG mode: only X\r\n"));
	}

	if (pm->cType == 'O')					// HP-28S: all levels of the RPL stack
	{
		DWORD dwTop = Rd5(O_DSKTOP_),dwEnd = Rd5(O_EDITLINE_);
		UINT  uDepth,l;

		uDepth = (dwEnd >= dwTop + 5) ? (UINT) ((dwEnd - dwTop) / 5 - 1) : 0;
		if (uDepth > 64) uDepth = 64;		// not a stack: stop here
		for (l = uDepth; l >= 1 && nPos >= 0; --l)
		{
			DWORD dwObj = Rd5(dwTop + (l - 1) * 5);
			LPCTSTR sz = cNum;

			if (!RealAt(dwObj,TRUE,cNum,ARRAYSIZEOF(cNum))) sz = _T("(not a real number)");
			cLab[0] = 0;
			Put(cLab,ARRAYSIZEOF(cLab),0,_T("Level "));
			PutNum(cLab,ARRAYSIZEOF(cLab),6,l);
			Put(cLab,ARRAYSIZEOF(cLab),lstrlen(cLab),_T(":  "));
			nPos = Line(cp,nSize,nPos,cLab,sz);
		}
		if (uDepth == 0) nPos = Put(cp,nSize,nPos,_T("The stack is empty.\r\n"));
		return nPos < 0 ? 0 : nPos;
	}

	{
		static CONST TCHAR szLevel[4][4] = { _T("X:"), _T("Y:"), _T("Z:"), _T("T:") };
		INT nLevels = bRpn ? pm->nLevels : 1;
		DWORD dwAddress;

		for (i = nLevels - 1; i >= 0 && nPos >= 0; --i)
		{
			LPCTSTR sz = cNum;
			INT n;

			if (pm->cType == 'A')			// HP-22S: the register of X follows an offset
				dwAddress = PlatoXAddress(pPeek);
			else
				dwAddress = (DWORD) ((LONG) pm->dwX + i * pm->nStep);
			if (pm->bPtr) dwAddress = Rd5(dwAddress);
			n = RealAt(dwAddress,pm->bPtr,cNum,ARRAYSIZEOF(cNum));
			if (!n) sz = _T("-");
			lstrcpy(cLab,szLevel[i]);
			lstrcat(cLab,_T("  "));
			nPos = Line(cp,nSize,nPos,cLab,sz);
		}
		if (nPos >= 0 && pm->dwLast)
		{
			DWORD dwAddr = pm->dwLast;
			LPCTSTR sz = cNum;

			if (pm->bPtr) dwAddr = Rd5(dwAddr);
			if (!RealAt(dwAddr,pm->bPtr,cNum,ARRAYSIZEOF(cNum))) sz = _T("-");
			nPos = Line(cp,nSize,nPos,_T("LAST X:  "),sz);
		}
		if (nPos >= 0 && pm->nRegs)
		{
			nPos = Put(cp,nSize,nPos,_T("\r\n"));
			for (i = 0; i < pm->nRegs && nPos >= 0; ++i)
			{
				LPCTSTR sz = cNum;

				if (!RealAt(pm->dwReg + 16 * i,FALSE,cNum,ARRAYSIZEOF(cNum))) sz = _T("-");
				lstrcpy(cLab,_T("R"));
				PutNum(cLab,ARRAYSIZEOF(cLab),1,i);
				lstrcat(cLab,_T(":  "));
				nPos = Line(cp,nSize,nPos,cLab,sz);
			}
		}
	}
	return nPos < 0 ? 0 : nPos;
}

#if !defined REGISTERS_HOST && !defined EMUPLUS_PORT_WEB	// the window; the web page shows the text itself
//################
//#
//#    Window
//#
//################

#define REG_TIMER	1
static HWND hRegWnd = NULL;
static HWND hRegEdit = NULL;
static HFONT hRegFont = NULL;
static TCHAR cRegLast[2048];

static VOID RegPeek(BYTE *pbyDest,DWORD dwAddress,UINT nCount)
{
	Npeek(pbyDest,dwAddress,nCount);
}

// the text twice, shown only when both reads agree (the calculator keeps running)
static VOID RegRefresh(VOID)
{
	TCHAR c1[2048],c2[2048];

	if (hRegEdit == NULL || nState != SM_RUN || !bDocumentAvail) return;
	RegistersFormat(cCurrentRomType,wRomCrc,RegPeek,c1,ARRAYSIZEOF(c1));
	RegistersFormat(cCurrentRomType,wRomCrc,RegPeek,c2,ARRAYSIZEOF(c2));
	if (lstrcmp(c1,c2) != 0 || lstrcmp(c1,cRegLast) == 0) return;
	lstrcpy(cRegLast,c1);
	SetWindowText(hRegEdit,c1);
}

static LRESULT CALLBACK RegWndProc(HWND hWnd_,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch (uMsg)
	{
	case WM_SIZE:
		if (hRegEdit) MoveWindow(hRegEdit,0,0,LOWORD(lParam),HIWORD(lParam),TRUE);
		return 0;
	case WM_TIMER:
		if (wParam == REG_TIMER) RegRefresh();
		return 0;
	case WM_CLOSE:
		DestroyWindow(hWnd_);
		return 0;
	case WM_DESTROY:
		KillTimer(hWnd_,REG_TIMER);
		hRegWnd = hRegEdit = NULL;
		if (hRegFont) { DeleteObject(hRegFont); hRegFont = NULL; }
		cRegLast[0] = 0;
		return 0;
	}
	return DefWindowProc(hWnd_,uMsg,wParam,lParam);
}

LRESULT OnToolRegisters(VOID)
{
	static BOOL bClass = FALSE;

	if (hRegWnd)							// already open: bring it to the front
	{
		SetForegroundWindow(hRegWnd);
		return 0;
	}
	if (!bClass)
	{
		WNDCLASS wc;
		ZeroMemory(&wc,sizeof(wc));
		wc.lpfnWndProc = RegWndProc;
		wc.hInstance = hApp;
		wc.hCursor = LoadCursor(NULL,IDC_ARROW);
		wc.hbrBackground = (HBRUSH) (COLOR_WINDOW + 1);
		wc.lpszClassName = _T("Emu42Registers");
		if (!RegisterClass(&wc)) return 0;
		bClass = TRUE;
	}
	hRegWnd = CreateWindow(_T("Emu42Registers"),_T("Stack and Registers"),WS_OVERLAPPEDWINDOW,
						   CW_USEDEFAULT,CW_USEDEFAULT,300,380,hWnd,NULL,hApp,NULL);
	if (hRegWnd == NULL) return 0;
	hRegEdit = CreateWindow(_T("EDIT"),_T(""),WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
							0,0,300,380,hRegWnd,NULL,hApp,NULL);
	hRegFont = CreateFont(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
						  CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,FIXED_PITCH | FF_MODERN,_T("Courier New"));
	if (hRegFont) SendMessage(hRegEdit,WM_SETFONT,(WPARAM) hRegFont,FALSE);
	ShowWindow(hRegWnd,SW_SHOW);
	RegRefresh();
	SetTimer(hRegWnd,REG_TIMER,250,NULL);
	return 0;
}

VOID RegistersClose(VOID)
{
	if (hRegWnd) DestroyWindow(hRegWnd);
}
#endif
