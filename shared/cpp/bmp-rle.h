// RLE4/RLE8 bitmap decoding for the Win32 layer (CreateDIBitmap).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define RLE_BMP_MAX_BYTES (64u * 1024 * 1024)

typedef struct _BmpFile {
	DWORD dwPos;                            // actual reading pos
	DWORD dwFileSize;                        // file size
	LPBYTE pbyFile;                            // buffer
} BMPFILE, FAR *LPBMPFILE, *PBMPFILE;

// Bytes of the decoded image, or 0 when the header is invalid or too large.
size_t RleBmpImageBytes(const BITMAPINFOHEADER *lpbi);
// Decode into ppvBits, which holds RleBmpImageBytes(lpbi) bytes. TRUE on error.
BOOL DecodeRleBmp(LPBYTE ppvBits, BITMAPINFOHEADER CONST *lpbi, LPBMPFILE pBmp);
