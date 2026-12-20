/*
 *   rplview.h
 *
 *   Plus: the RPL stack as text, for the stack viewer
 *
 */

// reads nCount nibbles from the Saturn address dwAddress, like Npeek
typedef VOID (*REGPEEK)(BYTE *pbyDest,DWORD dwAddress,UINT nCount);

// the kinds of RPL calculator
#define RPL_48	0							// HP48 and HP49
#define RPL_28S	1
#define RPL_28C	2

// Appends one line "Level n:  object" (ended by CR LF) for every level of the stack,
// the highest level first, to cp at nPos. dwTop and dwEnd are the contents of DSKTOP
// and EDITLINE, dwFlags the address of the system flags. nKind is one of the kinds above.
// Returns the new length, -1 if the text does not fit in nSize.
extern INT RplStack(REGPEEK pPeek,INT nKind,TCHAR cDec,DWORD dwFlags,DWORD dwTop,DWORD dwEnd,LPTSTR cp,INT nSize,INT nPos);
