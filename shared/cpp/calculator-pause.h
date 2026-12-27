// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Stop the calculator and let it go on (calculator-pause.c). Returns the state to go back to.
UINT PauseCalculator(VOID);
VOID ResumeCalculator(UINT before);
BOOL CalculatorWorks(VOID);                 // and does not come to rest soon
BOOL CalculatorSleeps(VOID);
VOID CalculatorOpened(VOID);                // from a file, before it runs
// After ON, 3 s at most: with no calculator, or one that works on, the caller says that it cannot go on.
VOID WaitForShutdown(VOID);
