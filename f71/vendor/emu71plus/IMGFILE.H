/*
 *   imgfile.h
 *
 *   This file is part of Emu71
 *
 *   An image file of a HP-IL drive inside Emu71+, and the journal
 *   that keeps it from being damaged
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#if !defined _IMGFILE_H
#define _IMGFILE_H

#include <stdint.h>
#include "LIF.H"

// The image is kept in memory and backed by a write-ahead journal file beside
// the image. Every sector write appends a CRC-32-protected 276-byte record to
// the journal and flushes it before acknowledging the write. The base image
// file is updated only during Commit (periodically, on format, on explicit
// commit, and on close), after which the base image is flushed and the journal
// is removed. If the emulator or host loses power at any point, reopening the
// image replays all complete, in-sequence journal records and discards any
// trailing torn record.
//
// Sparse/compact LIF images (e.g. 64 KB on disk for a 16 MB logical LIF
// volume) are supported directly: writing any sector below maxSectors extends
// the image cleanly, filling any skipped sectors with 0xFF, and crash recovery
// reproduces the exact same extension from the journal.
//
// The journal also has what the written sectors held before, and a sum over the
// whole image. When another disk or a copy that differs has got the name of the
// image since, the journal does not fit, not even after a commit that stopped: it
// is neither replayed nor removed, and the image is read-only while it is there.
// ImgFileKeepJournal renames it out of the way, so that the image can be written.
// Journals without marks (Emu71+ 1.20.5 and older) are replayed as they are, and
// those programs can read the new journals.

enum
{
	IMGFILE_OK = 0,
	IMGFILE_ENOENT,			// file does not exist
	IMGFILE_EDENIED,		// permission denied or sharing violation
	IMGFILE_ESIZE,			// not a whole number of 256-byte sectors, empty, or > 16 MB
	IMGFILE_EROFS,			// image is open read-only
	IMGFILE_ERANGE,			// sector out of bounds
	IMGFILE_EIO,			// I/O error on image or journal
	IMGFILE_ENOMEM,			// out of memory
	IMGFILE_EEXIST			// the name is taken
};

#define IMGFILE_RO		0
#define IMGFILE_RW		1
#define IMGFILE_CREATE	2

typedef struct IMGFILE_OPS
{
	void *os;
	int (*open)(void *os,const void *path,int mode,uint64_t *size,void **file);
	int (*read)(void *file,uint64_t pos,void *buf,uint32_t len);
	int (*write)(void *file,uint64_t pos,const void *buf,uint32_t len);
	int (*flush)(void *file);
	int (*resize)(void *file,uint64_t size);
	void (*close)(void *file);
	int (*erase)(void *os,const void *path);
	void *(*dupPath)(const void *path);			// a copy of a path, good until freePath
	void (*freePath)(void *path);
	// Renames path to path.old (number 1) or path.old<number>, never over a file
	// that exists: IMGFILE_EEXIST then. May be NULL: nothing is renamed.
	int (*keep)(void *os,const void *path,unsigned number);
} IMGFILE_OPS;

typedef struct IMGFILE IMGFILE;

// Opens the image at path, with the journal beside it: the path of the
// journal is copied, so it need not outlive the call. IMGFILE_CREATE makes an
// image that is not there, empty: it is no medium until it is formatted. A
// journal that is there is replayed; with IMGFILE_RW it is then committed and
// goes away, read-only it stays as it is.
extern IMGFILE *ImgFileOpen(const IMGFILE_OPS *ops,const void *path,const void *journal,int mode,int *error);

extern const uint8_t *ImgFileData(const IMGFILE *f);		// physical sectors in memory
extern uint32_t ImgFileSectors(const IMGFILE *f);			// physical sectors currently allocated
extern uint32_t ImgFileMaxSectors(const IMGFILE *f);		// logical capacity limit (<= LIF_MAX_SECTORS)
extern void ImgFileSetMaxSectors(IMGFILE *f,uint32_t maxSectors);
extern int ImgFileReadOnly(const IMGFILE *f);
extern int ImgFileForeign(const IMGFILE *f);					// 1 if the journal beside it is of another image
extern int ImgFileKeepJournal(IMGFILE *f);				// renames another image's journal: its number, 0 if not
extern uint32_t ImgFileReplayed(const IMGFILE *f);			// journal records replayed on open
extern int ImgFileTorn(const IMGFILE *f);					// 1 if journal had a trailing torn/corrupt record
extern const char *ImgFileError(int error);

// Read a sector: sectors in [physical .. maxSectors) return 0xFF
extern int ImgFileRead(const IMGFILE *f,uint32_t sector,uint8_t buf[LIF_SECTOR]);

// Write a sector (extends physical sectors up to maxSectors if needed)
extern int ImgFileWrite(IMGFILE *f,uint32_t sector,const uint8_t buf[LIF_SECTOR]);

// Format the image to initSectors blank (0xFF) physical sectors, setting logical
// maxSectors to maxSectors (initSectors <= maxSectors <= LIF_MAX_SECTORS)
extern int ImgFileFormat(IMGFILE *f,uint32_t initSectors,uint32_t maxSectors);

// Flush all journaled sectors to the base image and remove the journal
extern int ImgFileCommit(IMGFILE *f);

// Commit pending journaled writes and close the image
extern int ImgFileClose(IMGFILE *f);

// Win32 file ops (IMGFILEW.C)
extern const IMGFILE_OPS ImgFileWin32;

#endif
