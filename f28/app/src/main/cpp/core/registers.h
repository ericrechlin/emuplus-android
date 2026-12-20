/*
 *   registers.h
 *
 *   This file is part of Emu28
 *
 *   Plus: the stack of the RPL calculators, all levels, in a window
 *
 */
#include "rplview.h"

// Writes the text of the window (lines ended by CR LF) for the model cType.
// bSkipLevel leaves out level 1. FALSE if the text does not fit in nSize.
extern BOOL RegistersFormat(BYTE cType,REGPEEK pPeek,BOOL bSkipLevel,LPTSTR cp,INT nSize);

extern LRESULT OnToolRegisters(VOID);
