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
#if !defined REGISTERS_HOST && !defined EMUPLUS_PORT_WEB
#include "REGWIN.H"
#endif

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
	{ 'N', 0x8C95, _T("HP 32SII"),   0x200D6, -16, 4, 0x20096, 0,       0,       0,  0,   FALSE, FALSE, NULL,   &v32sii },
	{ 'D', 0x5DD5, _T("HP-42S"),     0x500F4,  -5, 4, 0x500F9, 0,       0,       0,  0,   FALSE, TRUE,  NULL,   NULL    },
	{ 'U', 0xD4F7, _T("HP 17BII"),   0x501F5,  16, 4, 0x50688, 0x5001F, 0x50448, 10, 16,  FALSE, FALSE, n17bii, NULL    },
	{ 'U', 0x748F, _T("HP 17BII"),   0x501F5,  16, 4, 0x50688, 0x5001F, 0x50448, 10, 16,  FALSE, FALSE, n17bii, NULL    },
	{ 'Y', 0xEF9F, _T("HP 19BII"),   0xC419D,  16, 4, 0xC418D, 0xC4824, 0xC448A, 10, 16,  FALSE, FALSE, n19bii, NULL    },
	{ 'M', 0x2BC1, _T("HP-27S"),     0x501F1,  16, 1, 0,       0,       0x5045B, 10, 16,  FALSE, FALSE, n27s,   NULL    },
	{ 'M', 0x2172, _T("HP-27S"),     0x501F1,  16, 1, 0,       0,       0x5045B, 10, 16,  FALSE, FALSE, n27s,   NULL    },
	{ 'T', 0x84EC, _T("HP-17B"),     0x501F4,  16, 1, 0,       0,       0x50447, 10, 16,  FALSE, FALSE, n17b,   NULL    },
	{ 'T', 0xCAA3, _T("HP-17B"),     0x501F4,  16, 1, 0,       0,       0x50447, 10, 16,  FALSE, FALSE, n17b,   NULL    },
	{ 'E', 0x14FC, _T("HP-10B"),     0x08016,  16, 1, 0,       0,       0x080A4, 10, 15,  TRUE,  FALSE, n10b,   NULL    },
	{ 'I', 0xCC7B, _T("HP-14B"),     0x20355,  16, 1, 0,       0,       0x20093, 4,  16,  FALSE, FALSE, n14b,   NULL    },
	{ 'F', 0xE66D, _T("HP-20S"),     0x08187,  16, 1, 0,       0,       0x08175, 10, -16, TRUE,  FALSE, NULL,   NULL    },
	{ 'C', 0x230B, _T("HP-21S"),     0x08187,  16, 1, 0,       0,       0x08175, 10, -16, TRUE,  FALSE, NULL,   NULL    },
	{ 'A', 0x0773, _T("HP-22S"),     0,        16, 1, 0,       0,       0,       0,  0,   FALSE, FALSE, NULL,   &v22s   },
};

#define OBJ_REAL	0x02933					// prolog of a real object (HP-42S)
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

// the object a HP-42S stack pointer points to: a real, or a complex number shown as "x iy"; 0 if neither
static INT ObjectAt(DWORD dwObject,LPTSTR cp,INT nSize)
{
	if (Rd5(dwObject) == OBJ_CPLX) return CplxAt(dwObject + 5,cp,nSize);
	return RealAt(dwObject,TRUE,cp,nSize);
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

// The HP 32SII (both ROM revisions, 5C5B and 8C95) while a fraction is typed, 2.3.5 shown as 2 3/5: X holds what
// came before the second period, 2.3, and the digits behind it are in the CPU's R3,
// newest first, ended by D, with their number in the last nibble. A flag in RAM says the
// second period was typed. The host test has no CPU: there R3 is read from a fake address.
#define REG_CPU			0x100000
#define FRAC_FLAG		0x20061
#define FRAC_DIGITS		8

static BOOL FractionEntry(LPTSTR cp,INT nSize)
{
	BYTE  byFlag,byR3[16];
	INT   nDigits,i,n = lstrlen(cp);
	TCHAR *pcPoint = NULL;

	pPeek(&byFlag,FRAC_FLAG,1);
	if (byFlag != 1) return FALSE;
#if defined REGISTERS_HOST
	pPeek(byR3,REG_CPU + 3 * 16,16);
#else
	CopyMemory(byR3,Chipset.R3,sizeof(byR3));
#endif
	nDigits = byR3[15];
	if (nDigits > FRAC_DIGITS || byR3[nDigits] != 0xD) return FALSE;
	for (i = 0; i < nDigits; ++i)
		if (byR3[i] > 9) return FALSE;
	for (i = 0; i < n; ++i)
	{
		if (cp[i] == _T('E')) return FALSE;	// not what the calculator shows as a number
		if (cp[i] == _T('.')) pcPoint = &cp[i];
	}
	if (n + 2 + nDigits >= nSize) return FALSE;
	if (pcPoint) *pcPoint = _T(' ');		// the whole number, a space, the numerator
	cp[n++] = _T('/');
	for (i = nDigits - 1; i >= 0; --i) cp[n++] = (TCHAR) (_T('0') + byR3[i]);
	cp[n] = 0;
	return TRUE;
}

BOOL RegistersShown(BYTE cType)
{
	INT i;

	for (i = 0; i < (INT) ARRAYSIZEOF(aModel); ++i)
		if (aModel[i].cType == cType) return TRUE;
	return FALSE;
}

INT RegistersFormat(BYTE cType,WORD wCrc,REGPEEK pPeekFn,LPTSTR cp,INT nSize)
{
	CONST MODEL *pm = NULL;
	INT  nPos = 0,i;
	TCHAR cNum[96];
	TCHAR cLab[16];
	BYTE byNib;
	BOOL bRpn = TRUE;

	pPeek = pPeekFn;
	cp[0] = 0;
	for (i = 0; i < (INT) ARRAYSIZEOF(aModel); ++i)
		if (aModel[i].cType == cType && (pm == NULL || aModel[i].wCrc == wCrc)) pm = &aModel[i];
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
			n = pm->bPtr ? ObjectAt(dwAddress,cNum,ARRAYSIZEOF(cNum)) : RealAt(dwAddress,FALSE,cNum,ARRAYSIZEOF(cNum));
			if (n && i == 0 && pm->cType == 'N') FractionEntry(cNum,ARRAYSIZEOF(cNum));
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
			if (!(pm->bPtr ? ObjectAt(dwAddr,cNum,ARRAYSIZEOF(cNum)) : RealAt(dwAddr,FALSE,cNum,ARRAYSIZEOF(cNum)))) sz = _T("-");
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

//################
//#
//#    Writing a value (Edit Mode)
//#
//################

typedef struct
{
	DWORD dwAddr;							// of the register, or of the pointer to it
	BOOL  bPtr;								// HP-42S stack: the pointer to a real object
	BOOL  bPacked;							// HP-10B
	BOOL  bNoZero;							// a variable: zero would give up its memory
} PLACE;

// the register at dwAddress holds a number
static BOOL IsNumber(BOOL bPacked,DWORD dwAddress)
{
	TCHAR cNum[40];

	if (bPacked) return PackedAt(dwAddress,cNum,ARRAYSIZEOF(cNum)) != 0;
	return RealAt(dwAddress,FALSE,cNum,ARRAYSIZEOF(cNum)) != 0;
}

static BOOL Place(PLACE *pl,DWORD dwAddress,BOOL bPacked)
{
	pl->dwAddr = dwAddress;
	pl->bPacked = bPacked;
	return IsNumber(bPacked,dwAddress);
}

// where the value shown as szLabel is kept; FALSE if it cannot be changed
static BOOL Locate(CONST MODEL *pm,BOOL bStack,LPCTSTR szLabel,PLACE *pl)
{
	TCHAR cLab[24];
	CONST NAMED *p;
	BYTE  byNib;
	INT   i;

	ZeroMemory(pl,sizeof(*pl));
	if (bStack)
	{
		static CONST LPCTSTR szLevel[4] = { _T("X"), _T("Y"), _T("Z"), _T("T") };
		BOOL  bRpn = TRUE;
		DWORD dwAddress = 0;

		if (pm->dwMode)
		{
			pPeek(&byNib,pm->dwMode,1);
			bRpn = (byNib & 0xF) == 0;
		}
		// Business models in algebraic mode (the HP-17B and 27S have no other) go on with
		// a copy of their own: a value written here would be shown and never used
		if (!bRpn || pm->cType == 'T' || pm->cType == 'M') return FALSE;
		if (lstrcmp(szLabel,_T("LAST X")) == 0)
			dwAddress = pm->dwLast;
		else
			for (i = 0; i < pm->nLevels; ++i)
				if (lstrcmp(szLabel,szLevel[i]) == 0)
					dwAddress = (pm->cType == 'A') ? PlatoXAddress(pPeek) : (DWORD) ((LONG) pm->dwX + i * pm->nStep);
		if (dwAddress == 0) return FALSE;
		if (pm->bPtr)
		{
			TCHAR cNum[40];
			DWORD dwObj = Rd5(dwAddress);

			pl->dwAddr = dwAddress;
			pl->bPtr = TRUE;
			pPeek(&byNib,dwObj + 5 + NIBREAL - 1,1);
			return (byNib == 0 || byNib == 9) && RealAt(dwObj,TRUE,cNum,ARRAYSIZEOF(cNum)) != 0;
		}
		return Place(pl,dwAddress,FALSE);	// the stack is never packed
	}

	for (i = 0; i < pm->nRegs; ++i)
	{
		lstrcpy(cLab,_T("R"));
		PutNum(cLab,ARRAYSIZEOF(cLab),1,i);
		if (pm->bStat && i >= 4)
		{
			lstrcat(cLab,_T(" ("));
			lstrcat(cLab,szStat[i - 4]);
			lstrcat(cLab,_T(")"));
		}
		if (lstrcmp(szLabel,cLab) == 0)
			return Place(pl,(DWORD) ((LONG) pm->dwReg + i * pm->nRegStep),pm->cType == 'E');
	}
	for (p = pm->pNamed; p != NULL && p->szLabel != NULL; ++p)
		if (lstrcmp(szLabel,p->szLabel) == 0) return Place(pl,p->dwAddr,pm->cType == 'E');

	if (pm->pVars != NULL)
	{
		CONST VARS *pv = pm->pVars;
		DWORD dwAddress = pv->dwStart;

		if (pv->dwPtr)
		{
			BYTE by[3];
			pPeek(by,pv->dwPtr,3);
			dwAddress = (pv->dwPtr & ~(DWORD) 0x3FF) + (by[0] | (by[1] << 4) | (by[2] << 8));
		}
		for (i = 0; i < pv->nVars + 6; ++i)
		{
			INT nStat = i - pv->nVars;
			INT nBit = (nStat > 0 && !pv->bStatBits) ? pv->nVars : i;
			BOOL bStored,bMatch;

			if (nStat >= 0)
				bMatch = lstrcmp(szLabel,szStat[nStat]) == 0;
			else
			{
				cLab[0] = (TCHAR) (i < 26 ? _T('A') + i : _T('i'));
				cLab[1] = 0;
				bMatch = lstrcmp(szLabel,cLab) == 0;
			}
			pPeek(&byNib,pv->dwMap - nBit / 4,1);
			bStored = (byNib & (8 >> (nBit % 4))) != 0;
			if (bMatch)
			{
				if (!bStored) return FALSE;	// takes no memory yet
				if (nStat >= 0 && !pv->bStatBits) dwAddress += 16 * pv->byStat[nStat];
				else pl->bNoZero = TRUE;
				pl->dwAddr = dwAddress;
				return IsNumber(FALSE,dwAddress);
			}
			if (bStored && (nStat < 0 || pv->bStatBits)) dwAddress += 16;
		}
	}

	if (pm->cType == 'D' && szLabel[0] == _T('R'))	// an element of the matrix REGS
	{
		DWORD dwObj = FindRegs(),dwCount,u = 0;
		LPCTSTR s = szLabel + 1;

		if (*s < _T('0') || *s > _T('9')) return FALSE;
		while (*s >= _T('0') && *s <= _T('9') && u < 100000000) u = u * 10 + (*s++ - _T('0'));
		if (*s != 0 || dwObj == 0 || Rd5(dwObj) != OBJ_ARRAY || Rd5(dwObj + 15) != 2) return FALSE;
		if (Rd5(dwObj + 10) != OBJ_REAL || Rd5(dwObj + 20) > 9999 || Rd5(dwObj + 25) > 9999) return FALSE;
		dwCount = Rd5(dwObj + 20) * Rd5(dwObj + 25);
		if (u >= dwCount || dwObj + 30 + (u + 1) * 16 > D_RAMEND) return FALSE;
		pl->dwAddr = dwObj + 30 + u * 16;
		return IsNumber(FALSE,pl->dwAddr);
	}
	return FALSE;
}

// "-1.5E-3" (a decimal comma will do) to the 16 nibbles of a real; NULL or what is wrong
static LPCTSTR Number(LPCTSTR s,BYTE *pbyNum,BOOL *pbZero)
{
	static CONST TCHAR szNot[] = _T("Please enter a number, for example -12.5 or 6.02E23.");
	BYTE byDigit[12];
	INT  nDigits = 0,nSeen = 0,i;
	LONG lExp = -1,lGiven = 0;
	BOOL bNeg,bPoint = FALSE,bNegExp = FALSE;

	ZeroMemory(pbyNum,NIBREAL);
	ZeroMemory(byDigit,sizeof(byDigit));
	while (*s == _T(' ')) ++s;
	bNeg = *s == _T('-');
	if (*s == _T('-') || *s == _T('+')) ++s;
	for (;; ++s)
	{
		if ((*s == _T('.') || *s == _T(',')) && !bPoint)
		{
			bPoint = TRUE;
			continue;
		}
		if (*s < _T('0') || *s > _T('9')) break;
		if (++nSeen > 400) return szNot;
		if (nDigits == 0 && *s == _T('0'))	// a leading zero
		{
			if (bPoint) --lExp;
			continue;
		}
		if (!bPoint) ++lExp;
		if (nDigits < 12) byDigit[nDigits] = (BYTE) (*s - _T('0'));
		else if (*s != _T('0')) return _T("The calculator keeps 12 digits.");
		++nDigits;
	}
	if (nSeen == 0) return szNot;
	if (*s == _T('E') || *s == _T('e'))
	{
		++s;
		bNegExp = *s == _T('-');
		if (*s == _T('-') || *s == _T('+')) ++s;
		if (*s < _T('0') || *s > _T('9')) return szNot;
		for (; *s >= _T('0') && *s <= _T('9'); ++s)
			if (lGiven < 10000) lGiven = lGiven * 10 + (*s - _T('0'));
	}
	while (*s == _T(' ')) ++s;
	if (*s != 0) return szNot;

	*pbZero = nDigits == 0;
	if (*pbZero) return NULL;
	lExp += bNegExp ? -lGiven : lGiven;
	if (lExp > 499 || lExp < -499) return _T("The exponent must be between -499 and 499.");
	if (lExp < 0) lExp += 1000;
	for (i = 0; i < 3; ++i, lExp /= 10) pbyNum[i] = (BYTE) (lExp % 10);
	for (i = 0; i < 12; ++i) pbyNum[14 - i] = byDigit[i];
	pbyNum[15] = (BYTE) (bNeg ? 9 : 0);
	return NULL;
}

// the same number in the 13 nibbles of an HP-10B register
static VOID Pack(BYTE CONST *pbyNum,BYTE *pbyDest)
{
	UINT uExp = pbyNum[0] + 10 * pbyNum[1] + 100 * pbyNum[2];
	INT  i,j;

	ZeroMemory(pbyDest,NIBPACKED);
	if (pbyNum[15] == 9) uExp |= 0x400;
	for (i = 0; i < 3; ++i) pbyDest[i] = (BYTE) ((uExp >> (4 * i)) & 0xF);
	for (i = 14; i >= 3; --i)				// decimal to binary, digit by digit
	{
		UINT u = pbyNum[i];
		for (j = 3; j < NIBPACKED; ++j)
		{
			u += pbyDest[j] * 10;
			pbyDest[j] = (BYTE) (u & 0xF);
			u >>= 4;
		}
	}
}

static CONST MODEL *Model(BYTE cType,WORD wCrc)
{
	INT i;

	for (i = 0; i < (INT) ARRAYSIZEOF(aModel); ++i)
		if (aModel[i].cType == cType && aModel[i].wCrc == wCrc) return &aModel[i];
	return NULL;
}

BOOL RegistersCanWrite(BYTE cType,WORD wCrc,REGPEEK pPeekFn,BOOL bStack,LPCTSTR szLabel)
{
	CONST MODEL *pm = Model(cType,wCrc);
	PLACE pl;

	pPeek = pPeekFn;
	return pm != NULL && Locate(pm,bStack,szLabel,&pl);
}

LPCTSTR RegistersWrite(BYTE cType,WORD wCrc,REGPEEK pPeekFn,REGPOKE pPoke,REGTEMP pTemp,
					   BOOL bStack,LPCTSTR szLabel,LPCTSTR szValue)
{
	CONST MODEL *pm = Model(cType,wCrc);
	PLACE pl;
	BYTE  byNum[NIBREAL],byPacked[NIBPACKED],byAddr[5];
	BOOL  bZero = FALSE;
	LPCTSTR szError;
	DWORD dwObj;
	INT   i;

	pPeek = pPeekFn;
	if (pm == NULL || !Locate(pm,bStack,szLabel,&pl)) return _T("This value cannot be changed.");
	if ((szError = Number(szValue,byNum,&bZero)) != NULL) return szError;
	if (bZero && pl.bNoZero)
		return _T("A variable that becomes zero gives up its memory.\r\nStore the zero with the calculator's keys.");

	if (pl.bPtr)							// HP-42S: a new object, levels may share the old one
	{
		for (i = 0; i < 5; ++i) byAddr[i] = (BYTE) ((OBJ_REAL >> (4 * i)) & 0xF);
		dwObj = pTemp(5 + NIBREAL);
		if (dwObj == 0) return _T("The calculator has not enough free memory.");
		pPoke(byAddr,dwObj,5);
		pPoke(byNum,dwObj + 5,NIBREAL);
		for (i = 0; i < 5; ++i) byAddr[i] = (BYTE) ((dwObj >> (4 * i)) & 0xF);
		pPoke(byAddr,pl.dwAddr,5);
	}
	else if (pl.bPacked)
	{
		Pack(byNum,byPacked);
		pPoke(byPacked,pl.dwAddr - 3,NIBPACKED);
	}
	else
		pPoke(byNum,pl.dwAddr,NIBREAL);
	return NULL;
}

#if !defined REGISTERS_HOST && !defined EMUPLUS_PORT_WEB	// the window; the web page shows the text itself
//################
//#
//#    Window
//#
//################

static VOID RegPeek(BYTE *pbyDest,DWORD dwAddress,UINT nCount)
{
	Npeek(pbyDest,dwAddress,nCount);
}

static VOID RegPoke(BYTE CONST *pbySrc,DWORD dwAddress,UINT nCount)
{
	Nwrite((BYTE *) pbySrc,dwAddress,nCount);
}

static BOOL RegText(LPTSTR cp,INT nSize)
{
	if (!bDocumentAvail)
	{
		lstrcpyn(cp,_T("No calculator is open.\r\n"),nSize);
		return TRUE;
	}
	return RegistersFormat(cCurrentRomType,wRomCrc,RegPeek,cp,nSize) != 0;
}

static BOOL RegShown(VOID)
{
	return !bDocumentAvail || RegistersShown(cCurrentRomType);
}

static BOOL RegCanWrite(BOOL bStack,LPCTSTR szLabel)
{
	return bDocumentAvail && RegistersCanWrite(cCurrentRomType,wRomCrc,RegPeek,bStack,szLabel);
}

static VOID WaitShutdn(VOID)
{
	DWORD dwRefTime = timeGetTime();

	while (!Chipset.Shutdn && timeGetTime() - dwRefTime < 1500L) Sleep(1);
}

// X is also what the display shows: have the calculator draw it again, with the key
// that Paste Stack uses. The business models have no key that only does that; their
// display catches up with the next key.
static VOID Redisplay(VOID)
{
	BYTE  byDisplayOn,byFlag = 0;
	DWORD dwFlag = 0;

	byDisplayOn = isModelBert(cCurrentRomType) ? Chipset.b.IORam[BCONTRAST] : Chipset.IORam[DSPCTL];
	if ((byDisplayOn & DON) == 0) return;

	switch (cCurrentRomType)
	{
	case 'A': case 'C': case 'E': case 'F':
		KeyboardEvent(TRUE,1,1);			// <=
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE,1,1);
		break;
	case 'L': case 'N':
		dwFlag = cCurrentRomType == 'L' ? L_SysFlags+1 : N_SysFlags+3;
		Npeek(&byFlag,dwFlag,1);			// stack lift, to be kept
		KeyboardEvent(TRUE,0,0x8000);		// <ON><C>
		KeyboardEvent(TRUE,3,64);
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE,3,64);
		KeyboardEvent(FALSE,0,0x8000);
		break;
	case 'D':
		KeyboardEvent(TRUE,0,0x8000);		// <ON>
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE,0,0x8000);
		break;
	default:
		return;
	}
	WaitShutdn();
	if (dwFlag && Chipset.Shutdn) Nwrite(&byFlag,dwFlag,1);
}

// The calculator keeps running while the window reads it, but a value is only written
// while the CPU waits for a key and the emulation thread is asleep.
static LPCTSTR RegWrite(BOOL bStack,LPCTSTR szLabel,LPCTSTR szValue)
{
	static CONST TCHAR szBusy[] = _T("The calculator is busy. Try again when it has stopped.");
	LPCTSTR szError;

	if (!bDocumentAvail || nState != SM_RUN) return _T("No calculator is running.");
	if (WaitForSleepState()) return szBusy;	// wait for cpu SHUTDN then sleep state

	szError = RegistersWrite(cCurrentRomType,wRomCrc,RegPeek,RegPoke,RPL_CreateTemp,bStack,szLabel,szValue);

	SwitchToState(SM_RUN);
	while (nState != nNextState) Sleep(0);
	if (szError == NULL && bStack && lstrcmp(szLabel,_T("X")) == 0) Redisplay();
	ResumeDebugger();
	return szError;
}

static BOOL RegGetEditMode(VOID)
{
	return ReadSettingsInt(_T("Settings"),_T("RegistersEditMode"),0) != 0;
}

static VOID RegSetEditMode(BOOL bOn)
{
	WriteSettingsInt(_T("Settings"),_T("RegistersEditMode"),bOn);
}

static CONST REGWINDATA sRegWin =
{
	_T("Emu42Registers"), _T("Stack and Registers"),
	RegShown, RegText, RegCanWrite, RegWrite, RegGetEditMode, RegSetEditMode
};

LRESULT OnToolRegisters(VOID)
{
	RegWinOpen(hApp,hWnd,&sRegWin);
	return 0;
}
#endif
