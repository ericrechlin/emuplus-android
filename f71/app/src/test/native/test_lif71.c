/*
 *   test_lif71.c
 *
 *   Emu71 for Android is free software; you can redistribute it and/or
 *   modify it under the terms of the GNU General Public License as
 *   published by the Free Software Foundation; either version 2 of the
 *   License, or (at your option) any later version.
 *
 *   Host unit test for the LIF container codec and the HP-71 RAM
 *   file-header model (app/src/main/cpp/lif71.c). Run with the Gradle
 *   task :app:nativeLifTest - no emulator or device required.
 *
 *   Fixtures are derived from the LIF specification (Finseth) and the
 *   lifutils directory-entry conventions (Duell), plus the empirically
 *   confirmed HP-71 nibble-reversed memory ordering.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lif71.h"
#include "fixtures/memt.h"
#include "fixtures/dat1.h"

static int failures = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg); \
        failures++; \
    } \
} while (0)

/* big-endian readers used by the fixtures */
static unsigned long get_32_be(const unsigned char *p)
{
    return ((unsigned long) p[0] << 24) | ((unsigned long) p[1] << 16)
         | ((unsigned long) p[2] << 8)  |  p[3];
}
static unsigned long get_16_be(const unsigned char *p)
{
    return ((unsigned long) p[0] << 8) | p[1];
}

static int byte_eq(const unsigned char *a, const unsigned char *b, int n)
{
    return memcmp(a, b, n) == 0;
}

static void test_volume_header(void)
{
    unsigned char block[LIF71_BLOCK_SIZE];

    lif71_volume_header(block, "EMU71", 3);
    CHECK(block[0] == 0x80 && block[1] == 0x00, "LIF identifier must be 0x8000");
    CHECK(block[2] == 'E' && block[3] == 'M' && block[4] == 'U'
          && block[5] == '7' && block[6] == '1' && block[7] == 0,
          "volume label must be 6 bytes NUL padded");
    CHECK(get_32_be(block + 8) == 2,  "directory start block must be 2");
    CHECK(get_16_be(block + 12) == 0x1000, "System 3000 id must be 0x1000");
    CHECK(get_32_be(block + 16) == 3, "directory length must round-trip");
    CHECK(get_16_be(block + 20) == 1, "LIF version must be 1");
    /* filler must be zero */
    {
        int i, zero = 1;
        for (i = 22; i < LIF71_BLOCK_SIZE; i++)
            if (block[i] != 0) { zero = 0; break; }
        CHECK(zero, "header filler must be zero");
    }
}

static void test_dir_entry_basic(void)
{
    unsigned char e[LIF71_ENTRY_SIZE];
    unsigned long blocks;
    static const unsigned char expected_header[14] = {
        'H','E','L','L','O',' ',' ',' ',' ',' ', 0xE2, 0x14
    };

    blocks = lif71_dir_entry(e, "hello", LIF71_TYPE_BASIC71,
                             2 + 3 /* first data block */, 1000, 0, 0);
    CHECK(byte_eq(e, expected_header, 12), "name upper-cased/padded, type BE");
    CHECK(e[26] == 0x80 && e[27] == 0x01,
          "volume flag bytes must be 80 01 (HP82401A IDS, lifutils)");
    CHECK(get_32_be(e + 12) == 5, "start block must round-trip");
    /* 1000 nibbles = 500 bytes = 2 blocks */
    CHECK(blocks == 2, "1000 nibbles must occupy 2 blocks");
    CHECK(get_32_be(e + 16) == 2, "allocated blocks must be 2");
    /* nibble length 1000 = 0x0003E8 as 3-byte LE in bytes 28..30 */
    CHECK(e[28] == 0xE8 && e[29] == 0x03 && e[30] == 0x00 && e[31] == 0,
          "nibble length must be 3-byte LE at offset 28");
}

static void test_dir_entry_rounding(void)
{
    unsigned char e[LIF71_ENTRY_SIZE];
    unsigned long blocks;

    /* 1 nibble still uses one block */
    blocks = lif71_dir_entry(e, "X", LIF71_TYPE_LEX71, 5, 1, 0, 0);
    CHECK(blocks == 1 && get_32_be(e + 16) == 1, "1 nibble must use 1 block");
    /* 513 nibbles = 257 bytes = 2 blocks */
    blocks = lif71_dir_entry(e, "X", LIF71_TYPE_BIN71, 5, 513, 0, 0);
    CHECK(blocks == 2 && get_32_be(e + 16) == 2, "513 nibbles must use 2 blocks");
    CHECK(e[28] == 0x01 && e[29] == 0x02 && e[30] == 0x00,
          "513 nibbles must encode LE as 01 02 00");
}

static void test_dir_entry_data71(void)
{
    unsigned char e[LIF71_ENTRY_SIZE];
    unsigned long blocks;

    /* DATA71: 10 records of 16 bytes = 160 bytes = 1 block; record count
     * and record size are little-endian (lifutils lif_dir_utils.c) */
    blocks = lif71_dir_entry(e, "DATA", LIF71_TYPE_DATA71, 5, 0, 10, 16);
    CHECK(e[10] == 0xE0 && e[11] == 0xF0, "DATA71 type bytes");
    CHECK(blocks == 1, "160 bytes must occupy 1 block");
    CHECK(e[28] == 0x0A && e[29] == 0x00, "LE record count at offset 28");
    CHECK(e[30] == 0x10 && e[31] == 0x00, "LE record length at offset 30");

    /* parse back */
    {
        lif71_dir_entry_info info;
        CHECK(lif71_parse_dir_entry(e, &info) == 0, "DATA71 parses");
        CHECK(info.records == 10 && info.record_len == 16, "LE fields back");
        CHECK(info.length_bytes == 160, "DATA71 length in bytes");
    }
}

/* SDATA against the real 71-emitted dat1.lif entry: name DAT1, type
 * E0D0, 30 blocks, 20 records of 8 bytes as big-endian 16-bit count. */
static void test_parse_sdata_fixture(void)
{
    lif71_dir_entry_info info;

    CHECK(lif71_parse_dir_entry(dat1_lif, &info) == 0, "dat1.lif parses");
    CHECK(strcmp(info.name, "DAT1      ") == 0, "dat1 name");
    CHECK(info.type == LIF71_TYPE_SDATA, "dat1 type must be SDATA");
    CHECK(info.records == 20, "dat1 must report 20 records");
    CHECK(info.length_bytes == 160, "20 records of 8 bytes");
    CHECK(info.length_nibs == 0, "SDATA is not in the nibble family");

    /* encoding must reproduce the fixture layout for the same data */
    {
        unsigned char e[LIF71_ENTRY_SIZE];
        lif71_dir_entry(e, "dat1", LIF71_TYPE_SDATA, 2, 0, 20, 0);
        CHECK(e[28] == 0x00 && e[29] == 0x14, "BE 20 at bytes 28..29");
        CHECK(get_32_be(e + 16) == 1, "160 bytes = 1 block");
    }
}

static void test_end_entry(void)
{
    unsigned char e[LIF71_ENTRY_SIZE];
    lif71_end_entry(e);
    CHECK(e[10] == 0xFF && e[11] == 0xFF, "end entry type must be 0xFFFF");
}

static void test_file_header_roundtrip(void)
{
    lif71_file_header in, out;
    unsigned char nib[LIF71_HEADER_NIBS];

    memset(&in, 0, sizeof in);
    strcpy(in.name, "WORK");           /* encode pads with spaces */
    in.type = LIF71_TYPE_BASIC71;
    in.flags = 3;
    in.copy_code = LIF71_COPY_SECURE;
    in.link_offset = 0x11;             /* live empty BASIC file value */
    in.time[0] = 5; in.time[1] = 4; in.time[2] = 0; in.time[3] = 2;  /* 20:45 */
    in.date[0] = 4; in.date[1] = 0; in.date[2] = 9; in.date[3] = 0;
    in.date[4] = 6; in.date[5] = 8;                                    /* 86/09/04 */
    in.link_offset = 0x9ABCDu;

    lif71_encode_file_header(nib, &in);
    CHECK(lif71_decode_file_header(nib, &out) == 0, "round-trip must decode");
    CHECK(strcmp(out.name, "WORK    ") == 0, "name must be space padded");
    CHECK(out.type == LIF71_TYPE_BASIC71, "type must round-trip");
    CHECK(out.flags == 3, "flags must round-trip");
    CHECK(out.copy_code == LIF71_COPY_SECURE, "copy code must round-trip");
    CHECK(out.link_offset == 0x9ABCDu, "link offset must round-trip");
    CHECK(out.time[0] == 5 && out.time[3] == 2, "time nibbles verbatim");
    CHECK(out.date[5] == 8, "date nibbles verbatim");
}

static void test_file_header_nibble_layout(void)
{
    /* exact nibble sequence for a known header: the nibble-reversed
     * convention. 'H' = 0x48 -> memory nibbles (8,4); type 0xE214 ->
     * (4,1,2,E); next 0x000AB -> (B,0,A,0,0). */
    lif71_file_header h;
    unsigned char nib[LIF71_HEADER_NIBS];
    static const unsigned char expected[LIF71_HEADER_NIBS] = {
        /* W=0x57 O=0x4F R=0x52 K=0x4B <4 spaces>, each char (lo,hi) */
        7,5, 0xF,4, 2,5, 0xB,4, 0,2, 0,2, 0,2, 0,2,
        4,1,2,0xE,                        /* type 0xE214 LSB-first */
        0,                                /* flags */
        0,                                /* copy code */
        0,0,0,0, 0,0,0,0,0,0,            /* time/date */
        0xB,0xA,0,0,0                     /* link 0x000AB LSB-first */
    };
    /* the live empty BASIC file (workfile) stored link nibbles 1,1,0,0,0
     * = 0x11 = 17: next header = 32+17 = 49 = 37 header + 12 subheader */

    memset(&h, 0, sizeof h);
    strcpy(h.name, "WORK");
    h.type = LIF71_TYPE_BASIC71;
    h.link_offset = 0xAB;
    lif71_encode_file_header(nib, &h);
    CHECK(byte_eq(nib, expected, LIF71_HEADER_NIBS),
          "encoded nibbles must follow the nibble-reversed convention");

    /* decoding garbage (unknown type) must be rejected, not crash */
    memset(nib, 0, sizeof nib);
    CHECK(lif71_decode_file_header(nib, &h) == -1,
          "type 0 must be rejected as not-a-file-header");
}

static void test_span_and_body(void)
{
    lif71_file_header h;

    /* link is an offset from its own position (nibble 32): the live empty
     * BASIC file stores 0x11 -> span 49 = 37 header + 12 subheader */
    memset(&h, 0, sizeof h);
    h.type = LIF71_TYPE_BASIC71;
    h.link_offset = 0x11;
    CHECK(lif71_file_span(&h) == 49, "empty BASIC span must be 49 nibbles");
    CHECK(lif71_body_nibbles(&h, 49) == 0, "empty BASIC has no body");

    h.link_offset = 0x100;
    CHECK(lif71_file_span(&h) == 32 + 0x100, "span = 32 + link offset");
    CHECK(lif71_body_nibbles(&h, 32 + 0x100) == 32 + 0x100 - 37 - 12,
          "BASIC body must subtract header and subheader");

    h.link_offset = 0;                 /* last file: caller derives span */
    CHECK(lif71_file_span(&h) == 0, "terminal link reports span 0");

    h.type = LIF71_TYPE_TEXT;
    h.link_offset = 0x100;
    CHECK(lif71_body_nibbles(&h, 32 + 0x100) == 32 + 0x100 - 37,
          "TEXT has no subheader");
    CHECK(lif71_body_nibbles(&h, 37) == 0, "header-only file has no body");
    CHECK(lif71_body_nibbles(&h, 30) == 0, "short span must not underflow");
}

static void test_pack_roundtrip(void)
{
    unsigned char nib[7] = { 8,4, 5,4, 0xC,4, 0xF };
    unsigned char bytes[4];
    unsigned char back[8];

    CHECK(lif71_pack_nibbles(bytes, nib, 7) == 4, "7 nibbles pack to 4 bytes");
    CHECK(bytes[0] == 0x48 && bytes[1] == 0x45 && bytes[2] == 0x4C,
          "nibble pairs must reproduce character values");
    CHECK(bytes[3] == 0x0F, "odd trailing nibble lands in the low nibble");
    CHECK(lif71_unpack_nibbles(back, bytes, 4) == 8, "unpack yields 8 nibbles");
    CHECK(byte_eq(back, nib, 7), "round-trip must preserve nibbles");
}

/* Validate the parser against the real 71-emitted memt.lif entry:
 * name "MEM", type LEX71 (0xE208), 4 blocks, 1917 data nibbles (0x77D). */
static void test_parse_real_fixture(void)
{
    lif71_dir_entry_info info;

    CHECK(lif71_parse_dir_entry(memt_lif, &info) == 0,
          "memt.lif first entry must be a regular entry");
    CHECK(strcmp(info.name, "MEM       ") == 0,
          "name must read MEM with space padding");
    CHECK(info.type == LIF71_TYPE_LEX71, "type must be LEX71 0xE208");
    CHECK(info.blocks == 4, "4 blocks: 1024 data bytes + 32-byte entry");
    CHECK(info.length_nibs == 1917, "length must be 1917 nibbles (0x77D)");
    CHECK(info.misc[4] == 0x00 && info.misc[5] == 0x00,
          "length field is 3 bytes, last misc byte zero");

    /* the end marker must be recognized as such */
    {
        unsigned char end[LIF71_ENTRY_SIZE];
        lif71_end_entry(end);
        CHECK(lif71_parse_dir_entry(end, &info) == 1,
              "end-of-directory marker must parse as marker");
    }
    /* a purged entry (type 0) is not a file */
    {
        unsigned char purged[LIF71_ENTRY_SIZE];
        memcpy(purged, memt_lif, sizeof purged);
        purged[10] = purged[11] = 0;
        CHECK(lif71_parse_dir_entry(purged, &info) == -1, "a purged entry must be rejected");
    }
}

static void test_export_selection(void)
{
    unsigned char nibbles[13] = {1, 2, 3};
    lif71_file files[] = {
        {{"PROG", LIF71_TYPE_BASIC71, 1}, 13, nibbles},
        {{"SECRET", LIF71_TYPE_BASIC71, 2}, 13, nibbles},
        {{"FORTH", LIF71_TYPE_FORTH71, 3}, 13, nibbles},
        {{"KEYS", LIF71_TYPE_KEY71}, 0, nibbles},
        {{"prog", LIF71_TYPE_BIN71}, 13, nibbles}
    };
    unsigned char selected[] = {1, 1, 1, 1, 0};
    size_t size;
    unsigned char *image = lif71_build_image(files, selected, 5, &size);
    CHECK(image != NULL, "export selected files");
    if (!image) return;
    const unsigned char *dir = image + 2 * LIF71_BLOCK_SIZE;
    CHECK(get_16_be(dir + 10) == 0xE215, "SECURE BASIC");
    CHECK(get_16_be(dir + 32 + 10) == 0xE216, "PRIVATE BASIC");
    CHECK(get_16_be(dir + 64 + 10) == 0xE218, "FORTH type ignores flags");
    CHECK(image[3 * LIF71_BLOCK_SIZE] == 0x21 && dir[28] == 13, "packed odd nibble count");
    CHECK(size == 7 * LIF71_BLOCK_SIZE && get_32_be(image + 32) == 7,
          "empty KEY file needs a sector within the volume");
    CHECK(get_32_be(dir + 96 + 12) == 6 && get_32_be(dir + 96 + 16) == 1,
          "empty KEY entry matches the final sector");
    free(image);

    selected[4] = 1;
    image = lif71_build_image(files, selected, 5, &size);
    CHECK(image == NULL, "case-folded duplicate names rejected");
    free(image);
}

int main(void)
{
    test_export_selection();
    test_volume_header();
    test_dir_entry_basic();
    test_dir_entry_rounding();
    test_dir_entry_data71();
    test_end_entry();
    test_file_header_roundtrip();
    test_file_header_nibble_layout();
    test_span_and_body();
    test_pack_roundtrip();
    test_parse_real_fixture();
    test_parse_sdata_fixture();

    if (failures == 0) {
        printf("lif71 codec: all tests passed\n");
        return 0;
    }
    fprintf(stderr, "lif71 codec: %d failure(s)\n", failures);
    return 1;
}
