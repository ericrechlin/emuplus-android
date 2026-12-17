/*
 *   lif71.h
 *
 *   LIF (Logical Interchange Format) container codec plus the HP-71B
 *   RAM file-header model used to translate HP-71 files into LIF images
 *   and back. Self-contained: no Android/JNI dependencies, compiled into
 *   the emulator and unit-tested on a plain POSIX host.
 *
 *   References:
 *   - LIF media/header/directory layout: C. Finseth, "LIF: The Logical
 *     Interchange Format" (finseth.com/hpdata/lif.php).
 *   - HP-71 file header field layout: "HP-71 BASIC" training text,
 *     File Chain / File Header Structure chapter (37 nibbles).
 *   - HP-71 LIF directory length convention (3-byte nibble length in
 *     directory entry bytes 28..30): lifutils, lif_create_entry.c
 *     (A. R. Duell, GPL).
 *
 *   Nibble conventions (HP-71 memory is nibble addressed and stores
 *   multi-nibble fields nibble-reversed, least significant nibble first):
 *   - Text/name characters occupy 2 nibbles in memory order (lo, hi).
 *     Verified empirically against command-stack text in an Emu71 state
 *     file; matches the documented REV$(PEEK$()) idiom.
 *   - LIF file data bytes pack memory nibble pairs as (hi << 4) | lo,
 *     i.e. each pair reproduces the character/nibble VALUE in one byte.
 *     Validated against real HP-71-emitted data: TEXT LIF files carry
 *     their characters directly as bytes, so a pair (lo,hi) in memory
 *     must become the ASCII value hi<<4|lo on the medium; the entry
 *     layout was cross-checked with the lifutils memt.lif fixture
 *     (LEX71, nibble length in entry bytes 28..30 little-endian).
 *
 *   Emu71 for Android is free software; you can redistribute it and/or
 *   modify it under the terms of the GNU General Public License as
 *   published by the Free Software Foundation; either version 2 of the
 *   License, or (at your option) any later version.
 */

#ifndef TRUNK_LIF71_H
#define TRUNK_LIF71_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LIF71_MAX_FILES       512  /* Android MAIN snapshot limit */
#define LIF71_BLOCK_SIZE      256
#define LIF71_DIR_ENTRIES     8    /* 32-byte entries per 256-byte block */
#define LIF71_ENTRY_SIZE      32
#define LIF71_NAME_71         8    /* HP-71 file name length */
#define LIF71_NAME_LIF        10   /* LIF directory name length */
#define LIF71_HEADER_NIBS     37   /* HP-71 RAM file header size in nibbles */

/* LIF file types relevant to the HP-71 */
#define LIF71_TYPE_TEXT       0x0001
#define LIF71_TYPE_SDATA      0xE0D0
#define LIF71_TYPE_DATA71     0xE0F0
#define LIF71_TYPE_BIN71      0xE204
#define LIF71_TYPE_LEX71      0xE208
#define LIF71_TYPE_KEY71      0xE20C
#define LIF71_TYPE_BASIC71    0xE214
#define LIF71_TYPE_FORTH71    0xE218
#define LIF71_TYPE_END        0xFFFF

/* copy code nibble of the HP-71 file header */
#define LIF71_COPY_NORMAL     0x0
#define LIF71_COPY_PRIVATE    0x4
#define LIF71_COPY_SECURE     0x8
#define LIF71_COPY_EXECUTE    0xB

/* HP-71 RAM file header, 37 nibbles (HP82441A FORTH/Assembler manual,
 * section 2 "Structure of the File Chain"; field layout cross-validated
 * against live Emu71 RAM). The time/date fields keep the raw memory
 * nibble order (BCD, minute/day in the low byte). */
typedef struct {
    char   name[LIF71_NAME_71 + 1]; /* space padded, NUL terminated */
    unsigned short type;            /* LIF71_TYPE_* (RAM code == LIF code) */
    unsigned char  flags;           /* 1 nibble: bit0 secure, bit1 private */
    unsigned char  copy_code;       /* LIF71_COPY_* */
    unsigned char  time[4];         /* raw BCD nibbles: minute, hour */
    unsigned char  date[6];         /* raw BCD nibbles: day, month, year */
    unsigned long  link_offset;     /* 5 nibbles: next header = addr+32+link,
                                      stored least significant nibble first;
                                      the chain ends at a separate zero name byte */
} lif71_file_header;

/* A snapshot of the nibbles following one RAM file header. */
typedef struct {
    lif71_file_header header;
    unsigned length;
    unsigned char *data;
} lif71_file;

/* Build a volume from selected E2xx files in a MAIN snapshot. The caller
 * frees the image. Returns NULL for an empty selection or duplicate names. */
unsigned char *lif71_build_image(const lif71_file *files, const unsigned char *chosen,
                                unsigned file_count, size_t *size);

/* Build a LIF volume header block (block 0). label is up to 6 bytes
 * (NUL-padded), dir_blocks the directory size in blocks (>= 1). */
void lif71_volume_header(unsigned char block[LIF71_BLOCK_SIZE],
                         const char *label,
                         unsigned short dir_blocks);

/* Build a LIF directory entry.
 *   name         up to 10 characters, upper-cased and space padded
 *   type         LIF71_TYPE_*
 *   start_block  first data block of the file
 *   length_nibs  file length in nibbles (nibble-length family: E2xx only)
 *   records      SDATA: 8-byte record count; DATA71: record count
 *   record_len   DATA71 record size in bytes (ignored for SDATA)
 * Length encodings per the lifutils directory conventions, confirmed by
 * the real 71-emitted fixtures: E2xx = 3-byte little-endian nibble count
 * at bytes 28..30; SDATA = big-endian 16-bit 8-byte record count at
 * 28..29 (dat1.lif: 00 14 = 20 records); DATA71 = little-endian 16-bit
 * records at 28..29 and record size at 30..31 (lif_dir_utils.c).
 * Volume flag bytes 26..27 are set to 80 01 (HP82401A HP-IL IDS vol1).
 * Returns the number of data blocks occupied by the file. */
unsigned long lif71_dir_entry(unsigned char entry[LIF71_ENTRY_SIZE],
                              const char *name,
                              unsigned short type,
                              unsigned long start_block,
                              unsigned long length_nibs,
                              unsigned short records,
                              unsigned short record_len);

/* Parsed LIF directory entry. */
typedef struct {
    char   name[LIF71_NAME_LIF + 1];  /* space padded, NUL terminated */
    unsigned short type;              /* LIF71_TYPE_* or 0xFFFF end    */
    unsigned long  start_block;
    unsigned long  blocks;            /* allocated length in blocks   */
    unsigned char  date_time[6];      /* raw BCD, may be all zero      */
    unsigned char  misc[6];           /* type specific, raw            */
    unsigned long  length_nibs;       /* E2xx family only, else 0      */
    unsigned long  length_bytes;      /* TEXT/SDATA/DATA71 byte length */
    unsigned short records;           /* SDATA/DATA71 record count     */
    unsigned short record_len;        /* DATA71 record size            */
} lif71_dir_entry_info;

/* Decode a directory entry. Returns 0 for a regular entry, 1 for the
 * end-of-directory marker and -1 for a purged/invalid entry. length_nibs
 * is only filled for the E2xx family; SDATA fills records (8-byte
 * records, big-endian count); DATA71 fills records and record_len
 * (little-endian); TEXT derives its byte length from the block count. */
int lif71_parse_dir_entry(const unsigned char entry[LIF71_ENTRY_SIZE],
                          lif71_dir_entry_info *info);

/* Build the end-of-directory marker entry. */
void lif71_end_entry(unsigned char entry[LIF71_ENTRY_SIZE]);

/* Decode/encode a HP-71 RAM file header. nib points at 37 nibbles in
 * memory order (one nibble per byte, as in Chipset.ir[].Ram). Returns 0
 * on success, -1 when the type field is not a known file type. */
int lif71_decode_file_header(const unsigned char *nib,
                             lif71_file_header *header);
void lif71_encode_file_header(unsigned char *nib,
                              const lif71_file_header *header);

/* Total nibbles occupied by a file: header + subheader + body. The link
 * field is an OFFSET relative to its own position (nibble 32), so the
 * span of a chained file is 32 + link_offset. Returns 0 for the last
 * file of the chain (link 0): its span must be derived by the caller
 * from the module's file-area end, not from the link. */
unsigned long lif71_file_span(const lif71_file_header *header);

/* Body length in nibbles (span minus header and a subheader, when the
 * type has one). subheader nibbles: BASIC71 12, BIN71 12, LEX71 6,
 * FORTH71 6, others 0. */
unsigned long lif71_body_nibbles(const lif71_file_header *header,
                                 unsigned long span_nibs);

/* Pack memory-order nibble pairs into LIF data bytes, (hi << 4) | lo per
 * pair; a trailing odd nibble lands in the low nibble of the last byte.
 * Returns the number of bytes written. */
unsigned long lif71_pack_nibbles(unsigned char *dst,
                                 const unsigned char *nib,
                                 unsigned long count);

/* Inverse of lif71_pack_nibbles: unpack LIF data bytes into memory-order
 * nibbles. Returns the number of nibbles written. */
unsigned long lif71_unpack_nibbles(unsigned char *nib,
                                   const unsigned char *src,
                                   unsigned long byte_count);

#ifdef __cplusplus
}
#endif

#endif /* TRUNK_LIF71_H */
