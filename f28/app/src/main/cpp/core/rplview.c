/*
 *   rplview.c
 *
 *   Plus: the RPL stack as text, for the stack viewer.
 *
 *   This only describes objects, it is no decompiler: numbers, strings, characters,
 *   names and binary integers are shown, every other object is named by its type,
 *   with the dimensions where the object has them in its first fields. Everything is
 *   read from the prolog and the simple length and size fields of the object.
 *
 */
#include "pch.h"
#include "rplview.h"

#define MAXCHARS	200						// characters of a string (or digits) shown
#define MAXLINE		280						// one object
#define MAXLEVELS	0x40000					// more is no stack (the memory is not set up)

enum OBJTYPE
{
	T_BINT, T_REAL, T_LREAL, T_CMP, T_LCMP, T_CHAR, T_ARRAY, T_LNKARRAY, T_STRING,
	T_HXS, T_LIST, T_DIR, T_SYMB, T_UNIT, T_TAG, T_GROB, T_LIB, T_BACKUP, T_PRG,
	T_CODE, T_NAME, T_LNAME, T_XLIB, T_ZINT, T_MATRIX, T_OTHER
};

typedef struct
{
	DWORD dwProlog;
	INT   nType;
	LPCTSTR szName;
} OBJ;

// HP-28C and HP-28S
static CONST OBJ a28[] =
{
	{ 0x02911, T_BINT,     _T("System Binary") },
	{ 0x02933, T_REAL,     _T("Real") },
	{ 0x02955, T_LREAL,    _T("Long Real") },
	{ 0x02977, T_CMP,      _T("Complex") },
	{ 0x0299D, T_LCMP,     _T("Long Complex") },
	{ 0x029BF, T_CHAR,     _T("Character") },
	{ 0x02A0A, T_ARRAY,    _T("Array") },
	{ 0x02A2C, T_LNKARRAY, _T("Linked Array") },
	{ 0x02A4E, T_STRING,   _T("String") },
	{ 0x02A70, T_HXS,      _T("Binary Integer") },
	{ 0x02A96, T_LIST,     _T("List") },
	{ 0x02AB8, T_DIR,      _T("Directory") },
	{ 0x02ADA, T_SYMB,     _T("Algebraic") },
	{ 0x02C67, T_PRG,      _T("Program") },
	{ 0x02C96, T_CODE,     _T("Code") },
	{ 0x02D12, T_NAME,     _T("Name") },
	{ 0x02D37, T_LNAME,    _T("Local Name") },
	{ 0x02D5C, T_XLIB,     _T("XLIB Name") },
	{ 0, T_OTHER, NULL }
};

// HP48SX/GX, HP49G, HP48gII, HP49g+/50g
static CONST OBJ a48[] =
{
	{ 0x02614, T_ZINT,     _T("Integer") },
	{ 0x0263A, T_OTHER,    _T("Precision Real") },
	{ 0x02660, T_OTHER,    _T("Precision Complex") },
	{ 0x02686, T_MATRIX,   _T("Symbolic Matrix") },
	{ 0x026AC, T_OTHER,    _T("Flash Pointer") },
	{ 0x026D5, T_OTHER,    _T("Aplet") },
	{ 0x026FE, T_OTHER,    _T("Minifont") },
	{ 0x02911, T_BINT,     _T("System Binary") },
	{ 0x02933, T_REAL,     _T("Real") },
	{ 0x02955, T_LREAL,    _T("Long Real") },
	{ 0x02977, T_CMP,      _T("Complex") },
	{ 0x0299D, T_LCMP,     _T("Long Complex") },
	{ 0x029BF, T_CHAR,     _T("Character") },
	{ 0x029E8, T_ARRAY,    _T("Array") },
	{ 0x02A0A, T_LNKARRAY, _T("Linked Array") },
	{ 0x02A2C, T_STRING,   _T("String") },
	{ 0x02A4E, T_HXS,      _T("Binary Integer") },
	{ 0x02A74, T_LIST,     _T("List") },
	{ 0x02A96, T_DIR,      _T("Directory") },
	{ 0x02AB8, T_SYMB,     _T("Algebraic") },
	{ 0x02ADA, T_UNIT,     _T("Unit") },
	{ 0x02AFC, T_TAG,      _T("Tagged") },
	{ 0x02B1E, T_GROB,     _T("Graphic") },
	{ 0x02B40, T_LIB,      _T("Library") },
	{ 0x02B62, T_BACKUP,   _T("Backup") },
	{ 0x02B88, T_OTHER,    _T("Library Data") },
	{ 0x02D9D, T_PRG,      _T("Program") },
	{ 0x02DCC, T_CODE,     _T("Code") },
	{ 0x02E48, T_NAME,     _T("Name") },
	{ 0x02E6D, T_LNAME,    _T("Local Name") },
	{ 0x02E92, T_XLIB,     _T("XLIB Name") },
	{ 0, T_OTHER, NULL }
};

typedef struct
{
	REGPEEK pPeek;
	CONST OBJ *pTable;
	TCHAR cDec;
	TCHAR c[MAXLINE];						// the text of one object
	INT   n;
	INT   nKind;							// calculator
	DWORD dwWordSize;						// binary integers: bits shown
	DWORD dwBase;							// and their base (flags: 0 DEC, 1 OCT, 2 BIN, 3 HEX)
} VIEW;

static DWORD Rd(VIEW *pv,DWORD d,UINT nNibbles)	// up to 8 nibbles, lowest first
{
	BYTE by[8];
	DWORD v = 0;

	pv->pPeek(by,d,nNibbles);
	while (nNibbles-- > 0) v = (v << 4) | (by[nNibbles] & 0xF);
	return v;
}

static VOID Ch(VIEW *pv,TCHAR c)
{
	if (pv->n < MAXLINE - 1) pv->c[pv->n++] = c;
	pv->c[pv->n] = 0;
}

static VOID Str(VIEW *pv,LPCTSTR sz)
{
	while (*sz) Ch(pv,*sz++);
}

static VOID Dec(VIEW *pv,DWORD u)
{
	TCHAR c[12];
	INT n = 0;
	do { c[n++] = (TCHAR) (_T('0') + u % 10); u /= 10; } while (u);
	while (n) Ch(pv,c[--n]);
}

// a real number: exponent (nExp nibbles), mantissa (nMant), sign, all lowest first
static BOOL Number(VIEW *pv,DWORD d,INT nMant,INT nExp)
{
	BYTE by[21];
	TCHAR cOut[48];
	LONG lExp = 0,v,lMod = 1;
	INT  i,nLen,nFirst,nPoint;

	pv->pPeek(by,d,(UINT) (nExp + nMant + 1));
	for (i = 0; i < nExp + nMant; ++i)
		if (by[i] > 9) return FALSE;
	for (i = 0; i < nExp; ++i)
	{
		lExp += (LONG) by[i] * lMod;
		lMod *= 10;
	}
	if (lExp >= lMod / 2) lExp -= lMod;		// negative exponent

	// the mantissa, highest digit first, without the zeros at its end
	nFirst = nExp + nMant - 1;
	for (nLen = nMant; nLen > 1 && by[nFirst - nLen + 1] == 0; --nLen) { }

	if (by[nExp + nMant] == 9) Ch(pv,_T('-'));
	i = 0;
	if (nLen == 1 && by[nFirst] == 0)		// zero
	{
		Ch(pv,_T('0'));
		return TRUE;
	}
	if (lExp >= 0 && lExp < nMant)			// an integer part
	{
		nPoint = (INT) lExp + 1;
		for (v = 0; v < nPoint; ++v) cOut[i++] = (TCHAR) (_T('0') + (v < nLen ? by[nFirst - v] : 0));
		if (nLen > nPoint)
		{
			cOut[i++] = pv->cDec;
			for (v = nPoint; v < nLen; ++v) cOut[i++] = (TCHAR) (_T('0') + by[nFirst - v]);
		}
		cOut[i] = 0;
		Str(pv,cOut);
	}
	else if (lExp < 0 && (LONG) nLen - lExp - 1 <= nMant)	// .000123
	{
		Ch(pv,pv->cDec);
		for (v = lExp + 1; v < 0; ++v) Ch(pv,_T('0'));
		for (v = 0; v < nLen; ++v) Ch(pv,(TCHAR) (_T('0') + by[nFirst - v]));
	}
	else									// with exponent
	{
		Ch(pv,(TCHAR) (_T('0') + by[nFirst]));
		if (nLen > 1) Ch(pv,pv->cDec);
		for (v = 1; v < nLen; ++v) Ch(pv,(TCHAR) (_T('0') + by[nFirst - v]));
		Ch(pv,_T('E'));
		if (lExp < 0) { Ch(pv,_T('-')); lExp = -lExp; }
		Dec(pv,(DWORD) lExp);
	}
	return TRUE;
}

static VOID Complex(VIEW *pv,DWORD d,INT nMant,INT nExp)
{
	Ch(pv,_T('('));
	Number(pv,d,nMant,nExp);
	Ch(pv,(TCHAR) (pv->cDec == _T('.') ? _T(',') : _T(';')));
	Number(pv,d + (DWORD) (nMant + nExp + 1),nMant,nExp);
	Ch(pv,_T(')'));
}

// nChars characters of two nibbles each
static VOID Text(VIEW *pv,DWORD d,DWORD dwChars)
{
	DWORD i,dwShown = dwChars > MAXCHARS ? MAXCHARS : dwChars;

	for (i = 0; i < dwShown; ++i)
	{
		DWORD c = Rd(pv,d + 2 * i,2);
		// the calculator's characters are those of Latin-1 except for 127 to 159
		Ch(pv,(TCHAR) (c < 32 ? _T(' ') : (c >= 127 && c < 160) ? _T('.') : (TCHAR) c));
	}
	if (dwShown < dwChars) Str(pv,_T("..."));
}

// the digits of a binary integer (hexadecimal) or of an HP49 integer, highest first
static VOID Digits(VIEW *pv,DWORD d,DWORD dwNibbles)
{
	static CONST TCHAR szHex[] = _T("0123456789ABCDEF");
	DWORD i,dwShown;

	while (dwNibbles > 1 && Rd(pv,d + dwNibbles - 1,1) == 0) --dwNibbles;
	dwShown = dwNibbles > MAXCHARS ? MAXCHARS : dwNibbles;
	for (i = 0; i < dwShown; ++i) Ch(pv,szHex[Rd(pv,d + dwNibbles - 1 - i,1)]);
	if (dwNibbles == 0) Ch(pv,_T('0'));
	if (dwShown < dwNibbles) Str(pv,_T("..."));
}

static CONST OBJ *Lookup(VIEW *pv,DWORD dwProlog)
{
	CONST OBJ *p;

	for (p = pv->pTable; p->szName != NULL; ++p)
		if (p->dwProlog == dwProlog) return p;
	return NULL;
}

// size, element type, number of dimensions, dimensions
static VOID Array(VIEW *pv,DWORD d)
{
	CONST OBJ *pElement = Lookup(pv,Rd(pv,d + 5,5));
	DWORD dwDims = Rd(pv,d + 10,5);
	LPCTSTR szKind = pElement ? pElement->szName : _T("");

	if (dwDims == 1)
	{
		Dec(pv,Rd(pv,d + 15,5));
		Str(pv,_T("-element "));
		Str(pv,szKind);
		Str(pv,_T(" Vector"));
	}
	else if (dwDims == 2)
	{
		Dec(pv,Rd(pv,d + 15,5));
		Ch(pv,_T('x'));
		Dec(pv,Rd(pv,d + 20,5));
		Ch(pv,_T(' '));
		Str(pv,szKind);
		Str(pv,_T(" Matrix"));
	}
	else
	{
		Str(pv,szKind);
		Str(pv,_T(" Array"));
	}
}

// up to 64 bit, shown like the calculator does
static VOID Binary(VIEW *pv,DWORD d,UINT nNibbles)
{
	static CONST UINT nRadix[] = { 10, 8, 2, 16 };
	static CONST TCHAR cBase[] = { _T('d'), _T('o'), _T('b'), _T('h') };

	BYTE  by[16];
	TCHAR c[65];
	unsigned long long u = 0;
	UINT  r = nRadix[pv->dwBase],i;
	INT   n = 0;

	pv->pPeek(by,d,nNibbles);
	if (pv->dwWordSize < nNibbles * 4) nNibbles = (pv->dwWordSize + 3) / 4;
	for (i = nNibbles; i > 0; --i) u = (u << 4) | (by[i-1] & 0xF);
	if (pv->dwWordSize < 64) u &= ((unsigned long long) 1 << pv->dwWordSize) - 1;

	do
	{
		i = (UINT) (u % r);
		c[n++] = (TCHAR) ((i < 10) ? _T('0') + i : _T('A') + i - 10);
		u /= r;
	}
	while (u != 0);
	while (n) Ch(pv,c[--n]);
	if (pv->nKind != RPL_28C) Ch(pv,cBase[pv->dwBase]);	// the HP-28C shows no letter
}

static VOID Object(VIEW *pv,DWORD d,INT nDepth)
{
	CONST OBJ *p = Lookup(pv,Rd(pv,d,5));
	DWORD dwLen;

	if (p == NULL)							// not a prolog: a ROM secondary or no object
	{
		Str(pv,_T("(unknown object)"));
		return;
	}
	d += 5;
	switch (p->nType)
	{
	case T_REAL:
		if (!Number(pv,d,12,3)) Str(pv,p->szName);
		break;
	case T_LREAL:
		Str(pv,p->szName);
		Ch(pv,_T(' '));
		Number(pv,d,15,5);
		break;
	case T_CMP:
		Complex(pv,d,12,3);
		break;
	case T_LCMP:
		Str(pv,p->szName);
		Ch(pv,_T(' '));
		Complex(pv,d,15,5);
		break;
	case T_BINT:
		Str(pv,p->szName);
		Str(pv,_T(" <"));
		Digits(pv,d,5);
		Str(pv,_T("h>"));
		break;
	case T_CHAR:
		Str(pv,p->szName);
		Str(pv,_T(" '"));
		Text(pv,d,1);
		Ch(pv,_T('\''));
		break;
	case T_STRING:
		dwLen = (Rd(pv,d,5) - 5) / 2;
		Ch(pv,_T('"'));
		if (dwLen < 0x80000) Text(pv,d + 5,dwLen);
		Ch(pv,_T('"'));
		break;
	case T_HXS:
		dwLen = Rd(pv,d,5) - 5;
		Str(pv,_T("# "));
		if (dwLen <= 16)					// a binary integer: in the calculator's base and word size
		{
			Binary(pv,d + 5,(UINT) dwLen);
		}
		else if (dwLen < 0x80000)			// a longer string of nibbles
		{
			Digits(pv,d + 5,dwLen);
			Ch(pv,_T('h'));
		}
		break;
	case T_ZINT:							// digits, then a sign nibble (none for zero)
		dwLen = Rd(pv,d,5) - 5;
		if (dwLen > 1 && dwLen < 0x80000)
		{
			--dwLen;
			if (Rd(pv,d + 5 + dwLen,1) == 9) Ch(pv,_T('-'));
			Digits(pv,d + 5,dwLen);
		}
		else
		{
			Ch(pv,_T('0'));
		}
		break;
	case T_NAME:
	case T_LNAME:
		if (p->nType == T_LNAME) Str(pv,_T("Local "));
		Ch(pv,_T('\''));
		Text(pv,d + 2,Rd(pv,d,2));
		Ch(pv,_T('\''));
		break;
	case T_XLIB:
		Str(pv,_T("XLIB "));
		Dec(pv,Rd(pv,d,3));
		Ch(pv,_T(' '));
		Dec(pv,Rd(pv,d + 3,3));
		break;
	case T_TAG:								// tag, then the object
		dwLen = Rd(pv,d,2);
		Ch(pv,_T(':'));
		Text(pv,d + 2,dwLen);
		Str(pv,_T(": "));
		if (nDepth < 4) Object(pv,d + 2 + 2 * dwLen,nDepth + 1);
		break;
	case T_ARRAY:
	case T_LNKARRAY:
		if (p->nType == T_LNKARRAY) Str(pv,_T("Linked "));
		Array(pv,d);
		break;
	case T_GROB:							// size, rows, columns
		Str(pv,p->szName);
		Ch(pv,_T(' '));
		Dec(pv,Rd(pv,d + 10,5));
		Ch(pv,_T('x'));
		Dec(pv,Rd(pv,d + 5,5));
		break;
	default:
		Str(pv,p->szName);
		break;
	}
}

static INT Append(LPTSTR cp,INT nSize,INT nPos,LPCTSTR sz)
{
	if (nPos < 0) return -1;
	while (*sz)
	{
		if (nPos + 1 >= nSize) return -1;
		cp[nPos++] = *sz++;
	}
	cp[nPos] = 0;
	return nPos;
}

INT RplStack(REGPEEK pPeek,INT nKind,TCHAR cDec,DWORD dwFlags,DWORD dwTop,DWORD dwEnd,LPTSTR cp,INT nSize,INT nPos)
{
	VIEW v;
	DWORD dwDepth,l;

	v.pPeek = pPeek;
	v.pTable = (nKind != RPL_48) ? a28 : a48;
	v.nKind = nKind;
	v.cDec = cDec;

	// word size (6 flags) and base (2 flags), flags 37-44 on the HP-28, -5 to -12 on the others
	l = Rd(&v,dwFlags + ((nKind != RPL_48) ? 9 : 1),2);
	v.dwWordSize = (l & 0x3F) + 1;
	v.dwBase = l >> 6;

	// the stack is a list of 5 nibble pointers, with a null pointer below level 1
	if (dwEnd < dwTop || (dwEnd - dwTop) % 5 != 0 || (dwEnd - dwTop) / 5 > MAXLEVELS)
		return Append(cp,nSize,nPos,_T("The stack can't be read.\r\n"));
	dwDepth = (dwEnd - dwTop) / 5;
	if (dwDepth <= 1) return Append(cp,nSize,nPos,_T("The stack is empty.\r\n"));
	--dwDepth;

	for (l = dwDepth; l >= 1 && nPos >= 0; --l)
	{
		v.n = 0;
		v.c[0] = 0;
		Str(&v,_T("Level "));
		Dec(&v,l);
		Str(&v,_T(":  "));
		Object(&v,Rd(&v,dwTop + (l - 1) * 5,5),0);
		nPos = Append(cp,nSize,nPos,v.c);
		nPos = Append(cp,nSize,nPos,_T("\r\n"));
	}
	return nPos;
}
