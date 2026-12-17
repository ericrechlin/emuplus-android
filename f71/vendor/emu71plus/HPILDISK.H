/*
 *   hpildisk.h
 *
 *   This file is part of Emu71
 *
 *   Internal HP-IL disc drives (HDRIVE1, HDRIVE2)
 *   for Emu71+
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#if !defined _HPILDISK_H
#define _HPILDISK_H

#include "LIF.H"

#define HPIL_DISK_DRIVES	2					// HDRIVE1 and HDRIVE2

// Per-user defaults and HP-IL device table callbacks
extern VOID HpilDiskSetDefaults(VOID);
extern VOID HpilDiskInit(VOID);
extern VOID HpilDiskShutdown(VOID);
extern BOOL HpilDiskEnabled(UINT nDrive);
extern WORD HpilDiskFrame1(WORD wFrame);
extern WORD HpilDiskFrame2(WORD wFrame);
extern VOID HpilDiskFlushAll(VOID);
extern VOID HpilDiskTrace(const char *szTag,const char *line);

// Programmatic drive control (used by the UI dialog and replay tests)
extern BOOL HpilDiskAttach(UINT nDrive,LPCTSTR szPath,BOOL bReadOnly,DWORD dwDefaultSectors,LPTSTR szErr,UINT nErr);
extern BOOL HpilDiskCreate(UINT nDrive,LPCTSTR szPath,DWORD dwSectors,LPCSTR szLabel,BOOL bBlank,LPTSTR szErr,UINT nErr);
extern VOID HpilDiskDetach(UINT nDrive);
extern BOOL HpilDiskSetDefaultSize(UINT nDrive,DWORD dwSectors);
extern BOOL HpilDiskGetStatus(UINT nDrive,BOOL *pbAttached,BOOL *pbReadOnly,DWORD *pdwSectors,LPTSTR szPath,UINT nPath,LIFINFO *pInfo);
extern BOOL HpilDiskHasFile(UINT nDrive,LPCTSTR szPath);
extern BOOL HpilDiskHasMedium(UINT nDrive);
extern DWORD HpilDiskDefaultSize(UINT nDrive);

// Get the default path in the per-user data folder.
extern BOOL HpilDiskDataPath(LPCTSTR szName,TCHAR szPath[MAX_PATH]);

// Resolve a relative path against szEmuDirectory
extern VOID HpilDiskFullPath(LPCTSTR szIn,TCHAR szOut[MAX_PATH]);

// Edit -> HP-IL Drives... dialog
extern LRESULT OnEditHpilDrives(VOID);

#endif
