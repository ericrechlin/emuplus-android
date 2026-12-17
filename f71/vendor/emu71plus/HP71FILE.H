/*
 *   hp71file.h
 *
 *   This file is part of Emu71
 *
 *   HP-71 files as they come from a PC: what Emu71+ loads into the calculator
 *  
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#if !defined _HP71FILE_H
#define _HP71FILE_H

// The layer knows the formats and nothing else. It has no dependency on
// Windows, so it compiles into the tests on the host as it is.

#include <stddef.h>
#include <stdint.h>
#include "LIF.H"

#define HP71_NAME		8u						// characters of a file name in the calculator
#define HP71_HEADER		37u						// nibbles of the header of a file in main RAM
#define HP71_MAX_BODY	1048576u				// nibbles: the largest file a LIF volume can hold
#define HP71_LINE		95u						// characters of a line the calculator takes from its keyboard

// what a file is
enum HP71_KIND
{
	HP71_NONE = 0,			// nothing the calculator can use
	HP71_TEXT,				// the text of a BASIC program
	HP71_DUMP,				// a hex dump of a file as it sits in RAM: header and body
	HP71_TRANSFER,			// a LIF directory entry followed by the file: what COPY sends over HP-IL
	HP71_LIF,				// a LIF volume with one or more files
	HP71_MODULE,			// the image of a plug-in ROM or RAM module
	HP71_DOCUMENT			// a calculator document of Emu71+
};

// why a file could not be used
enum HP71_FAULT
{
	HP71_OK = 0,
	HP71_FAULT_TYPE,		// a file type the calculator cannot take into main memory
	HP71_FAULT_NAME,		// no valid name for the calculator
	HP71_FAULT_LENGTH,		// the file is shorter than its header says, or has no length
	HP71_FAULT_DUMP,		// a hex dump with a bad header, a bad checksum or a bad row
	HP71_FAULT_SOURCE,		// text, but not every line starts with a line number
	HP71_FAULT_LONG,		// a line longer than the calculator takes from its keyboard
	HP71_FAULT_SIZE			// larger than any file of the calculator
};

typedef struct
{
	int      kind;			// enum HP71_KIND
	int      fault;			// enum HP71_FAULT
	size_t   line;			// HP71_FAULT_SOURCE, HP71_FAULT_LONG: the line of the text (from 1)
	size_t   row;			// HP71_FAULT_DUMP: the row of the dump (from 1)

	// The file for the calculator. With HP71_LIF it is one file of the volume
	// (Hp71FileVolumeEntry) when its kind is not HP71_LIF.
	char     name[HP71_NAME + 1];		// up to 8 characters, ended by a 0
	unsigned type;			// the type as the source has it: 0x0001, 0xE0D0, 0xE0F0, 0xE204 ... 0xE217
	unsigned baseType;		// the type the calculator keeps in RAM: the normal type
	unsigned flags;			// 1 SECURE, 2 PRIVATE
	unsigned copyCode;		// from the file type table of the ROM
	uint32_t body;			// nibbles after the header of the file
	uint8_t *nibbles;		// the body, one nibble per byte; NULL until Hp71FileUnpack() made it
	uint8_t  impl[4];		// DATA: the implementation field as the directory entry has it

	// HP71_TEXT: the text as the calculator takes it, a line to a "\n" line
	uint8_t *text;
	size_t   textSize;
	size_t   textLines;
	size_t   *textStart;	// textLines + 1 offsets into text

	// HP71_LIF
	const uint8_t *volume;	// the bytes of the volume
	const uint8_t *source;	// HP71_TRANSFER: the bytes of the transfer file
	uint32_t sectors;		// of the volume
	LIFINFO  info;			// as LifCheck() saw it
	uint32_t files;			// the files in its directory
	uint32_t slots;			// stored directory slots before the end marker, including purged entries
	uint32_t firstFile;		// slot of the first live entry when files > 0
	uint32_t start;			// the first sector of the file Hp71FileVolumeEntry() chose; 0 before

	// HP71_DUMP
	char     title[HP71_NAME + 1];		// the name in the first line of the dump
} HP71FILE;

//################
//#
//#    Look at a file
//#
//################

// What the bytes of a file are (enum HP71_KIND), and for a text, a dump, a transfer
// file or a LIF volume what it holds: fills file. Returns HP71_NONE for what the
// calculator cannot use; file->fault says why when it looked like something.
extern int Hp71FileLook(const uint8_t *data,size_t size,HP71FILE *file);

// Physical slot index (from 0, counting purged entries) of a file to load, with
// its name, type, flags and length. Returns 1, or 0 with file->fault set when
// the file is not one the calculator can take into main memory.
extern int Hp71FileVolumeEntry(HP71FILE *file,uint32_t index);

// Makes the body of a file that Hp71FileLook() or Hp71FileVolumeEntry()
// described: file->nibbles holds file->body nibbles, one nibble per byte.
// Returns 1, or 0 with file->fault set.
extern int Hp71FileUnpack(HP71FILE *file);

// Releases what belongs to file; zeroes it
extern void Hp71FileClear(HP71FILE *file);

// The name of the file in file for the calculator: the name as the source has
// it, or when that is not a name of the calculator, a name made from the name
// of the file on the PC. Returns 1 with file->name filled (up to 8 characters).
extern int Hp71FileNamed(HP71FILE *file,const char *pcname);

//################
//#
//#    LEX files
//#
//################

// The ID of a LEX file, the two nibbles its body begins with (54h for
// LIFELEX); -1 for any other file, or a LEX file without its nibbles
extern int Hp71FileLexId(const HP71FILE *file);

//################
//#
//#    Names
//#
//################

// The type of a file in the words of its manuals: "BASIC program", "LEX file",
// "binary file", "keyboard file", "DATA file", "TEXT file", "SDATA file", or
// "file" for any other
extern const char *Hp71FileTypeName(unsigned type);

// What the catalog of the calculator shows of the length of a file with body
// nibbles after its header, in bytes; 0 for what it does not show
extern uint32_t Hp71FileCatalogLength(const HP71FILE *file);

#endif
