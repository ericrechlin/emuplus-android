// libFuzzer target for the Win32 layer's RLE4/RLE8 bitmap decoder (bmp-rle.c),
// which decodes BMP faceplates from user-chosen KML folders.
// Input: 5 header bytes (width, signed height, bit count), then the RLE stream.
// The stream is copied to an exact-size buffer so AddressSanitizer reports any
// read past it, and the image buffer is exactly RleBmpImageBytes() long.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "core/pch.h"
#include "bmp-rle.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size < 5) return 0;
	BITMAPINFOHEADER header;
	memset(&header, 0, sizeof header);
	header.biSize = sizeof header;
	header.biWidth = (data[0] | (data[1] & 0x03) << 8) - 1;           // -1 .. 1022
	header.biHeight = (data[2] | (data[3] & 0x07) << 8) - 1024;       // -1024 .. 1023
	header.biBitCount = (data[4] & 1) ? 8 : 4;
	header.biCompression = header.biBitCount == 8 ? BI_RLE8 : BI_RLE4;
	if (data[4] & 2) header.biBitCount = data[4] >> 2;                // invalid counts too

	size_t length = size - 5;
	BYTE *stream = malloc(length ? length : 1);
	memcpy(stream, data + 5, length);
	BMPFILE bmp = { 0, (DWORD) length, stream };

	size_t bytes = RleBmpImageBytes(&header);
	BYTE *bits = malloc(bytes ? bytes : 1);
	BOOL failed = DecodeRleBmp(bits, &header, &bmp);
	if (!bytes && !failed) abort();                                   // an invalid header must fail
	free(bits);
	free(stream);
	return 0;
}
