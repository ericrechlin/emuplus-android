/*
 *   imgfile.c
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

#include "IMGFILE.H"
#include <stdlib.h>
#include <string.h>

#define J_MAGIC			0x4C4A524Eu			// "LJRN"
#define J_VERSION		1u
#define J_SECTOR		1u					// payload: one 256-byte sector
#define J_FORMAT		2u					// format to sector count (all 0xFF)
#define J_DATA			16u
#define J_CRC			(J_DATA + LIF_SECTOR)
#define J_RECORD		(J_CRC + 4u)		// 276 bytes
#define J_COMMIT		256u				// commit to base image every 256 records, including rewrites
#define J_MAX_BYTES		(32u * 1024u * 1024u)

#define CHUNK			(1u << 20)

struct IMGFILE
{
	const IMGFILE_OPS *ops;
	void *journalPath;						// a copy: the journal is made at the first write
	void *image;
	void *journal;
	int writable;
	uint8_t *chunk;							// CHUNK bytes for the commits, NULL when read only
	uint8_t *data;							// physical sectors in memory
	uint32_t sectors;						// physical sectors in memory
	uint32_t allocSectors;					// capacity of data buffer in sectors
	uint32_t maxSectors;					// logical medium limit (<= LIF_MAX_SECTORS)
	uint32_t fileSectors;					// physical sectors on base image file
	uint8_t held[LIF_MAX_SECTORS / 8];		// dirty sectors awaiting commit to base image
	uint32_t heldCount;
	uint32_t records;
	uint32_t replayed;
	int torn;
	enum { JOURNAL_OK, APPEND_FAILED, REPLAY_FAILED } journalError;
	uint64_t end;
};

//################
//#
//#    The records
//#
//################

static uint32_t Crc32(const uint8_t *p,unsigned n)
{
	uint32_t crc = 0xFFFFFFFFu;
	unsigned i, k;

	for (i = 0; i < n; ++i)
	{
		crc ^= p[i];
		for (k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return crc ^ 0xFFFFFFFFu;
}

static void Encode(uint8_t rec[J_RECORD],uint8_t type,uint32_t sector,uint32_t seq,const uint8_t *data)
{
	memset(rec,0,J_RECORD);
	LifPut(rec,4,J_MAGIC);
	rec[4] = J_VERSION;
	rec[5] = type;
	LifPut(rec + 8,4,seq);
	LifPut(rec + 12,4,sector);
	if (data != NULL) memcpy(rec + J_DATA,data,LIF_SECTOR);
	LifPut(rec + J_CRC,4,Crc32(rec,J_CRC));
	return;
}

static int Decode(const uint8_t *rec,uint32_t seq,uint32_t *sector,const uint8_t **data)
{
	if (LifGet(rec,4) != J_MAGIC || rec[4] != J_VERSION) return 0;
	if (rec[5] != J_SECTOR && rec[5] != J_FORMAT) return 0;
	if (LifGet(rec + 8,4) != seq) return 0;
	if (LifGet(rec + J_CRC,4) != Crc32(rec,J_CRC)) return 0;
	*sector = LifGet(rec + 12,4);
	if (rec[5] == J_SECTOR && *sector >= LIF_MAX_SECTORS) return 0;
	if (rec[5] == J_FORMAT && (*sector == 0 || *sector > LIF_MAX_SECTORS)) return 0;
	*data = rec + J_DATA;
	return rec[5];
}

static void Hold(IMGFILE *f,uint32_t sector)
{
	uint8_t bit = (uint8_t) (1u << (sector & 7u));

	if ((f->held[sector >> 3] & bit) == 0) ++f->heldCount;
	f->held[sector >> 3] |= bit;
	return;
}

static void Release(IMGFILE *f,uint32_t sector)
{
	uint8_t bit = (uint8_t) (1u << (sector & 7u));

	if (f->held[sector >> 3] & bit) --f->heldCount;
	f->held[sector >> 3] &= (uint8_t) ~bit;
	return;
}

static int EnsureBuf(IMGFILE *f,uint32_t sectors)
{
	uint32_t target;
	uint8_t *data;

	if (sectors <= f->allocSectors) return 1;
	target = f->allocSectors ? f->allocSectors : 128u;
	while (target < sectors)
	{
		if (target >= LIF_MAX_SECTORS / 2u) { target = LIF_MAX_SECTORS; break; }
		target *= 2u;
	}
	if (target < sectors) target = sectors;
	if (target > LIF_MAX_SECTORS) target = LIF_MAX_SECTORS;
	data = (uint8_t *) realloc(f->data,(size_t) target * LIF_SECTOR);
	if (data == NULL) return 0;
	f->data = data;
	f->allocSectors = target;
	return 1;
}

static int Apply(IMGFILE *f,int type,uint32_t sector,const uint8_t *data)
{
	uint32_t s;

	if (type == (int) J_SECTOR)
	{
		if (sector >= f->sectors)
		{
			// the image grows: what lies between is blank, and goes to the file with the commit
			if (!EnsureBuf(f,sector + 1u)) return 0;
			memset(f->data + (size_t) f->sectors * LIF_SECTOR,0xFF,
				   (size_t) (sector + 1u - f->sectors) * LIF_SECTOR);
			f->sectors = sector + 1u;
		}
		memcpy(f->data + (size_t) sector * LIF_SECTOR,data,LIF_SECTOR);
		Hold(f,sector);
		return 1;
	}
	// a format: the medium is blank from now on, and has that many sectors
	if (!EnsureBuf(f,sector)) return 0;
	f->sectors = sector;
	memset(f->data,0xFF,(size_t) sector * LIF_SECTOR);
	memset(f->held,0,sizeof(f->held));
	f->heldCount = 0;
	for (s = 0; s < sector; ++s) Hold(f,s);
	return 1;
}

static int Replay(IMGFILE *f,const uint8_t *buf,uint64_t size)
{
	uint32_t sector;
	const uint8_t *data;
	int type;

	f->end = 0;
	f->records = 0;
	while (size - f->end >= J_RECORD)
	{
		type = Decode(buf + f->end,f->records + 1u,&sector,&data);
		if (type == 0) break;
		if (!Apply(f,type,sector,data)) return IMGFILE_ENOMEM;
		f->end += J_RECORD;
		++f->records;
	}
	return IMGFILE_OK;
}

//################
//#
//#    The files
//#
//################

static int ReadAll(const IMGFILE_OPS *ops,void *file,uint64_t size,uint8_t *buf)
{
	uint64_t pos = 0;

	while (pos < size)
	{
		uint32_t len = (uint32_t) ((size - pos > CHUNK) ? CHUNK : (size - pos));
		int rc = ops->read(file,pos,buf + pos,len);

		if (rc != IMGFILE_OK) return rc;
		pos += len;
	}
	return IMGFILE_OK;
}

static int ReadJournal(IMGFILE *f,uint64_t size)
{
	uint8_t *buf;
	int rc;

	if (size == 0) return Replay(f,NULL,0);
	if (size > J_MAX_BYTES) return IMGFILE_EIO;
	buf = (uint8_t *) malloc((size_t) size);
	if (buf == NULL) return IMGFILE_ENOMEM;
	rc = ReadAll(f->ops,f->journal,size,buf);
	if (rc == IMGFILE_OK) rc = Replay(f,buf,size);
	free(buf);
	return rc;
}

static int JournalOpen(IMGFILE *f)
{
	uint64_t size;
	int rc;

	if (f->journal != NULL) return IMGFILE_OK;
	rc = f->ops->open(f->ops->os,f->journalPath,IMGFILE_CREATE,&size,&f->journal);
	if (rc == IMGFILE_OK) rc = ReadJournal(f,size);
	if (rc != IMGFILE_OK)
	{
		// Even a later Close must leave an incompletely replayed journal alone.
		f->journalError = REPLAY_FAILED;
		return rc;
	}
	if (size == 0) return IMGFILE_OK;

	if (f->end != size) rc = f->ops->resize(f->journal,f->end);
	if (rc == IMGFILE_OK) rc = f->ops->flush(f->journal);
	if (rc != IMGFILE_OK) f->journalError = APPEND_FAILED;
	return rc;
}

static int Append(IMGFILE *f,const uint8_t rec[J_RECORD])
{
	int rc;

	// A failed base commit can leave many batches in the journal. Never
	// acknowledge a record that would make the journal too large to read.
	if (f->end > J_MAX_BYTES - J_RECORD) return IMGFILE_EIO;
	rc = f->ops->write(f->journal,f->end,rec,J_RECORD);

	if (rc == IMGFILE_OK) rc = f->ops->flush(f->journal);
	if (rc != IMGFILE_OK)
	{
		f->journalError = APPEND_FAILED;
		return IMGFILE_EIO;
	}
	f->end += J_RECORD;
	++f->records;
	return IMGFILE_OK;
}

// Writes what the file does not have yet: whole runs of sectors at a time
static int WriteHeld(IMGFILE *f,uint32_t from,uint32_t to)
{
	uint32_t s = from, run, len;

	while (s < to)
	{
		if ((f->held[s >> 3] & (1u << (s & 7u))) == 0) { ++s; continue; }
		run = s;
		while (run < to && (f->held[run >> 3] & (1u << (run & 7u)))) ++run;
		while (s < run)
		{
			int rc;

			len = (run - s > CHUNK / LIF_SECTOR) ? CHUNK / LIF_SECTOR : (run - s);
			memcpy(f->chunk,f->data + (size_t) s * LIF_SECTOR,(size_t) len * LIF_SECTOR);
			rc = f->ops->write(f->image,(uint64_t) s * LIF_SECTOR,f->chunk,len * LIF_SECTOR);
			if (rc != IMGFILE_OK) return rc;
			while (len--) Release(f,s++);
		}
	}
	return IMGFILE_OK;
}

int ImgFileCommit(IMGFILE *f)
{
	uint32_t from;
	int rc;

	if (f == NULL) return IMGFILE_EIO;
	if (!f->writable) return IMGFILE_EROFS;
	if (f->journalError == REPLAY_FAILED) return IMGFILE_EIO;
	if (f->journal == NULL && f->heldCount == 0 && f->fileSectors == f->sectors) return IMGFILE_OK;

	if (f->fileSectors != f->sectors)
	{
		if (f->fileSectors < f->sectors)
		{
			// the image grew: what the file did not hold goes to it in one piece,
			// the blanks between and the sectors written. Written on past its end,
			// so that a stop on the way leaves a shorter file, never a wrong one
			from = f->fileSectors;
			while (from < f->sectors)
			{
				uint32_t len = (f->sectors - from > CHUNK / LIF_SECTOR) ? CHUNK / LIF_SECTOR : (f->sectors - from);

				memcpy(f->chunk,f->data + (size_t) from * LIF_SECTOR,(size_t) len * LIF_SECTOR);
				rc = f->ops->write(f->image,(uint64_t) from * LIF_SECTOR,f->chunk,len * LIF_SECTOR);
				if (rc != IMGFILE_OK) return rc;
				while (len--) Release(f,from++);
			}
			f->fileSectors = f->sectors;
		}
		else
		{
			// the image was made blank with fewer sectors: the rest is cut off
			rc = f->ops->resize(f->image,(uint64_t) f->sectors * LIF_SECTOR);
			if (rc != IMGFILE_OK) return rc;
			f->fileSectors = f->sectors;
		}
	}
	rc = WriteHeld(f,0,f->sectors);
	if (rc != IMGFILE_OK) return rc;		// the journal stays: it holds what is missing
	rc = f->ops->flush(f->image);
	if (rc != IMGFILE_OK) return rc;

	if (f->journal != NULL)
	{
		f->ops->close(f->journal);
		f->journal = NULL;
	}
	rc = f->ops->erase(f->ops->os,f->journalPath);
	if (rc != IMGFILE_OK) return rc;		// the image is complete; the journal will be read again, to no effect
	f->end = 0;
	f->records = 0;
	return IMGFILE_OK;
}

//################
//#
//#    The image
//#
//################

const char *ImgFileError(int error)
{
	switch (error)
	{
	case IMGFILE_OK:		return "no error";
	case IMGFILE_ENOENT:	return "file does not exist";
	case IMGFILE_EDENIED:	return "file cannot be opened (read-only or in use by another program)";
	case IMGFILE_ESIZE:		return "image size is invalid (must be a multiple of 256 bytes, up to 16 MB)";
	case IMGFILE_EROFS:		return "image is attached read-only";
	case IMGFILE_ERANGE:	return "sector address out of range";
	case IMGFILE_EIO:		return "I/O error reading or writing image or journal";
	case IMGFILE_ENOMEM:	return "out of memory";
	default:				return "unknown error";
	}
}

static IMGFILE *GiveUp(IMGFILE *f,void *file,int rc,int *error)
{
	if (file != NULL) f->ops->close(file);
	if (f != NULL)
	{
		if (f->journal != NULL) f->ops->close(f->journal);
		if (f->journalPath != NULL) f->ops->freePath(f->journalPath);
		if (f->chunk != NULL) free(f->chunk);
		if (f->data != NULL) free(f->data);
		free(f);
	}
	if (error != NULL) *error = rc;
	return NULL;
}

IMGFILE *ImgFileOpen(const IMGFILE_OPS *ops,const void *path,const void *journal,int mode,int *error)
{
	IMGFILE *f = (IMGFILE *) calloc(1,sizeof(*f));
	uint64_t size;
	uint32_t partial;
	int rc, writable = (mode != IMGFILE_RO);

	if (error != NULL) *error = IMGFILE_ENOMEM;
	if (f == NULL) return NULL;
	f->ops = ops;
	f->journalPath = ops->dupPath(journal);
	f->writable = writable;
	if (f->journalPath == NULL) return GiveUp(f,NULL,IMGFILE_ENOMEM,error);
	if (writable)
	{
		// Before a file is made or changed. Not on the stack: the linkers of
		// Visual C++ give a program 1 MB of it, as much as this buffer has.
		f->chunk = (uint8_t *) malloc(CHUNK);
		if (f->chunk == NULL) return GiveUp(f,NULL,IMGFILE_ENOMEM,error);
	}

	rc = ops->open(ops->os,path,mode,&size,&f->image);
	if (rc != IMGFILE_OK) return GiveUp(f,NULL,rc,error);

	partial = (uint32_t) (size % LIF_SECTOR);
	if (size == 0 && mode == IMGFILE_CREATE)
	{
		// a file just made: no medium until it is formatted
		f->sectors = f->fileSectors = f->maxSectors = 0;
	}
	else
	{
		if (size < LIF_SECTOR || size > (uint64_t) LIF_MAX_SECTORS * LIF_SECTOR)
			return GiveUp(f,f->image,IMGFILE_ESIZE,error);
		f->sectors = f->fileSectors = f->maxSectors = (uint32_t) (size / LIF_SECTOR);
		if (!EnsureBuf(f,f->sectors))
			return GiveUp(f,f->image,IMGFILE_ENOMEM,error);
		rc = ReadAll(ops,f->image,size - partial,f->data);
		if (rc != IMGFILE_OK) return GiveUp(f,f->image,rc,error);
	}

	// Replay any write-ahead journal left beside the image
	rc = ops->open(ops->os,journal,IMGFILE_RO,&size,&f->journal);
	if (rc == IMGFILE_OK)
	{
		rc = ReadJournal(f,size);
		if (rc != IMGFILE_OK) return GiveUp(f,f->image,rc,error);
		ops->close(f->journal);
		f->journal = NULL;
		f->replayed = f->records;
		f->torn = (f->end != size);

		// A short write while extending the base can leave part of a sector.
		// Only complete it if replay supplies that sector with a matching prefix.
		if (partial)
		{
			uint8_t tail[LIF_SECTOR];
			size_t pos = (size_t) f->fileSectors * LIF_SECTOR;

			if (f->sectors <= f->fileSectors) return GiveUp(f,f->image,IMGFILE_ESIZE,error);
			rc = ops->read(f->image,pos,tail,partial);
			if (rc != IMGFILE_OK) return GiveUp(f,f->image,rc,error);
			if (memcmp(tail,f->data + pos,partial) != 0) return GiveUp(f,f->image,IMGFILE_ESIZE,error);
		}

		if (writable)
		{
			// Commit recovered sectors to the base image and remove the journal
			ImgFileCommit(f);
		}
	}
	else if (rc != IMGFILE_ENOENT || partial)
	{
		return GiveUp(f,f->image,rc == IMGFILE_ENOENT ? IMGFILE_ESIZE : rc,error);
	}

	if (error != NULL) *error = IMGFILE_OK;
	return f;
}

const uint8_t *ImgFileData(const IMGFILE *f)
{
	return f->data;
}

uint32_t ImgFileSectors(const IMGFILE *f)
{
	return f->sectors;
}

uint32_t ImgFileMaxSectors(const IMGFILE *f)
{
	return f->maxSectors;
}

void ImgFileSetMaxSectors(IMGFILE *f,uint32_t maxSectors)
{
	if (maxSectors > LIF_MAX_SECTORS) maxSectors = LIF_MAX_SECTORS;
	if (maxSectors < f->sectors) maxSectors = f->sectors;
	f->maxSectors = maxSectors;
	return;
}

int ImgFileReadOnly(const IMGFILE *f)
{
	return !f->writable;
}

uint32_t ImgFileReplayed(const IMGFILE *f)
{
	return f->replayed;
}

int ImgFileTorn(const IMGFILE *f)
{
	return f->torn;
}

int ImgFileRead(const IMGFILE *f,uint32_t sector,uint8_t buf[LIF_SECTOR])
{
	if (sector >= f->maxSectors) return IMGFILE_ERANGE;
	if (sector >= f->sectors)
		memset(buf,0xFF,LIF_SECTOR);
	else
		memcpy(buf,f->data + (size_t) sector * LIF_SECTOR,LIF_SECTOR);
	return IMGFILE_OK;
}

int ImgFileWrite(IMGFILE *f,uint32_t sector,const uint8_t buf[LIF_SECTOR])
{
	uint8_t rec[J_RECORD];
	int rc;

	if (!f->writable) return IMGFILE_EROFS;
	if (f->journalError != JOURNAL_OK) return IMGFILE_EIO;
	if (sector >= f->maxSectors) return IMGFILE_ERANGE;
	if (!EnsureBuf(f,sector + 1u)) return IMGFILE_ENOMEM;

	rc = JournalOpen(f);
	if (rc != IMGFILE_OK) return rc;
	Encode(rec,J_SECTOR,sector,f->records + 1u,buf);
	rc = Append(f,rec);
	if (rc != IMGFILE_OK) return rc;

	Apply(f,J_SECTOR,sector,buf);
	if (f->records >= J_COMMIT) ImgFileCommit(f);
	return IMGFILE_OK;
}

int ImgFileFormat(IMGFILE *f,uint32_t initSectors,uint32_t maxSectors)
{
	uint8_t rec[J_RECORD];
	int rc;

	if (!f->writable) return IMGFILE_EROFS;
	if (f->journalError != JOURNAL_OK) return IMGFILE_EIO;
	if (initSectors == 0 || maxSectors == 0 || initSectors > maxSectors || maxSectors > LIF_MAX_SECTORS)
		return IMGFILE_ERANGE;
	if (!EnsureBuf(f,initSectors)) return IMGFILE_ENOMEM;

	rc = JournalOpen(f);
	if (rc != IMGFILE_OK) return rc;
	Encode(rec,J_FORMAT,initSectors,f->records + 1u,NULL);
	rc = Append(f,rec);
	if (rc != IMGFILE_OK) return rc;

	Apply(f,J_FORMAT,initSectors,NULL);
	f->maxSectors = maxSectors;
	ImgFileCommit(f);
	return IMGFILE_OK;
}

int ImgFileClose(IMGFILE *f)
{
	int rc = IMGFILE_OK;

	if (f == NULL) return IMGFILE_OK;
	if (f->writable) rc = ImgFileCommit(f);
	if (f->journal != NULL) f->ops->close(f->journal);
	if (f->image != NULL) f->ops->close(f->image);
	f->ops->freePath(f->journalPath);
	free(f->chunk);
	free(f->data);
	free(f);
	return rc;
}
