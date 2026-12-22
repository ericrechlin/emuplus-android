// Host unit test for the RLE4/RLE8 bitmap decoder (cpp/bmp-rle.c), which
// decodes BMP faceplates from user-chosen KML folders. Build it with an app's
// core headers (bmp-rle.c includes core/pch.h) and AddressSanitizer: every
// buffer is allocated at its exact size, so any read or write past it fails.
//
// GPL-2.0-or-later.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/pch.h"
#include "bmp-rle.h"

static int failures;
#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); failures++; } } while (0)

static BITMAPINFOHEADER header(LONG width, LONG height, WORD bits) {
	return (BITMAPINFOHEADER) {
		.biSize = sizeof(BITMAPINFOHEADER), .biWidth = width, .biHeight = height,
		.biBitCount = bits, .biCompression = bits == 8 ? BI_RLE8 : BI_RLE4
	};
}

// Decode stream into an exact-size image; returns the decoder's error flag and
// copies the image to out (when not NULL).
static BOOL decode(BITMAPINFOHEADER h, const BYTE *data, size_t length, BYTE *out) {
	BYTE *stream = malloc(length ? length : 1);
	memcpy(stream, data, length);
	BMPFILE bmp = { 0, (DWORD) length, stream };
	size_t bytes = RleBmpImageBytes(&h);
	BYTE *bits = malloc(bytes ? bytes : 1);
	BOOL failed = DecodeRleBmp(bits, &h, &bmp);
	if (out && bytes) memcpy(out, bits, bytes);
	free(bits);
	free(stream);
	return failed;
}

int main(void) {
	static const struct { LONG width, height; WORD depth; size_t bytes; } sizes[] = {
		{ 2, 2, 8, 8 }, { 3, 1, 4, 4 }, // padded rows
		{ 2, 0, 8, 0 }, { 0, 2, 8, 0 }, { 2, 2, 24, 0 },
		{ 0x7fffffff, 0x7fffffff, 8, 0 }
	};
	for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
		BITMAPINFOHEADER h = header(sizes[i].width, sizes[i].height, sizes[i].depth);
		CHECK(RleBmpImageBytes(&h) == sizes[i].bytes, "padded image size or invalid header");
	}

	// --- a valid RLE8 image: runs, end of line, end of bitmap ---
	{
		static const BYTE stream[] = { 2, 5, 0, 0, 2, 7, 0, 1 };
		BYTE image[8];
		CHECK(!decode(header(2, 2, 8), stream, sizeof stream, image), "a valid RLE8 stream decodes");
		CHECK(image[0] == 5 && image[1] == 5, "row 0 holds the first run");
		CHECK(image[4] == 7 && image[5] == 7, "row 1 holds the second run");
	}

	// RLE4: a three-pixel alternating run, then literals starting on a low nibble.
	{
		static const BYTE stream[] = { 3, 0x12, 0, 3, 0x34, 0x50, 0, 1 };
		BYTE image[4];
		CHECK(!decode(header(6, 1, 4), stream, sizeof stream, image), "a valid RLE4 stream decodes");
		CHECK(!memcmp(image, (BYTE[]){ 0x12, 0x13, 0x45, 0 }, 4), "packed RLE4 pixels and padding");
	}

	// --- invalid headers fail without touching the stream ---
	{
		static const BYTE stream[] = { 2, 5, 0, 1 };
		CHECK(decode(header(2, 0, 8), stream, sizeof stream, NULL), "a zero height fails");
		CHECK(decode(header(2, 2, 16), stream, sizeof stream, NULL), "16 bits per pixel fails");
	}

	// --- hostile streams stay inside the image and the stream ---
	{
		static const BYTE longRun[] = { 255, 1, 255, 2, 0, 1 };           // runs wider than the image
		decode(header(2, 2, 8), longRun, sizeof longRun, NULL);
		static const BYTE delta[] = { 0, 2, 255, 255, 2, 3, 0, 1 };        // a delta past the end
		decode(header(2, 2, 8), delta, sizeof delta, NULL);
		static const BYTE absolute[] = { 0, 16, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0, 1 };
		decode(header(2, 2, 8), absolute, sizeof absolute, NULL);         // absolute run past the row
		static const BYTE absolute4[] = { 0, 9, 0x12, 0x34, 0x56, 0x78, 0x9a, 0, 1 };
		decode(header(3, 1, 4), absolute4, sizeof absolute4, NULL);       // 4-bit absolute run
		static const BYTE truncated[] = { 0, 200, 1, 2 };                  // absolute run past the stream
		CHECK(decode(header(2, 2, 8), truncated, sizeof truncated, NULL), "a truncated stream fails");
		CHECK(decode(header(2, 2, 8), truncated, 0, NULL), "an empty stream fails");
	}

	// --- deltas that carry the position to just below 2^32: the run after them must not be written ---
	{
		// 4096 pixels in one row; the deltas add up to 2^32 - 2 = 4096 * (255 * 4112 + 15) + 255 * 16 + 14
		enum { DELTAS = 4113 };
		static BYTE stream[DELTAS * 4 + 4];
		BYTE *p = stream;
		for (int i = 0; i < DELTAS; ++i) {
			*p++ = 0; *p++ = 2;
			*p++ = i < 16 ? 255 : i == 16 ? 14 : 0;     // columns
			*p++ = i < DELTAS - 1 ? 255 : 15;            // rows
		}
		*p++ = 4; *p++ = 9;                              // a run of four pixels
		*p++ = 0; *p++ = 1;
		decode(header(4096, 1, 8), stream, sizeof stream, NULL);
		BYTE *absolute = malloc(sizeof stream + 4);
		memcpy(absolute, stream, DELTAS * 4);
		memcpy(absolute + DELTAS * 4, (BYTE[]){ 0, 4, 1, 2, 3, 4, 0, 1 }, 8);   // four literal pixels
		decode(header(4096, 1, 8), absolute, DELTAS * 4 + 8, NULL);
		free(absolute);
	}

	if (failures) {
		fprintf(stderr, "bmp-rle: %d check(s) failed\n", failures);
		return 1;
	}
	printf("bmp-rle: all tests passed\n");
	return 0;
}
