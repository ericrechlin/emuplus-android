/*
 *   hp71file.c
 *
 *   This file is part of Emu71
 *
 *   HP-71 files as they come from a PC: what Emu71+ loads into the calculator
 *  
 *
 *   A file of the HP-71 is a header of 37 nibbles, then its body. The header
 *   has the name (8 characters), the type, a flags nibble (SECURE, PRIVATE),
 *   the copy code, the time of day and the date of creation, and the distance
 *   to the next file. The calculator makes the header itself when a file is
 *   created; what comes from a PC is the name, the type with its flags, and
 *   the body.
 *
 *   The body is a stream of nibbles. In the bytes of a PC file two nibbles
 *   make a byte, the one at the lower address first.
 *
 *   A LIF volume keeps the body in the sectors of the file and the rest in its
 *   directory entry: the name (10 characters), the type (most significant byte
 *   first), and in its implementation field what says how long the body is.
 *   The volumes of the PIL-Box hold one file, with the directory in sector 1.
 *   What COPY sends to a device that is not a mass storage device is the
 *   directory entry followed by the sectors of the file.
 *
 *   Two hex dumps are in use, both of a file as it sits in RAM with 16 nibbles
 *   to a row. MAKELEX (Joe Horn) takes rows of four groups of four nibbles and
 *   a checksum byte: the characters of a row weighted by their position,
 *   modulo 256. LEXINPUT takes rows of eight bytes and a running checksum of
 *   the character codes plus one, modulo 4096, printed in two columns.
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#include "HP71FILE.H"
#include <stdlib.h>
#include <string.h>

#define DUMP_MAX (HP71_MAX_BODY + HP71_HEADER)	// nibbles a dump can hold

//################
//#
//#    Numbers and names
//#
//################

static uint32_t Little(const uint8_t *p,unsigned n)
{
	uint32_t v = 0;

	while (n--) v = v * 256 + *p++;
	return v;
}

static uint32_t Big(const uint8_t *p,unsigned n)
{
	uint32_t v = 0;

	while (n--) v = v * 256 + *p++;
	return v;
}

// The value of a hexadecimal digit, or -1
static int HexDigit(uint8_t c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	return -1;
}

static int IsLetter(uint8_t c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static int IsDigit(uint8_t c)
{
	return c >= '0' && c <= '9';
}

static int IsSpace(uint8_t c)
{
	return c == ' ' || c == '\t';
}

// The file types of the calculator in the file type table of its ROM. On a
// medium a secure file has the type plus one and a private file the type plus
// two; in RAM the type is always the normal one and the flags nibble has the rest.
typedef struct
{
	uint16_t   from, to;			// the types on the medium
	uint16_t   baseType;			// the type in RAM
	uint8_t    copyCode;
	uint8_t    offsetToData;		// from the chain length field of the header (0x20)
	const char *name;
} HP71TYPE;

static const HP71TYPE aTypes[] =
{
	{ 0xE204,0xE207,0xE204,0,0x11,"binary file"    },
	{ 0xE208,0xE20B,0xE208,0,0x05,"LEX file"       },
	{ 0xE20C,0xE20D,0xE20C,0,0x05,"keyboard file"  },
	{ 0xE214,0xE217,0xE214,0,0x11,"BASIC program"  },
	{ 0x0001,0x0001,0x0001,4,0x05,"TEXT file"      },
	{ 0xE0D1,0xE0D1,0x0001,4,0x05,"TEXT file"      },	// secure TEXT
	{ 0xE0D0,0xE0D0,0xE0D0,2,0x05,"SDATA file"     },
	{ 0xE0F0,0xE0F1,0xE0F0,1,0x0D,"DATA file"      }
};

static const HP71TYPE *TypeOf(unsigned type)
{
	unsigned i;

	for (i = 0; i < sizeof(aTypes) / sizeof(aTypes[0]); ++i)
	{
		if (type >= aTypes[i].from && type <= aTypes[i].to) return &aTypes[i];
	}
	return NULL;
}

const char *Hp71FileTypeName(unsigned type)
{
	const HP71TYPE *p = TypeOf(type);

	return p != NULL ? p->name : "file";
}

// A name of the calculator: a letter, then up to 7 letters and digits
static int ValidName(const char *name)
{
	unsigned i, n = (unsigned) strlen(name);

	if (n == 0 || n > HP71_NAME || !IsLetter((uint8_t) name[0])) return 0;
	for (i = 1; i < n; ++i)
	{
		if (!IsLetter((uint8_t) name[i]) && !IsDigit((uint8_t) name[i])) return 0;
	}
	return 1;
}

// The first characters of a padded field of a directory entry as a name: the
// eight the calculator keeps, without the blanks at the end
static void NameFromEntry(const uint8_t *p,char *name)
{
	unsigned i;

	for (i = 0; i < HP71_NAME && p[i] != 0 && p[i] != ' '; ++i) name[i] = (char) p[i];
	name[i] = 0;
	return;
}

int Hp71FileNamed(HP71FILE *file,const char *pcname)
{
	const char *start = pcname, *dot = NULL, *p;
	char name[HP71_NAME + 1];
	unsigned i, n = 0;

	if (ValidName(file->name)) return 1;

	// the name of the file on the PC, without its path and its extension: its
	// letters and digits, the letters as capitals
	if (start != NULL)
	{
		for (p = start; *p != 0; ++p)
		{
			if (*p == '\\' || *p == '/' || *p == ':') start = p + 1;
		}
		for (p = start; *p != 0; ++p)
		{
			if (*p == '.') dot = p;
		}
		for (p = start; *p != 0 && (dot == NULL || p < dot); ++p)
		{
			uint8_t c = (uint8_t) *p;

			if (c >= 'a' && c <= 'z') c = (uint8_t) (c - 'a' + 'A');
			if (n < HP71_NAME && ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) name[n++] = (char) c;
		}
	}
	if (n > 0 && IsDigit((uint8_t) name[0]))			// the first character has to be a letter
	{
		for (i = n; i > 0; --i) name[i] = name[i - 1];
		name[0] = 'X';
		if (n < HP71_NAME) ++n;
	}
	if (n == 0)
	{
		strcpy(name,"PROGRAM");
		n = 7;
	}
	name[n] = 0;
	strcpy(file->name,name);
	return 1;
}

uint32_t Hp71FileCatalogLength(const HP71FILE *file)
{
	const HP71TYPE *p = TypeOf(file->type);
	uint32_t data;

	if (p == NULL || file->body < (uint32_t) (p->offsetToData - 5)) return 0;
	data = file->body - (p->offsetToData - 5);						// without the subheader and the implementation field
	if (p->copyCode == 0) return (data + 1) / 2;					// what CAT shows in its LEN column
	return data / 2;
}

//################
//#
//#    The body of a file
//#
//################

// What the directory entry of a LIF volume, or the header of a transfer file,
// says of a file: its type, its flags and the length of its body in nibbles
static int FromDirectory(const uint8_t *e,HP71FILE *file)
{
	const HP71TYPE *p = TypeOf((unsigned) ((e[10] << 8) | e[11]));
	uint32_t records, length;

	if (p == NULL || (e[10] == 0x00 && e[11] == 0xFF))
	{
		file->fault = HP71_FAULT_TYPE;
		return 0;
	}
	file->type     = (unsigned) ((e[10] << 8) | e[11]);
	file->baseType = p->baseType;
	file->copyCode = p->copyCode;
	file->flags    = (file->type & 0xFF00) == 0xE200 || (file->type & 0xFFF0) == 0xE0F0
					 ? (file->type & 3) : (file->type == 0xE0D1 ? 1 : 0);
	switch (p->copyCode)
	{
	case 0:											// the length in nibbles is in the implementation field
		file->body = e[28] | ((uint32_t) e[29] << 8) | ((uint32_t) e[30] << 16);
		break;
	case 2:											// SDATA: registers of 8 bytes
		file->body = Little(e + 28,2) * 16;
		break;
	case 4:											// TEXT: every sector that was allocated to it
		file->body = Big(e + 16,4) * 512;
		break;
	default:										// DATA: a number of records of a length in bytes
		records = Little(e + 28,2);
		length  = Little(e + 30,2);
		memcpy(file->impl,e + 28,4);
		file->body = 8 + records * length * 2;
		break;
	}
	if (file->body == 0)
	{
		file->fault = HP71_FAULT_LENGTH;
		return 0;
	}
	if (file->body > HP71_MAX_BODY)
	{
		file->fault = HP71_FAULT_SIZE;
		return 0;
	}
	return 1;
}

// The name, the type, the flags and the copy code from the 37 nibbles of the
// header of a file as it sits in RAM
static void FromHeader(const uint8_t *nib,HP71FILE *file)
{
	unsigned i;

	for (i = 0; i < HP71_NAME; ++i)
	{
		unsigned c = nib[2 * i] | (nib[2 * i + 1] << 4);

		file->name[i] = (char) (c >= 33 && c <= 126 ? c : 0);
	}
	for (i = 0; i < HP71_NAME && file->name[i] != 0; ++i) { }
	for (; i < HP71_NAME; ++i) file->name[i] = 0;					// the blanks at the end
	file->type     = nib[16] | (nib[17] << 4) | (nib[18] << 8) | (nib[19] << 12);
	file->baseType = file->type;
	file->flags    = nib[20];
	file->copyCode = nib[21];
	return;
}

//################
//#
//#    Hex dumps
//#
//################

// The checksum of a row of MAKELEX over the characters of its nibbles
static unsigned ChecksumMakelex(const uint8_t *row,unsigned n)
{
	unsigned i, sum = 0;

	for (i = 0; i < n; ++i) sum += row[i] * (i + 1);
	return sum & 0xFF;
}

// True when the first line of the text is the first line of a hex dump
static int DumpHeader(const uint8_t *text,size_t size,size_t *pfirst,size_t *plength)
{
	size_t i, first = 0;

	while (first < size && (text[first] == ' ' || text[first] == '\t' || text[first] == '\n' || text[first] == '\r' || text[first] == 0x0C
							|| text[first] == 0xEF || text[first] == 0xBB || text[first] == 0xBF))
	{
		++first;
	}
	for (i = first; i < size && text[i] != '\n' && text[i] != '\r'; ++i) { }
	while (i > first && IsSpace(text[i - 1])) --i;
	*pfirst = first;
	*plength = i - first;
	for (i = first; i < first + *plength; ++i)
	{
		if (text[i] == ' ' || text[i] == '\t' || text[i] == ':') break;
	}
	if (i - first == 0 || i - first > HP71_NAME) return 0;
	while (i < first + *plength && IsSpace(text[i])) ++i;
	if (i + 3 <= first + *plength && memcmp(text + i,"ID#",3) == 0) return 1;
	while (i < first + *plength && IsSpace(text[i])) ++i;
	if (i + 1 > first + *plength || text[i] != ':') return 0;
	for (++i; i < first + *plength && IsSpace(text[i]); ++i) { }
	if (i >= first + *plength || !IsDigit(text[i])) return 0;
	while (i < first + *plength && IsDigit(text[i])) ++i;
	while (i < first + *plength && IsSpace(text[i])) ++i;
	return i + 4 <= first + *plength && memcmp(text + i,"Nibs",4) == 0
		   && (i + 4 == first + *plength || IsSpace(text[i + 4]));
}

// The rows of a hex dump as nibbles, one nibble per byte: the header and the
// body of a file as it sits in RAM. Returns 1 with *pnib holding *pn nibbles,
// or 0 with file->fault and file->row for the row that is wrong.
static int ParseDump(const uint8_t *text,size_t size,HP71FILE *file,uint8_t **pnib,uint32_t *pn)
{
	size_t first, length, i;
	const uint8_t *line, *end;
	uint8_t *nib, *have;
	uint32_t *check, *len;
	unsigned *sum;
	uint32_t n = 0, stated = 0;
	unsigned rows = 0, isShort = 0;
	int lexinput;

	if (!DumpHeader(text,size,&first,&length))
	{
		file->fault = HP71_FAULT_DUMP;
		return 0;
	}
	// the first line: "NAME   ID#54   457 bytes" or "NAME :    920 Nibs     (441.5 bytes)"
	for (i = first; i < first + length && text[i] != ' ' && text[i] != '\t' && text[i] != ':'; ++i) { }
	memcpy(file->title,text + first,i - first);
	file->title[i - first] = 0;
	while (i < first + length && IsSpace(text[i])) ++i;
	lexinput = i < first + length && text[i] == ':';
	if (lexinput)
	{
		while (++i < first + length && IsSpace(text[i])) { }
		while (i < first + length && IsDigit(text[i])) stated = stated * 10 + (uint32_t) (text[i] - '0'), ++i;
	}

	nib   = (uint8_t *) calloc(DUMP_MAX,1);
	have  = (uint8_t *) calloc(DUMP_MAX / 16 + 1,1);
	check = (uint32_t *) calloc(DUMP_MAX / 16 + 1,sizeof(*check));
	len   = (uint32_t *) calloc(DUMP_MAX / 16 + 1,sizeof(*len));
	sum   = (unsigned *) calloc(DUMP_MAX / 16 + 1,sizeof(*sum));
	if (nib == NULL || have == NULL || check == NULL || len == NULL || sum == NULL)
	{
		file->fault = HP71_FAULT_SIZE;
		goto bad;
	}

	// MAKELEX has a row to a line, "000: C494 6454 C454 8502 47". LEXINPUT has
	// words of hexadecimal digits, a row being its number, its bytes (a last
	// nibble), and its checksum; the second column of a line goes on where its
	// first column ends, and the checksums run in the order of the rows
	line = text + first + length;
	while (line < text + size)
	{
		end = line;
		while (end < text + size && *end != '\n') ++end;
		while (end > line && (end[-1] == '\r' || IsSpace(end[-1]))) --end;
		if (!lexinput)
		{
			// the ruler over the rows and blank lines are not rows
			if (line + 4 <= end && line[3] == ':' && HexDigit(line[0]) >= 0 && HexDigit(line[1]) >= 0 && HexDigit(line[2]) >= 0)
			{
				uint8_t row[16];
				unsigned count = 0, checksum;
				uint32_t number = (uint32_t) ((HexDigit(line[0]) << 8) | (HexDigit(line[1]) << 4) | HexDigit(line[2]));

				line += 4;
				while (line < end)
				{
					if (IsSpace(*line)) { ++line; continue; }
					if (end - line == 2) break;					// the checksum: the last two characters
					if (count >= 16 || HexDigit(*line) < 0) goto bad;
					row[count++] = *line++;
				}
				if (line + 2 != end || count == 0 || isShort || number * 16 != n || HexDigit(line[0]) < 0 || HexDigit(line[1]) < 0) goto bad;
				checksum = (unsigned) ((HexDigit(line[0]) << 4) | HexDigit(line[1]));
				if (ChecksumMakelex(row,count) != checksum) goto bad;
				for (i = 0; i < count; ++i) nib[n++] = (uint8_t) HexDigit(row[i]);
				isShort = count < 16;
				++rows;
			}
			else if (rows > 0 && end > line) goto bad;			// something else behind the rows
		}
		else
		{
			uint32_t number = 0, at = 0;
			unsigned count = 0, state = 0;						// 0 the number of a row, 1 its bytes behind it

			while (line < end)
			{
				const uint8_t *word, *stop;
				uint32_t value = 0;
				unsigned digits;

				while (line < end && IsSpace(*line)) ++line;
				if (line >= end) break;
				word = line;
				while (line < end && !IsSpace(*line)) ++line;
				stop = line;
				while (line < end && IsSpace(*line)) ++line;
				for (i = 0; word + i < stop && HexDigit(word[i]) >= 0; ++i) { }
				if (word + i != stop) continue;					// a word of the banner over the rows
				for (digits = 0; digits < (unsigned) (stop - word); ++digits)
				{
					value = value * 16 + (uint32_t) HexDigit(word[digits]);
				}
				if (digits == 3 && state == 0)
				{
					// the number of the row
					if (value >= DUMP_MAX / 16 || have[value]) goto bad;
					have[value] = 1;
					if (value >= rows) rows = value + 1;
					number = value;
					at = value * 16;
					count = 0;
					sum[number] = 0;
					state = 1;
				}
				else if (digits == 3)
				{
					// the checksum ends the row
					if (count == 0) goto bad;
					check[number] = value;
					len[number] = count;
					state = 0;
				}
				else if (digits == 2 && state == 1 && count < 16)
				{
					nib[at + count] = (uint8_t) ((value >> 4) & 15);
					nib[at + count + 1] = (uint8_t) (value & 15);
					count += 2;
					sum[number] += word[0] + 1 + word[1] + 1;
				}
				else if (digits == 1 && state == 1 && count < 16)
				{
					nib[at + count++] = (uint8_t) value;
					sum[number] += word[0] + 1;
				}
				else goto bad;
			}
			if (state != 0) goto bad;							// a row without its checksum
		}
		line = end;
		while (line < text + size && *line != '\n') ++line;
		if (line < text + size) ++line;
	}
	if (lexinput)
	{
		// the rows from 000 on without a gap, each with its checksum as it ran
		// over the rows before it; the first line says how many nibbles there are
		unsigned running = 0;

		for (n = 0; n < rows; ++n)
		{
			if (!have[n] || len[n] == 0 || (n + 1 < rows && len[n] != 16)) goto bad;
			running = (running + sum[n]) & 0xFFF;
			if (running != check[n])
			{
				file->row = n + 1;
				goto bad;
			}
		}
		if (rows == 0) goto bad;						// a header without rows: nothing to index
		if (stated != 0)
		{
			if (stated <= (rows - 1) * 16 || stated > (rows - 1) * 16 + len[rows - 1]) goto bad;
			n = stated;
		}
		else n = (rows - 1) * 16 + len[rows - 1];
	}
	if (rows == 0 || n < HP71_HEADER)
	{
		file->row = rows + 1;
		goto bad;
	}
	free(have);
	free(check);
	free(len);
	free(sum);
	*pnib = nib;
	*pn = n;
	return 1;

bad:
	file->fault = HP71_FAULT_DUMP;
	if (file->row == 0) file->row = rows + 1;					// the row after the last one that was right
	free(nib);
	free(have);
	free(check);
	free(len);
	free(sum);
	return 0;
}

static int Hp71FileText(const uint8_t *text,size_t size,HP71FILE *file);
static uint32_t VolumeFiles(const HP71FILE *file);

// Text that is not a hex dump: HP71_TEXT when every line is a program line
static int TextKind(const uint8_t *text,size_t size,HP71FILE *file)
{
	if (!Hp71FileText(text,size,file)) return HP71_NONE;
	file->kind = HP71_TEXT;
	return HP71_TEXT;
}

//################
//#
//#    Look at a file
//#
//################

void Hp71FileClear(HP71FILE *file)
{
	free(file->nibbles);
	free(file->text);
	free(file->textStart);
	memset(file,0,sizeof(*file));
	return;
}

static int IsDocument(const uint8_t *data,size_t size)
{
	static const uint8_t signature[] = "Emu71 Document";

	return size >= 64 && memcmp(data,signature,sizeof(signature) - 1) == 0;
}

// The image of a plug-in module of the HP-71: it begins with the module header 3B DD DD ED
static int IsModule(const uint8_t *data,size_t size)
{
	return size >= 16384 && (size & 16383) == 0 && data[0] == 0x3B && data[1] == 0xDD && data[2] == 0xDD && data[3] == 0xED;
}

// Text: what a program listing is written with. The characters of Roman-8
// above 127 are text too when hardly anything else is
static int IsText(const uint8_t *data,size_t size)
{
	size_t i, high = 0;

	if (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) data += 3, size -= 3;

	for (i = 0; i < size; ++i)
	{
		uint8_t c = data[i];

		if (c == 0x09 || c == 0x0A || c == 0x0D || c == 0x0C || c == 0x1A || (c >= 0x20 && c <= 0x7E)) continue;
		if (c < 0x80) return 0;
		++high;
	}
	return size != 0 && high * 20 <= size;
}

// The ten bytes a name of LIF takes: characters, with blanks behind a short one
static int LifName(const uint8_t *e)
{
	unsigned i, blanks = 0;

	for (i = 0; i < 10; ++i)
	{
		if (e[i] == ' ') blanks = 1;
		else if (blanks || e[i] < 33 || e[i] > 126) return 0;
	}
	return 1;
}

int Hp71FileLook(const uint8_t *data,size_t size,HP71FILE *file)
{
	uint8_t *nib;
	uint32_t n;

	if (size == 0) return HP71_NONE;
	file->kind = HP71_NONE;

	// a LIF volume: 8000h, then the LIF ID 1000h in the twelfth byte, and a
	// directory inside it. LifCheck() says whether the whole of it is sound;
	// a single file is read from its directory entry alone.
	if (size >= 2 * LIF_SECTOR && (size % LIF_SECTOR) == 0 && data[0] == 0x80 && data[1] == 0x00 && data[12] == 0x10 && data[13] == 0x00
		&& Big(data + 8,4) >= 1 && Big(data + 8,4) < size / LIF_SECTOR && Big(data + 16,4) >= 1
		&& Big(data + 8,4) + Big(data + 16,4) <= size / LIF_SECTOR)
	{
		file->kind    = HP71_LIF;
		file->volume  = data;
		file->sectors = (uint32_t) (size / LIF_SECTOR);
		LifCheck(data,file->sectors,&file->info);
		file->files   = VolumeFiles(file);
		return HP71_LIF;
	}
	if (IsDocument(data,size))
	{
		file->kind = HP71_DOCUMENT;
		return HP71_DOCUMENT;
	}
	if (IsModule(data,size))
	{
		file->kind = HP71_MODULE;
		return HP71_MODULE;
	}

	if (IsText(data,size))
	{
		// a hex dump of a file as it sits in RAM, or the text of a program
		size_t first, length;

		if (!DumpHeader(data,size,&first,&length)) return TextKind(data,size,file);
		if (!ParseDump(data,size,file,&nib,&n)) return HP71_NONE;
		FromHeader(nib,file);
		file->body = n - HP71_HEADER;
		file->nibbles = (uint8_t *) malloc(file->body);
		if (file->nibbles == NULL)
		{
			free(nib);
			file->fault = HP71_FAULT_SIZE;
			return HP71_NONE;
		}
		memcpy(file->nibbles,nib + HP71_HEADER,file->body);
		free(nib);
		if (!ValidName(file->name))
		{
			file->fault = HP71_FAULT_NAME;
			return HP71_NONE;
		}
		if (TypeOf(file->baseType) == NULL || file->copyCode != TypeOf(file->baseType)->copyCode || (file->flags & ~3) != 0)
		{
			file->fault = HP71_FAULT_TYPE;
			return HP71_NONE;
		}
		file->kind = HP71_DUMP;
		return HP71_DUMP;
	}

	if (size < 32) return HP71_NONE;								// a line of text is all it was

	// a transfer file: the directory entry of LIF, then the sectors of the file
	NameFromEntry(data,file->name);
	if (ValidName(file->name) && FromDirectory(data,file))
	{
		if (size >= 32 + (file->body + 1) / 2 && size <= 32 + Big(data + 16,4) * LIF_SECTOR)
		{
			file->kind   = HP71_TRANSFER;
			file->source = data;
			return HP71_TRANSFER;
		}
		file->fault = HP71_FAULT_LENGTH;		// shorter than its entry says, or longer than its sectors
	}
	// a directory entry with a name of LIF and a type the calculator has no
	// word for says so: anything else is nothing of the HP-71B
	if (LifName(data))
	{
		if (file->fault == HP71_OK) file->fault = HP71_FAULT_TYPE;
	}
	else
	{
		file->fault = HP71_OK;
		file->name[0] = 0;
	}
	return HP71_NONE;
}

// The entry index (from 0) of the directory of the volume, the purged entries
// counted: NULL past its end marker or its last sector
static const uint8_t *VolumeEntry(const HP71FILE *file,uint32_t index)
{
	uint32_t sector = Big(file->volume + 8,4), length = Big(file->volume + 16,4), i;

	for (i = 0; i <= index && i / LIF_ENTRIES < length; ++i)
	{
		const uint8_t *e = file->volume + (size_t) (sector + i / LIF_ENTRIES) * LIF_SECTOR + (i % LIF_ENTRIES) * LIF_ENTRY;

		if (Big(e + 10,2) == 0xFFFF) return NULL;
		if (i == index) return e;
	}
	return NULL;
}

// The active files in the directory of the volume
static uint32_t VolumeFiles(const HP71FILE *file)
{
	uint32_t index, files = 0;

	for (index = 0; index < Big(file->volume + 16,4) * LIF_ENTRIES; ++index)
	{
		const uint8_t *e = VolumeEntry(file,index);

		if (e == NULL) break;
		if (Big(e + 10,2) != 0) ++files;
	}
	return files;
}

int Hp71FileVolumeEntry(HP71FILE *file,uint32_t index)
{
	const uint8_t *e = VolumeEntry(file,index);
	HP71FILE one;
	uint32_t blocks;

	if (e == NULL || Big(e + 10,2) == 0)
	{
		file->fault = HP71_FAULT_LENGTH;
		return 0;
	}
	memset(&one,0,sizeof(one));
	if (!FromDirectory(e,&one))
	{
		file->fault = one.fault;
		return 0;
	}
	blocks = Big(e + 16,4);
	if (one.body > blocks * 512 || Big(e + 12,4) + blocks > file->sectors)
	{
		file->fault = HP71_FAULT_LENGTH;
		return 0;
	}
	NameFromEntry(e,file->name);
	file->start    = Big(e + 12,4);						// checked above against the volume
	file->type     = one.type;
	file->baseType = one.baseType;
	file->flags    = one.flags;
	file->copyCode = one.copyCode;
	file->body     = one.body;
	memcpy(file->impl,one.impl,4);
	return 1;
}

int Hp71FileUnpack(HP71FILE *file)
{
	const uint8_t *data;
	uint8_t *nib;
	size_t i;

	if (file->nibbles != NULL) return 1;
	nib = (uint8_t *) malloc(file->body);
	if (nib == NULL)
	{
		file->fault = HP71_FAULT_SIZE;
		return 0;
	}
	if (file->kind == HP71_TRANSFER || file->kind == HP71_LIF)
	{
		// a transfer file keeps its body behind the directory entry, a LIF volume in the sectors of the file
		data = file->kind == HP71_TRANSFER ? file->source + 32 : NULL;
		if (file->kind == HP71_LIF)
		{
			// the file Hp71FileVolumeEntry() checked: its sectors lie in the volume.
			// Not a lookup by name: names may repeat, and Hp71FileNamed() may rename it.
			if (file->start == 0)
			{
				free(nib);
				file->fault = HP71_FAULT_LENGTH;
				return 0;
			}
			data = file->volume + (size_t) file->start * LIF_SECTOR;
		}
		if (file->copyCode == 1)
		{
			// DATA: the implementation field of the directory entry goes before the records
			for (i = 0; i < 4; ++i) nib[i] = (uint8_t) ((file->impl[i / 2] >> (4 * (i % 2))) & 15);
			for (i = 0; i < 4; ++i) nib[4 + i] = (uint8_t) ((file->impl[2 + i / 2] >> (4 * (i % 2))) & 15);
		}
		else i = 0;
		for (; i < file->body; ++i) nib[i] = (uint8_t) ((data[i / 2] >> (4 * (i % 2))) & 15);
		file->nibbles = nib;
		return 1;
	}
	free(nib);
	file->fault = HP71_FAULT_TYPE;
	return 0;
}

//################
//#
//#    LEX files
//#
//################

int Hp71FileLexId(const HP71FILE *file)
{
	if (file->baseType != 0xE208 || file->nibbles == NULL || file->body < 2) return -1;
	return file->nibbles[0] | (file->nibbles[1] << 4);
}

//################
//#
//#    The text of a program
//#
//################

int Hp71FileText(const uint8_t *text,size_t size,HP71FILE *file)
{
	size_t i, lines = 0, n = 0;
	uint8_t *copy;
	size_t *at;
	int digits;

	if (size >= 3 && text[0] == 0xEF && text[1] == 0xBB && text[2] == 0xBF) text += 3, size -= 3;
	copy = (uint8_t *) malloc(size + size / 2 + 2);				// with a blank behind every line number
	at = (size_t *) malloc((size / 2 + 2) * sizeof(*at));
	if (copy == NULL || at == NULL)
	{
		free(copy);
		free(at);
		file->fault = HP71_FAULT_SIZE;
		return 0;
	}
	at[0] = 0;
	for (i = 0; i <= size; ++i)
	{
		uint8_t c = i < size ? text[i] : '\n';

		if (c == 0x1A && i + 1 < size) break;						// the end of a text file under MS-DOS
		if (c == '\r' || c == '\f' || c == '\t') c = ' ';
		if (c != '\n')
		{
			if (c < 0x20) c = ' ';
			copy[n++] = c;
			continue;
		}
		while (n > at[lines] && copy[n - 1] == ' ') --n;				// without the blanks at its end
		if (n == at[lines]) continue;								// a line without a character in it
		copy[n++] = '\n';
		{
			size_t p = at[lines], number = 0;

			while (copy[p] == ' ') ++p;								// without the blanks at its start
			if (p > at[lines])
			{
				memmove(copy + at[lines],copy + p,n - p);
				n -= p - at[lines];
			}
			p = at[lines];
			for (digits = 0; p < n && IsDigit(copy[p]) && digits <= 5; ++p)
			{
				number = number * 10 + (copy[p] - '0');
				++digits;
			}
			if (digits == 0 || digits > 5 || number == 0)
			{
				file->fault = HP71_FAULT_SOURCE;
				file->line = lines + 1;
				goto error;
			}
			if (copy[p] != ' ' && copy[p] != '\n')					// the calculator wants a blank behind the number
			{
				memmove(copy + p + 1,copy + p,n - p);
				copy[p] = ' ';
				++n;
			}
			if (n - at[lines] - 1 > HP71_LINE)
			{
				file->fault = HP71_FAULT_LONG;
				file->line = lines + 1;
				goto error;
			}
			++lines;
		}
		at[lines] = n;
	}
	if (lines == 0)
	{
		file->fault = HP71_FAULT_SOURCE;
		file->line = 1;
		goto error;
	}
	copy[n] = 0;
	file->text = copy;
	file->textSize = n;
	file->textStart = at;
	file->textLines = lines;
	return 1;

error:
	free(copy);
	free(at);
	return 0;
}
