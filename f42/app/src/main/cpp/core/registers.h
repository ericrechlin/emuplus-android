/*
 *   registers.h
 *
 *   This file is part of Emu42
 *
 *   Plus: the stack and the registers of the models, in a window
 *
 */

// reads nCount nibbles of the calculator's memory
typedef VOID (*REGPEEK)(BYTE *pbyDest,DWORD dwAddress,UINT nCount);

// room for the longest text: an HP-42S with all its memory given to registers
#define REGISTERS_SIZE 262144

// Writes the text of the window (lines separated by CR LF) for the model cType whose ROM
// has the fingerprint wCrc. Returns the length of the text, 0 if it does not fit in nSize.
extern INT RegistersFormat(BYTE cType,WORD wCrc,REGPEEK pPeek,LPTSTR cp,INT nSize);

// Copy the X displayed by the register window while an algebraic operation is pending.
extern DWORD RegistersXAddress(BYTE cType,WORD wCrc,REGPEEK pPeek,DWORD fallback);

// whether this calculator has the window at all (not the HP-28S)
extern BOOL RegistersShown(BYTE cType);

// Edit Mode: whether the stack level (bStack) or register shown as szLabel holds a number
// that can be changed, and change it: NULL, or why not. The CPU must be stopped. pTemp
// gives memory for a new object of so many nibbles (HP-42S), 0 if there is none.
typedef VOID (*REGPOKE)(BYTE CONST *pbySrc,DWORD dwAddress,UINT nCount);
typedef DWORD (*REGTEMP)(DWORD dwNibbles);
extern BOOL RegistersCanWrite(BYTE cType,WORD wCrc,REGPEEK pPeek,BOOL bStack,LPCTSTR szLabel);
extern LPCTSTR RegistersWrite(BYTE cType,WORD wCrc,REGPEEK pPeek,REGPOKE pPoke,REGTEMP pTemp,
							  BOOL bStack,LPCTSTR szLabel,LPCTSTR szValue);

extern LRESULT OnToolRegisters(VOID);
