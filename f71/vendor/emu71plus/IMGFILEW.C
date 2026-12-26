/*
 *   imgfilew.c
 *
 *   This file is part of Emu71
 *
 *   An image file of a HP-IL drive inside Emu71+: the file system
 *   of Windows for IMGFILE.C
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#include "pch.h"
#include "IMGFILE.H"

// A file that cannot be opened: there is none, or it is not ours to open
static int Denied(DWORD error)
{
	return (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) ? IMGFILE_ENOENT : IMGFILE_EDENIED;
}

static int WinOpen(void *os,const void *path,int mode,uint64_t *size,void **file)
{
	DWORD access, share, disposition;
	LARGE_INTEGER length;
	HANDLE h;

	UNREFERENCED_PARAMETER(os);
	access = (mode == IMGFILE_RO) ? GENERIC_READ : (GENERIC_READ | GENERIC_WRITE);
	// an image that is written to is open for reading elsewhere only, so
	// that no other program writes to it while the journal is at work
	share = (mode == IMGFILE_RO) ? (FILE_SHARE_READ | FILE_SHARE_WRITE) : FILE_SHARE_READ;
	disposition = (mode == IMGFILE_CREATE) ? OPEN_ALWAYS : OPEN_EXISTING;
	h = CreateFile((LPCTSTR) path,access,share,NULL,disposition,FILE_ATTRIBUTE_NORMAL,NULL);
	if (h == INVALID_HANDLE_VALUE) return Denied(GetLastError());
	if (!GetFileSizeEx(h,&length))
	{
		CloseHandle(h);
		return IMGFILE_EIO;
	}
	*size = (uint64_t) length.QuadPart;
	*file = h;
	return IMGFILE_OK;
}

static int WinRead(void *file,uint64_t pos,void *buf,uint32_t len)
{
	LARGE_INTEGER at;
	DWORD done = 0;

	at.QuadPart = (LONGLONG) pos;
	if (!SetFilePointerEx((HANDLE) file,at,NULL,FILE_BEGIN)) return IMGFILE_EIO;
	while (len > 0)
	{
		if (!ReadFile((HANDLE) file,buf,len,&done,NULL) || done == 0) return IMGFILE_EIO;
		buf = (BYTE *) buf + done;
		len -= done;
	}
	return IMGFILE_OK;
}

static int WinWrite(void *file,uint64_t pos,const void *buf,uint32_t len)
{
	LARGE_INTEGER at;
	DWORD done = 0;

	at.QuadPart = (LONGLONG) pos;
	if (!SetFilePointerEx((HANDLE) file,at,NULL,FILE_BEGIN)) return IMGFILE_EIO;
	while (len > 0)
	{
		if (!WriteFile((HANDLE) file,buf,len,&done,NULL) || done == 0) return IMGFILE_EIO;
		buf = (CONST BYTE *) buf + done;
		len -= done;
	}
	return IMGFILE_OK;
}

static int WinFlush(void *file)
{
	return FlushFileBuffers((HANDLE) file) ? IMGFILE_OK : IMGFILE_EIO;
}

static int WinResize(void *file,uint64_t size)
{
	LARGE_INTEGER at;

	at.QuadPart = (LONGLONG) size;
	if (!SetFilePointerEx((HANDLE) file,at,NULL,FILE_BEGIN)) return IMGFILE_EIO;
	return SetEndOfFile((HANDLE) file) ? IMGFILE_OK : IMGFILE_EIO;
}

static void WinClose(void *file)
{
	CloseHandle((HANDLE) file);
	return;
}

static int WinErase(void *os,const void *path)
{
	UNREFERENCED_PARAMETER(os);
	if (DeleteFile((LPCTSTR) path)) return IMGFILE_OK;
	return GetLastError() == ERROR_FILE_NOT_FOUND ? IMGFILE_OK : IMGFILE_EIO;
}

static int WinKeep(void *os,const void *path,unsigned number)
{
	size_t n = (size_t) lstrlen((LPCTSTR) path) + 16;
	TCHAR *to = (TCHAR *) malloc(n * sizeof(TCHAR));
	int rc = IMGFILE_OK;

	UNREFERENCED_PARAMETER(os);
	if (to == NULL) return IMGFILE_ENOMEM;
	lstrcpy(to,(LPCTSTR) path);
	lstrcat(to,_T(".old"));
	if (number > 1) wsprintf(to + lstrlen(to),_T("%u"),number);
	// without MOVEFILE_REPLACE_EXISTING: what is there under that name stays
	if (!MoveFileEx((LPCTSTR) path,to,0))
		rc = GetFileAttributes(to) != INVALID_FILE_ATTRIBUTES ? IMGFILE_EEXIST : IMGFILE_EIO;
	free(to);
	return rc;
}

static void *WinDupPath(const void *path)
{
	size_t n = ((size_t) lstrlen((LPCTSTR) path) + 1) * sizeof(TCHAR);
	void *copy = malloc(n);

	if (copy != NULL) CopyMemory(copy,path,n);
	return copy;
}

static void WinFreePath(void *path)
{
	free(path);
	return;
}

const IMGFILE_OPS ImgFileWin32 = { NULL,WinOpen,WinRead,WinWrite,WinFlush,WinResize,WinClose,WinErase,WinDupPath,WinFreePath,WinKeep };
