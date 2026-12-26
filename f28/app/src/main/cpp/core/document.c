/*
 *   document.c
 *
 *   This file is part of Emu28
 *
 *   Copyright (C) 2002 Christoph Gießelink
 *
 */
#include "pch.h"
#include "Emu28.h"
#include "KML.H"
#include "io.h"
#include "DEBUGGER.H"

// external memory
#define EXTMEM (Chipset.Ext1Size + Chipset.Ext2Size)

TCHAR  szCurrentKml[MAX_PATH];
TCHAR  szBackupKml[MAX_PATH];
TCHAR  szCurrentFilename[MAX_PATH];
TCHAR  szBackupFilename[MAX_PATH];
BOOL   bDocumentAvail = FALSE;				// document not available

LPBYTE pbyRamExt = NULL;					// external RAM memory pointer

BOOL   bBackup = FALSE;

// document signatures
static CONST BYTE bySignature[] = "Emu28 Document\xFE";
static HANDLE hCurrentFile = NULL;

static TCHAR   szBackupDirectory[MAX_PATH];
static CHIPSET BackupChipset;
static LPBYTE  pbyBackupRamExt;

//################
//#
//#    Documents
//#
//################

static BOOL IsDataPacked(VOID *pMem, DWORD dwSize)
{
	DWORD *pdwMem = (DWORD *) pMem;

	_ASSERT((dwSize % sizeof(DWORD)) == 0);
	if ((dwSize % sizeof(DWORD)) != 0) return TRUE;

	for (dwSize /= sizeof(DWORD); dwSize-- > 0;)
	{
		if ((*pdwMem++ & 0xF0F0F0F0) != 0)
			return TRUE;
	}
	return FALSE;
}

VOID ResetDocument(VOID)
{
	DisableDebugger();
	if (szCurrentKml[0])
	{
		KillKML();
	}
	if (hCurrentFile)
	{
		CloseHandle(hCurrentFile);
		hCurrentFile = NULL;
	}
	szCurrentKml[0] = 0;
	szCurrentFilename[0] = 0;
	if (hWnd) SetWindowTitle(NULL);
	if (pbyRamExt)
	{
		free(pbyRamExt);
		pbyRamExt = NULL;
	}
	ZeroMemory(&Chipset,sizeof(Chipset));
	ZeroMemory(&RMap,sizeof(RMap));			// delete MMU mappings
	ZeroMemory(&WMap,sizeof(WMap));
	bDocumentAvail = FALSE;					// document not available
	return;
}

// Keep the backup available for another try if the old skin cannot be loaded.
static VOID CancelReplacement(BOOL hadDocument)
{
	if (hadDocument && RestoreBackup()) ResetBackup();
	else ResetDocument();
}

static BOOL SaveBackupFrom(LPCTSTR directory);

// New and Open keep the outgoing calculator in the backup slot, to bring it back
// if they fail. The user's own backup is held aside meanwhile.
static struct
{
	BOOL bBackup;
	CHIPSET Chipset;
	TCHAR szFilename[MAX_PATH];
	TCHAR szKml[MAX_PATH];
	TCHAR szDirectory[MAX_PATH];
	LPBYTE pbyRamExt;
} Held;

static BOOL bRecovering = FALSE;

static BOOL HoldBackup(VOID)
{
	if (bRecovering)
	{
		AbortMessage(_T("Restore or discard the previous calculator in Edit, Backup before opening another one."));
		return FALSE;
	}
	Held.bBackup = bBackup;
	bBackup = FALSE;
	CopyMemory(&Held.Chipset,&BackupChipset,sizeof(BackupChipset));
	lstrcpy(Held.szFilename,szBackupFilename);
	szBackupFilename[0] = 0;
	lstrcpy(Held.szKml,szBackupKml);
	szBackupKml[0] = 0;
	lstrcpy(Held.szDirectory,szBackupDirectory);
	szBackupDirectory[0] = 0;
	Held.pbyRamExt = pbyBackupRamExt;
	pbyBackupRamExt = NULL;
	HoldBackupBreakpointList();
	return TRUE;
}

static VOID ReturnBackup(BOOL bSucc)
{
	// the old calculator could not be brought back: the slot holds its only copy
	if (!bSucc && bBackup)
	{
		bRecovering = Held.bBackup;
		return;
	}
	bRecovering = FALSE;
	ResetBackup();
	bBackup = Held.bBackup;
	CopyMemory(&BackupChipset,&Held.Chipset,sizeof(BackupChipset));
	lstrcpy(szBackupFilename,Held.szFilename);
	lstrcpy(szBackupKml,Held.szKml);
	lstrcpy(szBackupDirectory,Held.szDirectory);
	pbyBackupRamExt = Held.pbyRamExt;
	ReturnBackupBreakpointList();
	return;
}

static BOOL NewDocumentInSlot(VOID)
{
	BOOL hadDocument = bDocumentAvail;
	TCHAR selected[MAX_PATH] = _T(""), directory[MAX_PATH];

	// The selected script may be relative to a different directory.
	lstrcpy(directory,szEmuDirectory);
	if (!DisplayChooseKml(0,selected) || (hadDocument && !SaveBackupFrom(directory)))
	{
		lstrcpy(szEmuDirectory,directory);
		return FALSE;
	}
	ResetDocument();
	lstrcpy(szCurrentKml,selected);
	if (!InitKML(szCurrentKml,FALSE)) goto restore;
	Chipset.type = cCurrentRomType;
	CrcRom(&Chipset.wRomCrc);				// save fingerprint of loaded ROM

	switch (nCurrentClass)					// decode external RAM
	{
	case 0:  // no module
		break;
	case 4:  // Educalc #82-420  $65.95
		Chipset.Ext1Size = _KB(4);
		break;
	case 32: // Educalc #71-656  $149.95
		Chipset.Ext1Size = _KB(32);
		break;
	case 64: // Educalc #71-656B $294.95
		Chipset.Ext1Size = _KB(32);
		Chipset.Ext2Size = _KB(32);
		break;
	}

	if (EXTMEM)								// allocate external memory
	{
		pbyRamExt = (LPBYTE) calloc(EXTMEM,sizeof(*pbyRamExt));
		if (pbyRamExt == NULL) goto restore;
	}

	LoadBreakpointList(NULL);				// clear debugger breakpoint list
	bDocumentAvail = TRUE;					// document available
	return TRUE;
restore:
	CancelReplacement(hadDocument);
	return FALSE;
}

BOOL NewDocument(VOID)
{
	BOOL bSucc;

	if (!HoldBackup()) return FALSE;
	bSucc = NewDocumentInSlot();
	ReturnBackup(bSucc);
	return bSucc;
}

static VOID SetDocumentFile(HANDLE hFile, LPCTSTR szFilename)
{
	if (hCurrentFile) CloseHandle(hCurrentFile);
	hCurrentFile = hFile;
	lstrcpy(szCurrentFilename,szFilename);
#if defined _USRDLL
	if (pEmuDocumentNotify) pEmuDocumentNotify(szCurrentFilename);
#endif
	SetWindowPathTitle(szCurrentFilename);
}

static BOOL ReadBlock(HANDLE hFile, VOID *data, DWORD size)
{
	DWORD read;
	return ReadFile(hFile,data,size,&read,NULL) && read == size;
}

static BOOL SkipBytes(HANDLE hFile, DWORD count)
{
	// SetFilePointer takes a signed distance when the high word is absent.
	return count <= 0x7FFFFFFF && SetFilePointer(hFile,count,NULL,FILE_CURRENT) != INVALID_SET_FILE_POINTER;
}

// An external RAM module is mapped in whole pages and mirrored with its size
// as a mask: no module, or a power of two from one page to 128 KB.
static BOOL IsModuleSize(DWORD size)
{
	return size == 0 || (size >= ADDR_SIZE && size <= _KB(128) && (size & (size - 1)) == 0);
}

// A shorter chipset can predate the module fields. In that case only a
// breakpoint list may follow the declared memory. Otherwise a damaged size
// could hide entire modules and the next save would discard them.
static BOOL HasOnlyBreakpoints(HANDLE hFile)
{
	DWORD pos, end, high;
	WORD count, size;

	pos = SetFilePointer(hFile,0,NULL,FILE_CURRENT);
	end = GetFileSize(hFile,&high);
	if (end == 0xFFFFFFFF || high || pos > end) return FALSE;
	if (pos == end) return TRUE;
	return ReadBlock(hFile,&count,sizeof(count)) && count <= MAXBREAKPOINTS
		&& ReadBlock(hFile,&size,sizeof(size)) && size == sizeof(BP_T)
		&& end - pos == sizeof(count) + sizeof(size) + count * size
		&& SetFilePointer(hFile,pos,NULL,FILE_BEGIN) == pos;
}

static BOOL ReadKmlName(HANDLE hFile)
{
	UINT length;
#if defined _UNICODE
	CHAR name[MAX_PATH];
#endif
	if (!ReadBlock(hFile,&length,sizeof(length))) return FALSE;
	// Older files can have longer paths. Keep the suffix that fits.
	if (length >= ARRAYSIZEOF(szCurrentKml))
	{
		UINT limit = ARRAYSIZEOF(szCurrentKml) - 1;
		if (!SkipBytes(hFile,length - limit)) return FALSE;
		length = limit;
	}
#if defined _UNICODE
	if (length)
	{
		if (!ReadBlock(hFile,name,length)) return FALSE;
		length = MultiByteToWideChar(CP_ACP,0,name,length,szCurrentKml,ARRAYSIZEOF(szCurrentKml)-1);
		if (!length) return FALSE;
	}
#else
	if (length && !ReadBlock(hFile,szCurrentKml,length)) return FALSE;
#endif
	szCurrentKml[length] = 0;
	return TRUE;
}

#if defined SHAREDRAM_BY_PORT
// Keep the original before repairing RAM or running the CPU.
extern BOOL KeepSharedRamOriginal(VOID);
#else

// TRUE if the file holds exactly what hSource holds.
static BOOL IsSameContent(HANDLE hSource, LPCTSTR szName)
{
	BYTE  byA[4096], byB[4096];
	DWORD dwA, dwB;
	BOOL  bSame = FALSE;
	HANDLE h = CreateFile(szName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (h == INVALID_HANDLE_VALUE) return FALSE;
	if (SetFilePointer(hSource,0,NULL,FILE_BEGIN) == 0)
	{
		do
		{
			bSame = ReadFile(hSource,byA,sizeof(byA),&dwA,NULL)
				&& ReadFile(h,byB,sizeof(byB),&dwB,NULL)
				&& dwA == dwB && memcmp(byA,byB,dwA) == 0;
		}
		while (bSame && dwA > 0);
	}
	CloseHandle(h);
	return bSame;
}

// Keep the file as it is under its name with .old, .old2 ... behind it, never
// over another file. *pbNew is FALSE if such a copy was there already.
static BOOL KeepOriginal(HANDLE hSource, LPCTSTR szFilename, LPTSTR szKept, BOOL *pbNew)
{
	TCHAR szNumber[8];
	BYTE  byData[4096];
	DWORD dwRead, dwWritten;
	UINT  n;

	if (lstrlen(szFilename) + 7 > MAX_PATH) return FALSE;
	for (n = 1; n < 100; ++n)
	{
		HANDLE h;
		BOOL bOK;

		lstrcpy(szKept,szFilename);
		lstrcat(szKept,_T(".old"));
		if (n > 1)
		{
			wsprintf(szNumber,_T("%u"),n);
			lstrcat(szKept,szNumber);
		}
		h = CreateFile(szKept, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
		if (h == INVALID_HANDLE_VALUE)
		{
			if (GetFileAttributes(szKept) == 0xFFFFFFFF) return FALSE;
			*pbNew = FALSE;
			if (IsSameContent(hSource,szKept)) return TRUE;
			continue;
		}
		bOK = SetFilePointer(hSource,0,NULL,FILE_BEGIN) == 0;
		while (bOK)
		{
			bOK = ReadFile(hSource,byData,sizeof(byData),&dwRead,NULL);
			if (!bOK || dwRead == 0) break;
			bOK = WriteFile(h,byData,dwRead,&dwWritten,NULL) && dwWritten == dwRead;
		}
		bOK = bOK && FlushFileBuffers(h);
		CloseHandle(h);
		if (!bOK) DeleteFile(szKept);
		*pbNew = TRUE;
		return bOK;
	}
	return FALSE;
}

// Keep the original before repairing module 1. Never leave a damaged file
// open for autosave if the copy failed.
static BOOL RepairSharedExtRam(HANDLE hFile, LPCTSTR szFilename)
{
	TCHAR szKept[MAX_PATH], szMessage[MAX_PATH + 256];
	LPCTSTR p, szName;
	BOOL  bNew;

	if (!SharedExtRamLost()) return TRUE;
	if (!KeepOriginal(hFile,szFilename,szKept,&bNew))
	{
		AbortMessage(_T("The original file could not be kept before repairing its memory. ")
			_T("Copy the file to a writable folder with enough free space and open the copy."));
		return FALSE;
	}
	RestoreSharedExtRam();
	if (!bNew) return TRUE;						// said when the copy was made
	for (p = szName = szKept; *p; ++p)
		if (*p == _T('\\') || *p == _T('/')) szName = p + 1;
	wsprintf(szMessage,_T("This file was saved by an earlier version with part of its memory ")
		_T("in the wrong place. It has been put right. The original file was kept as %s."),szName);
	InfoMessage(szMessage);
	return TRUE;
}
#endif

// Earlier versions could save the CPU running past SHUTDN with its sleep
// flag still set. Only 807 can sleep with the display on on the HP-28C.
// RMap is empty until the first run. Read only mapped ROM, never I/O.
static BOOL ResumeOldSleep(VOID)
{
	DWORD i, dwStart;
	BYTE byOp[3];

	if (!Chipset.Shutdn || !Chipset.pc || !(Chipset.IORamM[DSPCTL] & DON)
		|| cCurrentRomType != 'P' || !pbyRom)
		return TRUE;
	for (i = 0; i < 3; ++i)
	{
		DWORD d = (Chipset.pc - 3 + i) & 0xFFFFF;
		if (d >= dwRomSize || MapData(d) != M_ROM) return TRUE;
		byOp[i] = pbyRom[d];
	}
	if (byOp[0] == 8 && byOp[1] == 0 && byOp[2] == 7) return TRUE;

	// Finish the interrupted operation before accepting input or saving.
	Chipset.Shutdn = FALSE;
	SwitchToState(SM_RUN);
	dwStart = timeGetTime();
	while (!Chipset.Shutdn && timeGetTime() - dwStart < 3000) Sleep(0);
	SwitchToState(SM_INVALID);
	if (Chipset.Shutdn) return TRUE;
	AbortMessage(_T("The saved calculator did not finish its last operation."));
	return FALSE;
}

static BOOL OpenDocumentInSlot(LPCTSTR szFilename)
{
	#define CHECKAREA(s,e) (offsetof(CHIPSET,e)-offsetof(CHIPSET,s)+sizeof(((CHIPSET *)NULL)->e))

	BOOL   hadDocument = bDocumentAvail;
	HANDLE hFile = INVALID_HANDLE_VALUE;
	DWORD  size, known;
	BYTE   byFileSignature[sizeof(bySignature)];

	// Open file
	if (lstrcmpi(szCurrentFilename,szFilename) == 0)
	{
		if (YesNoMessage(_T("Do you want to reload this document?")) == IDNO)
			return TRUE;
	}

	if (hadDocument && !SaveBackup()) return FALSE;
	ResetDocument();
#ifdef EMUPLUS_PORT_ANDROID
	{
		extern VOID AndroidOpenDirectory(VOID);
		AndroidOpenDirectory();
	}
#endif

	hFile = CreateFile(szFilename, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE)
	{
		DWORD dwError = GetLastError();	// why CreateFile failed
		DWORD dwAttributes = GetFileAttributes(szFilename);

		if (dwAttributes != 0xFFFFFFFF && ((dwAttributes & FILE_ATTRIBUTE_READONLY) || dwError == ERROR_ACCESS_DENIED))
			AbortMessage(_T("This file is write-protected. It can only be opened when it may be written."));
		else
			AbortMessage(_T("This file is missing or already loaded in another instance of Emu28+."));
		goto restore;
	}

	// Read and Compare Emu28 1.0 format signature
	if (!ReadBlock(hFile,byFileSignature,sizeof(byFileSignature))) goto read_err;
	if (memcmp(byFileSignature,bySignature,sizeof(byFileSignature)) != 0)
	{
		AbortMessage(_T("This file is not a valid Emu28+ document."));
		goto restore;
	}

	if (!ReadKmlName(hFile) || !ReadBlock(hFile,&size,sizeof(size))) goto read_err;

	// ResetDocument zeroed fields missing from older files. Skip any fields
	// appended by a newer version before reading the external RAM.
	known = size < sizeof(Chipset) ? size : sizeof(Chipset);
	if (!ReadBlock(hFile,&Chipset,known)) goto read_err;
	if (size > known && !SkipBytes(hFile,size - known)) goto read_err;

	if (!isModelValid(Chipset.type))		// check for valid model in emulator state file
	{
		AbortMessage(_T("Emulator state file with invalid calculator model."));
		goto restore;
	}

	// The file sets these sizes and indexes. A damaged one must not reach
	// memory outside the modules, the return stack and the registers.
	if (!IsModuleSize(Chipset.Ext1Size) || !IsModuleSize(Chipset.Ext2Size)) goto read_err;
	Chipset.pc &= 0xFFFFF;
	Chipset.d0 &= 0xFFFFF;
	Chipset.d1 &= 0xFFFFF;
	Chipset.rstkp &= 7;
	Chipset.P &= 0xF;
	Chipset.contrast &= 0x1F;

	if (EXTMEM)
	{
		pbyRamExt = (LPBYTE) malloc(EXTMEM);
		if (pbyRamExt == NULL)
		{
			AbortMessage(_T("Memory Allocation Failure."));
			goto restore;
		}

		if (!ReadBlock(hFile,pbyRamExt,EXTMEM)) goto read_err;

		// check if external RAM data is packed
		if (IsDataPacked(pbyRamExt,EXTMEM)) goto read_err;
	}

	if (size < sizeof(Chipset) && !HasOnlyBreakpoints(hFile))
	{
		AbortMessage(_T("This file contains more data than its memory sizes account for. It cannot be opened."));
		goto restore;
	}

	SetWindowLocation(hWnd,Chipset.nPosX,Chipset.nPosY);

	while (TRUE)
	{
		if (szCurrentKml[0])				// KML file name
		{
			BOOL bOK = InitKML(szCurrentKml,FALSE);
			bOK = bOK && (cCurrentRomType == Chipset.type);
			if (bOK) break;

			KillKML();
		}
		if (!DisplayChooseKml(Chipset.type,szCurrentKml))
			goto restore;
	}
	if (Chipset.wRomCrc != wRomCrc)			// ROM changed
	{
		// Reset clears the module configuration needed to recognize the loss.
		if (SharedExtRamLost())
		{
			AbortMessage(_T("To recover the HP-28C memory, open this file with the ROM it was saved with."));
			goto restore;
		}
		CpuReset();
		Chipset.Shutdn = FALSE;				// automatic restart
	}

	// check CPU main registers
	if (IsDataPacked(Chipset.A,CHECKAREA(A,R4))) goto read_err;

	// check internal IO and RAM data area
	if (IsDataPacked(Chipset.IORamM,CHECKAREA(IORamM,RamS))) goto read_err;

	// A saved key press has no matching host key-up after reopening.
	ZeroMemory(Chipset.Keyboard_Row,sizeof(Chipset.Keyboard_Row));
	Chipset.IR15X = 0;
	ScanKeyboard(TRUE,FALSE);
	ReloadButtons(Chipset.Keyboard_Row,ARRAYSIZEOF(Chipset.Keyboard_Row));

	LoadBreakpointList(hFile);				// load debugger breakpoint list
#if defined SHAREDRAM_BY_PORT
	if (SharedExtRamLost())
	{
		if (!KeepSharedRamOriginal()) goto restore;
		RestoreSharedExtRam();
	}
#else
	if (!RepairSharedExtRam(hFile,szFilename)) goto restore;
#endif
	if (!ResumeOldSleep()) goto restore;

	SetDocumentFile(hFile,szFilename);
	bDocumentAvail = TRUE;					// document available
	return TRUE;

read_err:
	AbortMessage(_T("This file must be truncated, and cannot be loaded."));
restore:
	if (INVALID_HANDLE_VALUE != hFile)		// close if valid handle
		CloseHandle(hFile);
	CancelReplacement(hadDocument);
	return FALSE;
	#undef CHECKAREA
}

BOOL OpenDocument(LPCTSTR szFilename)
{
	BOOL bSucc;

	if (!HoldBackup()) return FALSE;
	bSucc = OpenDocumentInSlot(szFilename);
	ReturnBackup(bSucc);
	return bSucc;
}

// The trailer is optional. Ignore missing, incompatible or incomplete lists.
WORD ReadBreakpointTable(HANDLE hFile, BP_T *table)
{
	WORD count, size;
	if (!hFile || !ReadBlock(hFile,&count,sizeof(count)) || count > MAXBREAKPOINTS ||
		!ReadBlock(hFile,&size,sizeof(size)) || size != sizeof(*table) ||
		!ReadBlock(hFile,table,count * size))
		return 0;
	return count;
}

static BOOL WriteBlock(HANDLE hFile, const VOID *data, DWORD size)
{
	DWORD written;
	return WriteFile(hFile,data,size,&written,NULL) && written == size;
}

BOOL WriteBreakpointTable(HANDLE hFile, const BP_T *table, WORD count)
{
	WORD size = sizeof(*table);
	if (!count) return TRUE;				// no trailer for an empty list
	return WriteBlock(hFile,&count,sizeof(count))
		&& WriteBlock(hFile,&size,sizeof(size))
		&& WriteBlock(hFile,table,count * size);
}

static BOOL WriteDocument(HANDLE hFile)
{
	DWORD size = sizeof(Chipset);
	UINT length;
	WINDOWPLACEMENT wndpl;
#if defined _UNICODE
	CHAR name[MAX_PATH];
	// The file stores a byte count. Check the conversion before writing anything.
	length = WideCharToMultiByte(CP_ACP,0,szCurrentKml,-1,name,sizeof(name),NULL,NULL);
	if (!length) return FALSE;
	--length;								// exclude the terminator
#else
	LPCTSTR name = szCurrentKml;
	length = lstrlen(name);
#endif

	wndpl.length = sizeof(wndpl);
	if (!GetWindowPlacement(hWnd,&wndpl)) return FALSE;
	Chipset.nPosX = (SWORD) wndpl.rcNormalPosition.left;
	Chipset.nPosY = (SWORD) wndpl.rcNormalPosition.top;
	if (!CrcRom(&Chipset.wRomCrc)) return FALSE;

	return SetFilePointer(hFile,0,NULL,FILE_BEGIN) == 0
		&& WriteBlock(hFile,bySignature,sizeof(bySignature))
		&& WriteBlock(hFile,&length,sizeof(length))
		&& WriteBlock(hFile,name,length)
		&& WriteBlock(hFile,&size,sizeof(size))
		&& WriteBlock(hFile,&Chipset,size)
		&& (!EXTMEM || WriteBlock(hFile,pbyRamExt,EXTMEM))
		&& SaveBreakpointList(hFile)
		&& SetEndOfFile(hFile);
}

// Open the document's file again. Another program, a virus scanner for one, may
// hold a new file for a moment.
static HANDLE OpenDocumentAgain(LPCTSTR szFilename)
{
	HANDLE hFile;
	UINT   i;

	for (i = 0; i < 20; ++i)
	{
		hFile = CreateFile(szFilename, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
		if (hFile != INVALID_HANDLE_VALUE) return hFile;
		Sleep(100);
	}
	return NULL;
}

#if !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
static BOOL IsSameFile(HANDLE hFile, LPCTSTR szFilename)
{
	BY_HANDLE_FILE_INFORMATION one, other;
	BOOL   bSame;
	HANDLE h = CreateFile(szFilename, 0, FILE_SHARE_READ|FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);

	if (h == INVALID_HANDLE_VALUE) return FALSE;
	bSame = GetFileInformationByHandle(hFile,&one) && GetFileInformationByHandle(h,&other)
		&& one.dwVolumeSerialNumber == other.dwVolumeSerialNumber
		&& one.nFileIndexHigh == other.nFileIndexHigh && one.nFileIndexLow == other.nFileIndexLow;
	CloseHandle(h);
	return bSame;
}

#include "SAVEFILE.H"
#endif

// The document is written beside its file and takes the file's place only when
// it is complete: a save cut short (power, a killed program) leaves the old one.
// *phFile is the open handle of the file, closed for the change and opened again.
// With the new file in place the save has succeeded, also if it cannot be opened
// again. The next save then requires an explicit choice of file.
static BOOL WriteDocumentFile(LPCTSTR szFilename, HANDLE *phFile)
{
#if defined(EMUPLUS_PORT_WEB) || defined(EMUPLUS_PORT_ANDROID)
	return WriteDocument(*phFile);
#else
	TCHAR  szFull[MAX_PATH], szNew[MAX_PATH];
	LPTSTR pszName;
	HANDLE hNew;
	DWORD  dwLength;
	BOOL   bSucc;

	dwLength = GetFullPathName(szFilename,ARRAYSIZEOF(szFull),szFull,&pszName);
	if (!dwLength || dwLength >= ARRAYSIZEOF(szFull)) return FALSE;
	if (*phFile && !IsSameFile(*phFile,szFull)) return FALSE;

	hNew = CreateSibling(szFull,pszName,szNew);
	if (hNew == INVALID_HANDLE_VALUE) return FALSE;
	bSucc = WriteDocument(hNew) && FlushFileBuffers(hNew);
	if (!CloseHandle(hNew)) bSucc = FALSE;
	if (bSucc)
	{
		// A new Save As destination must still be free at the time of the move.
		if (*phFile) CloseHandle(*phFile);
		bSucc = MoveFileEx(szNew,szFull,*phFile ? MOVEFILE_REPLACE_EXISTING : 0);
		if (*phFile || bSucc) *phFile = OpenDocumentAgain(szFull);
	}
	if (!bSucc) DeleteFile(szNew);
	return bSucc;
#endif
}

// Keep the full name for Save As when the handle was lost and the folder may change.
static VOID KeepFullName(VOID)
{
#ifndef EMUPLUS_PORT_ANDROID				// the name may be the address of a document, and no save closes the file
	TCHAR szFull[MAX_PATH];
	DWORD dwLength;

	if (hCurrentFile != NULL || !szCurrentFilename[0]) return;
	dwLength = GetFullPathName(szCurrentFilename,ARRAYSIZEOF(szFull),szFull,NULL);
	if (dwLength != 0 && dwLength < ARRAYSIZEOF(szFull)) lstrcpy(szCurrentFilename,szFull);
#endif
}

BOOL bSessionEnding = FALSE;			// Windows has already committed to sign-out

BOOL SaveDocument(VOID)
{
	// Without a lock the path may now hold somebody else's save.
#if !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
	if (!hCurrentFile && szCurrentFilename[0])
	{
		if (!bSessionEnding) AbortMessage(_T("The calculator file could not be kept open. Use Save As to avoid overwriting another save."));
		return FALSE;
	}
#elif defined(EMUPLUS_PORT_WEB)
	if (hCurrentFile == NULL && szCurrentFilename[0])
		hCurrentFile = OpenDocumentAgain(szCurrentFilename);
#endif
	if (hCurrentFile == NULL && !szCurrentFilename[0]) return FALSE;
	if (hCurrentFile != NULL && WriteDocumentFile(szCurrentFilename,&hCurrentFile))
	{
		KeepFullName();
		return TRUE;
	}
	KeepFullName();
	if (!bSessionEnding) AbortMessage(_T("Could not save the calculator safely. Try Save As in another folder."));
	return FALSE;
}

BOOL SaveDocumentAs(LPCTSTR szFilename)
{
	HANDLE hFile;

#if !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
	// The open file denies other writers, including a second handle of our own.
	if (hCurrentFile)
	{
		TCHAR path[MAX_PATH];
		DWORD n = GetFullPathName(szCurrentFilename,ARRAYSIZEOF(path),path,NULL);
		if (lstrcmpi(szCurrentFilename,szFilename) == 0 ||
			(n && n < ARRAYSIZEOF(path) && lstrcmpi(path,szFilename) == 0))
			return SaveDocument();
	}
#endif

#if defined(EMUPLUS_PORT_WEB) || defined(EMUPLUS_PORT_ANDROID)
	hFile = CreateFile(szFilename, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
#else
	hFile = CreateFile(szFilename, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND) hFile = NULL;
#endif
	if (hFile == INVALID_HANDLE_VALUE)
	{
		AbortMessage(_T("Could not open the file for writing."));
		return FALSE;
	}
	if (!WriteDocumentFile(szFilename,&hFile))
	{
		if (hFile != NULL) CloseHandle(hFile);
		AbortMessage(_T("Could not write into file !"));
		return FALSE;
	}
	SetDocumentFile(hFile,szFilename);
	KeepFullName();
	return TRUE;
}


//################
//#
//#    Backup
//#
//################

static LPBYTE CopyRam(LPBYTE data, DWORD size)
{
	LPBYTE copy = (LPBYTE) malloc(size);
	if (copy) CopyMemory(copy,data,size);
	else AbortMessage(_T("Memory Allocation Failure."));
	return copy;
}

BOOL SaveBackup(VOID)
{
	return SaveBackupFrom(szEmuDirectory);
}

static BOOL SaveBackupFrom(LPCTSTR directory)
{
	WINDOWPLACEMENT wndpl;
	LPBYTE ram = NULL;

	if (!bDocumentAvail) return FALSE;

	_ASSERT(nState != SM_RUN);				// emulation engine is running

	// Allocate first so a failure preserves both the live RAM and the previous backup.
	if (EXTMEM && !(ram = CopyRam(pbyRamExt,EXTMEM))) return FALSE;

	// save window position
	_ASSERT(hWnd);							// window open
	wndpl.length = sizeof(wndpl);			// update saved window position
	GetWindowPlacement(hWnd, &wndpl);
	Chipset.nPosX = (SWORD) wndpl.rcNormalPosition.left;
	Chipset.nPosY = (SWORD) wndpl.rcNormalPosition.top;

	lstrcpy(szBackupFilename, szCurrentFilename);
	lstrcpy(szBackupKml, szCurrentKml);
	lstrcpy(szBackupDirectory,directory);
	free(pbyBackupRamExt);
	pbyBackupRamExt = ram;
	CopyMemory(&BackupChipset,&Chipset,sizeof(Chipset));
	CreateBackupBreakpointList();
	bBackup = TRUE;
	return TRUE;
}

BOOL RestoreBackup(VOID)
{
	BOOL bDbgOpen;
	LPBYTE ram = NULL;
	DWORD size = BackupChipset.Ext1Size + BackupChipset.Ext2Size;

	if (!bBackup) return FALSE;
	if (size && !(ram = CopyRam(pbyBackupRamExt,size))) return FALSE;

	bDbgOpen = (nDbgState != DBG_OFF);		// debugger window open?
	ResetDocument();
	// need chipset for contrast setting in InitKML()
	Chipset.contrast = BackupChipset.contrast;
	lstrcpy(szEmuDirectory,szBackupDirectory);
	if (!InitKML(szBackupKml,TRUE))
	{
		free(ram);
		return FALSE;
	}
	lstrcpy(szCurrentKml, szBackupKml);
	lstrcpy(szCurrentFilename, szBackupFilename);
	if (szCurrentFilename[0])
	{
		hCurrentFile = CreateFile(szCurrentFilename, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
		if (hCurrentFile == INVALID_HANDLE_VALUE)
		{
			hCurrentFile = NULL;
			szCurrentFilename[0] = 0;
		}
	}
	CopyMemory(&Chipset, &BackupChipset, sizeof(Chipset));
	pbyRamExt = ram;
	ReloadButtons(Chipset.Keyboard_Row,ARRAYSIZEOF(Chipset.Keyboard_Row));
	SetWindowPathTitle(szCurrentFilename);	// update window title line
	SetWindowLocation(hWnd,Chipset.nPosX,Chipset.nPosY);
	RestoreBackupBreakpointList();			// restore the debugger breakpoint list
	if (bDbgOpen) OnToolDebug();			// reopen the debugger
	bDocumentAvail = TRUE;
	if (bRecovering) ReturnBackup(TRUE);
	return TRUE;
}

BOOL ResetBackup(VOID)
{
	if (bRecovering)
	{
		ReturnBackup(TRUE);				// discard the recovery copy only
		return TRUE;
	}
	if (!bBackup) return FALSE;
	szBackupFilename[0] = 0;
	szBackupKml[0] = 0;
	szBackupDirectory[0] = 0;
	if (pbyBackupRamExt)
	{
		free(pbyBackupRamExt);
		pbyBackupRamExt = NULL;
	}
	ZeroMemory(&BackupChipset,sizeof(BackupChipset));
	bBackup = FALSE;
	return TRUE;
}
