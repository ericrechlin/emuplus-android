// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

// The image file of an HP-IL drive (IMGFILE.C) on the file system of Android
// with the same operations as IMGFILEW.C, in POSIX calls. The images
// are files in the storage of the app; the Java side stages the pictures the
// user chooses there.

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pch.h"
#include "IMGFILE.H"

static int Denied(int error)
{
	return (error == ENOENT || error == ENOTDIR) ? IMGFILE_ENOENT : IMGFILE_EDENIED;
}

static int PosixOpen(void *os,const void *path,int mode,uint64_t *size,void **file)
{
	struct stat st;
	int flags = (mode == IMGFILE_RO) ? O_RDONLY : (mode == IMGFILE_CREATE ? O_RDWR | O_CREAT : O_RDWR);
	int fd;

	(void) os;
	fd = open((const char *) path,flags | O_CLOEXEC,0600);
	if (fd < 0) return Denied(errno);
	if (fstat(fd,&st) != 0)
	{
		close(fd);
		return IMGFILE_EIO;
	}
	*size = (uint64_t) st.st_size;
	*file = (void *) (intptr_t) (fd + 1);		// 0 is no file
	return IMGFILE_OK;
}

#define FD(file) ((int) ((intptr_t) (file) - 1))

static int PosixRead(void *file,uint64_t pos,void *buf,uint32_t len)
{
	while (len > 0)
	{
		ssize_t done = pread(FD(file),buf,len,(off_t) pos);

		if (done < 0 && errno == EINTR) continue;
		if (done <= 0) return IMGFILE_EIO;
		buf = (uint8_t *) buf + done;
		pos += (uint64_t) done;
		len -= (uint32_t) done;
	}
	return IMGFILE_OK;
}

static int PosixWrite(void *file,uint64_t pos,const void *buf,uint32_t len)
{
	while (len > 0)
	{
		ssize_t done = pwrite(FD(file),buf,len,(off_t) pos);

		if (done < 0 && errno == EINTR) continue;
		if (done <= 0) return IMGFILE_EIO;
		buf = (const uint8_t *) buf + done;
		pos += (uint64_t) done;
		len -= (uint32_t) done;
	}
	return IMGFILE_OK;
}

static int PosixFlush(void *file)
{
	return fsync(FD(file)) == 0 ? IMGFILE_OK : IMGFILE_EIO;
}

static int PosixResize(void *file,uint64_t size)
{
	return ftruncate(FD(file),(off_t) size) == 0 ? IMGFILE_OK : IMGFILE_EIO;
}

static void PosixClose(void *file)
{
	close(FD(file));
}

static int PosixErase(void *os,const void *path)
{
	(void) os;
	if (unlink((const char *) path) == 0 || errno == ENOENT) return IMGFILE_OK;
	return IMGFILE_EIO;
}

static void *PosixDupPath(const void *path)
{
	return strdup((const char *) path);
}

static void PosixFreePath(void *path)
{
	free(path);
}

// Puts a file aside as PATH.old, or PATH.old2, .old3 ... for a higher number.
// rename() replaces a file of that name without a word. So the name is taken first
// with an empty file of our own, which O_EXCL makes only where there is none, on
// every file system; then only that empty file can be replaced.
static int PosixKeep(void *os,const void *path,unsigned number)
{
	size_t size = strlen((const char *) path) + 16;
	char *kept = malloc(size);
	int result = IMGFILE_EIO, fd;

	(void) os;
	if (kept == NULL) return IMGFILE_ENOMEM;
	if (number > 1)
		snprintf(kept,size,"%s.old%u",(const char *) path,number);
	else
		snprintf(kept,size,"%s.old",(const char *) path);
	fd = open(kept,O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,0600);
	if (fd < 0)
		result = errno == EEXIST ? IMGFILE_EEXIST : IMGFILE_EIO;
	else
	{
		close(fd);
		if (rename((const char *) path,kept) == 0)
			result = IMGFILE_OK;
		else
			unlink(kept);							// the empty one
	}
	free(kept);
	return result;
}

// The name is the one HPILDISK.C uses for "the file system of the host"
const IMGFILE_OPS ImgFileWin32 = { NULL,PosixOpen,PosixRead,PosixWrite,PosixFlush,PosixResize,PosixClose,PosixErase,PosixDupPath,PosixFreePath,PosixKeep };
