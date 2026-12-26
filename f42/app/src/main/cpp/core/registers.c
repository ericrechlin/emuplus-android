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

// Algebraic calculation of the 10B, 14B, 20S, 21S and 22S. From dwBase on lie the
// numbers and, behind each, the operator that waits for the next one; an open
// parenthesis is a nibble of its own in front of its first number. The newest number
// is X, the one SWAP exchanges with what is in front of it.
typedef struct
{
	DWORD dwBase;							// first number
	DWORD dwCount;							// how much of it is used, see CountChain
	BYTE  byKind;							// CHAIN_...
	BYTE  byOps,byNums;						// what the counters read with nothing used
	BYTE  byPad;							// nibbles between a number and its operator
} CHAIN;

#define CHAIN_COUNTERS	0					// a counter of operators, one of numbers behind it
#define CHAIN_14B		1					// a counter of all the other nibbles, one of numbers
#define CHAIN_LENGTH	2					// HP-22S: a 3 nibble offset behind the last one,
											// stored variables in front of the first

// Calculator line of the 27S, 17B, and of the 17BII and 19BII in algebraic mode: from
// dwBase on v numbers, then 16*(v+1), a mark, 80*(n+1) and n addresses in the ROM, one
// for each operator and open parenthesis. The addresses differ from ROM to ROM.
typedef struct
{
	DWORD dwBase;							// first number
	DWORD dwMark;
	DWORD dwToken[6];						// + - * / ^ (
} CALC;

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
	CONST CHAIN *pChain;					// pending operations, NULL if there are none to show
	CONST CALC  *pCalc;						// same for the business models
} MODEL;

static CONST VARS v32s  = { 0x200EA, 0x200EE, 0,       27, FALSE, { 0, 1, 3, 2, 4, 5 } };
static CONST VARS v32sii= { 0x200FF, 0x200EF, 0,       27, TRUE,  { 0, 1, 2, 3, 4, 5 } };
static CONST VARS v22s  = { 0x2008F, 0,       0x200E5, 26, FALSE, { 0, 1, 3, 2, 4, 5 } };

static CONST CHAIN c10b = { 0x08016, 0x08014, CHAIN_COUNTERS, 6, 1, 0 };
static CONST CHAIN c14b = { 0x20355, 0x20351, CHAIN_14B,      5, 5, 1 };
static CONST CHAIN c21s = { 0x08187, 0x08185, CHAIN_COUNTERS, 7, 8, 0 };	// 20S too
static CONST CHAIN c22s = { 0x200E6, 0x20074, CHAIN_LENGTH,   0, 0, 1 };	// base with no variable

static CONST CALC l17b   = { 0x5083E, 0xF8E92, { 0x0FF89, 0x0E199, 0x0D399, 0x0C599, 0x0B799, 0x05E89 } };
static CONST CALC l17bii = { 0x5083E, 0xF8E92, { 0x0B389, 0x0A589, 0x09789, 0x08989, 0x07B89, 0x01289 } };
static CONST CALC l19bii = { 0xC4835, 0xF07A2, { 0x0624F, 0x0F34F, 0x0854F, 0x0174F, 0x0A84F, 0x0214F } };
static CONST CALC l27s   = { 0x50702, 0xF8E92, { 0x0B5B9, 0x0A7B9, 0x099B9, 0x08BB9, 0x07DB9, 0x014B9 } };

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
	{ 'L', 0x7DDE, _T("HP-32S"),     0x200D4, -16, 4, 0x20094, 0,       0,       0,  0,   FALSE, FALSE, NULL, &v32s,    NULL,  NULL },
	{ 'N', 0x5C5B, _T("HP 32SII"),   0x200D6, -16, 4, 0x20096, 0,       0,       0,  0,   FALSE, FALSE, NULL, &v32sii,  NULL,  NULL },
	{ 'N', 0x8C95, _T("HP 32SII"),   0x200D6, -16, 4, 0x20096, 0,       0,       0,  0,   FALSE, FALSE, NULL, &v32sii,  NULL,  NULL },
	{ 'D', 0x5DD5, _T("HP-42S"),     0x500F4,  -5, 4, 0x500F9, 0,       0,       0,  0,   FALSE, TRUE,  NULL, NULL,     NULL,  NULL },
	{ 'U', 0xD4F7, _T("HP 17BII"),   0x501F5,  16, 4, 0x50688, 0x5001F, 0x50448, 10, 16,  FALSE, FALSE, n17bii, NULL,     NULL,  &l17bii },
	{ 'U', 0x748F, _T("HP 17BII"),   0x501F5,  16, 4, 0x50688, 0x5001F, 0x50448, 10, 16,  FALSE, FALSE, n17bii, NULL,     NULL,  NULL },
	{ 'Y', 0xEF9F, _T("HP 19BII"),   0xC419D,  16, 4, 0xC418D, 0xC4824, 0xC448A, 10, 16,  FALSE, FALSE, n19bii, NULL,     NULL,  &l19bii },
	{ 'M', 0x2BC1, _T("HP-27S"),     0x501F1,  16, 1, 0,       0,       0x5045B, 10, 16,  FALSE, FALSE, n27s, NULL,     NULL,  &l27s },
	{ 'M', 0x2172, _T("HP-27S"),     0x501F1,  16, 1, 0,       0,       0x5045B, 10, 16,  FALSE, FALSE, n27s, NULL,     NULL,  NULL },
	{ 'T', 0x84EC, _T("HP-17B"),     0x501F4,  16, 1, 0,       0,       0x50447, 10, 16,  FALSE, FALSE, n17b, NULL,     NULL,  &l17b },
	{ 'T', 0xCAA3, _T("HP-17B"),     0x501F4,  16, 1, 0,       0,       0x50447, 10, 16,  FALSE, FALSE, n17b, NULL,     NULL,  NULL },
	{ 'E', 0x14FC, _T("HP-10B"),     0x08016,  16, 1, 0,       0,       0x080A4, 10, 15,  TRUE,  FALSE, n10b, NULL,     &c10b, NULL },
	{ 'I', 0xCC7B, _T("HP-14B"),     0x20355,  16, 1, 0x20073, 0,       0x20093, 4,  16,  FALSE, FALSE, n14b, NULL,     &c14b, NULL },
	{ 'F', 0xE66D, _T("HP-20S"),     0x08187,  16, 1, 0x081F0, 0,       0x08175, 10, -16, TRUE,  FALSE, NULL, NULL,     &c21s, NULL },
	{ 'C', 0x230B, _T("HP-21S"),     0x08187,  16, 1, 0x081F0, 0,       0x08175, 10, -16, TRUE,  FALSE, NULL, NULL,     &c21s, NULL },
	{ 'A', 0x0773, _T("HP-22S"),     0,        16, 1, 0x20090, 0,       0,       0,  0,   FALSE, FALSE, NULL, &v22s,    &c22s, NULL },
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

#define CHAIN_MAX		64					// operators; far more than the calculators take

// a chain as read: X, the number stored with INPUT, the operations that wait
typedef struct
{
	DWORD dwX;								// the newest number
	DWORD dwInput;							// 0: nothing stored with INPUT
	BOOL  bEntry;							// nothing waits behind X, so X can be changed
	TCHAR szPending[512];					// empty: nothing pending
} PENDING;

static BYTE Nib(DWORD dwAddress)
{
	BYTE by;
	pPeek(&by,dwAddress,1);
	return (BYTE) (by & 0xF);
}

// HP-22S: the chain lies behind the variables that are stored (26 bits of a map, and one
// for the six statistics sums)
static DWORD ChainBase(CONST CHAIN *pc)
{
	DWORD dwBase = pc->dwBase;
	INT   i;

	if (pc->byKind == CHAIN_LENGTH)
		for (i = 0; i <= v22s.nVars; ++i)
			if (Nib(v22s.dwMap - i / 4) & (8 >> (i % 4)))
				dwBase += (i == v22s.nVars) ? 6 * NIBREAL : NIBREAL;
	return dwBase;
}

// how many operators and numbers the chain holds; FALSE if that makes no sense
static BOOL CountChain(CONST CHAIN *pc,DWORD dwBase,INT *pnOps,INT *pnNums)
{
	INT nOps,nNums;

	if (pc->byKind == CHAIN_LENGTH)
	{
		BYTE by[3];
		INT  nLen;

		pPeek(by,pc->dwCount,3);
		// the offset is that of the first free nibble
		nLen = (INT) (by[0] | (by[1] << 4) | (by[2] << 8)) - (INT) (dwBase & 0xFFF);
		if (nLen < 17 || nLen > 17 * CHAIN_MAX) return FALSE;
		*pnNums = -1;						// not counted: the length ends the chain
		*pnOps = nLen;
		return TRUE;
	}
	if (pc->byKind == CHAIN_14B)
	{
		nNums = (INT) Nib(pc->dwCount + 1) - pc->byNums;
		nOps  = (INT) Nib(pc->dwCount) - pc->byOps - nNums;
	}
	else
	{
		nOps  = (INT) Nib(pc->dwCount) - pc->byOps;
		nNums = (INT) Nib(pc->dwCount + 1) - pc->byNums;
	}
	if (nOps < 0 || nNums < 1 || nNums > nOps + 1) return FALSE;
	*pnOps = nOps;
	*pnNums = nNums;
	return TRUE;
}

static VOID AddWord(PENDING *pp,LPCTSTR sz)
{
	INT n = lstrlen(pp->szPending);

	if (n >= 3 && lstrcmp(&pp->szPending[n - 3],_T("...")) == 0) return;
	if (n) pp->szPending[n++] = _T(' ');
	if (n + lstrlen(sz) + 5 > (INT) ARRAYSIZEOF(pp->szPending)) sz = _T("...");
	lstrcpy(&pp->szPending[n],sz);
}

static LPCTSTR Operator(BYTE byCode)
{
	switch (byCode)
	{
	case 1: return _T("+");
	case 2: return _T("-");
	case 3: return _T("*");
	case 4: return _T("/");
	case 5: return _T("^");
	}
	return NULL;
}

// Reads the chain of the model. FALSE: it cannot be read, show X at its usual place.
static BOOL ReadChain(CONST CHAIN *pc,PENDING *pp)
{
	TCHAR cLast[40];
	DWORD dwElement[2 * CHAIN_MAX + 2];
	DWORD dwBase = ChainBase(pc),dwPos,dwEnd;
	INT   nOps,nNums,n = 0;

	pp->dwX = 0;
	pp->dwInput = 0;
	pp->bEntry = FALSE;
	pp->szPending[0] = 0;
	cLast[0] = 0;
	if (!CountChain(pc,dwBase,&nOps,&nNums)) return FALSE;
	// where the chain ends; on the HP-22S nOps is its whole length
	dwEnd = dwBase + nOps;
	if (pc->byKind != CHAIN_LENGTH) dwEnd += nNums * (NIBREAL + pc->byPad);
	dwPos = dwEnd;

	// Read from the end, where nothing is in doubt: a number ends with its sign or the
	// nibble behind it, 0 or 9, which no operator and no parenthesis is. (From the front
	// a number whose exponent ends in 7 starts like a parenthesis.)
	while (dwPos > dwBase)
	{
		BYTE byCode = Nib(dwPos - 1);
		BOOL bNum = byCode == 0 || (byCode == 9 && pc->byPad == 0);
		DWORD dwSize = bNum ? NIBREAL + pc->byPad : 1;

		if (dwPos - dwBase < dwSize || n == (INT) ARRAYSIZEOF(dwElement)) return FALSE;
		dwPos -= dwSize;
		dwElement[n++] = dwPos;
	}

	while (n > 0)
	{
		BYTE byCode;

		dwPos = dwElement[--n];
		byCode = Nib(dwPos);
		// one nibble, or a whole number: by the distance to the next element
		if ((n > 0 ? dwElement[n - 1] : dwEnd) - dwPos > 1)
		{
			if (!RealAt(dwPos,FALSE,cLast,ARRAYSIZEOF(cLast))) return FALSE;
			pp->dwX = dwPos;
			pp->bEntry = TRUE;
		}
		else if (byCode == 7)
		{
			AddWord(pp,_T("("));
		}
		else if (byCode == 8)				// INPUT: a number set aside, no operation
		{
			pp->dwInput = pp->dwX;
		}
		else
		{
			LPCTSTR sz = Operator(byCode);

			if (sz == NULL || pp->dwX == 0) return FALSE;
			AddWord(pp,cLast);
			AddWord(pp,sz);
			pp->bEntry = FALSE;				// X is (again) what waits
		}
	}
	return pp->dwX != 0;
}

#define CALC_NUMS		32

// five nibbles in the order they are in memory, as the tables above give them
static DWORD Order5(DWORD dwAddress)
{
	DWORD dw = 0;
	INT   i;

	for (i = 0; i < 5; ++i) dw = (dw << 4) | Nib(dwAddress + i);
	return dw;
}

// the calculator line of a business model; FALSE: nothing to show
static BOOL ReadCalc(CONST CALC *pc,PENDING *pp)
{
	TCHAR cNum[40];
	DWORD dwPos,dwCount;
	INT   v,n,i,k,nRead = 0;

	pp->szPending[0] = 0;
	for (v = 0; v <= CALC_NUMS; ++v)
	{
		dwPos = pc->dwBase + v * NIBREAL;
		if (Rd5(dwPos) == (DWORD) (NIBREAL * (v + 1)) && Order5(dwPos + 5) == pc->dwMark) break;
	}
	if (v > CALC_NUMS) return FALSE;
	dwCount = Rd5(dwPos + 10);
	if (dwCount % 80 != 0 || dwCount < 160 || dwCount > 80 * (CHAIN_MAX + 1)) return FALSE;
	n = (INT) (dwCount / 80) - 1;
	dwPos += 15;

	for (i = 0; i < n; ++i, dwPos += 5)
	{
		DWORD dwToken = Order5(dwPos);

		for (k = 0; k < 6 && pc->dwToken[k] != dwToken; ++k) { }
		if (k == 6) return FALSE;			// something not known: better show nothing
		if (k < 5)							// an operator follows its first number
		{
			if (nRead >= v || !RealAt(pc->dwBase + nRead++ * NIBREAL,FALSE,cNum,ARRAYSIZEOF(cNum))) return FALSE;
			AddWord(pp,cNum);
		}
		AddWord(pp,k < 5 ? Operator((BYTE) (k + 1)) : _T("("));
	}
	for (; nRead < v; ++nRead)				// a number with its operator still to come
	{
		if (!RealAt(pc->dwBase + nRead * NIBREAL,FALSE,cNum,ARRAYSIZEOF(cNum))) return FALSE;
		AddWord(pp,cNum);
	}
	return TRUE;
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

// The HP-32S and 32SII share their RAM between programs, variables and
// statistics. The offset after the program pointer is the first free nibble.
static INT FreeMemory(CONST VARS *pv,LPTSTR cp,INT nSize,INT nPos)
{
	BYTE by[3];
	UINT end,available;
	TCHAR value[20];
	INT n;

	pPeek(by,pv->dwPtr + 3,3);
	end = by[0] | (by[1] << 4) | (by[2] << 8);
	if (end < (pv == &v32s ? 0xF4U : 0x100U) || end > 0x400) return Line(cp,nSize,nPos,_T("MEM:  "),_T("-"));
	available = 0x400 - end;
	n = PutNum(value,ARRAYSIZEOF(value),0,available / 2);
	if (available & 1) n = Put(value,ARRAYSIZEOF(value),n,_T(".5"));
	Put(value,ARRAYSIZEOF(value),n,_T(" bytes free"));
	return Line(cp,nSize,nPos,_T("MEM:  "),value);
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
			nPos = Line(cp,nSize,nPos,_T(":  "),_T("not allocated"));
		}
	}
	if (nPos >= 0 && pv->dwPtr) nPos = FreeMemory(pv,cp,nSize,nPos);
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
		nPos = Put(cp,nSize,nPos,bRpn ? _T("RPN mode\r\n") : _T("ALG mode\r\n"));
	}

	{
		static CONST TCHAR szLevel[4][4] = { _T("X:"), _T("Y:"), _T("Z:"), _T("T:") };
		INT nLevels = bRpn ? pm->nLevels : 1;
		DWORD dwAddress;
		PENDING sPending,sCalc;
		BOOL bChain = pm->pChain != NULL && ReadChain(pm->pChain,&sPending);
		// the business model is working in algebraic mode
		BOOL bAlg = pm->cType == 'T' || pm->cType == 'M' || !bRpn;

		for (i = nLevels - 1; i >= 0 && nPos >= 0; --i)
		{
			LPCTSTR sz = cNum;
			INT n;

			if (bChain)
				dwAddress = sPending.dwX;
			else if (pm->cType == 'A')		// HP-22S: the register of X follows an offset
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
		if (nPos >= 0 && (pm->dwLast || bAlg))
		{
			// in algebraic mode LAST brings back the number above the calculator line,
			// which lies where RPN mode has Y
			DWORD dwAddr = bAlg ? pm->dwX + NIBREAL : pm->dwLast;
			LPCTSTR sz = cNum;

			if (pm->bPtr) dwAddr = Rd5(dwAddr);
			if (!(pm->bPtr ? ObjectAt(dwAddr,cNum,ARRAYSIZEOF(cNum)) : RealAt(dwAddr,FALSE,cNum,ARRAYSIZEOF(cNum)))) sz = _T("-");
			nPos = Line(cp,nSize,nPos,pm->pChain == NULL && !bAlg ? _T("LAST X:  ") : _T("LAST:  "),sz);
		}
		if (nPos >= 0 && bChain)
		{
			if (sPending.dwInput != 0)
				nPos = RegLine(NULL,cp,nSize,nPos,_T("INPUT"),sPending.dwInput);
			if (nPos >= 0 && sPending.szPending[0])
				nPos = Line(cp,nSize,nPos,_T("PEND:  "),sPending.szPending);
		}
		if (nPos >= 0 && bAlg && pm->pCalc != NULL && ReadCalc(pm->pCalc,&sCalc) && sCalc.szPending[0])
			nPos = Line(cp,nSize,nPos,_T("PEND:  "),sCalc.szPending);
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
		if (lstrcmp(szLabel,pm->pChain == NULL && bRpn ? _T("LAST X") : _T("LAST")) == 0)
			dwAddress = pm->dwLast;
		else if (pm->pChain != NULL && lstrcmp(szLabel,_T("X")) == 0)
		{
			PENDING sPending;

			// while an operation waits for its second number, what shows as X is
			// its first one: not to be changed under that name
			if (ReadChain(pm->pChain,&sPending))
				dwAddress = sPending.bEntry ? sPending.dwX : 0;
			else
				dwAddress = (pm->cType == 'A') ? PlatoXAddress(pPeek) : pm->dwX;
		}
		else if (pm->pChain != NULL && lstrcmp(szLabel,_T("INPUT")) == 0)
		{
			PENDING sPending;

			if (ReadChain(pm->pChain,&sPending)) dwAddress = sPending.dwInput;
		}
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

DWORD RegistersXAddress(BYTE cType,WORD wCrc,REGPEEK pPeekFn,DWORD fallback)
{
	CONST MODEL *pm = Model(cType,wCrc);
	PENDING pending;

	pPeek = pPeekFn;
	if (pm && pm->pChain && ReadChain(pm->pChain,&pending)) return pending.dwX;
	return fallback;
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
