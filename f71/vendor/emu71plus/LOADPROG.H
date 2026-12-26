/*
 *   loadprog.h
 *
 *   This file is part of Emu71
 *
 *   File, Load Program, and files dropped on the window, for Emu71+
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#if !defined _LOADPROG_H
#define _LOADPROG_H

// File, Load Program: the dialog, then the files it names
extern LRESULT OnFileLoadProgram(VOID);

// File, Export LIF: files of the main memory onto a LIF disk image
extern LRESULT OnFileExportLif(VOID);

// WM_DROPFILES: the files a user dropped on the window
extern LRESULT OnDropFiles(HDROP hDrop);

// Loads files as File, Load Program does. HP71FILE.H says what a file is; a
// program, a LEX file or a hex dump goes into the main memory of the HP-71B,
// the text of a program is keyed in as a user would, and a LIF disk with
// several files goes into a drive on the HP-IL loop. A message box says what
// became of each file, and asks what has to be asked before anything is
// changed. Returns the number of the files the calculator took.
extern UINT LoadProgramFiles(const LPCTSTR *apszFile,UINT nFiles);

// TRUE while a load or a Paste of several lines is on its way: its dialog takes the
// messages of the window, and the calculator must not be exchanged for another
extern BOOL LoadOnItsWay(VOID);

// Edit, Paste: one line goes into the display, several are keyed in, each with
// END LINE
extern LRESULT OnEditPaste(VOID);

#endif
