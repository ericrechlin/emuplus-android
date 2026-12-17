/*
 *   lif71.c
 *
 *   LIF container codec + HP-71 RAM file-header model. See lif71.h for
 *   the format references and the nibble conventions.
 *
 *   Emu71 for Android is free software; you can redistribute it and/or
 *   modify it under the terms of the GNU General Public License as
 *   published by the Free Software Foundation; either version 2 of the
 *   License, or (at your option) any later version.
 */

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "lif71.h"

static unsigned long get_be(const unsigned char *p, int n)
{
    unsigned long v = 0;
    int i;
    for (i = 0; i < n; i++)
        v = (v << 8) | p[i];
    return v;
}

/* big-endian multi-byte writers */
static void put_be(unsigned char *p, unsigned long v, int n)
{
    int i;
    for (i = n - 1; i >= 0; i--) {
        p[i] = (unsigned char) (v & 0xFF);
        v >>= 8;
    }
}

void lif71_volume_header(unsigned char block[LIF71_BLOCK_SIZE],
                         const char *label,
                         unsigned short dir_blocks)
{
    size_t n;

    memset(block, 0, LIF71_BLOCK_SIZE);
    block[0] = 0x80;                    /* LIF identifier            */
    block[1] = 0x00;
    n = label ? strlen(label) : 0;
    if (n > 6)
        n = 6;
    memcpy(block + 2, label ? label : "", n);
    put_be(block + 8,  2,       4);     /* directory start block     */
    put_be(block + 12, 0x1000,  2);     /* System 3000 identifier    */
    put_be(block + 16, dir_blocks, 4);  /* directory length (blocks) */
    put_be(block + 20, 1,       2);     /* LIF version               */
    /* bytes 36..41 (volume date/time) and the geometry words stay zero */
}

/* nibble-length family: the directory misc field holds the file length
 * in NIBBLES as a 3-byte little-endian value at entry offset 28 (lifutils
 * writes the LSB first; confirmed by the memt.lif fixture bytes 7D 07 00
 * for 0x00077D). */
static void put_length_nibbles(unsigned char entry[LIF71_ENTRY_SIZE],
                               unsigned long length_nibs)
{
    entry[28] = (unsigned char) (length_nibs & 0xFF);
    entry[29] = (unsigned char) ((length_nibs >> 8) & 0xFF);
    entry[30] = (unsigned char) ((length_nibs >> 16) & 0xFF);
    entry[31] = 0;
}

/* The volume and the directory must reserve the same space, even for
 * empty files. Count blocks without rounding the byte count past ULONG_MAX. */
static unsigned long data_blocks(unsigned long bytes)
{
    return bytes ? 1 + (bytes - 1) / LIF71_BLOCK_SIZE : 1;
}

unsigned long lif71_dir_entry(unsigned char entry[LIF71_ENTRY_SIZE],
                              const char *name,
                              unsigned short type,
                              unsigned long start_block,
                              unsigned long length_nibs,
                              unsigned short records,
                              unsigned short record_len)
{
    unsigned long bytes, blocks;
    size_t i, n;

    /* zero the whole entry, spaces only inside the name field */
    memset(entry, 0, LIF71_ENTRY_SIZE);
    memset(entry, ' ', LIF71_NAME_LIF);
    /* volume flag bytes, HP82401A HP-IL IDS vol1 and lifutils */
    entry[26] = 0x80;
    entry[27] = 0x01;
    n = name ? strlen(name) : 0;
    if (n > LIF71_NAME_LIF)
        n = LIF71_NAME_LIF;
    for (i = 0; i < n; i++)
        entry[i] = (unsigned char) toupper((unsigned char) name[i]);

    put_be(entry + 10, type, 2);
    put_be(entry + 12, start_block, 4);

    if (type == LIF71_TYPE_DATA71) {
        /* little-endian record count and record size (lifutils) */
        entry[28] = (unsigned char) (records & 0xFF);
        entry[29] = (unsigned char) (records >> 8);
        entry[30] = (unsigned char) (record_len & 0xFF);
        entry[31] = (unsigned char) (record_len >> 8);
        bytes = (unsigned long) records * record_len;
    } else if (type == LIF71_TYPE_SDATA) {
        /* big-endian 16-bit count of 8-byte records (dat1.lif fixture) */
        put_be(entry + 28, records, 2);
        bytes = (unsigned long) records * 8;
    } else {
        put_length_nibbles(entry, length_nibs);
        bytes = (length_nibs + 1) / 2;
    }
    blocks = data_blocks(bytes);
    put_be(entry + 16, blocks, 4);      /* allocated length in blocks */
    /* entry[20..25] creation date/time stays zero */
    return blocks;
}

int lif71_parse_dir_entry(const unsigned char entry[LIF71_ENTRY_SIZE],
                          lif71_dir_entry_info *info)
{
    int i;

    if (entry == NULL || info == NULL)
        return -1;

    memcpy(info->name, entry, LIF71_NAME_LIF);
    info->name[LIF71_NAME_LIF] = '\0';
    for (i = 0; i < LIF71_NAME_LIF; i++)
        info->name[i] = (char) entry[i];

    info->type        = (unsigned short) get_be(entry + 10, 2);
    info->start_block = get_be(entry + 12, 4);
    info->blocks      = get_be(entry + 16, 4);
    memcpy(info->date_time, entry + 20, 6);
    memcpy(info->misc,      entry + 26, 6);

    info->length_nibs  = 0;
    info->length_bytes = 0;
    info->records      = 0;
    info->record_len   = 0;
    if (info->type == LIF71_TYPE_END)
        return 1;
    if (info->type == 0x0000)
        return -1;                      /* purged entry */

    if (info->type == LIF71_TYPE_DATA71) {
        info->records    = (unsigned short) (entry[28] | (entry[29] << 8));
        info->record_len = (unsigned short) (entry[30] | (entry[31] << 8));
        info->length_bytes = (unsigned long) info->records * info->record_len;
    } else if (info->type == LIF71_TYPE_SDATA) {
        info->records = (unsigned short) get_be(entry + 28, 2);
        info->length_bytes = (unsigned long) info->records * 8;
    } else if (info->type == LIF71_TYPE_TEXT) {
        info->length_bytes = info->blocks * LIF71_BLOCK_SIZE;
    } else {
        info->length_nibs = ((unsigned long) entry[30] << 16)
                          | ((unsigned long) entry[29] << 8)
                          | entry[28];
    }
    return 0;
}

void lif71_end_entry(unsigned char entry[LIF71_ENTRY_SIZE])
{
    memset(entry, 0, LIF71_ENTRY_SIZE);
    put_be(entry + 10, LIF71_TYPE_END, 2);
}

/* Decode a value from count nibbles stored least significant nibble
 * first (HP-71 nibble-reversed fields). */
static unsigned long get_nib_le(const unsigned char *nib, int count)
{
    unsigned long v = 0;
    int i;
    for (i = count - 1; i >= 0; i--)
        v = (v << 4) | (nib[i] & 0xF);
    return v;
}

static void put_nib_le(unsigned char *nib, int count, unsigned long v)
{
    int i;
    for (i = 0; i < count; i++) {
        nib[i] = (unsigned char) (v & 0xF);
        v >>= 4;
    }
}

int lif71_decode_file_header(const unsigned char *nib,
                             lif71_file_header *header)
{
    int i;

    if (nib == NULL || header == NULL)
        return -1;

    for (i = 0; i < LIF71_NAME_71; i++) {
        /* characters are stored (lo, hi); odd control codes are kept
         * as-is, printable ones pass through */
        unsigned char ch = (unsigned char) (((nib[2 * i + 1] & 0xF) << 4)
                                            | (nib[2 * i] & 0xF));
        header->name[i] = (char) ch;
    }
    header->name[LIF71_NAME_71] = '\0';

    header->type      = (unsigned short) get_nib_le(nib + 16, 4);
    header->flags     = (unsigned char)  (nib[20] & 0xF);
    header->copy_code = (unsigned char)  (nib[21] & 0xF);
    memcpy(header->time, nib + 22, 4);
    memcpy(header->date, nib + 26, 6);
    header->link_offset = get_nib_le(nib + 32, 5);

    switch (header->type) {
    case LIF71_TYPE_TEXT:
    case LIF71_TYPE_SDATA:
    case LIF71_TYPE_DATA71:
    case LIF71_TYPE_BIN71:
    case LIF71_TYPE_LEX71:
    case LIF71_TYPE_KEY71:
    case LIF71_TYPE_BASIC71:
    case LIF71_TYPE_FORTH71:
        break;
    default:
        return -1;                      /* not a file header */
    }
    return 0;
}

void lif71_encode_file_header(unsigned char *nib,
                              const lif71_file_header *header)
{
    int i;

    memset(nib, 0, LIF71_HEADER_NIBS);
    for (i = 0; i < LIF71_NAME_71; i++) {
        unsigned char ch = (unsigned char) header->name[i];
        if (ch == '\0')
            ch = ' ';                   /* space padded */
        nib[2 * i]     = (unsigned char) (ch & 0xF);
        nib[2 * i + 1] = (unsigned char) (ch >> 4);
    }
    put_nib_le(nib + 16, 4, header->type);
    nib[20] = (unsigned char) (header->flags & 0xF);
    nib[21] = (unsigned char) (header->copy_code & 0xF);
    memcpy(nib + 22, header->time, 4);
    memcpy(nib + 26, header->date, 6);
    put_nib_le(nib + 32, 5, header->link_offset & 0xFFFFF);
}

unsigned long lif71_file_span(const lif71_file_header *header)
{
    if (header->link_offset == 0)
        return 0;                       /* last file of the chain */
    return 32 + header->link_offset;
}

unsigned long lif71_body_nibbles(const lif71_file_header *header,
                                 unsigned long span_nibs)
{
    unsigned long sub = 0;

    if (span_nibs <= LIF71_HEADER_NIBS)
        return 0;
    switch (header->type) {
    case LIF71_TYPE_BASIC71:
    case LIF71_TYPE_BIN71:
        sub = 12;
        break;
    case LIF71_TYPE_LEX71:
    case LIF71_TYPE_FORTH71:
        sub = 6;
        break;
    default:
        sub = 0;
        break;
    }
    if (span_nibs <= LIF71_HEADER_NIBS + sub)
        return 0;
    return span_nibs - LIF71_HEADER_NIBS - sub;
}

unsigned long lif71_pack_nibbles(unsigned char *dst,
                                 const unsigned char *nib,
                                 unsigned long count)
{
    unsigned long i, bytes = count / 2;

    for (i = 0; i < bytes; i++)
        dst[i] = (unsigned char) (((nib[2 * i + 1] & 0xF) << 4)
                                  | (nib[2 * i] & 0xF));
    if (count & 1) {
        /* trailing odd nibble: keep the pair convention, high nibble 0 */
        dst[bytes] = (unsigned char) (nib[count - 1] & 0xF);
        bytes++;
    }
    return bytes;
}

unsigned long lif71_unpack_nibbles(unsigned char *nib,
                                   const unsigned char *src,
                                   unsigned long byte_count)
{
    unsigned long i;

    for (i = 0; i < byte_count; i++) {
        nib[2 * i]     = (unsigned char) (src[i] & 0xF);
        nib[2 * i + 1] = (unsigned char) (src[i] >> 4);
    }
    return byte_count * 2;
}

unsigned char *lif71_build_image(const lif71_file *files, const unsigned char *chosen,
                                unsigned file_count, size_t *image_size)
{
    if (file_count > LIF71_MAX_FILES) return NULL;
    unsigned count = 0;
    size_t blocks = 0;
    for (unsigned i = 0; i < file_count; ++i) {
        if (!chosen[i]) continue;
        /* MAIN addresses are 20 bits. Only E2xx files have nibble lengths. */
        if (files[i].length > 0xfffff || (files[i].header.type >> 8) != 0xe2) return NULL;
        ++count;
        blocks += data_blocks((files[i].length + 1) / 2);
    }
    if (!count) return NULL;
    unsigned dirs = count / LIF71_DIR_ENTRIES + 1;  /* include the end marker */
    unsigned block = 2 + dirs;
    blocks += block;
    size_t size = blocks * LIF71_BLOCK_SIZE;
    unsigned char *image = calloc(1, size);
    if (!image) return NULL;
    lif71_volume_header(image, "EMU71 ", dirs);
    put_be(image + 24, 1, 4);  /* one track */
    put_be(image + 28, 1, 4);  /* one surface */
    put_be(image + 32, blocks, 4);

    unsigned char *directory = image + 2 * LIF71_BLOCK_SIZE;
    unsigned char *entry = directory;
    for (unsigned i = 0; i < file_count; ++i) {
        if (!chosen[i]) continue;
        const lif71_file *file = &files[i];
        /* As in LOADPROG.C, SECURE and PRIVATE occupy the low type bits
         * on disk, except for FORTH. The RAM header stores them separately. */
        unsigned short type = file->header.type;
        if (type != LIF71_TYPE_FORTH71) type |= file->header.flags & 3;
        unsigned used = lif71_dir_entry(entry, file->header.name, type, block, file->length, 0, 0);
        for (unsigned char *p = directory; p < entry; p += LIF71_ENTRY_SIZE) {
            if (!memcmp(entry, p, LIF71_NAME_LIF)) {
                free(image);
                return NULL;
            }
        }
        lif71_pack_nibbles(image + block * LIF71_BLOCK_SIZE, file->data, file->length);
        block += used;
        entry += LIF71_ENTRY_SIZE;
    }
    lif71_end_entry(entry);
    *image_size = size;
    return image;
}
