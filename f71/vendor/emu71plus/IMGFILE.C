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
#define J_MARK			6u					// two bytes: what the sector held before (see "Is the journal of this image?"), or 0 in a journal of 1.20.5 and older
#define J_BEGUN			0xFFFFu				// as mark: the last record once more, a commit to the image begins
#define J_DATA			16u
#define J_CRC			(J_DATA + LIF_SECTOR)
#define J_RECORD		(J_CRC + 4u)		// 276 bytes
#define J_COMMIT		256u				// commit to base image every 256 writes, including rewrites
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
	int tail;								// the file can be longer: making it longer was stopped on the way
	uint32_t partial;						// opened: so many bytes are behind the last whole sector
	uint8_t rest[LIF_SECTOR];				// these bytes
	int restFits;							// a commit in the journal can have left them
	uint8_t held[LIF_MAX_SECTORS / 8];		// dirty sectors awaiting commit to base image
	uint32_t heldCount;
	uint8_t noted[LIF_MAX_SECTORS / 8];	// the journal tells what these sectors held before it
	uint32_t records;
	uint32_t writes;						// the records without those that only tell what was there
	uint32_t replayed;
	uint32_t sum;							// ImageSum of the sectors in memory
	int summed;								// it is known
	int torn;
	int foreign;							// the journal beside the image is not of this image
	int begun;								// the last record is a J_BEGUN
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

static int IsBlank(const uint8_t *p)
{
	unsigned i;

	for (i = 0; i < LIF_SECTOR; ++i)
		if (p[i] != 0xFF) return 0;
	return 1;
}

#define CRC_BLANK		0xFEA8A821u			// Crc32 of a blank sector, to be quick with a large empty medium

// The part of one sector in the sum over an image
static uint32_t SectorSum(uint32_t sector,const uint8_t *p)
{
	return (IsBlank(p) ? CRC_BLANK : Crc32(p,LIF_SECTOR)) * (2u * sector + 1u);
}

// The part of its length
static uint32_t LengthSum(uint32_t sectors)
{
	return (sectors + 1u) * 0x9E3779B1u;
}

static int Apply(IMGFILE *f,int type,uint32_t sector,const uint8_t *data)
{
	uint32_t s;

	if (type == (int) J_SECTOR)
	{
		if (f->summed)
		{
			if (sector < f->sectors) f->sum -= SectorSum(sector,f->data + (size_t) sector * LIF_SECTOR);
			f->sum += SectorSum(sector,data);
		}
		if (sector >= f->sectors)
		{
			// the image grows: what lies between is blank, and goes to the file with the commit
			if (!EnsureBuf(f,sector + 1u)) return 0;
			memset(f->data + (size_t) f->sectors * LIF_SECTOR,0xFF,
				   (size_t) (sector + 1u - f->sectors) * LIF_SECTOR);
			// also when the file is still longer, from before a format
			for (s = f->sectors; s < sector; ++s)
			{
				Hold(f,s);
				if (f->summed) f->sum += SectorSum(s,f->data + (size_t) s * LIF_SECTOR);
			}
			f->sectors = sector + 1u;
		}
		memcpy(f->data + (size_t) sector * LIF_SECTOR,data,LIF_SECTOR);
		Hold(f,sector);
		return 1;
	}
	// a format: the medium is blank from now on, and has that many sectors
	if (!EnsureBuf(f,sector)) return 0;
	f->sectors = sector;
	f->sum = 0;
	f->summed = 1;
	memset(f->data,0xFF,(size_t) sector * LIF_SECTOR);
	memset(f->held,0,sizeof(f->held));
	f->heldCount = 0;
	for (s = 0; s < sector; ++s)
	{
		Hold(f,s);
		f->sum += CRC_BLANK * (2u * s + 1u);
	}
	return 1;
}

//################
//#
//#    Is the journal of this image?
//#
//################

// A program that is stopped leaves the journal beside the image. By the time it is
// read, another disk or a copy can have the name of the image. So the journal tells
// what the image was before it:
// - It begins with three records of what sector 0 held. The first has the mark of
//   that, the marks of the two others are the sum over the whole image and its length.
// - Before the first new content of a sector is a record of the old one, with the mark
//   of just this. It is left out for a blank sector. Before the first format are the old
//   ones of the first sectors, J_FIRST of them. After a format there is none.
// - Before each commit is a J_BEGUN: what the sectors held at these moments, and only
//   that, can be in the image.
// For every program these are sectors written as they were, so an older one reads the
// journal too. Without a J_BEGUN the image is the old one. A commit that was stopped
// leaves sectors with the new content, and with the beginning of the new and the rest of
// the old. With the old content put back in these, the image must have the sum again.
//
#define J_BIND			3u					// so many records at the begin
#define J_FIRST			8u					// the header and the begin of the directory

typedef struct
{
	const uint8_t *buf;						// the records
	uint32_t count;
	uint32_t format;						// the first format, count = none
	uint32_t *head;							// for each sector 1 + its first record, 0 = none
	uint32_t *next;							// for each record 1 + the next one of the same sector
	uint32_t *begun;						// for each record the next J_BEGUN from it on, count = none
	uint32_t *formats;						// for each record the next format from it on, count = none
	uint32_t grown;							// the most sectors a commit made of the image
	uint32_t first;							// so many of the first sectors are known with a format, J_FIRST at most
	uint8_t blank[LIF_SECTOR];
} RECORDS;

static uint32_t RecordMark(const uint8_t *rec)
{
	return LifGet(rec + J_MARK,2);
}

// The record tells what the sector held
static int IsOld(const uint8_t *rec)
{
	return rec[5] == J_SECTOR && RecordMark(rec) == Mark(Crc32(rec + J_DATA,LIF_SECTOR));
}

// 16 bits of the sum as a mark: never 0, J_BEGUN or the mark of the sector
static uint32_t SumMark(uint32_t bits,uint32_t own)
{
	bits &= 0xFFFFu;
	if (bits == 0) bits = 1u;
	if (bits == J_BEGUN) bits = J_BEGUN - 1u;
	if (bits == own) bits = (own > 1u) ? own - 1u : own + 1u;
	return bits;
}

static int IsSum(const uint8_t *buf,uint32_t sum)
{
	uint32_t own = RecordMark(buf);

	return RecordMark(buf + J_RECORD) == SumMark(sum,own)
		&& RecordMark(buf + 2u * J_RECORD) == SumMark(sum >> 16,own);
}

// The first n records, 3 at most, are of what sector 0 held
static int IsBound(const uint8_t *buf,uint32_t n)
{
	uint32_t i;

	if (!IsOld(buf)) return 0;
	for (i = 0; i < n && i < J_BIND; ++i)
	{
		const uint8_t *rec = buf + (size_t) i * J_RECORD;

		if (rec[5] != J_SECTOR || LifGet(rec + 12,4) != 0) return 0;
		if (i > 0 && (IsOld(rec) || memcmp(rec + J_DATA,buf + J_DATA,LIF_SECTOR) != 0)) return 0;
	}
	return 1;
}

// What the sector held before the journal, NULL if the journal does not tell
static const uint8_t *OldData(const RECORDS *r,uint32_t sector)
{
	const uint8_t *rec;
	uint32_t n = r->head[sector];

	if (n == 0 || n > r->format) return (r->format < r->count && sector < r->first) ? r->blank : NULL;
	rec = r->buf + (size_t) (n - 1u) * J_RECORD;
	return IsOld(rec) ? rec + J_DATA : r->blank;
}

// p and q are the same from the result up to pos
static unsigned Back(const uint8_t *p,const uint8_t *q,unsigned pos)
{
	while (pos > 0 && p[pos - 1u] == q[pos - 1u]) --pos;
	return pos;
}

// The end of p, from pos on, is explained. Each commit writes a sector from the first byte
// on and can be stopped anywhere, so before that is what the commits wrote, the oldest one
// last: the result is where p begins to be that, 0 when all of p is. Only the records from
// 'from' up to 'to' count, and of these only what a sector held when a commit began.
static unsigned Written(const RECORDS *r,uint32_t sector,const uint8_t *p,unsigned pos,uint32_t from,uint32_t to)
{
	uint32_t n = r->head[sector], format = from < r->count ? r->formats[from] : r->count;

	while (n != 0 && n - 1u < from) n = r->next[n - 1u];
	while (pos > 0)
	{
		uint32_t at = n != 0 ? n - 1u : r->count, after;
		const uint8_t *data;

		if (format < at)
		{
			at = format;
			data = r->blank;
			format = at + 1u < r->count ? r->formats[at + 1u] : r->count;
		}
		else
		{
			if (at >= r->count) break;
			data = r->buf + (size_t) at * J_RECORD + J_DATA;
			n = r->next[at];
		}
		if (at >= to) break;
		after = n != 0 ? n - 1u : r->count;
		if (format < after) after = format;
		if (r->begun[at] < r->count && r->begun[at] <= after) pos = Back(p,data,pos);
	}
	return pos;
}

// The image had not this sector, and p is what it can have got when the commits made it
// longer: its first len bytes, the file ends there. When the computer lost power, the file can be longer already, and what had not
// reached the disk reads as zeros.
static int IsGrown(const RECORDS *r,uint32_t sector,const uint8_t *p,unsigned len)
{
	uint32_t n = r->head[sector];
	unsigned pos = len;

	if (n != 0 && n <= r->format && IsOld(r->buf + (size_t) (n - 1u) * J_RECORD)
		&& !IsBlank(r->buf + (size_t) (n - 1u) * J_RECORD + J_DATA)) return 0;
	while (pos > 0 && p[pos - 1u] == 0) --pos;
	return Written(r,sector,p,Back(p,r->blank,pos),0,r->count) == 0;
}

static int RecordsFit(const IMGFILE *f,const RECORDS *r)
{
	uint32_t s, cut = f->sectors, sum = 0;
	const uint8_t *old, *was;

	if (r->format < r->count && r->begun[r->format] < r->count)
	{
		// A commit of a format writes what the image did not have, then all from the first
		// sector on. What most of the others held is not in the journal. The first ones are:
		// until they all are new, the others are the old ones, and the sum tells.
		// LIMIT: another disk is taken for the image when these sectors, the begin of the
		// directory with them, are just the ones of the new medium.
		for (s = 0; s < r->first && s < f->sectors; ++s)
			if (Written(r,s,f->data + (size_t) s * LIF_SECTOR,LIF_SECTOR,r->format,r->count) > 0) break;
		if (s == r->first) return 1;
	}
	if (f->sectors <= r->grown)
		while (cut > 0 && IsGrown(r,cut - 1u,f->data + (size_t) (cut - 1u) * LIF_SECTOR,LIF_SECTOR)) --cut;
	for (s = 0; ; ++s)						// the image ended anywhere from cut on
	{
		if (s >= cut && IsSum(r->buf,sum + LengthSum(s))) return 1;
		if (s >= f->sectors) return 0;
		was = f->data + (size_t) s * LIF_SECTOR;
		old = OldData(r,s);
		if (old == NULL) old = was;
		else if (Written(r,s,was,Back(was,old,LIF_SECTOR),0,s < r->first ? r->count : r->format) > 0) return 0;
		sum += SectorSum(s,old);
	}
}

// Before the records are put into the image in memory, which is as the file is now:
// 1 if they fit, 0 if not, -1 without memory
static int JournalFits(IMGFILE *f,const uint8_t *buf,uint64_t size)
{
	RECORDS r;
	uint32_t n, sector, longest = 0, begun, format;
	const uint8_t *data;
	int fits;

	memset(&r,0,sizeof(r));
	memset(r.blank,0xFF,sizeof(r.blank));
	r.buf = buf;
	r.format = 0xFFFFFFFFu;
	r.first = J_FIRST;
	while (size - (uint64_t) r.count * J_RECORD >= J_RECORD)
	{
		const uint8_t *rec = buf + (size_t) r.count * J_RECORD;
		int type = Decode(rec,r.count + 1u,&sector,&data);

		if (type == 0) break;
		if (type == (int) J_FORMAT)
		{
			if (r.format == 0xFFFFFFFFu) r.format = r.count;
			if (sector < r.first) r.first = sector;
			if (sector > longest) longest = sector;
		}
		else if (sector + 1u > longest) longest = sector + 1u;
		if (RecordMark(rec) == J_BEGUN) r.grown = longest;
		++r.count;
	}
	if (r.count == 0) return 1;
	if (RecordMark(buf) == 0) return 1;		// of 1.20.5 and older: nothing tells
	if (!IsBound(buf,r.count)) return 0;
	if (r.count < J_BIND)					// stopped in the first write: nothing is in it
		return memcmp(f->sectors > 0 ? f->data : r.blank,buf + J_DATA,LIF_SECTOR) == 0;
	if (r.format > r.count) r.format = r.count;

	r.head = (uint32_t *) calloc(LIF_MAX_SECTORS,sizeof(*r.head));
	r.next = (uint32_t *) malloc((size_t) r.count * 3u * sizeof(*r.next));
	if (r.head == NULL || r.next == NULL)
	{
		free(r.head);
		free(r.next);
		return -1;
	}
	r.begun = r.next + r.count;
	r.formats = r.begun + r.count;
	begun = format = r.count;
	for (n = r.count; n-- > 0; )
	{
		const uint8_t *rec = buf + (size_t) n * J_RECORD;

		if (RecordMark(rec) == J_BEGUN) begun = n;
		if (rec[5] == J_FORMAT) format = n;
		r.begun[n] = begun;
		r.formats[n] = format;
		if (rec[5] != J_SECTOR) continue;
		sector = LifGet(rec + 12,4);
		r.next[n] = r.head[sector];
		r.head[sector] = n + 1u;
	}
	fits = RecordsFit(f,&r);
	if (fits && f->partial > 0)
		f->restFits = f->sectors < r.grown && IsGrown(&r,f->sectors,f->rest,f->partial);
	free(r.head);
	free(r.next);
	return fits;
}

static void Note(IMGFILE *f,int type,uint32_t sector)
{
	if (type == (int) J_FORMAT) memset(f->noted,0xFF,sizeof(f->noted));
	else f->noted[sector >> 3] |= (uint8_t) (1u << (sector & 7u));
	return;
}

// The records at the begin of a journal: how many
static unsigned Bind(IMGFILE *f,uint8_t *rec)
{
	uint8_t was[LIF_SECTOR];
	uint32_t s, own;

	if (f->records > 0) return 0;
	if (!f->summed)
	{
		f->sum = 0;
		for (s = 0; s < f->sectors; ++s) f->sum += SectorSum(s,f->data + (size_t) s * LIF_SECTOR);
		f->summed = 1;
	}
	memset(was,0xFF,sizeof(was));
	if (f->sectors > 0) memcpy(was,f->data,LIF_SECTOR);
	own = Mark(Crc32(was,LIF_SECTOR));
	Encode(rec,J_SECTOR,0,1u,own,was);
	s = f->sum + LengthSum(f->sectors);
	Encode(rec + J_RECORD,J_SECTOR,0,2u,SumMark(s,own),was);
	Encode(rec + 2u * J_RECORD,J_SECTOR,0,3u,SumMark(s >> 16,own),was);
	return J_BIND;
}

static int Replay(IMGFILE *f,const uint8_t *buf,uint64_t size)
{
	uint32_t sector;
	const uint8_t *data;
	int type;

	f->end = 0;
	f->records = f->writes = 0;
	memset(f->noted,0,sizeof(f->noted));
	while (size - f->end >= J_RECORD)
	{
		type = Decode(buf + f->end,f->records + 1u,&sector,&data);
		if (type == 0) break;
		memcpy(f->last,buf + f->end,J_RECORD);
		f->begun = RecordMark(f->last) == J_BEGUN;
		if (!f->begun && !IsOld(f->last) && (f->records == 0 || f->records >= J_BIND || !IsBound(buf,f->records + 1u))) ++f->writes;
		if (!Apply(f,type,sector,data)) return IMGFILE_ENOMEM;
		Note(f,type,sector);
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

// n records, the last one is what is new
static int Append(IMGFILE *f,const uint8_t *rec,unsigned n)
{
	int rc;

	// A failed base commit can leave many batches in the journal. Never
	// acknowledge a record that would make the journal too large to read.
	// The room of one record is left for Begin.
	if (f->end > J_MAX_BYTES - (n + 1u) * J_RECORD) return IMGFILE_EIO;
	rc = f->ops->write(f->journal,f->end,rec,n * J_RECORD);

	if (rc == IMGFILE_OK) rc = f->ops->flush(f->journal);
	if (rc != IMGFILE_OK)
	{
		f->journalError = APPEND_FAILED;
		return IMGFILE_EIO;
	}
	f->end += n * J_RECORD;
	f->records += n;
	f->begun = 0;
	++f->writes;
	memcpy(f->last,rec + (n - 1u) * J_RECORD,J_RECORD);
	return IMGFILE_OK;
}

// Before each writing to the image: the last record once more, with J_BEGUN. An older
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
				if (rc != IMGFILE_OK)
				{
					f->tail = 1;
					return rc;
				}
				while (len--) Release(f,from++);
			}
			f->fileSectors = f->sectors;
		}
		else
		{
			// the image was made blank with fewer sectors: the rest is cut off, but not
			// before the first sector is new, so that RecordsFit sees how far it came
			shorter = 1;
		}
	}
	rc = WriteHeld(f,0,f->sectors);
	if (rc != IMGFILE_OK) return rc;		// the journal stays: it holds what is missing
	if (shorter || f->tail)
	{
		rc = f->ops->resize(f->image,(uint64_t) f->sectors * LIF_SECTOR);
		if (rc != IMGFILE_OK) return rc;
		f->fileSectors = f->sectors;
		f->tail = 0;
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

	partial = f->partial = (uint32_t) (size % LIF_SECTOR);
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
		if (rc == IMGFILE_OK && partial) rc = ops->read(f->image,(uint64_t) f->sectors * LIF_SECTOR,f->rest,partial);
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
		f->replayed = f->writes;
		f->torn = (f->end != size);

		// A short write while extending the base can leave part of a sector. It is cut
		// off or written over when one of the commits can have left it, or when replay
		// supplies that sector with a matching prefix, all a journal of 1.20.5 tells.
		if (partial)
		{
			if (!f->restFits && (f->sectors <= f->fileSectors
				|| memcmp(f->rest,f->data + (size_t) f->fileSectors * LIF_SECTOR,partial) != 0))
				return GiveUp(f,f->image,IMGFILE_ESIZE,error);
			f->tail = 1;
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
	uint8_t rec[(J_BIND + 2u) * J_RECORD], was[LIF_SECTOR];
	uint32_t mark;
	unsigned n;
	int rc;

	if (!f->writable) return IMGFILE_EROFS;
	if (f->journalError != JOURNAL_OK) return IMGFILE_EIO;
	if (sector >= f->maxSectors) return IMGFILE_ERANGE;
	if (!EnsureBuf(f,sector + 1u)) return IMGFILE_ENOMEM;

	rc = JournalOpen(f);
	if (rc != IMGFILE_OK) return rc;
	n = Bind(f,rec);
	memset(was,0xFF,sizeof(was));
	if (sector < f->sectors) memcpy(was,f->data + (size_t) sector * LIF_SECTOR,LIF_SECTOR);
	mark = Mark(Crc32(was,LIF_SECTOR));
	if ((f->noted[sector >> 3] & (1u << (sector & 7u))) == 0
		&& (!IsBlank(was) || Mark(Crc32(buf,LIF_SECTOR)) == mark))	// else the new could pass for the old
	{
		Encode(rec + n * J_RECORD,J_SECTOR,sector,f->records + n + 1u,mark,was);
		++n;
	}
	Encode(rec + n * J_RECORD,J_SECTOR,sector,f->records + n + 1u,mark,buf);
	rc = Append(f,rec,n + 1u);
	if (rc != IMGFILE_OK) return rc;

	Note(f,J_SECTOR,sector);
	Apply(f,J_SECTOR,sector,buf);
	if (f->writes >= J_COMMIT) ImgFileCommit(f);
	return IMGFILE_OK;
}

int ImgFileFormat(IMGFILE *f,uint32_t initSectors,uint32_t maxSectors)
{
	uint8_t rec[(J_BIND + J_FIRST + 1u) * J_RECORD];
	unsigned n;
	uint32_t s;
	int rc;

	if (!f->writable) return IMGFILE_EROFS;
	if (f->journalError != JOURNAL_OK) return IMGFILE_EIO;
	if (initSectors == 0 || maxSectors == 0 || initSectors > maxSectors || maxSectors > LIF_MAX_SECTORS)
		return IMGFILE_ERANGE;
	if (!EnsureBuf(f,initSectors)) return IMGFILE_ENOMEM;

	rc = JournalOpen(f);
	if (rc != IMGFILE_OK) return rc;
	n = Bind(f,rec);
	for (s = 0; s < J_FIRST && s < f->sectors; ++s)
	{
		const uint8_t *was = f->data + (size_t) s * LIF_SECTOR;

		if ((f->noted[s >> 3] & (1u << (s & 7u))) || IsBlank(was)) continue;
		Encode(rec + n * J_RECORD,J_SECTOR,s,f->records + n + 1u,Mark(Crc32(was,LIF_SECTOR)),was);
		++n;
	}
	Encode(rec + n * J_RECORD,J_FORMAT,initSectors,f->records + n + 1u,1u,NULL);
	rc = Append(f,rec,n + 1u);
	if (rc != IMGFILE_OK) return rc;

	Note(f,J_FORMAT,0);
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
