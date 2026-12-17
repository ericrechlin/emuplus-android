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
// the same operations as IMGFILEW.C, with POSIX calls. The images
// are files in the storage of the app; the Java side stages the pictures the
// user chooses there.

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/pch.h"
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

// The name is the one HPILDISK.C uses for "the file system of the host"
const IMGFILE_OPS ImgFileWin32 = { NULL,PosixOpen,PosixRead,PosixWrite,PosixFlush,PosixResize,PosixClose,PosixErase,PosixDupPath,PosixFreePath };
