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
 *   The variables of the 32S, 32SII and 22S and the registers of the 42S move in
 *   memory, so they are found through the calculator's own bitmap, pointer or
 *   variable directory.
 *
 */
#include "pch.h"
#include "Emu42.h"
#include "io.h"
#include "rpl.h"
#include "registers.h"

#define NIBREAL		16						// a real register: exponent (3), mantissa (12), sign (1)
#define NIBPACKED	13						// HP-10B: exponent and sign (3), binary mantissa (10)

// a register at a fixed address, under its own name
typedef struct
{
	LPCTSTR szLabel;
	DWORD   dwAddr;
} NAMED;

// Variables of which only the non zero ones take memory (32S, 32SII, 22S). A bitmap,
// read downwards from nibble dwMap (bit 3 first), says which exist; those are stored
// one behind the other, 16 nibbles each, in the order of the bits.
typedef struct
{
	DWORD dwMap;							// nibble of the bitmap with the bit of A
	DWORD dwPtr;							// 3 nibble offset (in this 1K) of the first variable, 0 = none
	DWORD dwStart;							// address of the first variable if dwPtr is 0
	INT   nVars;							// 26 for A..Z, 27 with i
	BOOL  bStatBits;						// every statistics register has its own bit
	BYTE  byStat[6];						// with one bit for all: place of each of szStat in memory
} VARS;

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
	DWORD dwReg;							// storage register 0
	INT   nRegs;
	INT   nRegStep;							// address of the next storage register
	BOOL  bStat;							// R4..R9 are the statistics registers
	BOOL  bPtr;								// the stack holds pointers to objects (HP-42S)
	CONST NAMED *pNamed;					// further registers, ends with a NULL label
	CONST VARS  *pVars;						// variables
} MODEL;

static CONST VARS v32s  = { 0x200EA, 0x200EE, 0,       27, FALSE, { 0, 1, 3, 2, 4, 5 } };
static CONST VARS v32sii= { 0x200FF, 0x200EF, 0,       27, TRUE,  { 0, 1, 2, 3, 4, 5 } };
static CONST VARS v22s  = { 0x2008F, 0,       0x200E5, 26, FALSE, { 0, 1, 3, 2, 4, 5 } };

static CONST LPCTSTR szStat[6] =
{
	_T("n"), _T("Sum x"), _T("Sum y"), _T("Sum x^2"), _T("Sum y^2"), _T("Sum xy")
};

static CONST NAMED n10b[] =
{
	{ _T("M"),     0x08095 },
	{ _T("R.0"),   0x0813A }, { _T("R.1"),   0x08149 }, { _T("R.2"),   0x08158 },
	{ _T("R.3"),   0x08167 }, { _T("R.4"),   0x08176 },
	{ _T("N"),     0x08183 }, { _T("I/YR"),  0x08190 }, { _T("PV"),    0x0819D },
	{ _T("PMT"),   0x081AA }, { _T("FV"),    0x081B7 },
	{ _T("CST"),   0x081D1 }, { _T("PRC"),   0x081DE }, { _T("MAR"),   0x081EB },
	{ NULL, 0 }
};
static CONST NAMED n14b[] =
{
	{ _T("n"),       0x2027E }, { _T("Sum x"),   0x2028E }, { _T("Sum y"),   0x202AE },
	{ _T("Sum x^2"), 0x2029E }, { _T("Sum y^2"), 0x202BE }, { _T("Sum xy"),  0x202CE },
	{ _T("N"),       0x20103 }, { _T("I/YR"),    0x20113 }, { _T("PV"),      0x20123 },
	{ _T("PMT"),     0x20143 }, { _T("FV"),      0x20133 },
	{ _T("CST"),     0x200E3 }, { _T("PRC"),     0x200F3 }, { _T("MAR"),     0x200D3 },
	{ NULL, 0 }
};
// financial variables, one behind the other from dwN on
#define TVM(dwN) { _T("N"),(dwN) }, { _T("I%YR"),(dwN)+16 }, { _T("PV"),(dwN)+32 }, \
				 { _T("PMT"),(dwN)+48 }, { _T("FV"),(dwN)+64 }, { NULL,0 }
static CONST NAMED n17b[]   = { TVM(0x504E7) };
static CONST NAMED n17bii[] = { TVM(0x504E8) };
static CONST NAMED n19bii[] = { TVM(0xC452A) };
static CONST NAMED n27s[]   = { TVM(0x5055B) };

static CONST MODEL aModel[] =
{
	{ 'L', 0x7DDE, _T("HP-32S"),     0x200D4, -16, 4, 0x20094, 0,       0,       0,  0,   FALSE, FALSE, NULL,   &v32s   },
	{ 'N', 0x5C5B, _T("HP 32SII"),   0x200D6, -16, 4, 0x20096, 0,       0,       0,  0,   FALSE, FALSE, NULL,   &v32sii },
	{ 'D', 0x5DD5, _T("HP-42S"),     0x500F4,  -5, 4, 0x500F9, 0,       0,       0,  0,   FALSE, TRUE,  NULL,   NULL    },
	{ 'U', 0xD4F7, _T("HP 17BII"),   0x501F5,  16, 4, 0x50688, 0x5001F, 0x50448, 10, 16,  FALSE, FALSE, n17bii, NULL    },
	{ 'Y', 0xEF9F, _T("HP 19BII"),   0xC419D,  16, 4, 0xC418D, 0xC4824, 0xC448A, 10, 16,  FALSE, FALSE, n19bii, NULL    },
	{ 'M', 0x2BC1, _T("HP-27S"),     0x501F1,  16, 1, 0,       0,       0x5045B, 10, 16,  FALSE, FALSE, n27s,   NULL    },
	{ 'T', 0x84EC, _T("HP-17B"),     0x501F4,  16, 1, 0,       0,       0x50447, 10, 16,  FALSE, FALSE, n17b,   NULL    },
	{ 'E', 0x14FC, _T("HP-10B"),     0x08016,  16, 1, 0,       0,       0x080A4, 10, 15,  TRUE,  FALSE, n10b,   NULL    },
	{ 'I', 0xCC7B, _T("HP-14B"),     0x20355,  16, 1, 0,       0,       0x20093, 4,  16,  FALSE, FALSE, n14b,   NULL    },
	{ 'F', 0xE66D, _T("HP-20S"),     0x08187,  16, 1, 0,       0,       0x08175, 10, -16, TRUE,  FALSE, NULL,   NULL    },
	{ 'C', 0x230B, _T("HP-21S"),     0x08187,  16, 1, 0,       0,       0x08175, 10, -16, TRUE,  FALSE, NULL,   NULL    },
	{ 'A', 0x0773, _T("HP-22S"),     0,        16, 1, 0,       0,       0,       0,  0,   FALSE, FALSE, NULL,   &v22s   },
	{ 'O', 0x598B, _T("HP-28S"),     0,         0, 0, 0,       0,       0,       0,  0,   FALSE, FALSE, NULL,   NULL    }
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

// HP-10B: the same number as a register of 16 nibbles would give
static INT PackedAt(DWORD dwAddress,LPTSTR cp,INT nSize)
{
	BYTE by[NIBPACKED],byNum[NIBREAL] = { 0 };
	INT  i,j;
	UINT u,uExp;

	pPeek(by,dwAddress - 3,NIBPACKED);
	uExp = by[0] | (by[1] << 4) | (by[2] << 8);

	for (i = NIBPACKED - 1; i >= 3; --i)	// binary to 12 decimal digits
	{
		u = by[i];
		for (j = 3; j < 15; ++j)
		{
			u += byNum[j] * 16;
			byNum[j] = (BYTE) (u % 10);
			u /= 10;
		}
		if (u) return 0;					// more than 12 digits
	}
	byNum[15] = (uExp & 0x400) ? 9 : 0;		// sign
	uExp &= 0x3FF;
	if (uExp > 999) return 0;
	byNum[0] = (BYTE) (uExp % 10);
	byNum[1] = (BYTE) (uExp / 10 % 10);
	byNum[2] = (BYTE) (uExp / 100);
	return RegBcd(byNum,cp,nSize);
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

// "name:  value" line of the register at dwAddress
static INT RegLine(CONST MODEL *pm,LPTSTR cp,INT nSize,INT nPos,LPCTSTR szLabel,DWORD dwAddress)
{
	TCHAR cNum[40];
	INT n;

	if (pm != NULL && pm->cType == 'E')
		n = PackedAt(dwAddress,cNum,ARRAYSIZEOF(cNum));
	else
		n = RealAt(dwAddress,FALSE,cNum,ARRAYSIZEOF(cNum));
	if (nPos >= 0) nPos = Put(cp,nSize,nPos,szLabel);
	return Line(cp,nSize,nPos,_T(":  "),n ? cNum : _T("-"));
}

static INT Variables(CONST VARS *pv,LPTSTR cp,INT nSize,INT nPos)
{
	DWORD dwAddress = pv->dwStart;
	TCHAR cLab[4];
	BYTE  byNib;
	INT   i;

	if (pv->dwPtr)
	{
		BYTE by[3];
		pPeek(by,pv->dwPtr,3);
		dwAddress = (pv->dwPtr & ~(DWORD) 0x3FF) + (by[0] | (by[1] << 4) | (by[2] << 8));
	}
	for (i = 0; i < pv->nVars + 6 && nPos >= 0; ++i)
	{
		INT nStat = i - pv->nVars;
		INT nBit = (nStat > 0 && !pv->bStatBits) ? pv->nVars : i;	// one bit for all six
		LPCTSTR szLabel = cLab;

		if (nStat >= 0)
		{
			szLabel = szStat[nStat];
			if (nStat == 0) nPos = Put(cp,nSize,nPos,_T("\r\n"));
		}
		else
		{
			cLab[0] = (TCHAR) (i < 26 ? _T('A') + i : _T('i'));
			cLab[1] = 0;
		}
		if (nPos < 0) break;
		pPeek(&byNib,pv->dwMap - nBit / 4,1);
		if (byNib & (8 >> (nBit % 4)))		// stored
		{
			if (nStat >= 0 && !pv->bStatBits)	// a block of six in an order of its own
				nPos = RegLine(NULL,cp,nSize,nPos,szLabel,dwAddress + 16 * pv->byStat[nStat]);
			else
			{
				nPos = RegLine(NULL,cp,nSize,nPos,szLabel,dwAddress);
				dwAddress += 16;
			}
		}
		else
		{
			nPos = Put(cp,nSize,nPos,szLabel);
			nPos = Line(cp,nSize,nPos,_T(":  "),_T("0"));
		}
	}
	return nPos;
}

//
// HP-42S: the storage registers are the matrix REGS in variable memory
//

#define D_HOMEDIR	0x500D1					// pointer to the variable directory
#define D_RAMEND	0x60000
#define OBJ_ARRAY	0x029BF					// prolog of a matrix
#define OBJ_CPLX	0x02977					// element type of a complex matrix

static DWORD Rd2(DWORD dwAddress)
{
	BYTE by[2];
	pPeek(by,dwAddress,2);
	return by[0] | (by[1] << 4);
}

// address of the object of the variable REGS, 0 if there is none
static DWORD FindRegs(VOID)
{
	static CONST BYTE byName[4] = { 'R', 'E', 'G', 'S' };
	DWORD dwDir = Rd5(D_HOMEDIR),dwEntry,dwOff;
	INT   i,n;

	if (dwDir < 0x50000 || dwDir >= D_RAMEND - 16) return 0;
	// the offset behind the prolog points to the newest variable
	dwEntry = dwDir + 8 + Rd5(dwDir + 8);
	for (n = 0; n < 4000; ++n)
	{
		if (dwEntry <= dwDir || dwEntry >= D_RAMEND - 16) break;
		if (Rd2(dwEntry) == 4)
		{
			for (i = 0; i < 4 && Rd2(dwEntry + 2 + 2 * i) == byName[i]; ++i) { }
			if (i == 4) return dwEntry + 12;	// behind length, name, length
		}
		dwOff = Rd5(dwEntry - 5);			// each entry knows the distance to the one before
		if (dwOff == 0 || dwOff + 5 > dwEntry) break;
		dwEntry -= 5 + dwOff;
	}
	return 0;
}

// a complex element, or a text stored in a register; 0 if neither
static INT CplxAt(DWORD dwAddress,LPTSTR cp,INT nSize)
{
	TCHAR cIm[40];
	INT   n,nPos;

	n = RealAt(dwAddress,FALSE,cp,nSize);
	if (!n || !RealAt(dwAddress + 16,FALSE,cIm,ARRAYSIZEOF(cIm))) return 0;
	nPos = Put(cp,nSize,n,cIm[0] == _T('-') ? _T(" -i") : _T(" i"));
	if (nPos < 0) return 0;
	nPos = Put(cp,nSize,nPos,cIm + (cIm[0] == _T('-')));
	return nPos < 0 ? 0 : nPos;
}

static INT TextAt(DWORD dwAddress,LPTSTR cp,INT nSize)
{
	BYTE by[NIBREAL];
	INT  i,nLen;

	pPeek(by,dwAddress,NIBREAL);
	nLen = by[14];
	if (by[15] != 1 || nLen > 6 || nSize < nLen + 3) return 0;
	cp[0] = _T('"');
	for (i = 0; i < nLen; ++i)
	{
		BYTE c = (BYTE) (by[2 * i] | (by[2 * i + 1] << 4));
		cp[i + 1] = (TCHAR) ((c >= 0x20 && c < 0x7F) ? c : '?');
	}
	cp[nLen + 1] = _T('"');
	cp[nLen + 2] = 0;
	return nLen + 2;
}

static INT Regs42(LPTSTR cp,INT nSize,INT nPos)
{
	DWORD dwObj = FindRegs(),dwType,dwRows,dwCols,dwData,i,nCount;
	UINT  uElem;

	nPos = Put(cp,nSize,nPos,_T("\r\n"));
	if (nPos < 0) return -1;
	// prolog, length, element type, number of dimensions, rows, columns, elements
	if (dwObj == 0 || Rd5(dwObj) != OBJ_ARRAY || Rd5(dwObj + 15) != 2)
		return Put(cp,nSize,nPos,_T("No storage registers (no matrix REGS).\r\n"));
	dwType = Rd5(dwObj + 10);
	dwRows = Rd5(dwObj + 20);
	dwCols = Rd5(dwObj + 25);
	dwData = dwObj + 30;
	uElem = dwType == OBJ_CPLX ? 32 : 16;
	nCount = dwRows * dwCols;
	if (   (dwType != OBJ_REAL && dwType != OBJ_CPLX) || dwRows > 9999 || dwCols > 9999
		|| dwData > D_RAMEND || nCount > (D_RAMEND - dwData) / uElem)
		return Put(cp,nSize,nPos,_T("The matrix REGS cannot be read.\r\n"));

	for (i = 0; i < nCount && nPos >= 0; ++i)
	{
		DWORD dwAddress = dwData + i * uElem;
		TCHAR cNum[96];
		TCHAR cLab[12];
		INT   n;

		n = uElem == 32 ? CplxAt(dwAddress,cNum,ARRAYSIZEOF(cNum))
						: RealAt(dwAddress,FALSE,cNum,ARRAYSIZEOF(cNum));
		if (!n && uElem == 16) n = TextAt(dwAddress,cNum,ARRAYSIZEOF(cNum));
		cLab[0] = 0;
		Put(cLab,ARRAYSIZEOF(cLab),0,i < 10 ? _T("R0") : _T("R"));
		PutNum(cLab,ARRAYSIZEOF(cLab),lstrlen(cLab),(UINT) i);
		nPos = Put(cp,nSize,nPos,cLab);
		nPos = Line(cp,nSize,nPos,_T(":  "),n ? cNum : _T("-"));
	}
	return nPos;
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
				lstrcpy(cLab,_T("R"));
				PutNum(cLab,ARRAYSIZEOF(cLab),1,i);
				if (pm->bStat && i >= 4)
				{
					lstrcat(cLab,_T(" ("));
					lstrcat(cLab,szStat[i - 4]);
					lstrcat(cLab,_T(")"));
				}
				nPos = RegLine(pm,cp,nSize,nPos,cLab,(DWORD) ((LONG) pm->dwReg + i * pm->nRegStep));
			}
		}
		if (nPos >= 0 && pm->pNamed)
		{
			CONST NAMED *p;

			nPos = Put(cp,nSize,nPos,_T("\r\n"));
			for (p = pm->pNamed; p->szLabel && nPos >= 0; ++p)
				nPos = RegLine(pm,cp,nSize,nPos,p->szLabel,p->dwAddr);
		}
		if (nPos >= 0 && pm->pVars)
		{
			nPos = Put(cp,nSize,nPos,_T("\r\n"));
			if (nPos >= 0) nPos = Variables(pm->pVars,cp,nSize,nPos);
		}
		if (nPos >= 0 && pm->cType == 'D') nPos = Regs42(cp,nSize,nPos);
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
static TCHAR cRegLast[REGISTERS_SIZE];

static VOID RegPeek(BYTE *pbyDest,DWORD dwAddress,UINT nCount)
{
	Npeek(pbyDest,dwAddress,nCount);
}

// the text twice, shown only when both reads agree (the calculator keeps running)
static VOID RegRefresh(VOID)
{
	static TCHAR c1[REGISTERS_SIZE],c2[REGISTERS_SIZE];
	LRESULT lTop;

	if (hRegEdit == NULL || nState != SM_RUN || !bDocumentAvail) return;
	RegistersFormat(cCurrentRomType,wRomCrc,RegPeek,c1,ARRAYSIZEOF(c1));
	RegistersFormat(cCurrentRomType,wRomCrc,RegPeek,c2,ARRAYSIZEOF(c2));
	if (lstrcmp(c1,c2) != 0 || lstrcmp(c1,cRegLast) == 0) return;
	lstrcpy(cRegLast,c1);
	lTop = SendMessage(hRegEdit,EM_GETFIRSTVISIBLELINE,0,0);
	SetWindowText(hRegEdit,c1);
	SendMessage(hRegEdit,EM_LINESCROLL,0,lTop);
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
