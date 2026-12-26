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
#define J_MARK			6u					// two bytes: what the sector held before, or 0 in a journal of 1.20.5 and older
#define J_BEGUN			0xFFFFu				// as mark: the last record once more, the commit to the image has begun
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
	int foreign;							// the journal beside the image is not of this image
	int begun;								// the journal has a J_BEGUN
	uint8_t last[J_RECORD];					// the last record of the journal
	enum { JOURNAL_OK, APPEND_FAILED, REPLAY_FAILED } journalError;
	uint64_t end;
};

//################
//#
//#    The records
//#
//################

static uint32_t CrcMore(uint32_t crc,const uint8_t *p,unsigned n)
{
	unsigned i, k;

	for (i = 0; i < n; ++i)
	{
		crc ^= p[i];
		for (k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return crc;
}

static uint32_t Crc32(const uint8_t *p,unsigned n)
{
	return CrcMore(0xFFFFFFFFu,p,n) ^ 0xFFFFFFFFu;
}

// 1 to 0xFFFE from a checksum: never 0 and never J_BEGUN
static uint32_t Mark(uint32_t crc)
{
	crc = (crc ^ (crc >> 16)) & 0xFFFFu;
	return crc == 0 ? 1u : crc == J_BEGUN ? J_BEGUN - 1u : crc;
}

static void Encode(uint8_t rec[J_RECORD],uint8_t type,uint32_t sector,uint32_t seq,uint32_t mark,const uint8_t *data)
{
	memset(rec,0,J_RECORD);
	LifPut(rec,4,J_MAGIC);
	rec[4] = J_VERSION;
	rec[5] = type;
	LifPut(rec + J_MARK,2,mark);			// 1.20.5 and older do not look at it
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

//################
//#
//#    Is the journal of this image?
//#
//################

// A program that is stopped leaves the journal beside the image. By the time it is
// read, another disk or an older copy can have the name of the image. So a record has
// a mark of what its sector held before. While nothing of the journal is in the image,
// each of these sectors holds that. A commit that was stopped leaves some sectors with
// what is in the journal, and one with a part of it; the journal says so before
// (J_BEGUN), as otherwise an older copy could pass for such an image.

typedef struct
{
	const uint8_t *buf;						// the records
	uint32_t *head;							// for each sector 1 + its last record, 0 = none
	uint32_t *prev;							// for each record 1 + the one before it of the same sector
} RECORDS;

static const uint8_t *RecordData(const RECORDS *r,uint32_t n)
{
	return r->buf + (size_t) n * J_RECORD + J_DATA;
}

static int IsAll(const uint8_t *p,uint8_t value)
{
	unsigned i;

	for (i = 0; i < LIF_SECTOR; ++i)
		if (p[i] != value) return 0;
	return 1;
}

static int IsBlank(const uint8_t *p)
{
	return IsAll(p,0xFF);
}

// 1 if the journal has this for the sector, 2 if it only begins so
static int InRecords(const RECORDS *r,uint32_t sector,const uint8_t *p)
{
	uint32_t n;
	int found = 0;

	for (n = r->head[sector]; n != 0; n = r->prev[n - 1u])
	{
		const uint8_t *data = RecordData(r,n - 1u);

		if (memcmp(p,data,LIF_SECTOR) == 0) return 1;
		if (p[0] == data[0]) found = 2;
	}
	return found;
}

// What an image is before a format: up to its last sector that is not blank
static uint32_t ImageMark(const IMGFILE *f)
{
	uint32_t s, n = f->sectors, crc = 0xFFFFFFFFu;

	while (n > 0 && IsBlank(f->data + (size_t) (n - 1u) * LIF_SECTOR)) --n;
	for (s = 0; s < n; ++s) crc = CrcMore(crc,f->data + (size_t) s * LIF_SECTOR,LIF_SECTOR);
	return Mark(crc);
}

// The format at record 'at' was made on this image
static int FormatFits(const IMGFILE *f,const RECORDS *r,uint32_t at,int begun)
{
	uint32_t s, n, first = 0, crc = 0xFFFFFFFFu;
	int torn = 0;
	uint32_t mark = LifGet(r->buf + (size_t) at * J_RECORD + J_MARK,2);
	const uint8_t *p;

	if (begun && f->sectors > 0)
	{
		// the first sector is written before the others that the image had
		if (f->data[0] == 0xFF || InRecords(r,0,f->data)) return 1;
	}
	if (begun)
	{
		// what follows on the old end is blank or of the journal, or zeros (see JournalFits)
		first = f->sectors;
		while (first > 0)
		{
			int found;

			p = f->data + (size_t) (first - 1u) * LIF_SECTOR;
			found = (IsBlank(p) || IsAll(p,0)) ? 1 : InRecords(r,first - 1u,p);
			if (found == 0 || (found == 2 && torn++ != 0)) break;	// one half-written sector, as in JournalFits
			--first;
		}
	}
	else
	{
		first = f->sectors;
		for (n = 0; n < at; ++n)			// records before it can have made it longer
		{
			s = LifGet(r->buf + (size_t) n * J_RECORD + 12,4);
			if (s >= first) first = s + 1u;
		}
	}
	for (s = 0; ; ++s)
	{
		// the sectors as the records before the format left them
		if ((begun ? s >= first : 1) && Mark(crc) == mark)
		{
			uint32_t rest = s;

			if (begun) return 1;
			for (; rest < first; ++rest)
			{
				for (n = r->head[rest]; n != 0 && n - 1u >= at; n = r->prev[n - 1u]) { }
				p = n != 0 ? RecordData(r,n - 1u) : rest < f->sectors ? f->data + (size_t) rest * LIF_SECTOR : NULL;
				if (p != NULL && !IsBlank(p)) break;
			}
			if (rest == first) return 1;
		}
		if (s >= (begun ? f->sectors : first)) return 0;
		for (n = r->head[s]; n != 0 && n - 1u >= at; n = r->prev[n - 1u]) { }
		if (n != 0) crc = CrcMore(crc,RecordData(r,n - 1u),LIF_SECTOR);
		else if (s < f->sectors) crc = CrcMore(crc,f->data + (size_t) s * LIF_SECTOR,LIF_SECTOR);
		else for (n = 0; n < LIF_SECTOR; ++n) crc = CrcMore(crc,(const uint8_t *) "\xFF",1);
	}
}

// Before the records are put into the image in memory, which is as the file is now:
// 1 if they fit, 0 if not, -1 without memory
static int JournalFits(const IMGFILE *f,const uint8_t *buf,uint64_t size)
{
	RECORDS r;
	uint8_t blank[LIF_SECTOR];
	uint32_t n, count = 0, format, sector, blankMark;
	const uint8_t *data;
	int begun = 0, fits = 1, torn = 0, tornOld = 0, zeros = 0;

	format = 0xFFFFFFFFu;
	while (size - (uint64_t) count * J_RECORD >= J_RECORD)
	{
		const uint8_t *rec = buf + (size_t) count * J_RECORD;
		int type = Decode(rec,count + 1u,&sector,&data);

		if (type == 0) break;
		if (LifGet(rec + J_MARK,2) == J_BEGUN) begun = 1;
		else if (type == (int) J_FORMAT && format == 0xFFFFFFFFu) format = count;
		++count;
	}
	if (count == 0) return 1;

	r.buf = buf;
	r.head = (uint32_t *) calloc(LIF_MAX_SECTORS,sizeof(*r.head));
	r.prev = (uint32_t *) malloc((size_t) count * sizeof(*r.prev));
	if (r.head == NULL || r.prev == NULL)
	{
		free(r.head);
		free(r.prev);
		return -1;
	}
	for (n = 0; n < count; ++n)
	{
		if (buf[(size_t) n * J_RECORD + 5] != J_SECTOR) continue;
		sector = LifGet(buf + (size_t) n * J_RECORD + 12,4);
		r.prev[n] = r.head[sector];
		r.head[sector] = n + 1u;
	}

	memset(blank,0xFF,sizeof(blank));
	blankMark = Mark(Crc32(blank,LIF_SECTOR));
	for (n = 0; n < count && n < format && fits; ++n)
	{
		const uint8_t *rec = buf + (size_t) n * J_RECORD;
		uint32_t mark = LifGet(rec + J_MARK,2);
		const uint8_t *was;

		sector = LifGet(rec + 12,4);
		if (mark == 0 || mark == J_BEGUN || r.prev[n] != 0) continue;	// only the first record of a sector tells of the image
		was = sector < f->sectors ? f->data + (size_t) sector * LIF_SECTOR : blank;
		if (Mark(Crc32(was,LIF_SECTOR)) == mark) continue;
		if (begun)
		{
			// The commits write upwards and begin anew after a stop, so there is one
			// sector at most with a part of the new.
			// LIMIT: a copy that differs from the image in one such sector only is taken for it, and becomes it.
			int found = InRecords(&r,sector,was);

			if (found == 1) continue;
			if (found == 2 && torn++ == 0)
			{
				tornOld = (mark != blankMark);
				continue;
			}
			// The computer lost power while the image grew: the file can be longer
			// already, and what had not reached the disk reads as zeros.
			if (mark == blankMark && IsAll(was,0))
			{
				zeros = 1;
				continue;
			}
		}
		if (begun && format != 0xFFFFFFFFu && was[0] == 0xFF) continue;	// blank by the format after it
		fits = 0;
	}
	// The new part is written first. With zeros in it no older sector is half-written yet:
	// so another disk that is full of zeros is not taken for the image.
	if (zeros && tornOld) fits = 0;
	if (fits && format != 0xFFFFFFFFu && LifGet(buf + (size_t) format * J_RECORD + J_MARK,2) != 0)
		fits = FormatFits(f,&r,format,begun);
	free(r.head);
	free(r.prev);
	return fits;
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
		memcpy(f->last,buf + f->end,J_RECORD);
		if (LifGet(f->last + J_MARK,2) == J_BEGUN) f->begun = 1;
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

// check: the image in memory is as the file is, and the journal must be of it
static int ReadJournal(IMGFILE *f,uint64_t size,int check)
{
	uint8_t *buf;
	int rc;

	if (size == 0) return Replay(f,NULL,0);
	if (size > J_MAX_BYTES) return IMGFILE_EIO;
	buf = (uint8_t *) malloc((size_t) size);
	if (buf == NULL) return IMGFILE_ENOMEM;
	rc = ReadAll(f->ops,f->journal,size,buf);
	if (rc == IMGFILE_OK && check)
	{
		int fits = JournalFits(f,buf,size);

		if (fits < 0) rc = IMGFILE_ENOMEM;
		else if (fits == 0)
		{
			f->foreign = 1;
			free(buf);
			return IMGFILE_OK;
		}
	}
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
	if (rc == IMGFILE_OK) rc = ReadJournal(f,size,0);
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
	// The room of one record is left for Begin.
	if (f->end > J_MAX_BYTES - 2u * J_RECORD) return IMGFILE_EIO;
	rc = f->ops->write(f->journal,f->end,rec,J_RECORD);

	if (rc == IMGFILE_OK) rc = f->ops->flush(f->journal);
	if (rc != IMGFILE_OK)
	{
		f->journalError = APPEND_FAILED;
		return IMGFILE_EIO;
	}
	f->end += J_RECORD;
	++f->records;
	memcpy(f->last,rec,J_RECORD);
	return IMGFILE_OK;
}

// Before the image is written: the last record once more, with J_BEGUN. An older
// program takes it for what it is without that, the same sector again. When it
// cannot be written (a full disk), the image must not be written either: after a
// stop on the way its own journal would be taken for another one's.
static int Begin(IMGFILE *f)
{
	uint8_t rec[J_RECORD];
	int rc;

	if (f->records == 0 || f->begun) return IMGFILE_OK;
	if (f->journal == NULL) return IMGFILE_EIO;
	if (f->end > J_MAX_BYTES - J_RECORD) return IMGFILE_OK;	// so long only from 1.20.5 and older, without marks
	Encode(rec,f->last[5],LifGet(f->last + 12,4),f->records + 1u,J_BEGUN,f->last + J_DATA);
	rc = f->ops->write(f->journal,f->end,rec,J_RECORD);
	if (rc == IMGFILE_OK) rc = f->ops->flush(f->journal);
	if (rc != IMGFILE_OK) return rc;
	f->end += J_RECORD;
	++f->records;
	f->begun = 1;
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
	int rc, shorter = 0;

	if (f == NULL) return IMGFILE_EIO;
	if (!f->writable) return IMGFILE_EROFS;
	if (f->journalError == REPLAY_FAILED) return IMGFILE_EIO;
	if (f->journal == NULL && f->heldCount == 0 && f->fileSectors == f->sectors) return IMGFILE_OK;
	rc = Begin(f);
	if (rc != IMGFILE_OK) return rc;		// the journal holds everything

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
			// the image was made blank with fewer sectors: the rest is cut off, but not
			// before the first sector is new, so that JournalFits sees how far it came
			shorter = 1;
		}
	}
	rc = WriteHeld(f,0,f->sectors);
	if (rc != IMGFILE_OK) return rc;		// the journal stays: it holds what is missing
	if (shorter)
	{
		rc = f->ops->resize(f->image,(uint64_t) f->sectors * LIF_SECTOR);
		if (rc != IMGFILE_OK) return rc;
		f->fileSectors = f->sectors;
	}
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
	f->begun = 0;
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
	case IMGFILE_EEXIST:	return "the name is taken";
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
		rc = ReadJournal(f,size,1);
		if (rc != IMGFILE_OK) return GiveUp(f,f->image,rc,error);
		ops->close(f->journal);
		f->journal = NULL;
		f->replayed = f->records - (f->begun ? 1u : 0u);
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

		if (f->foreign)
		{
			// The journal stays as it is, and there is only one beside an image:
			// so this image is not written while it is there.
			f->writable = 0;
		}
		else if (writable)
		{
			// open for writing, for J_BEGUN
			if (f->records > 0 && JournalOpen(f) != IMGFILE_OK)
			{
				if (f->journal != NULL) ops->close(f->journal);
				f->journal = NULL;
				f->journalError = JOURNAL_OK;
			}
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

int ImgFileForeign(const IMGFILE *f)
{
	return f->foreign;
}

// The journal of another image goes out of the way, under a name of its own, and
// this image can be written: nothing of that journal was read into it. A caller
// does this once it has accepted the image, or knows that it then will. Not on an image opened to be read,
// whose journal stays where it is.
int ImgFileKeepJournal(IMGFILE *f)
{
	unsigned n;

	if (!f->foreign || f->chunk == NULL || f->ops->keep == NULL) return 0;
	for (n = 1; n < 1000; ++n)
	{
		int rc = f->ops->keep(f->ops->os,f->journalPath,n);

		if (rc == IMGFILE_OK)
		{
			f->foreign = f->torn = 0;
			f->writable = 1;
			return (int) n;
		}
		if (rc != IMGFILE_EEXIST) break;
	}
	return 0;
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
	{
		uint8_t blank[LIF_SECTOR];

		memset(blank,0xFF,sizeof(blank));
		Encode(rec,J_SECTOR,sector,f->records + 1u,
			   Mark(Crc32(sector < f->sectors ? f->data + (size_t) sector * LIF_SECTOR : blank,LIF_SECTOR)),buf);
	}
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
	Encode(rec,J_FORMAT,initSectors,f->records + 1u,ImageMark(f),NULL);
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
