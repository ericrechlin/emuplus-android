/*
 *   hpildisk.c
 *
 *   This file is part of Emu71
 *
 *   Internal HP-IL disc drives (HDRIVE1, HDRIVE2) and their configuration dialog
 *   for Emu71+
 *
 *   Supports up to 2 internal HP-IL mass-storage drives (HDRIVE1 and HDRIVE2)
 *   with LIF volumes from 128 KB (HP 82161A cassette) and 610 KB (HP 9114B)
 *   up to 16 MB (Emu71/DOS 2.44+ large volumes), backed by write-ahead
 *   journaled image files (IMGFILE.C) and strict LIF directory validation on
 *   mount (LIF.C).
 *   on the internal HP-IL device table.
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#include "pch.h"
#ifndef EMUPLUS_PORT_WEB
#include <shlobj.h>
#else
#include "emu-web-hpildisk.h"
#endif
#include "resource.h"
#include "Emu71.h"
#include "LIF.H"
#include "IMGFILE.H"
#include "HPILDRIVE.H"
#include "HPILDISK.H"
#if !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
#include "SAVEFILE.H"
#endif

typedef struct
{
	LPCTSTR szLabel;
	DWORD   dwSectors;
} DISKSIZEOPT;

static CONST DISKSIZEOPT aSizeOpts[] =
{
	{ _T("128 KB (HP 82161A Cassette)"),	LIF_SECTORS_128K },
	{ _T("610 KB (HP 9114B Disc)"),			LIF_SECTORS_610K },
	{ _T("640 KB (Emu71/DOS HDRIVE2)"),		LIF_SECTORS_640K },
	{ _T("2 MB"),							LIF_SECTORS_2M   },
	{ _T("4 MB"),							LIF_SECTORS_4M   },
	{ _T("8 MB"),							LIF_SECTORS_8M   },
	{ _T("16 MB (Emu71/DOS HDRIVE1)"),		LIF_SECTORS_16M  }
};

typedef struct
{
	HPILDRIVE_MEDIA sMedia;					// MUST stay first for container cast
	HPILDRIVE      *pDrive;
	IMGFILE        *pImg;
	volatile LONG   bAttached;				// sampled by the loop before dispatch
	BOOL            bReadOnly;
	DWORD           dwDefaultSectors;		// target size for Create / DDL 5 INITIALIZE
	TCHAR           szDisplayPath[MAX_PATH];// path as saved in settings (relative or full)
	TCHAR           szFullPath[MAX_PATH];
	TCHAR           szJournalPath[MAX_PATH + 16];
	TCHAR           szNews[HPIL_DISK_NEWS];	// what the user is to be told, until HpilDiskNews takes it
	TCHAR           szRefused[MAX_PATH];	// the image the user was told of that is not opened
	TCHAR           szForeign[MAX_PATH];	// the image the user was told of that has another one's journal
} DISKSLOT;

static CONST char * CONST aszDriveIds[HPIL_DISK_DRIVES] = { "HDRIVE1", "HDRIVE2" };
static CONST LPCTSTR aszDriveKeys[HPIL_DISK_DRIVES] = { _T("Drive1"), _T("Drive2") };
static CONST LPCTSTR aszDriveROKeys[HPIL_DISK_DRIVES] = { _T("Drive1ReadOnly"), _T("Drive2ReadOnly") };
static CONST LPCTSTR aszDriveSizeKeys[HPIL_DISK_DRIVES] = { _T("Drive1Size"), _T("Drive2Size") };
static CONST LPCTSTR aszDriveEnvPath[HPIL_DISK_DRIVES] = { _T("EMU71_HDRIVE1"), _T("EMU71_HDRIVE2") };
static CONST LPCTSTR aszDriveEnvSize[HPIL_DISK_DRIVES] = { _T("EMU71_HDRIVE1_SIZE"), _T("EMU71_HDRIVE2_SIZE") };
static CONST LPCTSTR aszDriveEnvRO[HPIL_DISK_DRIVES] = { _T("EMU71_HDRIVE1_RO"), _T("EMU71_HDRIVE2_RO") };
static CONST LPCTSTR aszDefaultImages[HPIL_DISK_DRIVES] = { _T("HDRIVE1.DAT"), _T("HDRIVE2.DAT") };
static CONST DWORD adwDefaultSectors[HPIL_DISK_DRIVES] = { LIF_SECTORS_16M, LIF_SECTORS_640K };

static DISKSLOT aSlots[HPIL_DISK_DRIVES];
static CRITICAL_SECTION csDisk;
static BOOL bDiskInit = FALSE;
static HANDLE hDiskTrace = INVALID_HANDLE_VALUE;

//################
//#
//#    Helpers
//#
//################

static VOID FormatAnsiError(LPTSTR szOut,UINT nOut,LPCSTR szSrc)
{
	if (szOut == NULL || nOut == 0) return;
#if defined _UNICODE
	MultiByteToWideChar(CP_ACP,0,szSrc,-1,szOut,(INT) nOut);
#else
	lstrcpyn(szOut,szSrc,nOut);
#endif
	return;
}

// A line into the trace file, when EMU71_DISK_TRACE names one
VOID HpilDiskTrace(const char *szTag,const char *line)
{
	TCHAR szName[MAX_PATH];
	char szBuf[128];
	DWORD dwWritten;

	if (hDiskTrace == INVALID_HANDLE_VALUE)
	{
		if (GetEnvironmentVariable(_T("EMU71_DISK_TRACE"),szName,ARRAYSIZEOF(szName)) == 0) return;
		hDiskTrace = CreateFile(szName,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
		if (hDiskTrace == INVALID_HANDLE_VALUE) return;
	}
	sprintf(szBuf,"%8lu [%s] %s\n",(unsigned long) GetTickCount(),szTag,line);
	WriteFile(hDiskTrace,szBuf,(DWORD) strlen(szBuf),&dwWritten,NULL);
	return;
}

static VOID DiskTrace(void *ctx,const char *line)
{
	HpilDiskTrace(aszDriveIds[(UINT) (ULONG_PTR) ctx],line);
}

static BOOL IsAbsolutePath(LPCTSTR szPath)
{
	if (szPath[0] == _T('\\') || szPath[0] == _T('/')) return TRUE;
	if (szPath[0] != 0 && szPath[1] == _T(':')) return TRUE;
	return FALSE;
}

VOID HpilDiskFullPath(LPCTSTR szIn,TCHAR szOut[MAX_PATH])
{
	LPCTSTR szBase;
	UINT nLen;

	szOut[0] = 0;
	if (szIn == NULL || szIn[0] == 0) return;
	if (IsAbsolutePath(szIn))
	{
		lstrcpyn(szOut,szIn,MAX_PATH);
		return;
	}
	szBase = szEmuDirectory[0] ? szEmuDirectory : szCurrentDirectory;
	if (szBase[0] == 0)
	{
		lstrcpyn(szOut,szIn,MAX_PATH);
		return;
	}
	lstrcpyn(szOut,szBase,MAX_PATH);
	nLen = (UINT) lstrlen(szOut);
	if (nLen > 0 && szOut[nLen - 1] != _T('\\') && szOut[nLen - 1] != _T('/') && nLen + 1 < MAX_PATH)
	{
		szOut[nLen++] = _T('\\');
		szOut[nLen] = 0;
	}
	if (nLen < MAX_PATH - 1)
		lstrcpyn(szOut + nLen,szIn,(INT) (MAX_PATH - nLen));
	return;
}

// The folder of the default disk images, under %LOCALAPPDATA%. A build to be
// tried beside an installed one is compiled with another name.
#if !defined HPIL_DATA_FOLDER
#define HPIL_DATA_FOLDER "Emu71+"
#endif

BOOL HpilDiskDataPath(LPCTSTR szName,TCHAR szPath[MAX_PATH])
{
	static CONST TCHAR szSubdir[] = _T("\\") _T(HPIL_DATA_FOLDER);
	DWORD dwAttrs;

#ifdef EMUPLUS_PORT_WEB
	// the web page keeps its images under /persist/hpil, in its IndexedDB (emu-web-hpildisk.h)
	return HpilDiskWebDataPath(szName,szPath);
#else
	if (FAILED(SHGetFolderPath(NULL,CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE,NULL,SHGFP_TYPE_CURRENT,szPath)))
		return FALSE;
	// Leave space for both the filename and its terminator.
	if ((UINT) lstrlen(szPath) + ARRAYSIZEOF(szSubdir) + (UINT) lstrlen(szName) + 1 > MAX_PATH)
		return FALSE;
	lstrcat(szPath,szSubdir);
	if (!CreateDirectory(szPath,NULL))
	{
		dwAttrs = GetFileAttributes(szPath);
		if (dwAttrs == INVALID_FILE_ATTRIBUTES || !(dwAttrs & FILE_ATTRIBUTE_DIRECTORY))
			return FALSE;
	}
	lstrcat(szPath,_T("\\"));
	lstrcat(szPath,szName);
	return TRUE;
#endif
}

VOID HpilDiskSetDefaults(VOID)
{
	UINT i;
	for (i = 0; i < HPIL_DISK_DRIVES; ++i)
	{
		static CONST TCHAR szUnset[] = _T("?");
		TCHAR szPath[MAX_PATH];

		// An empty setting records an explicit detach.
		ReadSettingsString(_T("HPILDrives"),aszDriveKeys[i],szUnset,szPath,ARRAYSIZEOF(szPath));
		if (lstrcmp(szPath,szUnset) == 0 && HpilDiskDataPath(aszDefaultImages[i],szPath))
			WriteSettingsString(_T("HPILDrives"),aszDriveKeys[i],szPath);
	}
}

static VOID ShortenToEmuDir(LPCTSTR szFull,TCHAR szShort[MAX_PATH])
{
	TCHAR szDir[MAX_PATH];
	LPTSTR lpFilePart = NULL;

	lstrcpyn(szShort,szFull,MAX_PATH);
	if (szEmuDirectory[0] == 0) return;
	if (GetFullPathName(szFull,ARRAYSIZEOF(szDir),szDir,&lpFilePart) && lpFilePart != NULL && lpFilePart > szDir)
	{
		*(lpFilePart - 1) = 0;
		if (lstrcmpi(szEmuDirectory,szDir) == 0)
			lstrcpyn(szShort,lpFilePart,MAX_PATH);
	}
	return;
}

static VOID MakeJournalPath(LPCTSTR szFull,TCHAR szJournal[MAX_PATH + 16])
{
	lstrcpyn(szJournal,szFull,MAX_PATH);
	lstrcat(szJournal,_T(".journal"));
	return;
}

static DWORD ClampSectors(DWORD dwSectors,DWORD dwFallback)
{
	if (dwSectors < 4 || dwSectors > LIF_MAX_SECTORS) return dwFallback;
	return dwSectors;
}

static VOID FillCurrentBcdDate(uint8_t date[6])
{
	SYSTEMTIME st;

	GetLocalTime(&st);
	date[0] = (uint8_t) ((((st.wYear % 100) / 10) << 4) | (st.wYear % 10));
	date[1] = (uint8_t) (((st.wMonth / 10) << 4) | (st.wMonth % 10));
	date[2] = (uint8_t) (((st.wDay / 10) << 4) | (st.wDay % 10));
	date[3] = (uint8_t) (((st.wHour / 10) << 4) | (st.wHour % 10));
	date[4] = (uint8_t) (((st.wMinute / 10) << 4) | (st.wMinute % 10));
	date[5] = (uint8_t) (((st.wSecond / 10) << 4) | (st.wSecond % 10));
	return;
}

//################
//#
//#    HPILDRIVE_MEDIA callbacks
//#
//################

static int MediaRead(HPILDRIVE_MEDIA *media,uint32_t sector,uint8_t buf[LIF_SECTOR]);
static int MediaWrite(HPILDRIVE_MEDIA *media,uint32_t sector,const uint8_t buf[LIF_SECTOR]);
static int MediaFormat(HPILDRIVE_MEDIA *media);

// What the drive is to say of its medium: its size, whether there is one,
// and whether it can be written
static VOID SetSlotMedia(DISKSLOT *pSlot,uint32_t sectors,BOOL bPresent,BOOL bWritable)
{
	pSlot->sMedia.sectors  = sectors;
	pSlot->sMedia.present  = bPresent ? 1 : 0;
	LifGeometry(sectors,&pSlot->sMedia.tracks,&pSlot->sMedia.surfaces,&pSlot->sMedia.blocks);
	pSlot->sMedia.writable = bWritable ? 1 : 0;
	pSlot->sMedia.read     = MediaRead;
	pSlot->sMedia.write    = MediaWrite;
	pSlot->sMedia.format   = MediaFormat;
	return;
}

static VOID ClearSlotMedia(DISKSLOT *pSlot)
{
	ZeroMemory(&pSlot->sMedia,sizeof(pSlot->sMedia));
	pSlot->sMedia.read   = MediaRead;
	pSlot->sMedia.write  = MediaWrite;
	pSlot->sMedia.format = MediaFormat;
	return;
}

static int MediaRead(HPILDRIVE_MEDIA *media,uint32_t sector,uint8_t buf[LIF_SECTOR])
{
	DISKSLOT *pSlot = (DISKSLOT *) media;
	int rc;

	if (pSlot->pImg == NULL) return HPIL_DRIVE_NO_MEDIUM;
	rc = ImgFileRead(pSlot->pImg,sector,buf);
	if (rc == IMGFILE_OK) return 0;
	if (rc == IMGFILE_ERANGE) return HPIL_DRIVE_SEEK;
	return HPIL_DRIVE_ERROR;
}

static int MediaWrite(HPILDRIVE_MEDIA *media,uint32_t sector,const uint8_t buf[LIF_SECTOR])
{
	DISKSLOT *pSlot = (DISKSLOT *) media;
	uint8_t header[LIF_SECTOR];
	int rc;

	if (pSlot->pImg == NULL) return HPIL_DRIVE_NO_MEDIUM;
	if (sector == 0)
	{
		memcpy(header,buf,sizeof(header));
		LifFixHeader(header,media->sectors);
		buf = header;
	}
	rc = ImgFileWrite(pSlot->pImg,sector,buf);
	if (rc != IMGFILE_OK)
	{
		char szLine[96];

		sprintf(szLine,"sector %lu not written: %s",(unsigned long) sector,ImgFileError(rc));
		HpilDiskTrace(aszDriveIds[(UINT) (pSlot - aSlots)],szLine);
	}
	if (rc == IMGFILE_OK) return 0;
	if (rc == IMGFILE_EROFS) return HPIL_DRIVE_PROTECTED;
	if (rc == IMGFILE_ERANGE) return HPIL_DRIVE_SEEK;
	return HPIL_DRIVE_PROTECTED;
}

static VOID SetNews(DISKSLOT *pSlot,LPCSTR szBefore,LPCTSTR szFull,LPCSTR szAfter,LPCSTR szWhy,LPCSTR szEnd);

// Another disk's journal that lay beside the image has been renamed, to
// .journal.old and from the second one on with the number n: both names are told
static VOID TellKept(DISKSLOT *pSlot,LPCTSTR szFull,int n)
{
	LPCTSTR szName = szFull;
	LPCTSTR p;
	TCHAR szKept[MAX_PATH + 24];

	for (p = szFull; *p != 0; ++p)
		if (*p == _T('\\') || *p == _T('/')) szName = p + 1;
	lstrcpyn(szKept,szName,MAX_PATH);
	lstrcat(szKept,_T(".journal.old"));
	if (n > 1) wsprintf(szKept + lstrlen(szKept),_T("%d"),n);
	SetNews(pSlot,"The .journal file beside disk image ",szFull," belongs to another disk or to an older or newer copy. ",
			"It was not used and is kept as ","");
	lstrcpyn(pSlot->szNews + lstrlen(pSlot->szNews),szKept,ARRAYSIZEOF(pSlot->szNews) - lstrlen(pSlot->szNews));
	lstrcpyn(pSlot->szNews + lstrlen(pSlot->szNews),_T("."),ARRAYSIZEOF(pSlot->szNews) - lstrlen(pSlot->szNews));
	return;
}

static int MediaFormat(HPILDRIVE_MEDIA *media)
{
	DISKSLOT *pSlot = (DISKSLOT *) media;
	uint32_t target, initSectors;
	int rc;

	if (!pSlot->sMedia.writable) return HPIL_DRIVE_PROTECTED;	// also with another disk's journal beside it
	target = ClampSectors(pSlot->dwDefaultSectors,LIF_SECTORS_640K);
	initSectors = (target < 128u) ? target : 128u;

	// a drive without a medium: INITIALIZE makes the image file, as Emu71/DOS does
	if (pSlot->pImg == NULL)
	{
		int err;

		pSlot->pImg = ImgFileOpen(&ImgFileWin32,pSlot->szFullPath,pSlot->szJournalPath,IMGFILE_CREATE,&err);
		if (pSlot->pImg == NULL) return HPIL_DRIVE_PROTECTED;
		if (ImgFileForeign(pSlot->pImg))
		{
			int n = ImgFileKeepJournal(pSlot->pImg);

			if (n != 0)
			{
				TellKept(pSlot,pSlot->szFullPath,n);
				PostMessage(hWnd,WM_DISK_NEWS,0,0);
			}
		}
	}
	rc = ImgFileFormat(pSlot->pImg,initSectors,target);
	if (rc != IMGFILE_OK)
		return (rc == IMGFILE_EROFS) ? HPIL_DRIVE_PROTECTED : HPIL_DRIVE_ERROR;

	SetSlotMedia(pSlot,target,TRUE,pSlot->sMedia.writable != 0);
	return 0;
}

//################
//#
//#    Initialization & Persistence
//#
//################

static VOID DiskOnce(VOID)
{
	UINT i;

	if (bDiskInit) return;
	bDiskInit = TRUE;
	InitializeCriticalSection(&csDisk);
	for (i = 0; i < HPIL_DISK_DRIVES; ++i)
	{
		aSlots[i].dwDefaultSectors = adwDefaultSectors[i];
		ClearSlotMedia(&aSlots[i]);
	}
	return;
}

static VOID SaveDriveSettings(UINT nDrive)
{
	TCHAR szPathCopy[MAX_PATH];

	if (nDrive >= HPIL_DISK_DRIVES) return;
	lstrcpyn(szPathCopy,aSlots[nDrive].szDisplayPath,ARRAYSIZEOF(szPathCopy));
	WriteSettingsString(_T("HPILDrives"),aszDriveKeys[nDrive],szPathCopy);
	WriteSettingsInt(_T("HPILDrives"),aszDriveROKeys[nDrive],aSlots[nDrive].bReadOnly ? 1 : 0);
	WriteSettingsInt(_T("HPILDrives"),aszDriveSizeKeys[nDrive],(INT) aSlots[nDrive].dwDefaultSectors);
	return;
}

static VOID DetachLocked(UINT nDrive)
{
	DISKSLOT *pSlot = &aSlots[nDrive];

	if (pSlot->pImg != NULL)
	{
		ImgFileClose(pSlot->pImg);
		pSlot->pImg = NULL;
	}
	InterlockedExchange(&pSlot->bAttached,FALSE);
	pSlot->szDisplayPath[0] = 0;
	pSlot->szFullPath[0] = 0;
	pSlot->szJournalPath[0] = 0;
	ClearSlotMedia(pSlot);
	if (pSlot->pDrive != NULL) HpilDriveSetMedia(pSlot->pDrive,&pSlot->sMedia);
	return;
}

// The HP-71B writes the directory first and the data after it. An image that was
// left between the two names a file that ends past the end of the image. When that
// is its only fault, the image can be written, and the file fits on the disk, then
// the missing sectors are added blank, as sectors never written read: the other
// files can be used again. Nothing else on the image changes, and an image that is
// refused is not changed at all. The name of the file goes to szCut; pnCut gets the
// number of such files, or 0 when more is wrong than that.
static int CheckImage(IMGFILE *pImg,LIFINFO *pInfo,char szCut[11],UINT *pnCut)
{
	uint8_t byBlank[LIF_SECTOR];
	LIFINFO sFull;
	LIFFILE sFile;
	uint8_t *pbyFull;
	uint32_t dwSectors, dwNeeded, i;
	UINT nCut = 0;
	int rc, n;

	szCut[0] = 0;
	*pnCut = 0;
	dwSectors = ImgFileSectors(pImg);
	rc = LifCheck(ImgFileData(pImg),dwSectors,pInfo);
	if (rc != LIF_BAD_DIRECTORY || pInfo->fault != LIF_FAULT_BEYOND) return rc;
	dwNeeded = pInfo->needed;
	if (dwNeeded <= dwSectors || dwNeeded > pInfo->mediumSectors) return rc;

	// first on a copy
	pbyFull = (uint8_t *) malloc((size_t) pInfo->mediumSectors * LIF_SECTOR);
	if (pbyFull == NULL) return rc;
	memcpy(pbyFull,ImgFileData(pImg),(size_t) dwSectors * LIF_SECTOR);
	memset(pbyFull + (size_t) dwSectors * LIF_SECTOR,0xFF,(size_t) (pInfo->mediumSectors - dwSectors) * LIF_SECTOR);
	if (LifCheck(pbyFull,pInfo->mediumSectors,&sFull) == LIF_OK)
	{
		for (i = 0; LifEntry(pbyFull,&sFull,i,&sFile) && sFile.type != 0xFFFF; ++i)
		{
			if (sFile.type != 0 && sFile.start + sFile.blocks > dwSectors) ++nCut;
		}
	}
	free(pbyFull);
	*pnCut = nCut;
	if (nCut != 1 || ImgFileReadOnly(pImg)) return rc;

	memset(byBlank,0xFF,sizeof(byBlank));
	ImgFileSetMaxSectors(pImg,dwNeeded);
	if (ImgFileWrite(pImg,dwNeeded - 1,byBlank) != IMGFILE_OK) return rc;
	ImgFileCommit(pImg);					// if it fails, the journal has it
	strcpy(szCut,pInfo->errorName);
	for (n = (int) strlen(szCut); n > 0 && szCut[n - 1] == ' '; --n) szCut[n - 1] = 0;
	return LifCheck(ImgFileData(pImg),ImgFileSectors(pImg),pInfo);
}

// Why an image is refused, in plain words
static LPCSTR RefusedWhy(int imgErr,int lifRc,CONST LIFINFO *pInfo,UINT nCut)
{
	switch (imgErr)
	{
	case IMGFILE_OK:		break;
	case IMGFILE_EDENIED:	return "another program is using it, or it cannot be read";
	case IMGFILE_ESIZE:		return "its size is not that of a disk image";
	case IMGFILE_ENOMEM:	return "there is not enough memory";
	default:				return "it could not be read completely";
	}
	switch (lifRc)
	{
	case LIF_NOT_LIF:		return "it does not hold an HP-71B disk";
	case LIF_BAD_SIZE:		return "its size is not that of a disk image";
	case LIF_BAD_HEADER:	return "the description of the disk at its beginning is damaged";
	}
	switch (pInfo->fault)
	{
	case LIF_FAULT_NO_END:		return "the end of its directory is missing";
	case LIF_FAULT_IN_DIRECTORY:return "a file on it is in the place of the directory";
	case LIF_FAULT_OVERLAP:		return "two files on it use the same place";
	case LIF_FAULT_ZERO_LEN:	return "a file on it has no length";
	case LIF_FAULT_BAD_NAME:	return "a file on it has a damaged name";
	case LIF_FAULT_BEYOND:
		if (pInfo->needed > pInfo->mediumSectors) return "a file on it is longer than the disk";
		if (nCut == 1) return "a file on it is incomplete, and the disk image cannot be written";
		if (nCut > 1) return "more than one file on it is incomplete";
		return "a file on it is incomplete, and its directory is damaged";
	}
	return "its directory is damaged";
}

// Keeps a sentence for the user: szBefore, the file name of the image, szAfter, szWhy, szEnd.
// What is not yet taken stays, and the sentence comes after it
static VOID SetNews(DISKSLOT *pSlot,LPCSTR szBefore,LPCTSTR szFull,LPCSTR szAfter,LPCSTR szWhy,LPCSTR szEnd)
{
	LPCTSTR szName = szFull;
	LPCTSTR p;
	UINT n;

	for (p = szFull; *p != 0; ++p)
		if (*p == _T('\\') || *p == _T('/')) szName = p + 1;
	n = (UINT) lstrlen(pSlot->szNews);
	if (n != 0)
	{
		FormatAnsiError(pSlot->szNews + n,ARRAYSIZEOF(pSlot->szNews) - n,"\n\n");
		n = (UINT) lstrlen(pSlot->szNews);
	}
	FormatAnsiError(pSlot->szNews + n,ARRAYSIZEOF(pSlot->szNews) - n,szBefore);
	n = (UINT) lstrlen(pSlot->szNews);
	lstrcpyn(pSlot->szNews + n,szName,(INT) (ARRAYSIZEOF(pSlot->szNews) - n));
	n = (UINT) lstrlen(pSlot->szNews);
	FormatAnsiError(pSlot->szNews + n,ARRAYSIZEOF(pSlot->szNews) - n,szAfter);
	n = (UINT) lstrlen(pSlot->szNews);
	FormatAnsiError(pSlot->szNews + n,ARRAYSIZEOF(pSlot->szNews) - n,szWhy);
	n = (UINT) lstrlen(pSlot->szNews);
	FormatAnsiError(pSlot->szNews + n,ARRAYSIZEOF(pSlot->szNews) - n,szEnd);
	return;
}

// What the user is to be told of a drive, once: TRUE with the text. HpilDiskInit
// and HpilDiskAttach only keep it, as they run while a calculator is being opened;
// the program asks for it when its window can show a message.
BOOL HpilDiskNews(UINT nDrive,LPTSTR szText,UINT nText)
{
	BOOL bNews;

	if (nDrive >= HPIL_DISK_DRIVES || szText == NULL || nText == 0) return FALSE;
	DiskOnce();
	EnterCriticalSection(&csDisk);
	{
		bNews = aSlots[nDrive].szNews[0] != 0;
		lstrcpyn(szText,aSlots[nDrive].szNews,(INT) nText);
		aSlots[nDrive].szNews[0] = 0;
	}
	LeaveCriticalSection(&csDisk);
	return bNews;
}

// pszWhy: gets the reason in plain words when the image is refused
static BOOL AttachInternal(UINT nDrive,LPCTSTR szPath,BOOL bReadOnly,DWORD dwDefaultSectors,BOOL bPersist,LPTSTR szErr,UINT nErr,LPCSTR *pszWhy)
{
	TCHAR szFull[MAX_PATH];
	TCHAR szJournal[MAX_PATH + 16];
	IMGFILE *pImg;
	LIFINFO sInfo;
	WIN32_FILE_ATTRIBUTE_DATA fas;
	DWORD dwCapacity, dwAttrs;
	int imgErr = IMGFILE_OK;
	int lifRc;
	BOOL bEffectiveRO = bReadOnly;
	BOOL bNoFile;
	char szCut[11];
	UINT nCut = 0;
	int nKept = 0;							// another disk's journal was renamed to this number

	szCut[0] = 0;
	*pszWhy = "there is not enough memory";
	if (szErr != NULL && nErr > 0) szErr[0] = 0;
	if (nDrive >= HPIL_DISK_DRIVES || szPath == NULL || szPath[0] == 0)
	{
		FormatAnsiError(szErr,nErr,"No image file specified.");
		return FALSE;
	}

	DiskOnce();
	HpilDiskFullPath(szPath,szFull);
	MakeJournalPath(szFull,szJournal);
	dwDefaultSectors = ClampSectors(dwDefaultSectors,adwDefaultSectors[nDrive]);

	// Check if already attached to the same file on the other drive
	EnterCriticalSection(&csDisk);
	{
		UINT other = 1u - nDrive;
		if (aSlots[other].bAttached && lstrcmpi(aSlots[other].szFullPath,szFull) == 0)
		{
			LeaveCriticalSection(&csDisk);
			*pszWhy = "it is already in the other drive";
			FormatAnsiError(szErr,nErr,"That image file is already attached to the other drive.");
			return FALSE;
		}
		// If replacing this same drive's image, detach it first so the file handle is released
		if (aSlots[nDrive].bAttached && lstrcmpi(aSlots[nDrive].szFullPath,szFull) == 0)
		{
			DetachLocked(nDrive);
		}
	}
	LeaveCriticalSection(&csDisk);

	// No image file, or an empty one: the drive is on the loop without a medium.
	// INITIALIZE on the HP-71B makes one, of the size the drive is set to.
	if (!GetFileAttributesEx(szFull,GetFileExInfoStandard,&fas))
	{
		DWORD dwError = GetLastError();

		if (dwError != ERROR_FILE_NOT_FOUND && dwError != ERROR_PATH_NOT_FOUND)
		{
			*pszWhy = RefusedWhy(IMGFILE_EDENIED,LIF_OK,NULL,0);
			FormatAnsiError(szErr,nErr,ImgFileError(IMGFILE_EDENIED));
			return FALSE;
		}
		bNoFile = TRUE;
	}
	else bNoFile = fas.nFileSizeLow == 0 && fas.nFileSizeHigh == 0;

	// Open image file; if file has the OS read-only attribute and user asked RW,
	// fall back to read-only (matching Emu71/DOS behavior for archive discs).
	pImg = bNoFile ? NULL : ImgFileOpen(&ImgFileWin32,szFull,szJournal,bEffectiveRO ? IMGFILE_RO : IMGFILE_RW,&imgErr);
	if (pImg == NULL && !bNoFile && !bEffectiveRO && imgErr == IMGFILE_EDENIED)
	{
		dwAttrs = GetFileAttributes(szFull);
		if (dwAttrs != INVALID_FILE_ATTRIBUTES && (dwAttrs & FILE_ATTRIBUTE_READONLY) != 0)
		{
			bEffectiveRO = TRUE;
			pImg = ImgFileOpen(&ImgFileWin32,szFull,szJournal,IMGFILE_RO,&imgErr);
		}
	}
	if (pImg == NULL && !bNoFile)
	{
		*pszWhy = RefusedWhy(imgErr,LIF_OK,NULL,0);
		FormatAnsiError(szErr,nErr,ImgFileError(imgErr));
		return FALSE;
	}

	if (pImg == NULL)						// on the loop without a medium: the HP-71B is told the size, and makes one with INITIALIZE
	{
		dwCapacity = dwDefaultSectors;
	}
	else
	{
		// Validate the LIF header and directory before exposing the image to the HP-71B
		lifRc = CheckImage(pImg,&sInfo,szCut,&nCut);
		// One file cut off is made good only on an image that can be written, and
		// another disk's journal beside it must not stand in the way of that
		if (lifRc == LIF_BAD_DIRECTORY && nCut == 1 && !bEffectiveRO && ImgFileForeign(pImg))
		{
			nKept = ImgFileKeepJournal(pImg);
			if (nKept != 0) lifRc = CheckImage(pImg,&sInfo,szCut,&nCut);
		}
		if (lifRc == LIF_OK)
		{
			dwCapacity = sInfo.mediumSectors;
			if (dwCapacity < ImgFileSectors(pImg)) dwCapacity = ImgFileSectors(pImg);
		}
		else if (lifRc == LIF_BLANK)
		{
			// a blank image: INITIALIZE makes a volume on it, of the size the drive is set to
			dwCapacity = ImgFileSectors(pImg);
			if (dwDefaultSectors > dwCapacity) dwCapacity = dwDefaultSectors;
			else dwCapacity = LifStandardSectors(dwCapacity);
		}
		else
		{
			char szDetail[256];

			if (lifRc == LIF_BAD_DIRECTORY)
			{
				sprintf(szDetail,"%s (entry #%lu \"%s\").",
						LifErrorText(lifRc,sInfo.fault),
						(unsigned long) sInfo.errorIndex,
						sInfo.errorName);
			}
			else
			{
				sprintf(szDetail,"%s.",LifErrorText(lifRc,sInfo.fault));
			}
			ImgFileClose(pImg);
			*pszWhy = RefusedWhy(IMGFILE_OK,lifRc,&sInfo,nCut);
			FormatAnsiError(szErr,nErr,szDetail);
			return FALSE;
		}
		ImgFileSetMaxSectors(pImg,dwCapacity);	// the HP-71B can write every sector of the medium, and no other
	}

	EnterCriticalSection(&csDisk);
	{
		DISKSLOT *pSlot = &aSlots[nDrive];

		if (pSlot->pDrive == NULL)
		{
			HPILDRIVE_TRACE trace = GetEnvironmentVariable(_T("EMU71_DISK_TRACE"),NULL,0) ? DiskTrace : NULL;
			pSlot->pDrive = HpilDriveCreate(aszDriveIds[nDrive],2,&pSlot->sMedia,0,
										   trace,(void *) (ULONG_PTR) nDrive);
			if (pSlot->pDrive == NULL)
			{
				LeaveCriticalSection(&csDisk);
				if (pImg != NULL) ImgFileClose(pImg);
				FormatAnsiError(szErr,nErr,"Could not allocate the HP-IL drive.");
				return FALSE;
			}
		}
		if (pSlot->pImg != NULL) ImgFileClose(pSlot->pImg);
		pSlot->pImg = pImg;
		pSlot->bReadOnly = bEffectiveRO;
		pSlot->dwDefaultSectors = dwDefaultSectors;
		ShortenToEmuDir(szFull,pSlot->szDisplayPath);
		lstrcpyn(pSlot->szFullPath,szFull,ARRAYSIZEOF(pSlot->szFullPath));
		lstrcpyn(pSlot->szJournalPath,szJournal,ARRAYSIZEOF(pSlot->szJournalPath));
		pSlot->szNews[0] = 0;				// what was to be told of the image that was here
		if (pImg != NULL && !bEffectiveRO && ImgFileForeign(pImg)) nKept = ImgFileKeepJournal(pImg);
		if (nKept != 0) TellKept(pSlot,szFull,nKept);
		// with the journal of another disk still beside it, the image can only be read
		SetSlotMedia(pSlot,dwCapacity,pImg != NULL,!bEffectiveRO && (pImg == NULL || !ImgFileForeign(pImg)));
		HpilDriveSetMedia(pSlot->pDrive,&pSlot->sMedia);
		InterlockedExchange(&pSlot->bAttached,TRUE);
		pSlot->szRefused[0] = 0;
		if (szCut[0] != 0)
		{
			char szFile[32];

			sprintf(szFile,"%s on disk image ",szCut);
			SetNews(pSlot,szFile,szFull," was not completely written. ","The missing part is blank; ","the other files are unchanged.");
		}
		if (pImg == NULL || !ImgFileForeign(pImg)) pSlot->szForeign[0] = 0;
		else if (bPersist || lstrcmpi(pSlot->szForeign,szFull) != 0)
		{
			lstrcpyn(pSlot->szForeign,szFull,ARRAYSIZEOF(pSlot->szForeign));
			SetNews(pSlot,"The .journal file beside disk image ",szFull," belongs to another disk or to an older or newer copy. ",
					"It was not used and is kept. ","The disk can only be read. To write to it, first move the .journal file to another folder.");
		}
		if (bPersist) SaveDriveSettings(nDrive);
	}
	LeaveCriticalSection(&csDisk);
	return TRUE;
}

BOOL HpilDiskAttach(UINT nDrive,LPCTSTR szPath,BOOL bReadOnly,DWORD dwDefaultSectors,LPTSTR szErr,UINT nErr)
{
	LPCSTR szWhy;

	return AttachInternal(nDrive,szPath,bReadOnly,dwDefaultSectors,TRUE,szErr,nErr,&szWhy);
}

BOOL HpilDiskCreate(UINT nDrive,LPCTSTR szPath,DWORD dwSectors,LPCSTR szLabel,BOOL bBlank,LPTSTR szErr,UINT nErr)
{
	TCHAR szFull[MAX_PATH];
#if defined(EMUPLUS_PORT_WEB) || defined(EMUPLUS_PORT_ANDROID)
	TCHAR szTmp[MAX_PATH + 16];
	UINT attempt;
#else
	OUTPUTFILE out;
#endif
	TCHAR szJournal[MAX_PATH + 16];
	uint32_t dirSectors, physSectors;
	uint8_t *buf;
	uint8_t date[6];
	HANDLE hFile;
	LPCSTR szWhy;
	DWORD dwWritten = 0, dwTotal;
	BOOL bOk = FALSE;

	if (szErr != NULL && nErr > 0) szErr[0] = 0;
	if (nDrive >= HPIL_DISK_DRIVES || szPath == NULL || szPath[0] == 0)
	{
		FormatAnsiError(szErr,nErr,"No image filename specified.");
		return FALSE;
	}
	if (dwSectors < 4 || dwSectors > LIF_MAX_SECTORS)
	{
		FormatAnsiError(szErr,nErr,"Invalid disc size (must be between 4 and 65536 sectors).");
		return FALSE;
	}

	DiskOnce();
	HpilDiskFullPath(szPath,szFull);
	MakeJournalPath(szFull,szJournal);

	// Detach first if overwriting the image currently attached to this drive
	EnterCriticalSection(&csDisk);
	{
		UINT other = 1u - nDrive;
		if (aSlots[other].bAttached && lstrcmpi(aSlots[other].szFullPath,szFull) == 0)
		{
			LeaveCriticalSection(&csDisk);
			FormatAnsiError(szErr,nErr,"That image file is currently attached to the other drive.");
			return FALSE;
		}
		if (aSlots[nDrive].bAttached && lstrcmpi(aSlots[nDrive].szFullPath,szFull) == 0)
		{
			DetachLocked(nDrive);
		}
	}
	LeaveCriticalSection(&csDisk);

	if (bBlank)
	{
		physSectors = (dwSectors < 128u) ? dwSectors : 128u;
		buf = (uint8_t *) malloc((size_t) physSectors * LIF_SECTOR);
		if (buf == NULL)
		{
			FormatAnsiError(szErr,nErr,"Out of memory creating image.");
			return FALSE;
		}
		memset(buf,0xFF,(size_t) physSectors * LIF_SECTOR);
	}
	else
	{
		dirSectors = LifDefaultDirSectors(dwSectors);
		physSectors = 2u + dirSectors + 1u;
		if (physSectors > dwSectors) physSectors = dwSectors;
		buf = (uint8_t *) malloc((size_t) physSectors * LIF_SECTOR);
		if (buf == NULL)
		{
			FormatAnsiError(szErr,nErr,"Out of memory creating image.");
			return FALSE;
		}
		FillCurrentBcdDate(date);
		if (LifCreate(buf,physSectors,dwSectors,dirSectors,szLabel,date) != LIF_OK)
		{
			free(buf);
			FormatAnsiError(szErr,nErr,"Failed to initialize LIF volume header.");
			return FALSE;
		}
	}

	// Atomic create: write temp file, flush, replace target, clean stale journal
	dwTotal = physSectors * LIF_SECTOR;
#if defined(EMUPLUS_PORT_WEB) || defined(EMUPLUS_PORT_ANDROID)
	for (attempt = 0; attempt < 100; ++attempt)
	{
		wsprintf(szTmp,_T("%s.tmp%02u"),szFull,attempt);
		hFile = CreateFile(szTmp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
		if (hFile != INVALID_HANDLE_VALUE) break;
	}
	if (hFile != INVALID_HANDLE_VALUE)
	{
		bOk = WriteFile(hFile,buf,dwTotal,&dwWritten,NULL) && dwWritten == dwTotal && FlushFileBuffers(hFile);
		if (!CloseHandle(hFile)) bOk = FALSE;
		if (bOk) bOk = MoveFileEx(szTmp,szFull,MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
		if (!bOk) DeleteFile(szTmp);
	}
#else
	hFile = BeginOutput(&out,szFull);
	if (hFile != INVALID_HANDLE_VALUE)
	{
		bOk = WriteFile(hFile,buf,dwTotal,&dwWritten,NULL) && dwWritten == dwTotal;
		bOk = FinishOutput(&out,hFile,bOk);
	}
#endif
	free(buf);
	if (!bOk)
	{
		FormatAnsiError(szErr,nErr,"Could not save the new image file.");
		return FALSE;
	}
	DeleteFile(szJournal);

	return AttachInternal(nDrive,szFull,FALSE,dwSectors,TRUE,szErr,nErr,&szWhy);
}

VOID HpilDiskDetach(UINT nDrive)
{
	if (nDrive >= HPIL_DISK_DRIVES) return;
	DiskOnce();
	EnterCriticalSection(&csDisk);
	{
		DetachLocked(nDrive);
		SaveDriveSettings(nDrive);
	}
	LeaveCriticalSection(&csDisk);
	return;
}

BOOL HpilDiskSetDefaultSize(UINT nDrive,DWORD dwSectors)
{
	if (nDrive >= HPIL_DISK_DRIVES || dwSectors < 4 || dwSectors > LIF_MAX_SECTORS) return FALSE;
	DiskOnce();
	EnterCriticalSection(&csDisk);
	{
		aSlots[nDrive].dwDefaultSectors = dwSectors;
		SaveDriveSettings(nDrive);
	}
	LeaveCriticalSection(&csDisk);
	return TRUE;
}

BOOL HpilDiskGetStatus(UINT nDrive,BOOL *pbAttached,BOOL *pbReadOnly,DWORD *pdwSectors,LPTSTR szPath,UINT nPath,LIFINFO *pInfo)
{
	BOOL bAttached;

	if (nDrive >= HPIL_DISK_DRIVES) return FALSE;
	DiskOnce();
	EnterCriticalSection(&csDisk);
	{
		DISKSLOT *pSlot = &aSlots[nDrive];

		bAttached = pSlot->bAttached;
		if (pbAttached != NULL) *pbAttached = bAttached;
		if (pbReadOnly != NULL) *pbReadOnly = pSlot->bReadOnly;
		if (pdwSectors != NULL) *pdwSectors = bAttached ? pSlot->sMedia.sectors : pSlot->dwDefaultSectors;
		if (szPath != NULL && nPath > 0) lstrcpyn(szPath,pSlot->szDisplayPath,(INT) nPath);
		if (pInfo != NULL)
		{
			if (bAttached && pSlot->pImg != NULL)
				LifCheck(ImgFileData(pSlot->pImg),ImgFileSectors(pSlot->pImg),pInfo);
			else
				ZeroMemory(pInfo,sizeof(*pInfo));
		}
	}
	LeaveCriticalSection(&csDisk);
	return bAttached;
}

// TRUE when the drive has this image file: the path as it is, or as it is from
// the directory of the emulator
BOOL HpilDiskHasFile(UINT nDrive,LPCTSTR szPath)
{
	TCHAR szFull[MAX_PATH];
	BOOL bHas;

	if (nDrive >= HPIL_DISK_DRIVES || szPath == NULL || szPath[0] == 0) return FALSE;
	DiskOnce();
	HpilDiskFullPath(szPath,szFull);
	EnterCriticalSection(&csDisk);
	bHas = aSlots[nDrive].bAttached && lstrcmpi(aSlots[nDrive].szFullPath,szFull) == 0;
	LeaveCriticalSection(&csDisk);
	return bHas;
}

// TRUE when there is a medium in the drive
BOOL HpilDiskHasMedium(UINT nDrive)
{
	BOOL bHas;

	if (nDrive >= HPIL_DISK_DRIVES) return FALSE;
	DiskOnce();
	EnterCriticalSection(&csDisk);
	bHas = aSlots[nDrive].bAttached && aSlots[nDrive].pImg != NULL;
	LeaveCriticalSection(&csDisk);
	return bHas;
}

// The size of the medium the drive makes when the calculator initializes it
DWORD HpilDiskDefaultSize(UINT nDrive)
{
	DWORD dwSectors;

	if (nDrive >= HPIL_DISK_DRIVES) return 0;
	DiskOnce();
	EnterCriticalSection(&csDisk);
	dwSectors = aSlots[nDrive].dwDefaultSectors;
	LeaveCriticalSection(&csDisk);
	return dwSectors;
}

//################
//#
//#    HP-IL loop integration
//#
//################

VOID HpilDiskInit(VOID)
{
	UINT i;

	DiskOnce();
	for (i = 0; i < HPIL_DISK_DRIVES; ++i)
	{
		TCHAR szPath[MAX_PATH];
		TCHAR szEnv[MAX_PATH];
		DWORD dwSectors;
		BOOL bRO;
		BOOL bFromEnv = FALSE;

		szPath[0] = 0;
		dwSectors = ClampSectors((DWORD) ReadSettingsInt(_T("HPILDrives"),aszDriveSizeKeys[i],(INT) adwDefaultSectors[i]),
								 adwDefaultSectors[i]);
		bRO = ReadSettingsInt(_T("HPILDrives"),aszDriveROKeys[i],0) != 0;

		if (GetEnvironmentVariable(aszDriveEnvSize[i],szEnv,ARRAYSIZEOF(szEnv)) > 0)
			dwSectors = ClampSectors((DWORD) _ttoi(szEnv),dwSectors);
		if (GetEnvironmentVariable(aszDriveEnvRO[i],szEnv,ARRAYSIZEOF(szEnv)) > 0)
			bRO = (_ttoi(szEnv) != 0);

		if (GetEnvironmentVariable(aszDriveEnvPath[i],szEnv,ARRAYSIZEOF(szEnv)) > 0)
		{
			lstrcpyn(szPath,szEnv,ARRAYSIZEOF(szPath));
			bFromEnv = TRUE;
		}
		else
		{
			ReadSettingsString(_T("HPILDrives"),aszDriveKeys[i],_T(""),szPath,ARRAYSIZEOF(szPath));
		}

		EnterCriticalSection(&csDisk);
		{
			aSlots[i].dwDefaultSectors = dwSectors;
			if (aSlots[i].pDrive != NULL) HpilDriveResetLoop(aSlots[i].pDrive);
		}
		LeaveCriticalSection(&csDisk);

		if (szPath[0] != 0)
		{
			TCHAR szErr[256];
			LPCSTR szWhy;

			if (!AttachInternal(i,szPath,bRO,dwSectors,FALSE,szErr,ARRAYSIZEOF(szErr),&szWhy))
			{
				TCHAR szFull[MAX_PATH];

				// told once while the program runs, not with each calculator that is opened
				HpilDiskFullPath(szPath,szFull);
				EnterCriticalSection(&csDisk);
				if (lstrcmpi(aSlots[i].szRefused,szFull) != 0)
				{
					lstrcpyn(aSlots[i].szRefused,szFull,ARRAYSIZEOF(aSlots[i].szRefused));
					aSlots[i].szNews[0] = 0;
					SetNews(&aSlots[i],"Disk image ",szFull," could not be opened: ",szWhy,". The file is kept as it is.");
				}
				LeaveCriticalSection(&csDisk);
				if (bFromEnv)
				{
					OutputDebugString(_T("HPILDISK: "));
					OutputDebugString(szErr);
					OutputDebugString(_T("\n"));
				}
			}
		}
	}
	return;
}

VOID HpilDiskFlushAll(VOID)
{
	UINT i;

	if (!bDiskInit) return;
	EnterCriticalSection(&csDisk);
	{
		for (i = 0; i < HPIL_DISK_DRIVES; ++i)
		{
			if (aSlots[i].pImg != NULL && !ImgFileReadOnly(aSlots[i].pImg))
				ImgFileCommit(aSlots[i].pImg);
		}
	}
	LeaveCriticalSection(&csDisk);
	return;
}

VOID HpilDiskShutdown(VOID)
{
	UINT i;

	if (!bDiskInit) return;
	EnterCriticalSection(&csDisk);
	{
		for (i = 0; i < HPIL_DISK_DRIVES; ++i)
		{
			if (aSlots[i].pImg != NULL)
			{
				ImgFileClose(aSlots[i].pImg);
				aSlots[i].pImg = NULL;
			}
			InterlockedExchange(&aSlots[i].bAttached,FALSE);
			ClearSlotMedia(&aSlots[i]);
			HpilDriveDestroy(aSlots[i].pDrive);
			aSlots[i].pDrive = NULL;
		}
	}
	LeaveCriticalSection(&csDisk);
	if (hDiskTrace != INVALID_HANDLE_VALUE)
	{
		CloseHandle(hDiskTrace);
		hDiskTrace = INVALID_HANDLE_VALUE;
	}
	return;
}

BOOL HpilDiskEnabled(UINT nDrive)
{
	// Dispatch rechecks attachment under the lock, which protects both
	// the device instance and its media. Ordering only needs a snapshot.
	return InterlockedCompareExchange(&aSlots[nDrive].bAttached,0,0) != 0;
}

static WORD DiskFrame(UINT nDrive,WORD wFrame)
{
	DISKSLOT *pSlot = &aSlots[nDrive];
	BOOL bCommit = (wFrame == 0x414 || wFrame == 0x404);	// DCL or SDC

	EnterCriticalSection(&csDisk);
	if (pSlot->bAttached)
	{
		wFrame = HpilDriveFrame(pSlot->pDrive,wFrame);
		if (bCommit && pSlot->pImg != NULL && !ImgFileReadOnly(pSlot->pImg))
			ImgFileCommit(pSlot->pImg);
	}
	LeaveCriticalSection(&csDisk);
	return wFrame;
}

WORD HpilDiskFrame1(WORD wFrame)
{
	return DiskFrame(0,wFrame);
}

WORD HpilDiskFrame2(WORD wFrame)
{
	return DiskFrame(1,wFrame);
}

#ifndef EMUPLUS_PORT
//################
//#
//#    HP-IL Drives Dialog
//#
//################

static INT SizeComboIndex(DWORD dwSectors)
{
	UINT i;

	for (i = 0; i < ARRAYSIZEOF(aSizeOpts); ++i)
		if (aSizeOpts[i].dwSectors == dwSectors) return (INT) i;
	return (INT) (ARRAYSIZEOF(aSizeOpts) - 1);
}

static DWORD SelectedSizeSectors(HWND hDlg,INT nComboId,DWORD dwFallback)
{
	INT sel = (INT) SendDlgItemMessage(hDlg,nComboId,CB_GETCURSEL,0,0);

	if (sel >= 0 && sel < (INT) ARRAYSIZEOF(aSizeOpts)) return aSizeOpts[sel].dwSectors;
	return dwFallback;
}

static BOOL BrowseForFile(HWND hDlg,BOOL bSave,LPCTSTR szFilter,LPCTSTR szDefExt,LPTSTR szOut,DWORD dwOut)
{
	OPENFILENAME ofn;

	ZeroMemory(&ofn,sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = hDlg;
	ofn.lpstrFilter = szFilter;
	ofn.lpstrDefExt = szDefExt;
	ofn.nFilterIndex = 1;
	ofn.lpstrFile = szOut;
	ofn.lpstrFile[0] = 0;
	ofn.nMaxFile = dwOut;
	ofn.lpstrInitialDir = szEmuDirectory[0] ? szEmuDirectory : NULL;
	ofn.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_NOCHANGEDIR
			  | (bSave ? (OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT) : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST));
	return bSave ? GetSaveFileName(&ofn) : GetOpenFileName(&ofn);
}

// Shows what there is to tell of the drives
VOID HpilDiskShowNews(HWND hOwner)
{
	TCHAR szText[HPIL_DISK_NEWS];
	UINT i;

	for (i = 0; i < HPIL_DISK_DRIVES; ++i)
		if (HpilDiskNews(i,szText,ARRAYSIZEOF(szText)))
			AppMessageBox(hOwner,szText,_T("HP-IL Drives"),MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
	return;
}

static IMGFILE *pImgOf(UINT nDrive)
{
	IMGFILE *pImg;

	EnterCriticalSection(&csDisk);
	pImg = aSlots[nDrive].pImg;
	LeaveCriticalSection(&csDisk);
	return pImg;
}

static VOID RefreshDriveRow(HWND hDlg,UINT nDrive)
{
	INT idPath   = (nDrive == 0) ? IDC_DRV1_PATH   : IDC_DRV2_PATH;
	INT idSize   = (nDrive == 0) ? IDC_DRV1_SIZE   : IDC_DRV2_SIZE;
	INT idRO     = (nDrive == 0) ? IDC_DRV1_RO     : IDC_DRV2_RO;
	INT idDetach = (nDrive == 0) ? IDC_DRV1_DETACH : IDC_DRV2_DETACH;
	INT idStatus = (nDrive == 0) ? IDC_DRV1_STATUS : IDC_DRV2_STATUS;

	BOOL bAttached = FALSE, bRO = FALSE;
	DWORD dwSectors = adwDefaultSectors[nDrive];
	TCHAR szPath[MAX_PATH];
	TCHAR szStatus[256];
	LIFINFO sInfo;

	szPath[0] = 0;
	HpilDiskGetStatus(nDrive,&bAttached,&bRO,&dwSectors,szPath,ARRAYSIZEOF(szPath),&sInfo);

	SetDlgItemText(hDlg,idPath,szPath);
	CheckDlgButton(hDlg,idRO,bRO ? BST_CHECKED : BST_UNCHECKED);
	SendDlgItemMessage(hDlg,idSize,CB_SETCURSEL,(WPARAM) SizeComboIndex(aSlots[nDrive].dwDefaultSectors),0);
	EnableWindow(GetDlgItem(hDlg,idDetach),bAttached);

	if (!bAttached)
	{
		lstrcpyn(szStatus,_T("Not attached"),ARRAYSIZEOF(szStatus));
	}
	else if (pImgOf(nDrive) == NULL)		// on the loop without a medium
	{
		wsprintf(szStatus,_T("No image file yet: INITIALIZE on the HP-71B makes one%s of %lu KB"),
				 bRO ? _T(", read-only,") : _T(""),
				 (unsigned long) (aSlots[nDrive].dwDefaultSectors / 4u));
	}
	else if (sInfo.result == LIF_BLANK)
	{
		wsprintf(szStatus,_T("Blank %s(%lu KB) - ready for INITIALIZE"),
				 bRO ? _T("read-only ") : _T(""),
				 (unsigned long) (dwSectors / 4u));
	}
	else
	{
		TCHAR szLabel[16];
		FormatAnsiError(szLabel,ARRAYSIZEOF(szLabel),sInfo.label);
		wsprintf(szStatus,_T("LIF%s: %lu KB, %lu files, %lu KB free (label \"%s\")"),
				 bRO ? _T(" (RO)") : _T(""),
				 (unsigned long) (dwSectors / 4u),
				 (unsigned long) sInfo.files,
				 (unsigned long) (sInfo.free / 4u),
				 szLabel);
	}
	SetDlgItemText(hDlg,idStatus,szStatus);
	return;
}


static VOID OnDriveAttachClick(HWND hDlg,UINT nDrive)
{
	static CONST TCHAR szFilter[] =
		_T("LIF Disc Images (*.lif;*.dat;*.img)\0*.lif;*.dat;*.img\0")
		_T("All Files (*.*)\0*.*\0");
	INT idSize = (nDrive == 0) ? IDC_DRV1_SIZE : IDC_DRV2_SIZE;
	INT idRO   = (nDrive == 0) ? IDC_DRV1_RO   : IDC_DRV2_RO;
	TCHAR szFile[MAX_PATH];
	TCHAR szErr[256];
	BOOL bRO;
	DWORD dwSize;

	if (!BrowseForFile(hDlg,FALSE,szFilter,_T("lif"),szFile,ARRAYSIZEOF(szFile))) return;
	bRO = (IsDlgButtonChecked(hDlg,idRO) == BST_CHECKED);
	dwSize = SelectedSizeSectors(hDlg,idSize,adwDefaultSectors[nDrive]);
	if (!HpilDiskAttach(nDrive,szFile,bRO,dwSize,szErr,ARRAYSIZEOF(szErr)))
	{
		AppMessageBox(hDlg,szErr,_T("HP-IL Drives"),MB_OK | MB_ICONEXCLAMATION);
	}
	RefreshDriveRow(hDlg,nDrive);
	HpilDiskShowNews(hDlg);
	return;
}

static VOID OnDriveCreateClick(HWND hDlg,UINT nDrive)
{
	static CONST TCHAR szFilter[] =
		_T("LIF Disc Images (*.lif;*.dat)\0*.lif;*.dat\0")
		_T("All Files (*.*)\0*.*\0");
	INT idSize = (nDrive == 0) ? IDC_DRV1_SIZE : IDC_DRV2_SIZE;
	TCHAR szFile[MAX_PATH];
	TCHAR szErr[256];
	DWORD dwSize;

	if (!BrowseForFile(hDlg,TRUE,szFilter,_T("lif"),szFile,ARRAYSIZEOF(szFile))) return;
	dwSize = SelectedSizeSectors(hDlg,idSize,adwDefaultSectors[nDrive]);
	if (!HpilDiskCreate(nDrive,szFile,dwSize,(nDrive == 0) ? "HDRIV1" : "HDRIV2",FALSE,szErr,ARRAYSIZEOF(szErr)))
	{
		AppMessageBox(hDlg,szErr,_T("HP-IL Drives"),MB_OK | MB_ICONEXCLAMATION);
	}
	RefreshDriveRow(hDlg,nDrive);
	return;
}

static VOID OnDriveReadOnlyClick(HWND hDlg,UINT nDrive)
{
	INT idSize = (nDrive == 0) ? IDC_DRV1_SIZE : IDC_DRV2_SIZE;
	INT idRO   = (nDrive == 0) ? IDC_DRV1_RO   : IDC_DRV2_RO;
	BOOL bAttached = FALSE;
	TCHAR szPath[MAX_PATH];
	TCHAR szErr[256];

	szPath[0] = 0;
	HpilDiskGetStatus(nDrive,&bAttached,NULL,NULL,szPath,ARRAYSIZEOF(szPath),NULL);
	if (bAttached && szPath[0] != 0)
	{
		BOOL bRO = (IsDlgButtonChecked(hDlg,idRO) == BST_CHECKED);
		DWORD dwSize = SelectedSizeSectors(hDlg,idSize,adwDefaultSectors[nDrive]);
		if (!HpilDiskAttach(nDrive,szPath,bRO,dwSize,szErr,ARRAYSIZEOF(szErr)))
		{
			AppMessageBox(hDlg,szErr,_T("HP-IL Drives"),MB_OK | MB_ICONEXCLAMATION);
		}
		RefreshDriveRow(hDlg,nDrive);
		HpilDiskShowNews(hDlg);
	}
	return;
}


static INT_PTR CALLBACK HpilDrivesDlgProc(HWND hDlg,UINT message,WPARAM wParam,LPARAM lParam)
{
	UINT i;

	switch (message)
	{
	case WM_INITDIALOG:
		DiskOnce();
		for (i = 0; i < ARRAYSIZEOF(aSizeOpts); ++i)
		{
			SendDlgItemMessage(hDlg,IDC_DRV1_SIZE,CB_ADDSTRING,0,(LPARAM) aSizeOpts[i].szLabel);
			SendDlgItemMessage(hDlg,IDC_DRV2_SIZE,CB_ADDSTRING,0,(LPARAM) aSizeOpts[i].szLabel);
		}
		RefreshDriveRow(hDlg,0);
		RefreshDriveRow(hDlg,1);
		return TRUE;

	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case IDC_DRV1_ATTACH: OnDriveAttachClick(hDlg,0); return TRUE;
		case IDC_DRV1_CREATE: OnDriveCreateClick(hDlg,0); return TRUE;
		case IDC_DRV1_DETACH: HpilDiskDetach(0); RefreshDriveRow(hDlg,0); return TRUE;
		case IDC_DRV1_RO:     OnDriveReadOnlyClick(hDlg,0); return TRUE;
		case IDC_DRV1_SIZE:
			if (HIWORD(wParam) == CBN_SELENDOK)
				HpilDiskSetDefaultSize(0,SelectedSizeSectors(hDlg,IDC_DRV1_SIZE,LIF_SECTORS_16M));
			return TRUE;

		case IDC_DRV2_ATTACH: OnDriveAttachClick(hDlg,1); return TRUE;
		case IDC_DRV2_CREATE: OnDriveCreateClick(hDlg,1); return TRUE;
		case IDC_DRV2_DETACH: HpilDiskDetach(1); RefreshDriveRow(hDlg,1); return TRUE;
		case IDC_DRV2_RO:     OnDriveReadOnlyClick(hDlg,1); return TRUE;
		case IDC_DRV2_SIZE:
			if (HIWORD(wParam) == CBN_SELENDOK)
				HpilDiskSetDefaultSize(1,SelectedSizeSectors(hDlg,IDC_DRV2_SIZE,LIF_SECTORS_640K));
			return TRUE;

		case IDOK:
			HpilDiskFlushAll();
			EndDialog(hDlg,IDOK);
			return TRUE;
		case IDCANCEL:
			EndDialog(hDlg,IDCANCEL);
			return TRUE;
		}
		break;
	}
	return FALSE;
	UNREFERENCED_PARAMETER(lParam);
}

LRESULT OnEditHpilDrives(VOID)
{
	UINT nOldState = bDocumentAvail ? SwitchToState(SM_INVALID) : SM_INVALID;	// the calculator must not use the drives while they change

	if (DialogBox(hApp,MAKEINTRESOURCE(IDD_HPILDRIVES),hWnd,(DLGPROC) HpilDrivesDlgProc) == -1)
		AbortMessage(_T("HP-IL Drives Dialog Creation Error!"));
	if (bDocumentAvail) SwitchToState(nOldState);
	return 0;
}
#endif
