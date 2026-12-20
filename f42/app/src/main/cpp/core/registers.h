/*
 *   registers.h
 *
 *   This file is part of Emu42
 *
 *   Plus: the stack and the registers of the models, in a window
 *
 */

// reads nCount nibbles from the Saturn address dwAddress, like Npeek
typedef VOID (*REGPEEK)(BYTE *pbyDest,DWORD dwAddress,UINT nCount);

// Writes the text of the window (lines separated by CR LF) for the model cType whose ROM
// has the fingerprint wCrc. Returns the length of the text, 0 if it does not fit in nSize.
extern INT RegistersFormat(BYTE cType,WORD wCrc,REGPEEK pPeek,LPTSTR cp,INT nSize);

extern LRESULT OnToolRegisters(VOID);
extern VOID    RegistersClose(VOID);
