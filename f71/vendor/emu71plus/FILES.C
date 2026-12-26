/*
 *   files.c
 *
 *   This file is part of Emu71
 *
 *   Copyright (C) 2010 Christoph Gießelink
 *   Modified for Emu71+ in 2026 (see CHANGELOG.md)
 *
 */
#include "pch.h"
#ifdef EMUPLUS_PORT_WEB
#include "emscripten/web-cache.h"
#endif
#include "HPILDISK.H"
#include "HPILVID.H"
#include "Emu71.h"
#include "TCPIP.H"
#include "ops.h"
#include "io.h"								// I/O register definitions
#include "kml.h"
#include "FACEWIN.H"
#include "debugger.h"
#include "lodepng.h"

#pragma intrinsic(abs,labs)

#define CKSUM1			0x0000D				// =CKSUM1
#define CKSUM2			0x0AA81				// =CKSUM2
#define CKSUM3			0x153A9				// =CKSUM3
#define CKSUM4			0x1DBA6				// =CKSUM4

#define WARM1X			0x010A6				// =WARM1X (INIT: 1)

typedef struct
{
	DWORD	dwStructSize;
	DWORD	dwPortRev;						// port implementation revision
} PORTPLUG, *PPORTPLUG;

TCHAR  szEmuDirectory[MAX_PATH];
TCHAR  szCurrentDirectory[MAX_PATH];
TCHAR  szCurrentKml[MAX_PATH];
TCHAR  szBackupKml[MAX_PATH];
static TCHAR szBackupDirectory[MAX_PATH];
TCHAR  szCurrentFilename[MAX_PATH];
TCHAR  szBackupFilename[MAX_PATH];
TCHAR  szBufferFilename[MAX_PATH];

PPORTDATA psExtPortData[NOEXTPORTS];		// port data

BOOL   bDocumentAvail = FALSE;				// document not available

LPBYTE pbyRom = NULL;
DWORD  dwRomSize = 0;
WORD   wRomCrc = 0;							// fingerprint of patched ROM
BYTE   cCurrentRomType = 0;					// Model -> hardware
UINT   nCurrentClass = 0;					// Class -> derivate

BOOL   bBackup = FALSE;

// document signatures
static CONST BYTE bySignature[] = "Emu71 Document\xFE";

// The screen of the Large Screen follows the breakpoint list, behind this
// tag and its size (HPILVID.C, TerminalSaveState): a version without it
// stops reading before it
static CONST BYTE byScreenTag[] = "Emu71+ Screen\x01";
static HANDLE hCurrentFile = NULL;

static CHIPSET   BackupChipset;
static PPORTDATA psExtPortDataBackup[NOEXTPORTS]; // port data

//################
//#
//#    Window Position Tools
//#
//################

VOID SetWindowLocation(HWND hWnd,INT nPosX,INT nPosY)
{
	WINDOWPLACEMENT wndpl;
	RECT *pRc = &wndpl.rcNormalPosition;

	wndpl.length = sizeof(wndpl);
	GetWindowPlacement(hWnd,&wndpl);
	pRc->right = pRc->right - pRc->left + nPosX;
	pRc->bottom = pRc->bottom - pRc->top + nPosY;
	pRc->left = nPosX;
	pRc->top = nPosY;
	SetWindowPlacement(hWnd,&wndpl);
	return;
}



//################
//#
//#    Filename Title Helper Tool
//#
//################

DWORD GetCutPathName(LPCTSTR szFileName, LPTSTR szBuffer, DWORD dwBufferLength, INT nCutLength)
{
	TCHAR cPath[_MAX_PATH];					// full filename
	TCHAR cDrive[_MAX_DRIVE];
	TCHAR cDir[_MAX_DIR];
	TCHAR cFname[_MAX_FNAME];
	TCHAR cExt[_MAX_EXT];

	_ASSERT(nCutLength >= 0);				// 0 = only drive and name

	// split original filename into parts
	_tsplitpath(szFileName,cDrive,cDir,cFname,cExt);

	if (*cDir != 0)							// contain directory part
	{
		LPTSTR lpFilePart;					// address of file name in path
		INT    nNameLen,nPathLen,nMaxPathLen;

		GetFullPathName(szFileName,ARRAYSIZEOF(cPath),cPath,&lpFilePart);
		_tsplitpath(cPath,cDrive,cDir,cFname,cExt);

		// calculate size of drive/name and path
		nNameLen = lstrlen(cDrive) + lstrlen(cFname) + lstrlen(cExt);
		nPathLen = lstrlen(cDir);

		// maximum length for path
		nMaxPathLen = nCutLength - nNameLen;

		if (nPathLen > nMaxPathLen)			// have to cut path
		{
			TCHAR cDirTemp[_MAX_DIR] = _T("");
			LPTSTR szPtr;

			// UNC name
			if (cDir[0] == _T('\\') && cDir[1] == _T('\\'))
			{
				// skip server
				if ((szPtr = _tcschr(cDir + 2,_T('\\'))) != NULL)
				{
					// skip share
					if ((szPtr = _tcschr(szPtr + 1,_T('\\'))) != NULL)
					{
						INT nLength = (INT) (szPtr - cDir);

						*szPtr = 0;			// set EOS behind share

						// enough room for \\server\\share and "\...\"
						if (nLength + 5 <= nMaxPathLen)
						{
							lstrcpyn(cDirTemp,cDir,ARRAYSIZEOF(cDirTemp));
							nMaxPathLen -= nLength;
						}
					}
				}
			}

			lstrcat(cDirTemp,_T("\\..."));
			nMaxPathLen -= 5;				// need 6 chars for additional "\..." + "\"
			if (nMaxPathLen < 0) nMaxPathLen = 0;

			// get earliest possible '\' character
			szPtr = &cDir[nPathLen - nMaxPathLen];
			szPtr = _tcschr(szPtr,_T('\\'));
			// not found
			if (szPtr == NULL) szPtr = _T("");

			lstrcat(cDirTemp,szPtr);		// copy path with preample to dir buffer
			lstrcpyn(cDir,cDirTemp,ARRAYSIZEOF(cDir));
		}
	}

	_tmakepath(cPath,cDrive,cDir,cFname,cExt);
	lstrcpyn(szBuffer,cPath,dwBufferLength);
	return lstrlen(szBuffer);
}

VOID SetWindowPathTitle(LPCTSTR szFileName)
{
	TCHAR name[MAX_PATH], ext[MAX_PATH];

	_tsplitpath(szFileName,NULL,NULL,name,ext);
	// Keep a leading dot when the entire filename is a dotfile.
	SetWindowTitle(*name ? name : ext);
}



//################
//#
//#    generic file mapping
//#
//################

BOOL MapFile(LPCTSTR szFilename,LPBYTE *ppbyData,LPDWORD pdwFileSize)
{
	HANDLE hFile;
	DWORD  dwFileSize,dwRead;
	QWORD  qwData;

	SetCurrentDirectory(szEmuDirectory);
	hFile = CreateFile(szFilename,
					   GENERIC_READ,
					   FILE_SHARE_READ,
					   NULL,
					   OPEN_EXISTING,
					   FILE_FLAG_SEQUENTIAL_SCAN,
					   NULL);
	SetCurrentDirectory(szCurrentDirectory);

	if (hFile == INVALID_HANDLE_VALUE) return FALSE;

	// get file size
	dwFileSize = GetFileSize(hFile, NULL);
	if (dwFileSize == INVALID_FILE_SIZE && GetLastError() != NO_ERROR)
	{
		CloseHandle(hFile);
		return FALSE;
	}

	// No module has more than 16 MB. The size is doubled for a packed image:
	// that must not overflow, the buffer would be too small for the file.
	if (dwFileSize > 0x1000000)
	{
		CloseHandle(hFile);
		return FALSE;
	}

	// read the first 8 bytes
	ReadFile(hFile,&qwData,sizeof(qwData),&dwRead,NULL);
	if (dwRead < sizeof(qwData))
	{ // file is too small.
		CloseHandle(hFile);
		return FALSE;
	}

	*pdwFileSize = dwFileSize;				// calculate image buffer size
	if ((qwData & CLL(0xF0F0F0F0F0F0F0F0)) != 0) // packed image ->
		*pdwFileSize *= 2;					// unpacked image has double size

	if (ppbyData != NULL)					// mapping data
	{
		*ppbyData = (LPBYTE) malloc(*pdwFileSize);
		if (*ppbyData == NULL)
		{
			CloseHandle(hFile);
			*pdwFileSize = 0;
			return FALSE;
		}

		*((QWORD *)(*ppbyData)) = qwData;	// save first 8 bytes

		// load rest of file content
		if (   !ReadFile(hFile,&(*ppbyData)[sizeof(qwData)],dwFileSize - sizeof(qwData),&dwRead,NULL)
			|| dwRead != dwFileSize - sizeof(qwData))
		{
			free(*ppbyData);				// the image is not complete
			*ppbyData = NULL;
			CloseHandle(hFile);
			*pdwFileSize = 0;
			return FALSE;
		}

		if (*pdwFileSize != dwFileSize)		// packed ROM image
		{
#ifdef EMUPLUS_PORT_WEB
			emuUnpackRom(*ppbyData,dwFileSize);
#else
			// source start address
			LPBYTE pbySrc = (*ppbyData) + dwFileSize;
			// destination start address
			LPBYTE pbyDest = (*ppbyData) + *pdwFileSize;
			while (pbySrc != pbyDest)		// unpack source
			{
				CONST BYTE byValue = *(--pbySrc);
				*(--pbyDest) = byValue >> 4;
				*(--pbyDest) = byValue & 0xF;
			}
			_ASSERT(pbySrc == *ppbyData);
#endif
		}
	}
	CloseHandle(hFile);
	return TRUE;
}



//################
//#
//#    BEEP Patch check
//#
//################

BOOL CheckForBeepPatch(VOID)
{
	typedef struct beeppatch
	{
		const DWORD dwAddress;				// patch address
		const BYTE  byPattern[4];			// patch pattern
	} BEEPPATCH, *PBEEPPATCH;

	// known beep patches
	const BEEPPATCH s71[] = { { 0x0254A, { 0x8, 0x1, 0xB, 0x0 } },		// =RCKBp
							  { 0x0EB40, { 0x8, 0x1, 0xB, 0x1 } } };	// =BP+C

	const BEEPPATCH *psData;
	UINT nDataItems;
	BOOL bMatch;

	switch (cCurrentRomType)
	{
	case 'T':								// HP71B
		psData = s71;
		nDataItems = ARRAYSIZEOF(s71);
		break;
	default:
		psData = NULL;
		nDataItems = 0;
	}

	// check if one data set match
	for (bMatch = FALSE; !bMatch && nDataItems > 0; --nDataItems)
	{
		_ASSERT(pbyRom != NULL && psData != NULL);

		// pattern matching?
		bMatch =  (psData->dwAddress + ARRAYSIZEOF(psData->byPattern) < dwRomSize)
			   && (memcmp(&pbyRom[psData->dwAddress],psData->byPattern,ARRAYSIZEOF(psData->byPattern))) == 0;
		++psData;							// next data set
	}
	return bMatch;
}



//################
//#
//#    Patch
//#
//################

// checksum calculation
static BYTE Checksum(LPBYTE pbyROM, DWORD dwStart)
{
	INT  i;
	BYTE byDat,byChk;

	byChk = 0;								// reset checksum
	pbyROM += dwStart;						// start address

	for (i = 0; i < 0x4000; ++i)			// address 0-7FFFF
	{
		// data byte
		byDat = (pbyROM[1] << 4) | pbyROM[0];

		byChk += byDat;						// new checksum
		if (byChk < byDat) ++byChk;			// add carry

		pbyROM += 2;						// next byte
	}
	return byChk;
}

static VOID CorrectChecksum(DWORD dwAddress)
{
	BYTE byChk;

	pbyRom[dwAddress+0] = 0;				// clear old checksum
	pbyRom[dwAddress+1] = 0;

	// recalculate checksum
	byChk = Checksum(pbyRom,dwAddress & ~0x7FFF);

	if (byChk > 0)							// adjust checksum
		byChk = -byChk;						// last addition with carry set
	else
		byChk = 1;							// last addition with carry clear

	pbyRom[dwAddress+(0^(dwAddress & 1))] = byChk & 0xF;
	pbyRom[dwAddress+(1^(dwAddress & 1))] = byChk >> 4;
	return;
}

static VOID RebuildRomChecksum(VOID)
{
	CorrectChecksum(CKSUM1);				// patch ROM chip 1st section
	CorrectChecksum(CKSUM2);				// patch ROM chip 2nd section
	CorrectChecksum(CKSUM3);				// patch ROM chip 3rd section
	CorrectChecksum(CKSUM4);				// patch ROM chip 4th section
	return;
}

static __inline BYTE Asc2Nib(BYTE c)
{
	if (c<'0') return 0;
	if (c<='9') return c-'0';
	if (c<'A') return 0;
	if (c<='F') return c-'A'+10;
	if (c<'a') return 0;
	if (c<='f') return c-'a'+10;
	return 0;
}

BOOL PatchRom(LPCTSTR szFilename)
{
	HANDLE hFile = NULL;
	DWORD  dwFileSizeLow = 0;
	DWORD  dwFileSizeHigh = 0;
	DWORD  lBytesRead = 0;
	PSZ    lpStop,lpBuf = NULL;
	DWORD  dwAddress = 0;
	UINT   nPos = 0;
	BOOL   bPatched = FALSE;
	BOOL   bSucc = TRUE;

	if (pbyRom == NULL) return FALSE;
	SetCurrentDirectory(szEmuDirectory);
	hFile = CreateFile(szFilename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	SetCurrentDirectory(szCurrentDirectory);
	if (hFile == INVALID_HANDLE_VALUE) return FALSE;
	dwFileSizeLow = GetFileSize(hFile, &dwFileSizeHigh);
	if (dwFileSizeHigh != 0 || dwFileSizeLow == 0)
	{ // file is too large or empty
		CloseHandle(hFile);
		return FALSE;
	}
	lpBuf = (PSZ) malloc(dwFileSizeLow+1);
	if (lpBuf == NULL)
	{
		CloseHandle(hFile);
		return FALSE;
	}
	ReadFile(hFile, lpBuf, dwFileSizeLow, &lBytesRead, NULL);
	CloseHandle(hFile);
	lpBuf[dwFileSizeLow] = 0;
	nPos = 0;
	while (lpBuf[nPos])
	{
		// skip whitespace characters
		nPos += (UINT) strspn(&lpBuf[nPos]," \t\n\r");

		if (lpBuf[nPos] == ';')				// comment?
		{
			do
			{
				nPos++;
				if (lpBuf[nPos] == '\n')
				{
					nPos++;
					break;
				}
			} while (lpBuf[nPos]);
			continue;
		}
		dwAddress = strtoul(&lpBuf[nPos], &lpStop, 16);
		nPos = (UINT) (lpStop - lpBuf);		// position of lpStop

		if (*lpStop != 0)					// data behind address
		{
			if (*lpStop != ':')				// invalid syntax
			{
				// skip to end of line
				while (lpBuf[nPos] != '\n' && lpBuf[nPos] != 0)
				{
					++nPos;
				}
				bSucc = FALSE;
				continue;
			}

			while (lpBuf[++nPos])
			{
				if (isxdigit(lpBuf[nPos]) == FALSE) break;
				if (dwAddress < dwRomSize)	// patch ROM
				{
					pbyRom[dwAddress] = Asc2Nib(lpBuf[nPos]);
					bPatched = TRUE;
				}
				++dwAddress;
			}
		}
	}
	_ASSERT(nPos <= dwFileSizeLow);			// buffer overflow?
	free(lpBuf);
	if (bPatched)							// ROM has been patched
	{
		RebuildRomChecksum();				// rebuild the ROM checksums
	}
	return bSucc;
}



//################
//#
//#    ROM
//#
//################

BOOL CrcRom(WORD *pwChk)					// calculate fingerprint of ROM
{
	DWORD *pdwData,dwSize;
	DWORD dwChk = 0;

	if (pbyRom == NULL) return TRUE;		// ROM CRC isn't available

	_ASSERT(pbyRom);						// view on ROM
	pdwData = (DWORD *) pbyRom;

	_ASSERT((dwRomSize % sizeof(*pdwData)) == 0);
	dwSize = dwRomSize / sizeof(*pdwData);	// file size in DWORD's

	// use checksum, because it's faster
	while (dwSize-- > 0)
	{
		CONST DWORD dwData = *pdwData++;
		if ((dwData & 0xF0F0F0F0) != 0)		// data packed?
			return FALSE;
		dwChk += dwData;
	}

	*pwChk = (WORD) ((dwChk >> 16) + (dwChk & 0xFFFF));
	return TRUE;
}

BOOL MapRom(LPCTSTR szFilename)
{
	if (pbyRom != NULL) return FALSE;
	if (!MapFile(szFilename,&pbyRom,&dwRomSize)) return FALSE;

	// The memory mapping mirrors the ROM with its size as mask. A size that
	// is no power of two, or below one page, is no ROM image: a file that
	// was cut short would be read behind its end.
	if (dwRomSize < ADDR_SIZE || (dwRomSize & (dwRomSize - 1)) != 0)
	{
		UnmapRom();
		return FALSE;
	}
	return TRUE;
}

VOID UnmapRom(VOID)
{
	free(pbyRom);
	pbyRom = NULL;
	dwRomSize = 0;
	wRomCrc = 0;
	return;
}



//################
//#
//#    Documents
//#
//################

BOOL IsDataPacked(VOID *pMem, DWORD dwSize)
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

VOID CalcWarmstart(VOID)					// perform a =WARM1X if calculator ROM enabled
{
	if (Chipset.bOD == FALSE)				// ROM enabled
	{
		Chipset.pc = WARM1X;				// execute INIT: 1 (warmstart)
	}
	else
	{
		CpuReset();							// execute INIT: 3 (coldstart)
		Chipset.Shutdn = FALSE;				// automatic restart
	}
	return;
}

VOID ResetPortModule(PPORTDATA psData)
{
	_ASSERT(psData != NULL);

	// delete the data of my instance
	if (psData->psCfg)   free(psData->psCfg);
	if (psData->pszName) free(psData->pszName);
	if (psData->pbyData) free(psData->pbyData);
	if (psData->psTcp)
	{
		if (psData->psTcp->lpszAddrOut)
			free(psData->psTcp->lpszAddrOut);
		free(psData->psTcp);
	}
	free(psData);
	return;
}

VOID ResetPortData(PPORTDATA *ppsData)
{
	_ASSERT(ppsData != NULL);

	if (*ppsData != NULL)					// still data in the queue
	{
		ResetPortData(&(*ppsData)->pNext);	// delete successor
		ResetPortModule(*ppsData);			// delete the data of my instance
		*ppsData = NULL;
	}
	return;
}

VOID ResetDocument(VOID)
{
	UINT i;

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
	ZeroMemory(&Chipset,sizeof(Chipset));
	bClockLost = FALSE;						// a cold start belonged to the previous document

	DismountPorts();						// dismount the ports
	HpilVideoDetach();

	// init external port data
	for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
	{
		ResetPortData(&psExtPortData[i]);
	}

	// delete MMU mappings
	ZeroMemory(&RMap,sizeof(RMap));
	ZeroMemory(&WMap,sizeof(WMap));
	bDocumentAvail = FALSE;					// document not available
	return;
}

// The port dialog stores an HP-IL interface followed by its companion ROM.
static BOOL PlugTerminalHpil(UINT nPort,LPCTSTR path)
{
	static const char address[] = HPIL_TCP_DEFAULT_HOST;
	PPORTDATA io = calloc(1,sizeof(*io));
	PPORTDATA rom = calloc(1,sizeof(*rom));

	if (!io || !rom) goto fail;
	io->sInfo.dwStructSize = sizeof(io->sInfo);
	io->sInfo.dwCfgSize = sizeof(*io->psCfg);
	io->sInfo.nType = TYPE_HPIL;
	io->sInfo.dwSize = 16;
	io->sInfo.dwChips = 1;
	io->psCfg = calloc(1,sizeof(*io->psCfg));
	io->pbyData = calloc(io->sInfo.dwSize,1);
	io->psTcp = calloc(1,sizeof(*io->psTcp));
	if (!io->psCfg || !io->pbyData || !io->psTcp) goto fail;
	io->psTcp->lpszAddrOut = malloc(sizeof(address));
	if (!io->psTcp->lpszAddrOut) goto fail;
	CopyMemory(io->psTcp->lpszAddrOut,address,sizeof(address));
	io->psTcp->dwAddrSize = sizeof(address) - 1;
	io->psTcp->wPortOut = HPIL_TCP_DEFAULT_OUT;
	io->psTcp->wPortIn = HPIL_TCP_DEFAULT_IN;

	rom->sInfo.dwStructSize = sizeof(rom->sInfo);
	rom->sInfo.dwCfgSize = sizeof(*rom->psCfg);
	rom->sInfo.nType = TYPE_ROM;
	rom->sInfo.dwChips = 1;
	rom->sInfo.bHybrid = TRUE;
	rom->psCfg = calloc(1,sizeof(*rom->psCfg));
	rom->dwNameSize = lstrlen(path);
	rom->pszName = DuplicateString(path);
	if (!rom->psCfg || !rom->pszName ||
	    !MapFile(path,NULL,&rom->sInfo.dwSize) || rom->sInfo.dwSize != 32768 ||
	    !MapFile(path,&rom->pbyData,&rom->sInfo.dwSize) || rom->sInfo.dwSize != 32768) goto fail;

	io->pNext = rom;
	psExtPortData[nPort] = io;
	Chipset.bExtModulesPlugged = TRUE;
	Chipset.HST |= MP;						// module plugged: the HP-71B configures it
	HpilDiskSetDefaults();
	return TRUE;

fail:
	ResetPortData(&io);
	ResetPortData(&rom);
	return FALSE;
}

// The Large Screen is the display of an HP-IL loop, and the HP-71B reaches it
// through the HP-IL interface only: without one, a program for the display
// stops with "XFN Not Found" at its first HP-IL keyword (DEVADDR, DISPLAY IS).
// A calculator with a Large Screen face and no HP-IL interface gets the one
// beside the skin (Hpilrom.bin), in the first free port from Port 1, as the
// Port Configuration dialog would put it: at File > New, when a Large Screen
// face replaces another one, and when a calculator with a Large Screen is
// opened that was saved without it. A calculator that has an HP-IL interface
// keeps it as it is. The caller has stopped the emulation.
BOOL EnsureTerminalHpil(VOID)
{
	TCHAR path[MAX_PATH];
	PPORTDATA p;
	INT cols, rows;
	UINT i, nPort;
	BOOL bOk;

	if (!FaceTerminalSize(&cols,&rows)) return TRUE;	// no Large Screen
	for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
	{
		for (p = psExtPortData[i]; p != NULL; p = p->pNext)
		{
			if (p->sInfo.nType == TYPE_HPIL) return TRUE;
		}
	}
	for (nPort = 1; nPort < ARRAYSIZEOF(psExtPortData) && psExtPortData[nPort] != NULL; ++nPort) {}
	if (nPort == ARRAYSIZEOF(psExtPortData))
	{
		InfoMessage(_T("The Large Screen needs the HP-IL interface, and Ports 1 to 5 are full. ")
#ifdef EMUPLUS_PORT_WEB
					_T("Make room with the Ports dialog, then add the HP-IL interface there."));
#else
					_T("Make room with the Edit,Port Configuration menu item, then add the HP-IL interface there."));
#endif
		return FALSE;
	}
	DismountPorts();
	bOk = PlugTerminalHpil(nPort,KmlAsset(_T("Hpilrom.bin"),path));
	MountPorts();
	if (!bOk) InfoMessage(_T("The Large Screen HP-IL ROM (Hpilrom.bin) is missing or could not be loaded."));
	return bOk;
}

// Only roll back a document that this operation actually backed up.
static BOOL BeginDocumentChange(BOOL *pbHadDocument)
{
	*pbHadDocument = bDocumentAvail;
	if (*pbHadDocument && !SaveBackup())
	{
		AbortMessage(_T("Not enough memory to back up the current document."));
		return FALSE;
	}
	ResetDocument();
	return TRUE;
}

static VOID CancelDocumentChange(BOOL bHadDocument)
{
	if (!bHadDocument)
		ResetDocument();
	else if (RestoreBackup())
		ResetBackup();
}

// New and Open keep the outgoing calculator in the backup slot, to bring it back
// if they fail. The user's own backup is held aside meanwhile.
static struct
{
	BOOL bBackup;
	CHIPSET Chipset;
	TCHAR szFilename[MAX_PATH];
	TCHAR szKml[MAX_PATH];
	TCHAR szDirectory[MAX_PATH];
	PPORTDATA psPortData[NOEXTPORTS];
} Held;

static BOOL bRecovering = FALSE;

// What the Large Screen shows, in the backup and in the one held aside: NULL without one
static LPBYTE pbyBackupScreen = NULL, pbyHeldScreen = NULL;
static DWORD  dwBackupScreen = 0, dwHeldScreen = 0;

static VOID ResetBackupScreen(VOID)
{
	free(pbyBackupScreen);
	pbyBackupScreen = NULL;
	dwBackupScreen = 0;
	return;
}

static BOOL SaveBackupScreen(VOID)
{
	DWORD dwSize = HpilVideoStateSize();

	ResetBackupScreen();
	if (dwSize == 0) return TRUE;			// no Large Screen
	if ((pbyBackupScreen = (LPBYTE) malloc(dwSize)) == NULL) return FALSE;
	dwBackupScreen = HpilVideoSaveState(pbyBackupScreen,dwSize);
	return dwBackupScreen != 0;
}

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
	lstrcpy(Held.szDirectory,szBackupDirectory);
	szBackupKml[0] = 0;
	szBackupDirectory[0] = 0;
	CopyMemory(Held.psPortData,psExtPortDataBackup,sizeof(psExtPortDataBackup));
	ZeroMemory(psExtPortDataBackup,sizeof(psExtPortDataBackup));
	pbyHeldScreen = pbyBackupScreen;
	dwHeldScreen = dwBackupScreen;
	pbyBackupScreen = NULL;
	dwBackupScreen = 0;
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
	CopyMemory(psExtPortDataBackup,Held.psPortData,sizeof(psExtPortDataBackup));
	ResetBackupScreen();
	pbyBackupScreen = pbyHeldScreen;
	dwBackupScreen = dwHeldScreen;
	pbyHeldScreen = NULL;
	dwHeldScreen = 0;
	ReturnBackupBreakpointList();
	return;
}

static BOOL NewDocumentInSlot(VOID)
{
	BOOL  bHadDocument;
	TCHAR selected[MAX_PATH] = _T(""), directory[MAX_PATH];

	// Choosing a new script may change the folder before we back up the old one.
	lstrcpy(directory,szEmuDirectory);
	if (!DisplayChooseKml(0,selected) || !BeginDocumentChange(&bHadDocument))
	{
		lstrcpy(szEmuDirectory,directory);
		return FALSE;
	}
	if (bHadDocument) lstrcpy(szBackupDirectory,directory);
	lstrcpy(szCurrentKml,selected);
	if (!InitKML(szCurrentKml,FALSE)) goto restore;
	Chipset.type = cCurrentRomType;
	CrcRom(&Chipset.wRomCrc);				// save fingerprint of loaded ROM
	EnsureTerminalHpil();					// the Large Screen is the display of an HP-IL loop

	bClockLost = TRUE;						// the ROM cold starts and clears the date
	LoadBreakpointList(NULL);				// clear debugger breakpoint list
	bDocumentAvail = TRUE;					// document available
	return TRUE;
restore:
	CancelDocumentChange(bHadDocument);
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

static BOOL WriteBlock(HANDLE hFile,CONST VOID *pData,DWORD dwSize)
{
	DWORD dwWritten;

	return WriteFile(hFile,pData,dwSize,&dwWritten,NULL) && dwWritten == dwSize;
}

// A name as the file holds it: its length in bytes, then its ANSI characters
static BOOL WriteName(HANDLE hFile,LPCTSTR szName)
{
	#if defined _UNICODE
	{
		BOOL  bOk = FALSE;
		LPSTR szTmp;
		DWORD dwLength;
		INT   nSize = WideCharToMultiByte(CP_ACP,WC_COMPOSITECHECK,szName,-1,NULL,0,NULL,NULL);

		if (nSize <= 0 || (szTmp = (LPSTR) malloc(nSize)) == NULL) return FALSE;
		if (WideCharToMultiByte(CP_ACP,WC_COMPOSITECHECK,szName,-1,szTmp,nSize,NULL,NULL) == nSize)
		{
			dwLength = nSize - 1;			// without the terminator
			bOk = WriteBlock(hFile,&dwLength,sizeof(dwLength)) && WriteBlock(hFile,szTmp,dwLength);
		}
		free(szTmp);
		return bOk;
	}
	#else
	{
		DWORD dwLength = lstrlen(szName);

		return WriteBlock(hFile,&dwLength,sizeof(dwLength)) && WriteBlock(hFile,szName,dwLength);
	}
	#endif
}

CONST TCHAR szModuleName[] =
	_T("The name or the folder of a plug-in module file has characters that a saved calculator cannot hold. ")
	_T("Copy the file to a folder and a name with plain letters, then choose it there in Port Configuration.");

BOOL bSessionEnding = FALSE;			// Windows has already committed to sign-out

#if defined _UNICODE && !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
// The characters of a name come back from the ANSI characters of a file as they are
static BOOL IsAnsiName(LPCTSTR szName)
{
	LPSTR  szAnsi;
	LPWSTR szBack;
	BOOL   bSame = FALSE;
	INT    nSize = lstrlen(szName) + 1;

	szAnsi = (LPSTR) malloc(4 * nSize);
	szBack = (LPWSTR) malloc(4 * nSize * sizeof(*szBack));
	if (szAnsi != NULL && szBack != NULL)
	{
		bSame = WideCharToMultiByte(CP_ACP,0,szName,-1,szAnsi,4 * nSize,NULL,NULL) != 0
			 && MultiByteToWideChar(CP_ACP,0,szAnsi,-1,szBack,4 * nSize) == nSize
			 && memcmp(szName,szBack,nSize * sizeof(*szBack)) == 0;
	}
	free(szAnsi);
	free(szBack);
	return bSame;
}

// Another name of a module, for one that has other characters: without its folder when
// that is the one of the skins, where MapFile looks, else its short path. Not every disk
// has short names
static BOOL OtherModuleName(LPCTSTR szName,TCHAR szOther[MAX_PATH])
{
	TCHAR szFull[MAX_PATH];
	DWORD n = lstrlen(szEmuDirectory);

	if (szName[0] == _T('\\') || (szName[0] != 0 && szName[1] == _T(':')))
	{
		if (lstrlen(szName) >= ARRAYSIZEOF(szFull)) return FALSE;
		lstrcpyn(szFull,szName,n + 1);
		if ((DWORD) lstrlen(szName) > n && szName[n] == _T('\\') && lstrcmpi(szFull,szEmuDirectory) == 0 && IsAnsiName(szName + n + 1))
		{
			lstrcpy(szOther,szName + n + 1);
			return TRUE;
		}
		lstrcpy(szFull,szName);
	}
	else									// a name in the folder of the skins
	{
		if (n + 1 + lstrlen(szName) >= ARRAYSIZEOF(szFull)) return FALSE;
		wsprintf(szFull,_T("%s\\%s"),szEmuDirectory,szName);
	}
	n = GetShortPathName(szFull,szOther,MAX_PATH);
	return n != 0 && n < MAX_PATH && IsAnsiName(szOther);
}

// A saved calculator finds its module again
BOOL ModuleNameFits(LPCTSTR szName)
{
	TCHAR szOther[MAX_PATH];

	return IsAnsiName(szName) || OtherModuleName(szName,szOther);
}

// FALSE also for a name that would not come back: the save fails, and the old one stays
static BOOL WriteModuleName(HANDLE hFile,LPCTSTR szName)
{
	TCHAR szOther[MAX_PATH];

	if (IsAnsiName(szName)) return WriteName(hFile,szName);
	if (OtherModuleName(szName,szOther)) return WriteName(hFile,szOther);
	if (!bSessionEnding) InfoMessage(szModuleName);
	return FALSE;
}
#else
BOOL ModuleNameFits(LPCTSTR szName)
{
	(void) szName;
	return TRUE;
}
#define WriteModuleName WriteName
#endif

// The screen of the Large Screen behind the breakpoint list. When the list
// is empty, SaveBreakpointList writes nothing: an empty list (no breakpoints,
// a breakpoint size no version has) is written then, so that a version
// without the screen reads no breakpoints from it
static BOOL SaveScreenState(HANDLE hFile,DWORD dwBreakpoints)
{
	DWORD dwSize = HpilVideoStateSize();
	BYTE *pbyData;
	BOOL bOk = TRUE;

	if (dwSize == 0) return TRUE;			// no Large Screen
	if ((pbyData = (BYTE *) malloc(dwSize)) == NULL) return FALSE;
	dwSize = HpilVideoSaveState(pbyData,dwSize);
	if (dwSize != 0)
	{
		if (SetFilePointer(hFile,0,NULL,FILE_CURRENT) == dwBreakpoints)
		{
			WORD wEmpty[2] = { 0, 0xFFFF };	// count, size of one breakpoint
			bOk = WriteBlock(hFile,wEmpty,sizeof(wEmpty));
		}
		bOk = bOk
		   && WriteBlock(hFile,byScreenTag,sizeof(byScreenTag))
		   && WriteBlock(hFile,&dwSize,sizeof(dwSize))
		   && WriteBlock(hFile,pbyData,dwSize);
	}
	free(pbyData);
	return bOk;
}

static BOOL ReadBlock(HANDLE hFile,VOID *pData,DWORD dwSize)
{
	DWORD dwRead;

	return ReadFile(hFile,pData,dwSize,&dwRead,NULL) && dwRead == dwSize;
}

// The module of a state file fits the memory mapping: its chips have the
// same size, a power of two of at least one page. The HP-IL mailbox is one chip
static BOOL IsModuleValid(CONST PORTDATAINFO *psInfo)
{
	DWORD dwChipSize;

	if (psInfo->nType == TYPE_HPIL) return psInfo->dwChips == 1;
	if (psInfo->dwChips == 0 || psInfo->dwSize > 0x1000000) return FALSE;
	if ((psInfo->dwSize % psInfo->dwChips) != 0) return FALSE;
	dwChipSize = psInfo->dwSize / psInfo->dwChips;
	return dwChipSize >= ADDR_SIZE && (dwChipSize & (dwChipSize - 1)) == 0;
}

// FALSE when the file has the screen, but not whole. A file without one, as the
// versions before the Large Screen wrote it, is TRUE
static BOOL LoadScreenState(HANDLE hFile)
{
	BYTE  byTag[sizeof(byScreenTag)];
	BYTE  *pbyData;
	DWORD dwSize, dwRead;
	BOOL  bOk;

	if (!ReadFile(hFile,byTag,sizeof(byTag),&dwRead,NULL)) return FALSE;
	if (dwRead == 0 || memcmp(byTag,byScreenTag,dwRead) != 0) return TRUE;	// no screen
	if (dwRead != sizeof(byTag) || !ReadBlock(hFile,&dwSize,sizeof(dwSize))) return FALSE;
	if (dwSize == 0 || dwSize > 1024 * 1024) return FALSE;
	if ((pbyData = (BYTE *) malloc(dwSize)) == NULL) return FALSE;
	bOk = ReadBlock(hFile,pbyData,dwSize) && HpilVideoLoadState(pbyData,dwSize);
	free(pbyData);
	return bOk;
}

#ifdef EMUPLUS_PORT_ANDROID
// Android: the app has opened the document (a file descriptor of the document
// provider) and passes it in; the core does not keep it (hCurrentFile stays NULL)
static BOOL OpenDocumentInSlot(LPCTSTR szFilename, HANDLE hFile)
#else
static BOOL OpenDocumentInSlot(LPCTSTR szFilename)
#endif
{
	#define CHECKAREA(s,e) (offsetof(CHIPSET,e)-offsetof(CHIPSET,s)+sizeof(((CHIPSET *)NULL)->e))

	BOOL   bHadDocument;
#ifndef EMUPLUS_PORT_ANDROID
	HANDLE hFile = INVALID_HANDLE_VALUE;
#endif
	DWORD  lBytesRead,lSizeofChipset,dwLength;
	BYTE   byFileSignature[sizeof(bySignature)];
	LPBYTE pbyPlugData = NULL;				// the module types of the ports
	UINT   i;

	// Open file
	if (lstrcmpi(szCurrentFilename,szFilename) == 0)
	{
		if (YesNoMessage(_T("Do you want to reload this document?")) == IDNO)
			return TRUE;
	}

	if (!BeginDocumentChange(&bHadDocument)) return FALSE;

#ifndef EMUPLUS_PORT_ANDROID
	hFile = CreateFile(szFilename, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (hFile == INVALID_HANDLE_VALUE)
	{
		DWORD dwError = GetLastError();	// why CreateFile failed
		DWORD dwAttributes = GetFileAttributes(szFilename);

		if (dwAttributes != 0xFFFFFFFF && ((dwAttributes & FILE_ATTRIBUTE_READONLY) || dwError == ERROR_ACCESS_DENIED))
			AbortMessage(_T("This file is write-protected. It can only be opened when it may be written."));
		else
			AbortMessage(_T("This file is missing or already loaded in another instance of Emu71+."));
		goto restore;
	}
#endif

	// Read and Compare Emu71 1.0 format signature
	if (   !ReadBlock(hFile,byFileSignature,sizeof(byFileSignature))
		|| memcmp(byFileSignature,bySignature,sizeof(byFileSignature)) != 0)
	{
		AbortMessage(_T("This file is not a valid Emu71+ document."));
		goto restore;
	}

	// read length of KML script name
	if (!ReadBlock(hFile,&dwLength,sizeof(dwLength))) goto read_err;

	// KML script name too long for file buffer
	if (dwLength >= ARRAYSIZEOF(szCurrentKml))
	{
		// skip heading KML script name characters until remainder fits into file buffer
		UINT nSkip = dwLength - (ARRAYSIZEOF(szCurrentKml) - 1);
		SetFilePointer(hFile, nSkip, NULL, FILE_CURRENT);

		dwLength = ARRAYSIZEOF(szCurrentKml) - 1;
	}
	#if defined _UNICODE
	{
		CHAR szTmp[MAX_PATH];
		INT  nChars;

		if (!ReadBlock(hFile,szTmp,dwLength)) goto read_err;
		nChars = MultiByteToWideChar(CP_ACP, MB_PRECOMPOSED, szTmp, dwLength,
									 szCurrentKml, ARRAYSIZEOF(szCurrentKml)-1);
		if (dwLength && !nChars) goto read_err;
		szCurrentKml[nChars] = 0;
	}
	#else
	{
		if (!ReadBlock(hFile,szCurrentKml,dwLength)) goto read_err;
		szCurrentKml[dwLength] = 0;
	}
	#endif
	{	// a saved calculator may name the skin folder by its old name
		LPTSTR p = _tcsstr(szCurrentKml,_T("real71b-xl\\"));
		if (p && lstrlen(szCurrentKml) + 6 < ARRAYSIZEOF(szCurrentKml))
		{
			MoveMemory(p+16,p+10,(lstrlen(p+10) + 1) * sizeof(TCHAR));
			CopyMemory(p,_T("real71b-adaptive"),16 * sizeof(TCHAR));
		}
	}

	// read chipset size inside file
	ReadFile(hFile, &lSizeofChipset, sizeof(lSizeofChipset), &lBytesRead, NULL);
	if (lBytesRead != sizeof(lSizeofChipset)) goto read_err;
	if (lSizeofChipset <= sizeof(Chipset))	// actual or older chipset version
	{
		// read chipset content
		ZeroMemory(&Chipset,sizeof(Chipset)); // init chipset
		ReadFile(hFile, &Chipset, lSizeofChipset, &lBytesRead, NULL);
	}
	else									// newer chipset version
	{
		// read my used chipset content
		ReadFile(hFile, &Chipset, sizeof(Chipset), &lBytesRead, NULL);

		// skip rest of chipset
		SetFilePointer(hFile, lSizeofChipset-sizeof(Chipset), NULL, FILE_CURRENT);
		lSizeofChipset = sizeof(Chipset);
	}
	if (lBytesRead != lSizeofChipset) goto read_err;

	if (!isModelValid(Chipset.type))		// check for valid model in emulator state file
	{
		AbortMessage(_T("Emulator state file with invalid calculator model."));
		goto restore;
	}

	// The file sets these pointers and indexes. A damaged one must not
	// reach memory outside the return stack and the registers.
	Chipset.pc &= 0xFFFFF;
	Chipset.d0 &= 0xFFFFF;
	Chipset.d1 &= 0xFFFFF;
	Chipset.rstkp &= 7;
	Chipset.P &= 0xF;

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
	if (Chipset.bExtModulesPlugged)			// ports plugged
	{
		PORTPLUG sExtPlugInfo;				// port plugged info
		DWORD    dwModules,dwIndex;
		BYTE     byType;
		BOOL     bSucc;

		// port plug info structure
		if (!ReadBlock(hFile,&sExtPlugInfo,sizeof(PORTPLUG))) goto read_err;

		switch (sExtPlugInfo.dwPortRev)
		{
		case 0: // 2nd generation since v0.10
			// no. of module types
			if (   sExtPlugInfo.dwStructSize < sizeof(sExtPlugInfo)
				|| sExtPlugInfo.dwStructSize > 0x10000)
				goto read_err;
			dwModules = sExtPlugInfo.dwStructSize - sizeof(sExtPlugInfo);

			// read the module types
			if ((pbyPlugData = (LPBYTE) malloc(dwModules + 1)) == NULL) goto alloc_err;
			if (!ReadBlock(hFile,pbyPlugData,dwModules)) goto read_err;
			break;
		case 6:	// 1st generation until v0.09
			{
				UINT nType[NOEXTPORTS];		// enum MODULETYPE

				_ASSERT(sExtPlugInfo.dwStructSize == 32);

				// read the module type area
				if (!ReadBlock(hFile,&nType,sizeof(nType))) goto read_err;

				// a port holds up to 8 modules, one in each nibble, and its delimiter
				pbyPlugData = (LPBYTE) malloc(sizeof(nType)*2 + ARRAYSIZEOF(nType));
				if (pbyPlugData == NULL) goto alloc_err;

				// read the module data
				for (dwModules = 0, i = 0; i < ARRAYSIZEOF(nType); ++i)
				{
					for (; nType[i] != 0; nType[i] >>= 4)
					{
						pbyPlugData[dwModules++] = nType[i] & 0xF;
					}
					pbyPlugData[dwModules++] = TYPE_EMPTY;
				}
			}
			break;
		default:
			goto read_err;					// error exit
		}

		// read the module data
		for (dwIndex = 0, i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
		{
			PPORTDATA *ppsData = &psExtPortData[i];

			while (dwIndex < dwModules && (byType = pbyPlugData[dwIndex++]) != TYPE_EMPTY)
			{
				if (byType != TYPE_HRD && byType != TYPE_ROM && byType != TYPE_RAM && byType != TYPE_HPIL)
					goto read_err;			// no module of this version

				if ((*ppsData = (PPORTDATA) calloc(1,sizeof(*psExtPortData[0]))) == NULL)
					goto alloc_err;

				// read the port data info block, it describes a module of this type
				if (!ReadBlock(hFile,&(*ppsData)->sInfo,sizeof(psExtPortData[0]->sInfo))) goto read_err;
				if ((*ppsData)->sInfo.nType != byType || !IsModuleValid(&(*ppsData)->sInfo)) goto read_err;

				// read chip configuration data
				dwLength = sizeof(*psExtPortData[0]->psCfg) * (*ppsData)->sInfo.dwChips;
				if (((*ppsData)->psCfg = (PSATCFG) malloc(dwLength)) == NULL)
					goto alloc_err;
				if (!ReadBlock(hFile,(*ppsData)->psCfg,dwLength)) goto read_err;

				switch (byType)
				{
				case TYPE_HRD:
				case TYPE_ROM:
					// length of filename
					if (   !ReadBlock(hFile,&(*ppsData)->dwNameSize,sizeof((*ppsData)->dwNameSize))
						|| (*ppsData)->dwNameSize >= 0x8000)
						goto read_err;

					// filename target buffer length
					dwLength = sizeof(TCHAR) * ((*ppsData)->dwNameSize + 1);

					// read the filename
					if (((*ppsData)->pszName = (LPTSTR) calloc(dwLength,1)) == NULL)
						goto alloc_err;

					#if defined _UNICODE
					{
						LPSTR szTmp = (LPSTR) malloc((*ppsData)->dwNameSize + 1);
						BOOL  bRead;

						if (szTmp == NULL) goto alloc_err;
						bRead = ReadBlock(hFile,szTmp,(*ppsData)->dwNameSize);
						if (bRead)
						{
							MultiByteToWideChar(CP_ACP, MB_PRECOMPOSED, szTmp, (*ppsData)->dwNameSize,
												(*ppsData)->pszName, (*ppsData)->dwNameSize);
							(*ppsData)->dwNameSize = lstrlen((*ppsData)->pszName);
						}
						free(szTmp);
						if (!bRead) goto read_err;
					}
					#else
					{
						if (!ReadBlock(hFile,(*ppsData)->pszName,(*ppsData)->dwNameSize)) goto read_err;
					}
					#endif

					do
					{
						// load the file into memory
						bSucc = MapFile((*ppsData)->pszName,&(*ppsData)->pbyData,&dwLength);

						if (!bSucc || (*ppsData)->sInfo.dwSize != dwLength)
						{
							TCHAR szBuffer[MAX_PATH+128];

							wsprintf(szBuffer,
									 _T("The external file \"%s\" is corrupt or missing.\n\n")
									 _T("Do you want to load the file from a new location?"),
									 (*ppsData)->pszName);
							if (YesNoMessage(szBuffer) == IDYES)
							{
								if (GetOpenImageFile(hWnd,szBuffer,ARRAYSIZEOF(szBuffer)) == TRUE)
								{
									// data loaded -> free data
									if ((*ppsData)->pbyData != NULL)
									{
										free((*ppsData)->pbyData);
										(*ppsData)->pbyData = NULL;
									}

									if (!ModuleNameFits(szBuffer))
									{
										InfoMessage(szModuleName);
										bSucc = FALSE;
										continue;	// ask again
									}

									// retry with new file name
									free((*ppsData)->pszName);
									(*ppsData)->dwNameSize = lstrlen(szBuffer);
									(*ppsData)->pszName = DuplicateString(szBuffer);
									bSucc = FALSE;
									continue;
								}
							}

							goto restore;	// error exit
						}
					}
					while (!bSucc);
					break;
				case TYPE_RAM:
					(*ppsData)->pszName = NULL;

					// alloc the module memory
					if (((*ppsData)->pbyData = (LPBYTE) malloc((*ppsData)->sInfo.dwSize)) == NULL)
						goto alloc_err;

					// read the port data block
					if (!ReadBlock(hFile,(*ppsData)->pbyData,(*ppsData)->sInfo.dwSize)) goto read_err;
					break;
				case TYPE_HPIL:
					// read length of TCP/IP server name
					if (((*ppsData)->psTcp = (PPORTTCPIP) calloc(1,sizeof(*(*ppsData)->psTcp))) == NULL)
						goto alloc_err;
					if (   !ReadBlock(hFile,&(*ppsData)->psTcp->dwAddrSize,sizeof((*ppsData)->psTcp->dwAddrSize))
						|| (*ppsData)->psTcp->dwAddrSize >= 0x8000)
						goto read_err;

					// read the TCP/IP server name (always ANSI string)
					if (((*ppsData)->psTcp->lpszAddrOut = (LPSTR) malloc((*ppsData)->psTcp->dwAddrSize+1)) == NULL)
						goto alloc_err;
					if (!ReadBlock(hFile,(*ppsData)->psTcp->lpszAddrOut,(*ppsData)->psTcp->dwAddrSize)) goto read_err;
					(*ppsData)->psTcp->lpszAddrOut[(*ppsData)->psTcp->dwAddrSize] = 0; // EOS

					// read the TCP/IP server out port and in port
					if (   !ReadBlock(hFile,&(*ppsData)->psTcp->wPortOut,sizeof((*ppsData)->psTcp->wPortOut))
						|| !ReadBlock(hFile,&(*ppsData)->psTcp->wPortIn,sizeof((*ppsData)->psTcp->wPortIn)))
						goto read_err;

					// alloc the MM I/O buffer data
					if (   (*ppsData)->sInfo.dwSize > 0x100000
						|| ((*ppsData)->pbyData = (LPBYTE) malloc((*ppsData)->sInfo.dwSize + 1)) == NULL)
						goto read_err;

					// read the MM I/O buffer data
					if (!ReadBlock(hFile,(*ppsData)->pbyData,(*ppsData)->sInfo.dwSize)) goto read_err;
					break;
				}

				ppsData = &(*ppsData)->pNext;
			}
			_ASSERT(*ppsData == NULL);
		}
		free(pbyPlugData);
		pbyPlugData = NULL;
		_ASSERT(dwIndex == dwModules);
	}

	if (Chipset.wRomCrc != wRomCrc)			// ROM changed
	{
		CalcWarmstart();					// if calculator ROM enabled do a warmstart else a coldstart
	}

	// check CPU main registers
	if (IsDataPacked(Chipset.A,CHECKAREA(A,R4))) goto read_err;

	// 1LF3 RAM data area
	for (i = 0; i < ARRAYSIZEOF(Chipset.dd); ++i)
	{
		if (IsDataPacked(Chipset.dd[i].Ram,  ARRAYSIZEOF(Chipset.dd[0].Ram)))   goto read_err;
		if (IsDataPacked(Chipset.dd[i].IORam,ARRAYSIZEOF(Chipset.dd[0].IORam))) goto read_err;
	}

	// 1LG8 RAM data area
	for (i = 0; i < ARRAYSIZEOF(Chipset.ir); ++i)
	{
		if (IsDataPacked(Chipset.ir[i].Ram,ARRAYSIZEOF(Chipset.ir[0].Ram))) goto read_err;
	}

	if (Chipset.bExtModulesPlugged)			// ports plugged
	{
		// external port data area
		for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
		{
			PPORTDATA psData = psExtPortData[i];

			while (psData != NULL)			// walk through all modules
			{
				if (psData->sInfo.nType != TYPE_HPIL)
				{
					_ASSERT(psData->pbyData != NULL);
					if (IsDataPacked(psData->pbyData,psData->sInfo.dwSize)) goto read_err;
				}
				psData = psData->pNext;
			}
		}

		MountPorts();						// mount the ports
	}

	EnsureTerminalHpil();					// a Large Screen saved without the HP-IL interface gets it
	// A saved key press has no matching host key-up after reopening.
	ZeroMemory(Chipset.Keyboard_Row,sizeof(Chipset.Keyboard_Row));
	Chipset.IR15X = 0;
	ScanKeyboard(TRUE,FALSE);
	ReloadButtons(Chipset.Keyboard_Row,ARRAYSIZEOF(Chipset.Keyboard_Row));

	LoadBreakpointList(hFile);				// load debugger breakpoint list
	if (!LoadScreenState(hFile))			// what the Large Screen showed
	{
		// the calculator is whole. It goes on without the name of the file: no save, and no
		// automatic one, may put an empty screen over what the file still has
#ifndef EMUPLUS_PORT_ANDROID
		CloseHandle(hFile);
#endif
		SetWindowTitle(_T("Untitled"));
		bDocumentAvail = TRUE;				// document available
		InfoMessage(_T("The Large Screen in this file is incomplete. The file may have been cut short.\n\n")
					_T("The calculator is open with an empty Large Screen, as a new document. The file stays as it is."));
		return TRUE;
	}

	lstrcpy(szCurrentFilename, szFilename);
#ifndef EMUPLUS_PORT_ANDROID
	_ASSERT(hCurrentFile == NULL);
	hCurrentFile = hFile;
#endif
	#if defined _USRDLL						// DLL version
		// notify main proc about current document file
		if (pEmuDocumentNotify) pEmuDocumentNotify(szCurrentFilename);
	#endif
	SetWindowPathTitle(szCurrentFilename);	// update window title line
	bDocumentAvail = TRUE;					// document available
	return TRUE;

alloc_err:
	AbortMessage(_T("Memory Allocation Failure."));
	goto restore;
read_err:
	AbortMessage(_T("This file is incomplete and cannot be loaded. It may have been cut short."));
restore:
#ifndef EMUPLUS_PORT_ANDROID
	if (INVALID_HANDLE_VALUE != hFile)		// close if valid handle
		CloseHandle(hFile);
#endif
	if (pbyPlugData != NULL) free(pbyPlugData);

	// reset external port data
	for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
	{
		ResetPortData(&psExtPortData[i]);
	}

	CancelDocumentChange(bHadDocument);
	return FALSE;
	#undef CHECKAREA
}

// Older versions could set the clock past WAIT while saving. Put the
// missed deadline back and subtract the same distance from the counter
// so a wait that still had time left keeps it. A negative T2 is due.
static VOID RecoverWait(VOID)
{
	LPBYTE pIrq = IRAM(0x2F70D);			// NXTIRQ
	LPBYTE pWait = IRAM(0x2F749);			// ALRM5
	LPBYTE pTimer = &Chipset.dd[SLAVE2].IORam[TIMER2 & 0xFF];
	ULONGLONG irq = 0, alarm = 0;
	DWORD timer;
	INT i;

	if (!Chipset.Shutdn || !(*IRAM(0x2F479) & 4) || (*IRAM(0x2F762) & 1))
		return;								// cursor on, or ALRM5 already pending
	for (i = 11; i >= 0; --i)
	{
		irq = (irq << 4) | pIrq[i];
		alarm = (alarm << 4) | pWait[i];
	}
	if (alarm && irq > alarm)
	{
		timer = Npack(pTimer,6);
		CopyMemory(pIrq,pWait,12);
		Nunpack(pTimer,(timer & 0x800000) || irq - alarm >= timer
				? 0xFFFFFF : timer - (DWORD)(irq - alarm),6);
	}
}

#ifdef EMUPLUS_PORT_ANDROID
BOOL OpenDocument(LPCTSTR szFilename, HANDLE hFile)
#else
BOOL OpenDocument(LPCTSTR szFilename)
#endif
{
	BOOL bSucc;

	if (!HoldBackup()) return FALSE;
#ifdef EMUPLUS_PORT_ANDROID
	bSucc = OpenDocumentInSlot(szFilename,hFile);
#else
	bSucc = OpenDocumentInSlot(szFilename);
#endif
	if (bSucc) RecoverWait();
	ReturnBackup(bSucc);
	return bSucc;
}

// Write the document into the file. Every part is checked: a save that
// did not reach the disk completely must not be reported as done
static BOOL WriteDocument(HANDLE hFile)
{
	PORTPLUG        sExtPlugInfo;			// port plugged info
	PPORTDATA       psData;
	DWORD           lSizeofChipset;
	DWORD           dwModules;
	DWORD           dwBreakpoints;
	UINT            i,nLength;
	WINDOWPLACEMENT wndpl;

	_ASSERT(hWnd);							// window open
	wndpl.length = sizeof(wndpl);			// update saved window position
	if (GetWindowPlacement(hWnd, &wndpl))
	{
		Chipset.nPosX = (SWORD) wndpl.rcNormalPosition.left;
		Chipset.nPosY = (SWORD) wndpl.rcNormalPosition.top;
	}

	if (SetFilePointer(hFile,0,NULL,FILE_BEGIN) != 0) return FALSE;

	if (!WriteBlock(hFile,bySignature,sizeof(bySignature))) return FALSE;

	CrcRom(&Chipset.wRomCrc);				// save fingerprint of ROM

	// count the number of plugged modules
	for (dwModules = 0, i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
	{
		// walk through all modules in a slot
		for (psData = psExtPortData[i]; psData != NULL; psData = psData->pNext)
		{
			++dwModules;
		}
	}

	// any external module plugged
	Chipset.bExtModulesPlugged = (dwModules != 0);

	if (!WriteName(hFile,szCurrentKml)) return FALSE;
	lSizeofChipset = sizeof(Chipset);
	if (   !WriteBlock(hFile,&lSizeofChipset,sizeof(lSizeofChipset))
		|| !WriteBlock(hFile,&Chipset,lSizeofChipset))
		return FALSE;

	if (Chipset.bExtModulesPlugged)			// ports plugged
	{
		LPBYTE	pbyPlugData;
		BOOL	bOk;

		// add the TYPE_EMPTY delimiter for each port slot
		dwModules += ARRAYSIZEOF(psExtPortData);

		// write port plug info structure head
		sExtPlugInfo.dwStructSize = sizeof(sExtPlugInfo) + dwModules;
		sExtPlugInfo.dwPortRev = 0;
		if (!WriteBlock(hFile,&sExtPlugInfo,sizeof(sExtPlugInfo))) return FALSE;

		// allocate the module type buffer
		if ((pbyPlugData = (LPBYTE) malloc(dwModules)) == NULL) return FALSE;

		// build port plug info structure body
		for (nLength = 0, i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
		{
			// walk through all modules
			for (psData = psExtPortData[i]; psData != NULL; psData = psData->pNext)
			{
				pbyPlugData[nLength++] = psData->sInfo.nType;
			}
			pbyPlugData[nLength++] = TYPE_EMPTY;
		}
		_ASSERT(nLength == dwModules);

		// write port plug info structure body
		bOk = WriteBlock(hFile,pbyPlugData,dwModules);
		free(pbyPlugData);
		if (!bOk) return FALSE;

		// save the module data
		for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
		{
			psData = psExtPortData[i];

			while (psData != NULL)			// walk through all modules
			{
				// write the port data info block and the chip configuration data
				if (   !WriteBlock(hFile,&psData->sInfo,sizeof(psExtPortData[0]->sInfo))
					|| !WriteBlock(hFile,psData->psCfg,
								   sizeof(*psExtPortData[0]->psCfg) * psData->sInfo.dwChips))
					return FALSE;

				switch (psData->sInfo.nType)
				{
				case TYPE_HRD:
				case TYPE_ROM:
					// length of filename and the filename
					if (!WriteModuleName(hFile,psData->pszName)) return FALSE;
					break;
				case TYPE_RAM:
					// write the port data block
					if (!WriteBlock(hFile,psData->pbyData,psData->sInfo.dwSize)) return FALSE;
					break;
				case TYPE_HPIL:
					_ASSERT(psData->psTcp != NULL);
					// write length of TCP/IP server name, the name (always ANSI string),
					// the TCP/IP server out and in port and the MM I/O buffer data
					if (   !WriteBlock(hFile,&psData->psTcp->dwAddrSize,sizeof(psData->psTcp->dwAddrSize))
						|| !WriteBlock(hFile,psData->psTcp->lpszAddrOut,psData->psTcp->dwAddrSize)
						|| !WriteBlock(hFile,&psData->psTcp->wPortOut,sizeof(psData->psTcp->wPortOut))
						|| !WriteBlock(hFile,&psData->psTcp->wPortIn,sizeof(psData->psTcp->wPortIn))
						|| !WriteBlock(hFile,psData->pbyData,psData->sInfo.dwSize))
						return FALSE;
					break;
				default: _ASSERT(FALSE);
				}

				psData = psData->pNext;
			}
			_ASSERT(psData == NULL);
		}
	}

	dwBreakpoints = SetFilePointer(hFile,0,NULL,FILE_CURRENT);
	return SaveBreakpointList(hFile)		// save debugger breakpoint list
		&& SaveScreenState(hFile,dwBreakpoints) // what the Large Screen shows
		&& SetEndOfFile(hFile);				// cut the rest
}

#ifdef EMUPLUS_PORT_ANDROID
// Android: the app saves into the file descriptor it opened for the document,
// and reports a failure itself
BOOL SaveDocumentToHandle(HANDLE hFile)
{
	return WriteDocument(hFile);
}
#else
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
	TCHAR szFull[MAX_PATH];
	DWORD dwLength;

	if (hCurrentFile != NULL || !szCurrentFilename[0]) return;
	dwLength = GetFullPathName(szCurrentFilename,ARRAYSIZEOF(szFull),szFull,NULL);
	if (dwLength != 0 && dwLength < ARRAYSIZEOF(szFull)) lstrcpy(szCurrentFilename,szFull);
}

BOOL SaveDocument(VOID)
{
	// Without a lock the path may now hold somebody else's save.
#if !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
	if (!hCurrentFile && szCurrentFilename[0])
	{
		if (!bSessionEnding) AbortMessage(_T("The calculator file could not be kept open. Use Save As to avoid overwriting another save."));
		return FALSE;
	}
#else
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

	// Keep the current document open until its replacement has been written. (not in the browser: the
	// page writes its saves to a temporary file it removes again, so a save to the same
	// name starts the file anew)
#if !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
	// The open file denies other writers, including a second handle of our own:
	// its name may be a relative one, as the command line gave it.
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
		AbortMessage(_T("This file must be currently used by another instance of Emu71+."));
		return FALSE;
	}
	if (!WriteDocumentFile(szFilename,&hFile))				// the document in use stays as it is
	{
		if (hFile != NULL) CloseHandle(hFile);
		AbortMessage(_T("Could not write into file !"));
		return FALSE;
	}
	if (hCurrentFile) CloseHandle(hCurrentFile);
	lstrcpy(szCurrentFilename, szFilename);	// save new file name
	hCurrentFile = hFile;					// and the corresponding handle
	KeepFullName();
	#if defined _USRDLL						// DLL version
		// notify main proc about current document file
		if (pEmuDocumentNotify) pEmuDocumentNotify(szCurrentFilename);
	#endif
	SetWindowPathTitle(szCurrentFilename);	// update window title line
	return TRUE;
}
#endif



//################
//#
//#    Backup
//#
//################

BOOL SaveBackup(VOID)
{
	WINDOWPLACEMENT wndpl;
	UINT i;

	BOOL bSucc = TRUE;

	if (!bDocumentAvail) return FALSE;

	_ASSERT(nState != SM_RUN);				// emulation engine is running

	// save window position
	_ASSERT(hWnd);							// window open
	wndpl.length = sizeof(wndpl);			// update saved window position
	GetWindowPlacement(hWnd, &wndpl);
	Chipset.nPosX = (SWORD) wndpl.rcNormalPosition.left;
	Chipset.nPosY = (SWORD) wndpl.rcNormalPosition.top;

	lstrcpy(szBackupFilename, szCurrentFilename);
	lstrcpy(szBackupKml, szCurrentKml);
	lstrcpy(szBackupDirectory,szEmuDirectory);
	CopyMemory(&BackupChipset, &Chipset, sizeof(Chipset));

	for (i = 0; bSucc && i < ARRAYSIZEOF(psExtPortDataBackup); ++i)
	{
		PPORTDATA psData,*ppsDataBackup;

		_ASSERT(i < ARRAYSIZEOF(psExtPortData));

		// puge old backup content first
		ResetPortData(&psExtPortDataBackup[i]);

		// create backup of port
		psData        = psExtPortData[i];
		ppsDataBackup = &psExtPortDataBackup[i];

		while (bSucc && psData != NULL)		// walk through all modules
		{
			bSucc = ((*ppsDataBackup = (PPORTDATA) calloc(1,sizeof(*psExtPortDataBackup[0]))) != NULL);
			if (bSucc)
			{
				_ASSERT(sizeof(psExtPortData[0]->sInfo) == sizeof(psExtPortDataBackup[0]->sInfo));
				CopyMemory(&(*ppsDataBackup)->sInfo,&psData->sInfo,sizeof(psExtPortData[0]->sInfo));

				if (psData->psCfg != NULL)
				{
					// chip configuration data
					SIZE_T dwBytes = sizeof(*psExtPortData[0]->psCfg) * psData->sInfo.dwChips;
					if (((*ppsDataBackup)->psCfg = (PSATCFG) malloc(dwBytes)))
					{
						CopyMemory((*ppsDataBackup)->psCfg,psData->psCfg,dwBytes);
					}
					bSucc = bSucc && ((*ppsDataBackup)->psCfg != NULL);
				}
				if (psData->pszName != NULL)
				{
					(*ppsDataBackup)->dwNameSize = lstrlen(psData->pszName);
					(*ppsDataBackup)->pszName = DuplicateString(psData->pszName);
					bSucc = bSucc && ((*ppsDataBackup)->pszName != NULL);
				}
				if (psData->pbyData != NULL)
				{
					if (((*ppsDataBackup)->pbyData = (LPBYTE) malloc(psData->sInfo.dwSize)))
					{
						CopyMemory((*ppsDataBackup)->pbyData,psData->pbyData,psData->sInfo.dwSize);
					}
					bSucc = bSucc && ((*ppsDataBackup)->pbyData != NULL);
				}
				if (psData->psTcp != NULL)
				{
					if (((*ppsDataBackup)->psTcp = (PPORTTCPIP) malloc(sizeof(*(*ppsDataBackup)->psTcp))))
					{
						(*ppsDataBackup)->psTcp->dwAddrSize = psData->psTcp->dwAddrSize;
						if (((*ppsDataBackup)->psTcp->lpszAddrOut = (LPSTR) malloc(psData->psTcp->dwAddrSize+1)))
						{
							CopyMemory((*ppsDataBackup)->psTcp->lpszAddrOut,psData->psTcp->lpszAddrOut,psData->psTcp->dwAddrSize+1);
						}
						bSucc = bSucc && ((*ppsDataBackup)->psTcp->lpszAddrOut != NULL);
						(*ppsDataBackup)->psTcp->wPortOut = psData->psTcp->wPortOut;
						(*ppsDataBackup)->psTcp->wPortIn  = psData->psTcp->wPortIn;
					}
					bSucc = bSucc && ((*ppsDataBackup)->psTcp != NULL);
				}

				psData        = psData->pNext;
				ppsDataBackup = &(*ppsDataBackup)->pNext;
			}
		}
	}
	CreateBackupBreakpointList();
	if (bSucc) bSucc = SaveBackupScreen();
	if (!bSucc)								// backup not successful (memory allocation errors)
	{
		ResetBackup();						// cleanup remainders
	}
	bBackup = bSucc;
	return bSucc;
}

BOOL RestoreBackup(VOID)
{
	BOOL bDbgOpen;
	UINT i;

	BOOL bSucc = TRUE;

	if (!bBackup) return FALSE;

	bDbgOpen = (nDbgState != DBG_OFF);		// debugger window open?
	ResetDocument();
	// need chipset for contrast setting in InitKML()
	Chipset.dd[MASTER].IORam[DCONTR & 0xFF] = BackupChipset.dd[MASTER].IORam[DCONTR & 0xFF];
	lstrcpy(szEmuDirectory,szBackupDirectory);
	if (!InitKML(szBackupKml,TRUE)) return FALSE;
	lstrcpy(szCurrentKml, szBackupKml);
	lstrcpy(szCurrentFilename, szBackupFilename);
#ifndef EMUPLUS_PORT_ANDROID
	if (szCurrentFilename[0])
	{
		hCurrentFile = CreateFile(szCurrentFilename, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
		if (hCurrentFile == INVALID_HANDLE_VALUE)
		{
			hCurrentFile = NULL;
			szCurrentFilename[0] = 0;
		}
	}
#endif
	CopyMemory(&Chipset, &BackupChipset, sizeof(Chipset));

	for (i = 0; bSucc && i < ARRAYSIZEOF(psExtPortData); ++i)
	{
		PPORTDATA *ppsData,psDataBackup;

		_ASSERT(i < ARRAYSIZEOF(psExtPortDataBackup));

		psDataBackup = psExtPortDataBackup[i];
		ppsData      = &psExtPortData[i];

		while (bSucc && psDataBackup != NULL) // walk through all modules
		{
			bSucc = ((*ppsData = (PPORTDATA) calloc(1,sizeof(*psExtPortData[0]))) != NULL);
			if (bSucc)
			{
				// restore port info block
				CopyMemory(&(*ppsData)->sInfo,&psDataBackup->sInfo,sizeof(psExtPortData[0]->sInfo));

				// create port
				if (psDataBackup->psCfg != NULL)
				{
					// chip configuration data
					SIZE_T dwBytes = sizeof(*psExtPortDataBackup[0]->psCfg) * psDataBackup->sInfo.dwChips;
					if (((*ppsData)->psCfg = (PSATCFG) malloc(dwBytes)))
					{
						CopyMemory((*ppsData)->psCfg,psDataBackup->psCfg,dwBytes);
					}
					bSucc = bSucc && ((*ppsData)->psCfg != NULL);
				}
				if (psDataBackup->pszName != NULL)
				{
					(*ppsData)->dwNameSize = lstrlen(psDataBackup->pszName);
					(*ppsData)->pszName = DuplicateString(psDataBackup->pszName);
					bSucc = bSucc && ((*ppsData)->pszName != NULL);
				}
				if (psDataBackup->pbyData != NULL)
				{
					if (((*ppsData)->pbyData = (LPBYTE) malloc(psDataBackup->sInfo.dwSize)))
					{
						CopyMemory((*ppsData)->pbyData,psDataBackup->pbyData,psDataBackup->sInfo.dwSize);
					}
					bSucc = bSucc && ((*ppsData)->pbyData != NULL);
				}
				if (psDataBackup->psTcp != NULL)
				{
					if (((*ppsData)->psTcp = (PPORTTCPIP) malloc(sizeof(*(*ppsData)->psTcp))))
					{
						(*ppsData)->psTcp->dwAddrSize = psDataBackup->psTcp->dwAddrSize;
						if (((*ppsData)->psTcp->lpszAddrOut = (LPSTR) malloc(psDataBackup->psTcp->dwAddrSize+1)))
						{
							CopyMemory((*ppsData)->psTcp->lpszAddrOut,psDataBackup->psTcp->lpszAddrOut,psDataBackup->psTcp->dwAddrSize+1);
						}
						bSucc = bSucc && ((*ppsData)->psTcp->lpszAddrOut != NULL);
						(*ppsData)->psTcp->wPortOut = psDataBackup->psTcp->wPortOut;
						(*ppsData)->psTcp->wPortIn  = psDataBackup->psTcp->wPortIn;
					}
					bSucc = bSucc && ((*ppsData)->psTcp != NULL);
				}

				psDataBackup = psDataBackup->pNext;
				ppsData      = &(*ppsData)->pNext;
			}
		}
	}

	MountPorts();							// mount the ports
	if (pbyBackupScreen != NULL) HpilVideoLoadState(pbyBackupScreen,dwBackupScreen);
	SetWindowPathTitle(szCurrentFilename);	// update window title line
	SetWindowLocation(hWnd,Chipset.nPosX,Chipset.nPosY);
	RestoreBackupBreakpointList();			// restore the debugger breakpoint list
	if (bDbgOpen) OnToolDebug();			// reopen the debugger
	if (!bSucc)								// restore not successful (memory allocation errors)
	{
		ResetDocument();					// cleanup remainders
	}
	bDocumentAvail = bSucc;					// document available
	if (bSucc && bRecovering) ReturnBackup(TRUE);
	return bSucc;
}

BOOL ResetBackup(VOID)
{
	UINT i;

	if (bRecovering)
	{
		ReturnBackup(TRUE);				// discard the recovery copy only
		return TRUE;
	}
	ResetBackupScreen();
	if (!bBackup) return FALSE;
	szBackupFilename[0] = 0;
	szBackupKml[0] = 0;
	szBackupDirectory[0] = 0;
	ZeroMemory(&BackupChipset,sizeof(BackupChipset));
	for (i = 0; i < ARRAYSIZEOF(psExtPortDataBackup); ++i)
	{
		ResetPortData(&psExtPortDataBackup[i]);
	}
	bBackup = FALSE;
	return TRUE;
}



//################
//#
//#    Open File Common Dialog Boxes
//#
//################

static VOID InitializeOFN(LPOPENFILENAME ofn)
{
	ZeroMemory((LPVOID)ofn, sizeof(OPENFILENAME));
	ofn->lStructSize = sizeof(OPENFILENAME);
	ofn->hwndOwner = hWnd;
	ofn->Flags = OFN_EXPLORER|OFN_HIDEREADONLY;
	return;
}

BOOL GetOpenFilename(VOID)
{
	TCHAR szBuffer[ARRAYSIZEOF(szBufferFilename)];
	OPENFILENAME ofn;

	InitializeOFN(&ofn);
	ofn.lpstrFilter =
		_T("Emu71+ Files (*.e71)\0*.e71\0")
		_T("All Files (*.*)\0*.*\0");
	ofn.nFilterIndex = 1;					// default
	ofn.lpstrFile = szBuffer;
	ofn.lpstrFile[0] = 0;
	ofn.nMaxFile = ARRAYSIZEOF(szBuffer);
	ofn.Flags |= OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
	if (GetOpenFileName(&ofn) == FALSE) return FALSE;
	_ASSERT(ARRAYSIZEOF(szBufferFilename) == ofn.nMaxFile);
	lstrcpy(szBufferFilename, ofn.lpstrFile);
	return TRUE;
}

BOOL GetSaveAsFilename(VOID)
{
	TCHAR szBuffer[ARRAYSIZEOF(szBufferFilename)];
	OPENFILENAME ofn;

	InitializeOFN(&ofn);
	ofn.lpstrFilter =
		_T("HP-71B Files (*.e71)\0*.e71\0")
		_T("All Files (*.*)\0*.*\0");
	ofn.nFilterIndex = 2;					// default
	if (cCurrentRomType == 'T')				// Titan, HP71B
	{
		ofn.lpstrDefExt = _T("e71");
		ofn.nFilterIndex = 1;
	}
	ofn.lpstrFile = szBuffer;
	ofn.lpstrFile[0] = 0;
	ofn.nMaxFile = ARRAYSIZEOF(szBuffer);
	ofn.Flags |= OFN_CREATEPROMPT|OFN_OVERWRITEPROMPT;
	if (GetSaveFileName(&ofn) == FALSE) return FALSE;
	_ASSERT(ARRAYSIZEOF(szBufferFilename) == ofn.nMaxFile);
	lstrcpy(szBufferFilename, ofn.lpstrFile);
	return TRUE;
}



//################
//#
//#    Load Icon
//#
//################

BOOL LoadIconFromFile(LPCTSTR szFilename)
{
	HANDLE hIcon;

	SetCurrentDirectory(szEmuDirectory);
	// not necessary to destroy because icon is shared
	hIcon = LoadImage(NULL, szFilename, IMAGE_ICON, 0, 0, LR_DEFAULTSIZE|LR_LOADFROMFILE|LR_SHARED);
	SetCurrentDirectory(szCurrentDirectory);

	if (hIcon)
	{
		SendMessage(hWnd, WM_SETICON, ICON_SMALL, (LPARAM) hIcon);
		SendMessage(hWnd, WM_SETICON, ICON_BIG,   (LPARAM) hIcon);
	}
	return hIcon != NULL;
}

VOID LoadIconDefault(VOID)
{
	// use window class icon
	SendMessage(hWnd, WM_SETICON, ICON_SMALL, (LPARAM) NULL);
	SendMessage(hWnd, WM_SETICON, ICON_BIG, (LPARAM) NULL);
	return;
}



//################
//#
//#    Load Bitmap
//#
//################

#define WIDTHBYTES(bits) (((bits) + 31) / 32 * 4)

typedef struct _BmpFile
{
	DWORD  dwPos;							// actual reading pos
	DWORD  dwFileSize;						// file size
	LPBYTE pbyFile;							// buffer
} BMPFILE, FAR *LPBMPFILE, *PBMPFILE;

static __inline WORD DibNumColors(__unaligned BITMAPINFOHEADER CONST *lpbi)
{
	if (lpbi->biClrUsed != 0) return (WORD) lpbi->biClrUsed;

	/* a 24 bitcount DIB has no color table */
	return (lpbi->biBitCount <= 8) ? (1 << lpbi->biBitCount) : 0;
}

static HPALETTE CreateBIPalette(__unaligned BITMAPINFOHEADER CONST *lpbi)
{
	LOGPALETTE* pPal;
	HPALETTE    hpal = NULL;
	WORD        wNumColors;
	BYTE        red;
	BYTE        green;
	BYTE        blue;
	UINT        i;
	__unaligned RGBQUAD* pRgb;

	if (!lpbi || lpbi->biSize != sizeof(BITMAPINFOHEADER))
		return NULL;

	// Get a pointer to the color table and the number of colors in it
	pRgb = (RGBQUAD FAR *)((LPBYTE)lpbi + (WORD)lpbi->biSize);
	wNumColors = DibNumColors(lpbi);

	if (wNumColors)
	{
		// Allocate for the logical palette structure
		pPal = (PLOGPALETTE) malloc(sizeof(LOGPALETTE) + wNumColors * sizeof(PALETTEENTRY));
		if (!pPal) return NULL;

		pPal->palVersion    = 0x300;
		pPal->palNumEntries = wNumColors;

		// Fill in the palette entries from the DIB color table and
		// create a logical color palette.
		for (i = 0; i < pPal->palNumEntries; i++)
		{
			pPal->palPalEntry[i].peRed   = pRgb[i].rgbRed;
			pPal->palPalEntry[i].peGreen = pRgb[i].rgbGreen;
			pPal->palPalEntry[i].peBlue  = pRgb[i].rgbBlue;
			pPal->palPalEntry[i].peFlags = 0;
		}
		hpal = CreatePalette(pPal);
		free(pPal);
	}
	else
	{
		// create halftone palette for 16, 24 and 32 bitcount bitmaps

		// 16, 24 and 32 bitcount DIB's have no color table entries so, set the
		// number of to the maximum value (256).
		wNumColors = 256;
		pPal = (PLOGPALETTE) malloc(sizeof(LOGPALETTE) + wNumColors * sizeof(PALETTEENTRY));
		if (!pPal) return NULL;

		pPal->palVersion    = 0x300;
		pPal->palNumEntries = wNumColors;

		red = green = blue = 0;

		// Generate 256 (= 8*8*4) RGB combinations to fill the palette
		// entries.
		for (i = 0; i < pPal->palNumEntries; i++)
		{
			pPal->palPalEntry[i].peRed   = red;
			pPal->palPalEntry[i].peGreen = green;
			pPal->palPalEntry[i].peBlue  = blue;
			pPal->palPalEntry[i].peFlags = 0;

			if (!(red += 32))
				if (!(green += 32))
					blue += 64;
		}
		hpal = CreatePalette(pPal);
		free(pPal);
	}
	return hpal;
}

static HBITMAP DecodeBmp(LPBMPFILE pBmp,BOOL bPalette)
{
	DWORD dwFileSize,dwData;
	struct
	{
		BITMAPINFOHEADER bmiHeader;
		RGBQUAD          bmiColors[256];
	} bmi;								// a copy: the file is mapped read only

	HBITMAP hBitmap = NULL;

	// map memory to BITMAPFILEHEADER and BITMAPINFO
	const LPBITMAPFILEHEADER pBmfh = (LPBITMAPFILEHEADER) pBmp->pbyFile;
	const __unaligned LPBITMAPINFO pBmi = (__unaligned LPBITMAPINFO) & pBmfh[1];

	// size of bitmap header information & check for bitmap
	dwFileSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
	if (   pBmp->dwFileSize < dwFileSize	// minimum size to read data from BITMAPFILEHEADER + BITMAPINFOHEADER
		|| pBmfh->bfType != 0x4D42			// "BM"
		// other headers have width and height elsewhere
		|| pBmi->bmiHeader.biSize != sizeof(BITMAPINFOHEADER))
		return NULL;

	// size with color table
	if (pBmi->bmiHeader.biCompression == BI_BITFIELDS)
	{
		if (pBmi->bmiHeader.biClrUsed != 0) return NULL;
		dwFileSize += 3 * sizeof(DWORD);
	}
	else
	{
		if ((DWORD) DibNumColors(&pBmi->bmiHeader) > ARRAYSIZEOF(bmi.bmiColors)) return NULL;
		dwFileSize += DibNumColors(&pBmi->bmiHeader) * sizeof(RGBQUAD);
	}
	if (dwFileSize != pBmfh->bfOffBits || pBmp->dwFileSize < dwFileSize) return NULL;

	// size with bitmap data: of uncompressed data it follows from width and
	// height, which are limited so that the product cannot wrap
	if (pBmi->bmiHeader.biCompression != BI_RGB && pBmi->bmiHeader.biCompression != BI_BITFIELDS)
	{
		dwData = pBmi->bmiHeader.biSizeImage;
	}
	else
	{
		if (   pBmi->bmiHeader.biWidth <= 0 || pBmi->bmiHeader.biWidth > 0x7FFF
			|| pBmi->bmiHeader.biHeight < -0x7FFF || pBmi->bmiHeader.biHeight > 0x7FFF
			|| pBmi->bmiHeader.biBitCount > 32)
			return NULL;
		dwData = WIDTHBYTES(pBmi->bmiHeader.biWidth * pBmi->bmiHeader.biBitCount)
				 * labs(pBmi->bmiHeader.biHeight);
	}
	if (dwData > pBmp->dwFileSize - dwFileSize) return NULL;

	// the file may name another data size than its width and height need
	CopyMemory(&bmi,pBmi,dwFileSize - sizeof(BITMAPFILEHEADER));
	bmi.bmiHeader.biSizeImage = dwData;

	VERIFY(hBitmap = CreateDIBitmap(
		hWindowDC,
		&bmi.bmiHeader,
		CBM_INIT,
		pBmp->pbyFile + pBmfh->bfOffBits,
		(LPBITMAPINFO) &bmi, DIB_RGB_COLORS));
	if (hBitmap == NULL) return NULL;

	if (bPalette && hPalette == NULL)
	{
		hPalette = CreateBIPalette(&pBmi->bmiHeader);
		// save old palette
		hOldPalette = SelectPalette(hWindowDC, hPalette, FALSE);
		RealizePalette(hWindowDC);
	}
	return hBitmap;
}

static BOOL ReadGifByte(LPBMPFILE pGif, INT *n)
{
	// outside GIF file
	if (pGif->dwPos >= pGif->dwFileSize)
		return TRUE;

	*n = pGif->pbyFile[pGif->dwPos++];
	return FALSE;
}

static BOOL ReadGifWord(LPBMPFILE pGif, INT *n)
{
	// outside GIF file
	if (pGif->dwPos + 1 >= pGif->dwFileSize)
		return TRUE;

	*n = pGif->pbyFile[pGif->dwPos++];
	*n |= (pGif->pbyFile[pGif->dwPos++] << 8);
	return FALSE;
}

static HBITMAP DecodeGif(LPBMPFILE pBmp,DWORD *pdwTransparentColor,BOOL bPalette)
{
	// this implementation base on the GIF image file
	// decoder engine of Free42 (c) by Thomas Okken

	HBITMAP hBitmap;

	typedef struct cmap
	{
		WORD    biBitCount;					// bits used in color map
		DWORD   biClrUsed;					// no of colors in color map
		RGBQUAD bmiColors[256];				// color map
	} CMAP;

	BOOL    bHasGlobalCmap;
	CMAP    sGlb;							// data of global color map

	INT     nWidth,nHeight,nInfo,nBackground,nZero;
	LONG    lBytesPerLine;

	LPBYTE  pbyPixels;

	BITMAPINFO bmi;							// global bitmap info

	BOOL bDecoding = TRUE;

	hBitmap = NULL;

	pBmp->dwPos = 6;						// position behind GIF header

	/* Bits 6..4 of info contain one less than the "color resolution",
	 * defined as the number of significant bits per RGB component in
	 * the source image's color palette. If the source image (from
	 * which the GIF was generated) was 24-bit true color, the color
	 * resolution is 8, so the value in bits 6..4 is 7. If the source
	 * image had an EGA color cube (2x2x2), the color resolution would
	 * be 2, etc.
	 * Bit 3 of info must be zero in GIF87a; in GIF89a, if it is set,
	 * it indicates that the global colormap is sorted, the most
	 * important entries being first. In PseudoColor environments this
	 * can be used to make sure to get the most important colors from
	 * the X server first, to optimize the image's appearance in the
	 * event that not all the colors from the colormap can actually be
	 * obtained at the same time.
	 * The 'zero' field is always 0 in GIF87a; in GIF89a, it indicates
	 * the pixel aspect ratio, as (PAR + 15) : 64. If PAR is zero,
	 * this means no aspect ratio information is given, PAR = 1 means
	 * 1:4 (narrow), PAR = 49 means 1:1 (square), PAR = 255 means
	 * slightly over 4:1 (wide), etc.
	 */

	if (   ReadGifWord(pBmp,&nWidth)
		|| ReadGifWord(pBmp,&nHeight)
		|| ReadGifByte(pBmp,&nInfo)
		|| ReadGifByte(pBmp,&nBackground)
		|| ReadGifByte(pBmp,&nZero))
		goto quit;

	ZeroMemory(&bmi,sizeof(bmi));			// init bitmap info
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = nWidth;
	bmi.bmiHeader.biHeight = nHeight;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 24;			// create a true color DIB
	bmi.bmiHeader.biCompression = BI_RGB;

	ZeroMemory(&sGlb,sizeof(sGlb));			// init global color map
	bHasGlobalCmap = (nInfo & 0x80) != 0;

	sGlb.biBitCount = (nInfo & 7) + 1;		// bits used in global color map
	sGlb.biClrUsed = (1 << sGlb.biBitCount); // no of colors in global color map

	// color table should not exceed 256 colors
	_ASSERT(sGlb.biClrUsed <= ARRAYSIZEOF(sGlb.bmiColors));

	if (bHasGlobalCmap)						// global color map
	{
		DWORD i;

		for (i = 0; i < sGlb.biClrUsed; ++i)
		{
			int r, g, b;

			if (ReadGifByte(pBmp,&r) || ReadGifByte(pBmp,&g) || ReadGifByte(pBmp,&b))
				goto quit;

			sGlb.bmiColors[i].rgbRed   = r;
			sGlb.bmiColors[i].rgbGreen = g;
			sGlb.bmiColors[i].rgbBlue  = b;
		}
	}
	else									// no color map
	{
		DWORD i;

		for (i = 0; i < sGlb.biClrUsed; ++i)
		{
			BYTE k = (BYTE) ((i * sGlb.biClrUsed) / (sGlb.biClrUsed - 1));

			sGlb.bmiColors[i].rgbRed   = k;
			sGlb.bmiColors[i].rgbGreen = k;
			sGlb.bmiColors[i].rgbBlue  = k;
		}
	}

	// bitmap dimensions
	lBytesPerLine = WIDTHBYTES(bmi.bmiHeader.biWidth * bmi.bmiHeader.biBitCount);
	bmi.bmiHeader.biSizeImage = lBytesPerLine * bmi.bmiHeader.biHeight;

	// create top-down DIB
	bmi.bmiHeader.biHeight = -bmi.bmiHeader.biHeight;

	// allocate buffer for pixels
	VERIFY(hBitmap = CreateDIBSection(hWindowDC,
									  &bmi,
									  DIB_RGB_COLORS,
									  (VOID **)&pbyPixels,
									  NULL,
									  0));
	if (hBitmap == NULL) goto quit;

	// fill pixel buffer with background color
	for (nHeight = 0; nHeight < labs(bmi.bmiHeader.biHeight); ++nHeight)
	{
		LPBYTE pbyLine = pbyPixels + nHeight * lBytesPerLine;

		for (nWidth = 0; nWidth < bmi.bmiHeader.biWidth; ++nWidth)
		{
			*pbyLine++ = sGlb.bmiColors[nBackground].rgbBlue;
			*pbyLine++ = sGlb.bmiColors[nBackground].rgbGreen;
			*pbyLine++ = sGlb.bmiColors[nBackground].rgbRed;
		}

		_ASSERT((DWORD) (pbyLine - pbyPixels) <= bmi.bmiHeader.biSizeImage);
	}

	while (bDecoding)
	{
		INT nBlockType;

		if (ReadGifByte(pBmp,&nBlockType)) goto quit;

		switch (nBlockType)
		{
		case ',': // image
			{
				CMAP sAct;					// data of actual color map

				INT  nLeft,nTop,nWidth,nHeight;
				INT  i,nInfo;

				BOOL bInterlaced;
				INT h,v;
				INT nCodesize;				// LZW codesize in bits
				INT nBytecount;

				SHORT prefix_table[4096];
				SHORT code_table[4096];

				INT  nMaxcode;
				INT  nClearCode;
				INT  nEndCode;

				INT  nCurrCodesize;
				INT  nCurrCode;
				INT  nOldCode;
				INT  nBitsNeeded;
				BOOL bEndCodeSeen;

				// read image dimensions
				if (   ReadGifWord(pBmp,&nLeft)
					|| ReadGifWord(pBmp,&nTop)
					|| ReadGifWord(pBmp,&nWidth)
					|| ReadGifWord(pBmp,&nHeight)
					|| ReadGifByte(pBmp,&nInfo))
					goto quit;

				// an image without a width or a height never completes a row or
				// the image, and its dots would be written behind the bitmap
				if (   nWidth == 0 || nHeight == 0
					|| nTop + nHeight > labs(bmi.bmiHeader.biHeight)
					|| nLeft + nWidth > bmi.bmiHeader.biWidth)
					goto quit;

				/* Bit 3 of info must be zero in GIF87a; in GIF89a, if it
				 * is set, it indicates that the local colormap is sorted,
				 * the most important entries being first. In PseudoColor
				 * environments this can be used to make sure to get the
				 * most important colors from the X server first, to
				 * optimize the image's appearance in the event that not
				 * all the colors from the colormap can actually be
				 * obtained at the same time.
				 */

				if ((nInfo & 0x80) == 0)	// using global color map
				{
					sAct = sGlb;
				}
				else						// using local color map
				{
					DWORD i;

					sAct.biBitCount = (nInfo & 7) + 1;	// bits used in color map
					sAct.biClrUsed = (1 << sAct.biBitCount); // no of colors in color map

					for (i = 0; i < sAct.biClrUsed; ++i)
					{
						int r, g, b;

						if (ReadGifByte(pBmp,&r) || ReadGifByte(pBmp,&g) || ReadGifByte(pBmp,&b))
							goto quit;

						sAct.bmiColors[i].rgbRed   = r;
						sAct.bmiColors[i].rgbGreen = g;
						sAct.bmiColors[i].rgbBlue  = b;
					}
				}

				// interlaced image
				bInterlaced = (nInfo & 0x40) != 0;

				h = 0;
				v = 0;
				if (   ReadGifByte(pBmp,&nCodesize)
					|| ReadGifByte(pBmp,&nBytecount))
					goto quit;

				// the LZW tables hold 4096 codes of at most 12 bits
				if (nCodesize > 11) goto quit;

				nMaxcode = (1 << nCodesize);

				// preset LZW table
				for (i = 0; i < nMaxcode + 2; ++i)
				{
					prefix_table[i] = -1;
					code_table[i] = i;
				}
				nClearCode = nMaxcode++;
				nEndCode = nMaxcode++;

				nCurrCodesize = nCodesize + 1;
				nCurrCode = 0;
				nOldCode = -1;
				nBitsNeeded = nCurrCodesize;
				bEndCodeSeen = FALSE;

				while (nBytecount != 0)
				{
					for (i = 0; i < nBytecount; ++i)
					{
						INT nCurrByte;
						INT nBitsAvailable;

						if (ReadGifByte(pBmp,&nCurrByte))
							goto quit;

						if (bEndCodeSeen) continue;

						nBitsAvailable = 8;
						while (nBitsAvailable != 0 && !bEndCodeSeen)
						{
							INT nBitsCopied = (nBitsNeeded < nBitsAvailable)
											? nBitsNeeded
											: nBitsAvailable;

							INT nBits = nCurrByte >> (8 - nBitsAvailable);

							nBits &= 0xFF >> (8 - nBitsCopied);
							nCurrCode |= nBits << (nCurrCodesize - nBitsNeeded);
							nBitsAvailable -= nBitsCopied;
							nBitsNeeded -= nBitsCopied;

							if (nBitsNeeded == 0)
							{
								BYTE byExpanded[4096];
								INT  nExplen;

								do
								{
									if (nCurrCode == nEndCode)
									{
										bEndCodeSeen = TRUE;
										break;
									}

									if (nCurrCode == nClearCode)
									{
										nMaxcode = (1 << nCodesize) + 2;
										nCurrCodesize = nCodesize + 1;
										nOldCode = -1;
										break;
									}

									if (nCurrCode < nMaxcode)
									{
										if (nMaxcode < 4096 && nOldCode != -1)
										{
											INT c = nCurrCode;
											while (prefix_table[c] != -1)
												c = prefix_table[c];
											c = code_table[c];
											prefix_table[nMaxcode] = nOldCode;
											code_table[nMaxcode] = c;
											nMaxcode++;
											if (nMaxcode == (1 << nCurrCodesize) && nCurrCodesize < 12)
												nCurrCodesize++;
										}
									}
									else
									{
										INT c;

										if (nCurrCode > nMaxcode || nOldCode == -1) goto quit;

										_ASSERT(nCurrCode == nMaxcode);

										/* Once maxcode == 4096, we can't get here
										 * any more, because we refuse to raise
										 * nCurrCodeSize above 12 -- so we can
										 * never read a bigger code than 4095.
										 */

										c = nOldCode;
										while (prefix_table[c] != -1)
											c = prefix_table[c];
										c = code_table[c];
										prefix_table[nMaxcode] = nOldCode;
										code_table[nMaxcode] = c;
										nMaxcode++;

										if (nMaxcode == (1 << nCurrCodesize) && nCurrCodesize < 12)
											nCurrCodesize++;
									}
									nOldCode = nCurrCode;

									// output nCurrCode!
									nExplen = 0;
									while (nCurrCode != -1)
									{
										_ASSERT(nExplen < ARRAYSIZEOF(byExpanded));
										byExpanded[nExplen++] = (BYTE) code_table[nCurrCode];
										nCurrCode = prefix_table[nCurrCode];
									}
									_ASSERT(nExplen > 0);

									while (--nExplen >= 0)
									{
										// get color map index
										BYTE byColIndex = byExpanded[nExplen];

										LPBYTE pbyRgbr = pbyPixels + (lBytesPerLine * (nTop + v) + 3 * (nLeft + h));

										_ASSERT(pbyRgbr + 2 < pbyPixels + bmi.bmiHeader.biSizeImage);
										_ASSERT(byColIndex < sAct.biClrUsed);

										*pbyRgbr++ = sAct.bmiColors[byColIndex].rgbBlue;
										*pbyRgbr++ = sAct.bmiColors[byColIndex].rgbGreen;
										*pbyRgbr   = sAct.bmiColors[byColIndex].rgbRed;

										if (++h == nWidth)
										{
											h = 0;
											if (bInterlaced)
											{
												switch (v & 7)
												{
												case 0:
													v += 8;
													if (v < nHeight)
														break;
													/* Some GIF en/decoders go
													 * straight from the '0'
													 * pass to the '4' pass
													 * without checking the
													 * height, and blow up on
													 * 2/3/4 pixel high
													 * interlaced images.
													 */
													if (nHeight > 4)
														v = 4;
													else
														if (nHeight > 2)
															v = 2;
														else
															if (nHeight > 1)
																v = 1;
															else
																bEndCodeSeen = TRUE;
													break;
												case 4:
													v += 8;
													if (v >= nHeight)
														v = 2;
													break;
												case 2:
												case 6:
													v += 4;
													if (v >= nHeight)
														v = 1;
													break;
												case 1:
												case 3:
												case 5:
												case 7:
													v += 2;
													if (v >= nHeight)
														bEndCodeSeen = TRUE;
													break;
												}
												if (bEndCodeSeen)
													break; // while (--nExplen >= 0)
											}
											else // non interlaced
											{
												if (++v == nHeight)
												{
													bEndCodeSeen = TRUE;
													break; // while (--nExplen >= 0)
												}
											}
										}
									}
								}
								while (FALSE);

								nCurrCode = 0;
								nBitsNeeded = nCurrCodesize;
							}
						}
					}

					if (ReadGifByte(pBmp,&nBytecount))
						goto quit;
				}
			}
			break;

		case '!': // extension block
			{
				INT i,nFunctionCode,nByteCount,nDummy;

				if (ReadGifByte(pBmp,&nFunctionCode)) goto quit;
				if (ReadGifByte(pBmp,&nByteCount)) goto quit;

				// Graphic Control Label & correct Block Size
				if (nFunctionCode == 0xF9 && nByteCount == 0x04)
				{
					INT nPackedFields,nColorIndex;

					// packed fields
					if (ReadGifByte(pBmp,&nPackedFields)) goto quit;

					// delay time
					if (ReadGifWord(pBmp,&nDummy)) goto quit;

					// transparent color index
					if (ReadGifByte(pBmp,&nColorIndex)) goto quit;

					// transparent color flag set
					if ((nPackedFields & 0x1) != 0)
					{
						if (pdwTransparentColor != NULL)
						{
							*pdwTransparentColor = RGB(sGlb.bmiColors[nColorIndex].rgbRed,
													   sGlb.bmiColors[nColorIndex].rgbGreen,
													   sGlb.bmiColors[nColorIndex].rgbBlue);
						}
					}

					// block terminator (0 byte)
					if (!(!ReadGifByte(pBmp,&nDummy) && nDummy == 0)) goto quit;
				}
				else // other function
				{
					while (nByteCount != 0)
					{
						for (i = 0; i < nByteCount; ++i)
						{
							if (ReadGifByte(pBmp,&nDummy)) goto quit;
						}

						if (ReadGifByte(pBmp,&nByteCount)) goto quit;
					}
				}
			}
			break;

		case ';': // terminator
			bDecoding = FALSE;
			break;

		default: goto quit;
		}
	}

	_ASSERT(bDecoding == FALSE);			// decoding successful

	// normal decoding exit
	if (bPalette && hPalette == NULL)
	{
		hPalette = CreateBIPalette((PBITMAPINFOHEADER) &bmi);
		// save old palette
		hOldPalette = SelectPalette(hWindowDC, hPalette, FALSE);
		RealizePalette(hWindowDC);
	}

quit:
	if (hBitmap != NULL && bDecoding)		// creation failed
	{
		DeleteObject(hBitmap);				// delete bitmap
		hBitmap = NULL;
	}
	return hBitmap;
}

#ifndef EMUPLUS_PORT_WEB_LITE
static HBITMAP DecodePng(LPBMPFILE pBmp,BOOL bPalette)
{
	// this implementation use the PNG image file decoder
	// engine of Copyright (c) 2005-2018 Lode Vandevenne

	HBITMAP hBitmap;

	UINT    uError,uWidth,uHeight;
	INT     nWidth,nHeight;
	LONG    lBytesPerLine;

	LPBYTE  pbyImage;						// PNG RGB image data
	LPBYTE  pbySrc;							// source buffer pointer
	LPBYTE  pbyPixels;						// BMP buffer

	BITMAPINFO bmi;

	hBitmap = NULL;
	pbyImage = NULL;

	// decode PNG image
	uError = lodepng_decode_memory(&pbyImage,&uWidth,&uHeight,pBmp->pbyFile,pBmp->dwFileSize,LCT_RGB,8);
	if (uError) goto quit;

	ZeroMemory(&bmi,sizeof(bmi));			// init bitmap info
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = (LONG) uWidth;
	bmi.bmiHeader.biHeight = (LONG) uHeight;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 24;			// create a true color DIB
	bmi.bmiHeader.biCompression = BI_RGB;

	// bitmap dimensions
	lBytesPerLine = WIDTHBYTES(bmi.bmiHeader.biWidth * bmi.bmiHeader.biBitCount);
	bmi.bmiHeader.biSizeImage = lBytesPerLine * bmi.bmiHeader.biHeight;

	// allocate buffer for pixels
	VERIFY(hBitmap = CreateDIBSection(hWindowDC,
									  &bmi,
									  DIB_RGB_COLORS,
									  (VOID **)&pbyPixels,
									  NULL,
									  0));
	if (hBitmap == NULL) goto quit;

	pbySrc = pbyImage;						// init source loop pointer
	pbyPixels += bmi.bmiHeader.biSizeImage;	// end of destination bitmap

	// fill bottom up DIB pixel buffer with color information
	for (nHeight = 0; nHeight < bmi.bmiHeader.biHeight; ++nHeight)
	{
		LPBYTE pbyLine;

		pbyPixels -= lBytesPerLine;			// begin of previous row
		pbyLine = pbyPixels;				// row working copy

		for (nWidth = 0; nWidth < bmi.bmiHeader.biWidth; ++nWidth)
		{
			*pbyLine++ = pbySrc[2];			// blue
			*pbyLine++ = pbySrc[1];			// green
			*pbyLine++ = pbySrc[0];			// red
			pbySrc += 3;
		}
	}

	if (bPalette && hPalette == NULL)
	{
		hPalette = CreateBIPalette((PBITMAPINFOHEADER) &bmi);
		// save old palette
		hOldPalette = SelectPalette(hWindowDC, hPalette, FALSE);
		RealizePalette(hWindowDC);
	}

quit:
	free(pbyImage);							// free allocated PNG image data
	return hBitmap;
}
#endif

HBITMAP LoadBitmapFile(LPCTSTR szFilename,BOOL bPalette)
{
	HANDLE  hFile;
	HANDLE  hMap;
	BMPFILE Bmp;
	HBITMAP hBitmap;

	SetCurrentDirectory(szEmuDirectory);
	hFile = CreateFile(szFilename, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	SetCurrentDirectory(szCurrentDirectory);
	if (hFile == INVALID_HANDLE_VALUE) return NULL;
	Bmp.dwFileSize = GetFileSize(hFile, NULL);
	hMap = CreateFileMapping(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
	if (hMap == NULL)
	{
		CloseHandle(hFile);
		return NULL;
	}
	Bmp.pbyFile = (LPBYTE) MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
	if (Bmp.pbyFile == NULL)
	{
		CloseHandle(hMap);
		CloseHandle(hFile);
		return NULL;
	}

	do
	{
		// check for bitmap file header "BM"
		if (Bmp.dwFileSize >= 2 && *(WORD *) Bmp.pbyFile == 0x4D42)
		{
			hBitmap = DecodeBmp(&Bmp,bPalette);
			break;
		}

		// check for GIF file header
		if (   Bmp.dwFileSize >= 6
			&& (memcmp(Bmp.pbyFile,"GIF87a",6) == 0 || memcmp(Bmp.pbyFile,"GIF89a",6) == 0))
		{
			hBitmap = DecodeGif(&Bmp,&dwTColor,bPalette);
			break;
		}

#ifndef EMUPLUS_PORT_WEB_LITE
		// check for PNG file header
		if (Bmp.dwFileSize >= 8 && memcmp(Bmp.pbyFile,"\x89PNG\r\n\x1a\n",8) == 0)
		{
			hBitmap = DecodePng(&Bmp,bPalette);
			break;
		}
#endif

		// unknown file type
		hBitmap = NULL;
	}
	while (FALSE);

	UnmapViewOfFile(Bmp.pbyFile);
	CloseHandle(hMap);
	CloseHandle(hFile);
	return hBitmap;
}

static BOOL AbsColorCmp(DWORD dwColor1,DWORD dwColor2,DWORD dwTol)
{
	DWORD dwDiff;

	dwDiff =  (DWORD) abs((INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF));
	dwColor1 >>= 8;
	dwColor2 >>= 8;
	dwDiff += (DWORD) abs((INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF));
	dwColor1 >>= 8;
	dwColor2 >>= 8;
	dwDiff += (DWORD) abs((INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF));

	return dwDiff > dwTol;					// FALSE = colors match
}

static BOOL LabColorCmp(DWORD dwColor1,DWORD dwColor2,DWORD dwTol)
{
	DWORD dwDiff;
	INT   nDiffCol;

	nDiffCol = (INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF);
	dwDiff = (DWORD) (nDiffCol * nDiffCol);
	dwColor1 >>= 8;
	dwColor2 >>= 8;
	nDiffCol = (INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF);
	dwDiff += (DWORD) (nDiffCol * nDiffCol);
	dwColor1 >>= 8;
	dwColor2 >>= 8;
	nDiffCol = (INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF);
	dwDiff += (DWORD) (nDiffCol * nDiffCol);
	dwTol *= dwTol;

	return dwDiff > dwTol;					// FALSE = colors match
}

static DWORD EncodeColorBits(DWORD dwColorVal,DWORD dwMask)
{
	#define MAXBIT 32
	UINT uLshift = MAXBIT;
	UINT uRshift = 8;
	DWORD dwBitMask = dwMask;

	dwColorVal &= 0xFF;						// the color component using the lowest 8 bit

	// position of highest bit
	while ((dwBitMask & (1<<(MAXBIT-1))) == 0 && uLshift > 0)
	{
		dwBitMask <<= 1;					// next bit
		--uLshift;							// next position
	}

	if (uLshift > 24)						// avoid overflow on 32bit mask
	{
		uLshift -= uRshift;					// normalize left shift
		uRshift = 0;
	}

	return ((dwColorVal << uLshift) >> uRshift) & dwMask;
	#undef MAXBIT
}

BOOL BitmapColorDiffers(DWORD first,DWORD second,DWORD tolerance)
{
	if (!tolerance) return first != second;
	if (tolerance >= 1000) return LabColorCmp(first,second,tolerance - 1000);
	return AbsColorCmp(first,second,tolerance);
}

HRGN CreateRgnFromBitmap(HBITMAP hBmp,COLORREF color,DWORD dwTol)
{
	#define ADD_RECTS_COUNT  256

	BOOL (*fnColorCmp)(DWORD dwColor1,DWORD dwColor2,DWORD dwTol);

	DWORD dwRed,dwGreen,dwBlue;
	LPRGNDATA pRgnData;
	LPBITMAPINFO bi;
	LPBYTE pbyBits;
	LPBYTE pbyColor;
	DWORD dwAlignedWidthBytes;
	DWORD dwBpp;
	DWORD dwRectsCount;
	LONG x,y,xleft;
	BOOL bFoundLeft;
	WORD   depth;
	BOOL bIsMask;

	HRGN hRgn = NULL;						// no region defined

	if (dwTol >= 1000)						// use CIE L*a*b compare
	{
		fnColorCmp = LabColorCmp;
		dwTol -= 1000;						// remove L*a*b compare selector
	}
	else									// use Abs summation compare
	{
		fnColorCmp = AbsColorCmp;
	}

	// allocate memory for extended image information incl. RGBQUAD color table
	if ((bi = (LPBITMAPINFO) calloc(1,sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD))) == NULL)
	{
		return hRgn;						// no region
	}
	bi->bmiHeader.biSize = sizeof(bi->bmiHeader);
	_ASSERT(bi->bmiHeader.biBitCount == 0); // for query without color table

	// get information about image
	GetDIBits(hWindowDC,hBmp,0,0,NULL,bi,DIB_RGB_COLORS);

	// DWORD aligned bitmap width in BYTES
	dwAlignedWidthBytes = WIDTHBYTES(  bi->bmiHeader.biWidth
									 * bi->bmiHeader.biPlanes
									 * bi->bmiHeader.biBitCount);

	// biSizeImage is empty
	if (bi->bmiHeader.biSizeImage == 0 && bi->bmiHeader.biCompression == BI_RGB)
	{
		bi->bmiHeader.biSizeImage = dwAlignedWidthBytes * bi->bmiHeader.biHeight;
	}

	// allocate memory for image data (colors)
	if ((pbyBits = (LPBYTE) malloc(bi->bmiHeader.biSizeImage)) == NULL)
	{
		free(bi);							// free bitmap info
		return hRgn;						// no region
	}

	// fill bits buffer
	depth = bi->bmiHeader.biBitCount;
	if ((depth != 8 && depth != 16 && depth != 24 && depth != 32)
		|| !GetDIBits(hWindowDC,hBmp,0,bi->bmiHeader.biHeight,pbyBits,bi,DIB_RGB_COLORS))
	{
		free(pbyBits);
		free(bi);
		return hRgn;
	}

	// convert color if current DC is 16-bit/32-bit bitfield coded
	if (bi->bmiHeader.biCompression == BI_BITFIELDS)
	{
		dwRed   = *(LPDWORD) &bi->bmiColors[0];
		dwGreen = *(LPDWORD) &bi->bmiColors[1];
		dwBlue  = *(LPDWORD) &bi->bmiColors[2];
	}
	else // RGB coded
	{
		// convert color if current DC is 16-bit RGB coded
		if (bi->bmiHeader.biBitCount == 16)
		{
			// for 15 bit (5:5:5)
			dwRed   = 0x00007C00;
			dwGreen = 0x000003E0;
			dwBlue  = 0x0000001F;
		}
		else
		{
			// convert COLORREF to RGBQUAD color
			dwRed   = 0x00FF0000;
			dwGreen = 0x0000FF00;
			dwBlue  = 0x000000FF;
		}
	}
	color = EncodeColorBits((color >> 16), dwBlue)
		  | EncodeColorBits((color >>  8), dwGreen)
		  | EncodeColorBits((color >>  0), dwRed);

	dwBpp = bi->bmiHeader.biBitCount >> 3;	// bytes per pixel

	// DIB is bottom up image so we begin with the last scanline
	pbyColor = pbyBits + (bi->bmiHeader.biHeight - 1) * dwAlignedWidthBytes;

	dwRectsCount = bi->bmiHeader.biHeight;	// number of rects in allocated buffer

	bFoundLeft = FALSE;						// set when mask has been found in current scan line

	// allocate memory for region data
	pRgnData = (PRGNDATA) malloc(sizeof(RGNDATAHEADER) + dwRectsCount * sizeof(RECT));
	if (pRgnData)
	{
		// fill it by default
		ZeroMemory(&pRgnData->rdh,sizeof(pRgnData->rdh));
		pRgnData->rdh.dwSize = sizeof(pRgnData->rdh);
		pRgnData->rdh.iType = RDH_RECTANGLES;
		SetRect(&pRgnData->rdh.rcBound,MAXLONG,MAXLONG,0,0);
	}

	for (y = 0; pRgnData && y < bi->bmiHeader.biHeight; ++y)
	{
		LPBYTE pbyLineStart = pbyColor;

		for (x = 0; pRgnData && x < bi->bmiHeader.biWidth; ++x)
		{
			// get color
			switch (depth)
			{
			case 8:
				bIsMask = fnColorCmp(*(LPDWORD)(&bi->bmiColors)[*pbyColor],color,dwTol);
				break;
			case 16:
				// it makes no sense to allow a tolerance here
				bIsMask = (*(LPWORD)pbyColor != (WORD) color);
				break;
			case 24:
				// three bytes: a fourth is behind the buffer at the last dot
				bIsMask = fnColorCmp(pbyColor[0] | (pbyColor[1] << 8) | ((DWORD) pbyColor[2] << 16),color,dwTol);
				break;
			default: // 32 bpp, checked above
				bIsMask = fnColorCmp(*(LPDWORD)pbyColor,color,dwTol);
			}
			pbyColor += dwBpp;				// shift pointer to next color

			if (!bFoundLeft && bIsMask)		// non transparent color found
			{
				xleft = x;
				bFoundLeft = TRUE;
			}

			if (bFoundLeft)					// found non transparent color in scanline
			{
				// transparent color or last column
				if (!bIsMask || x + 1 == bi->bmiHeader.biWidth)
				{
					// non transparent color and last column
					if (bIsMask && x + 1 == bi->bmiHeader.biWidth)
						++x;

					// save current RECT
					((LPRECT) pRgnData->Buffer)[pRgnData->rdh.nCount].left = xleft;
					((LPRECT) pRgnData->Buffer)[pRgnData->rdh.nCount].top  = y;
					((LPRECT) pRgnData->Buffer)[pRgnData->rdh.nCount].right = x;
					((LPRECT) pRgnData->Buffer)[pRgnData->rdh.nCount].bottom = y + 1;
					pRgnData->rdh.nCount++;

					if (xleft < pRgnData->rdh.rcBound.left)
						pRgnData->rdh.rcBound.left = xleft;

					if (y < pRgnData->rdh.rcBound.top)
						pRgnData->rdh.rcBound.top = y;

					if (x > pRgnData->rdh.rcBound.right)
						pRgnData->rdh.rcBound.right = x;

					if (y + 1 > pRgnData->rdh.rcBound.bottom)
						pRgnData->rdh.rcBound.bottom = y + 1;

					// if buffer full reallocate it with more room
					if (pRgnData->rdh.nCount >= dwRectsCount)
					{
						LPRGNDATA pNewRgnData;

						dwRectsCount += ADD_RECTS_COUNT;
						pNewRgnData = (LPRGNDATA) realloc(pRgnData,sizeof(RGNDATAHEADER) + dwRectsCount * sizeof(RECT));
						if (pNewRgnData)
						{
							pRgnData = pNewRgnData;
						}
						else
						{
							free(pRgnData);
							pRgnData = NULL;
						}
					}

					bFoundLeft = FALSE;
				}
			}
		}

		// previous scanline
		pbyColor = pbyLineStart - dwAlignedWidthBytes;
	}
	// release image data
	free(pbyBits);
	free(bi);

	if (pRgnData)							// has region data, create region
	{
		hRgn = ExtCreateRegion(NULL,sizeof(RGNDATAHEADER) + pRgnData->rdh.nCount * sizeof(RECT),pRgnData);
		free(pRgnData);
	}
	return hRgn;
	#undef ADD_RECTS_COUNT
}
