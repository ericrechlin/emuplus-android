/* Safe replacement of Windows files. GPL-2.0-or-later. */
#ifndef EMU_SAVEFILE_H
#define EMU_SAVEFILE_H

#if !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
// Claim a free name in the same folder. A file left by another save, or
// belonging to the user, must never be opened for writing or removed.
static HANDLE CreateSibling(LPCTSTR szFull, LPCTSTR pszName, LPTSTR szNew)
{
	UINT i;
	HANDLE h;

	if (!pszName || pszName - szFull + 9 >= MAX_PATH) return INVALID_HANDLE_VALUE;
	lstrcpy(szNew,szFull);
	for (i = 0; i < 100; ++i)
	{
		wsprintf(szNew + (pszName - szFull),_T("~hp%02u.tmp"),i);
		if (!lstrcmpi(szFull,szNew)) continue;
		h = CreateFile(szNew, GENERIC_READ|GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
		if (h != INVALID_HANDLE_VALUE) return h;
		if (GetLastError() != ERROR_FILE_EXISTS) break;
	}
	return INVALID_HANDLE_VALUE;
}
#endif

#if defined(_WIN32) && !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)
typedef struct
{
	TCHAR path[MAX_PATH], temporary[MAX_PATH];
	DWORD flags;
} OUTPUTFILE;

static __inline HANDLE BeginOutput(OUTPUTFILE *out,LPCTSTR name)
{
	LPTSTR part;
	DWORD n = GetFullPathName(name,MAX_PATH,out->path,&part);

	if (!n || n >= MAX_PATH) return INVALID_HANDLE_VALUE;
	out->flags = MOVEFILE_REPLACE_EXISTING;
	if (GetFileAttributes(out->path) == INVALID_FILE_ATTRIBUTES)
	{
		if (GetLastError() != ERROR_FILE_NOT_FOUND) return INVALID_HANDLE_VALUE;
		out->flags = 0;
	}
	return CreateSibling(out->path,part,out->temporary);
}

static __inline BOOL FinishOutput(OUTPUTFILE *out,HANDLE file,BOOL ok)
{
	if (ok && !FlushFileBuffers(file)) ok = FALSE;
	if (!CloseHandle(file)) ok = FALSE;
	if (ok && MoveFileEx(out->temporary,out->path,out->flags | MOVEFILE_WRITE_THROUGH)) return TRUE;
	DeleteFile(out->temporary);
	return FALSE;
}
#elif defined(EMUPLUS_PORT_WEB) || defined(EMUPLUS_PORT_ANDROID)
// The browser provides a temporary file and Android a document provider.
typedef int OUTPUTFILE;
#define BeginOutput(out,name) CreateFile(name,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,0,NULL)
#define FinishOutput(out,file,ok) (CloseHandle(file) && (ok))
#endif
#endif
