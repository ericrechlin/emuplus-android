// Android: the RLE4/RLE8 bitmap decoder of the Win32 layer, in its own file so
// tests/fuzz can drive it. GPL-2.0-or-later, like win32-layer.c.
#include "core/pch.h"
#include "bmp-rle.h"

#define WIDTHBYTES(bits) ((((bits) + 31) / 32) * 4)

size_t RleBmpImageBytes(const BITMAPINFOHEADER *lpbi) {
	// Decoded size of a bottom-up 4- or 8-bit bitmap, or 0 if it is invalid or larger
	// than RLE_BMP_MAX_BYTES (the DWORD arithmetic of the decoder must not wrap).
	if (lpbi->biWidth <= 0 || lpbi->biHeight == 0 || (lpbi->biBitCount != 4 && lpbi->biBitCount != 8))
		return 0;
	uint64_t stride = WIDTHBYTES((uint64_t) lpbi->biWidth * lpbi->biBitCount);
	uint64_t height = lpbi->biHeight < 0 ? -(int64_t) lpbi->biHeight : (uint64_t) lpbi->biHeight;
	uint64_t bytes = stride * height;
	return bytes > RLE_BMP_MAX_BYTES ? 0 : (size_t) bytes;
}

// RLE decode from Christoph Giesselink in FILES.C from Emu48forPocketPC v125
static BOOL ReadRleBmpByte(LPBMPFILE pBmp, BYTE *n) {
	// outside BMP file
	if (pBmp->dwPos >= pBmp->dwFileSize)
		return TRUE;

	*n = pBmp->pbyFile[pBmp->dwPos++];
	return FALSE;
}

BOOL DecodeRleBmp(LPBYTE ppvBits, BITMAPINFOHEADER CONST *lpbi, LPBMPFILE pBmp) {
	BYTE byLength, byColorIndex;
	DWORD dwPos, dwRow, dwSizeImage, dwPixelPerLine;
	BOOL bDecoding;

	_ASSERT(ppvBits != NULL);                // destination
	_ASSERT(lpbi != NULL);                    // BITMAPINFOHEADER
	_ASSERT(pBmp != NULL);                    // bitmap data

	// valid bit count for RLE bitmaps
	_ASSERT(lpbi->biBitCount == 4 || lpbi->biBitCount == 8);

	// wrong bit count for compressed bitmap, top-down, empty or oversized bitmap
	if ((lpbi->biBitCount != 4 && lpbi->biBitCount != 8) || lpbi->biHeight <= 0 || lpbi->biWidth <= 0)
		return TRUE;
	if (RleBmpImageBytes(lpbi) == 0)
		return TRUE;

	bDecoding = TRUE;                        // RLE decoder running
	dwPos = dwRow = 0;                        // reset absolute position and row counter

	// image size
	_ASSERT(lpbi->biHeight >= 0);
	dwSizeImage = (DWORD) RleBmpImageBytes(lpbi);

	ZeroMemory(ppvBits, dwSizeImage);        // clear bitmap

	// image size in pixel
	dwSizeImage *= (8 / lpbi->biBitCount);

	// no. of pixels per line
	dwPixelPerLine = dwSizeImage / lpbi->biHeight;

	do {
		// length information is WORD aligned
		_ASSERT(((DWORD) &pBmp->pbyFile[pBmp->dwPos] % sizeof(WORD)) == 0);
		if (ReadRleBmpByte(pBmp, &byLength)) return TRUE;
		if (ReadRleBmpByte(pBmp, &byColorIndex)) return TRUE;

		if (byLength)                        // length information
		{
			// check for buffer overflow (deltas can carry dwPos up to 2^32, so the sum may wrap)
			if (dwPos > dwSizeImage || byLength > dwSizeImage - dwPos) {
				// write rest of data until buffer full
				byLength = (dwPos > dwSizeImage) ? 0 : (BYTE) (dwSizeImage - dwPos);
				bDecoding = FALSE;            // abort
			}

			if (lpbi->biBitCount == 4)        // RLE4
			{
				BYTE byColor[2];
				UINT s, d;

				// split into upper/lower nibble
				byColor[0] = byColorIndex >> 4;
				byColor[1] = byColorIndex & 0x0F;

				s = 0;                        // source nibble selector [0/1]
				d = (~dwPos & 1) * 4;        // destination shift [0/4]

				while (byLength-- > 0) {
					// write nibble to memory
					_ASSERT((byColor[s] & 0xF0) == 0);
					ppvBits[dwPos++ / 2] |= (byColor[s] << d);
					s ^= 1;                    // next source nibble
					d ^= 4;                    // next destination shift
				}
			} else                            // RLE8
			{
				while (byLength-- > 0)
					ppvBits[dwPos++] = byColorIndex;
			}
		} else                                // escape sequence
		{
			switch (byColorIndex) {
				case 0: // End of Line
					dwPos = ++dwRow * dwPixelPerLine;
					break;
				case 1: // End of Bitmap
					bDecoding = FALSE;
					break;
				case 2: // Delta
					// column offset
					if (ReadRleBmpByte(pBmp, &byColorIndex)) return TRUE;
					dwPos += byColorIndex;
					// row offset
					if (ReadRleBmpByte(pBmp, &byColorIndex)) return TRUE;
					dwRow += byColorIndex;
					dwPos += dwPixelPerLine * byColorIndex;
					break;
				default: // absolute mode
					// check for buffer overflow (as above, without a sum that can wrap)
					if (dwPos > dwSizeImage || byColorIndex > dwSizeImage - dwPos) {
						// write rest of data until buffer full
						byColorIndex = (dwPos > dwSizeImage) ? 0 : (BYTE) (dwSizeImage - dwPos);
						bDecoding = FALSE;        // abort
					}

					if (lpbi->biBitCount == 4)    // RLE4
					{
						BYTE byColor, byColorPair;
						UINT s, d;

						d = (~dwPos & 1) * 4;    // destination shift [0/4]

						for (s = 0; s < byColorIndex; ++s) {
							if ((s & 1) == 0)    // upper nibble
							{
								// fetch color pair
								if (ReadRleBmpByte(pBmp, &byColorPair)) return TRUE;

								// get upper nibble
								byColor = (byColorPair >> 4);
							} else                // lower nibble
							{
								// get lower nibble
								byColor = (byColorPair & 0x0F);
							}

							// write nibble to memory
							_ASSERT((byColor & 0xF0) == 0);
							ppvBits[dwPos++ / 2] |= (byColor << d);
							d ^= 4;                // next destination shift
						}

						// for odd byte length detection
						byColorIndex = (BYTE) ((byColorIndex + 1) >> 1);
					} else                        // RLE8
					{
						if (pBmp->dwPos + byColorIndex > pBmp->dwFileSize) return TRUE;
						CopyMemory(ppvBits + dwPos, &pBmp->pbyFile[pBmp->dwPos], byColorIndex);
						dwPos += byColorIndex;
						pBmp->dwPos += byColorIndex;
					}
					// word align on odd byte length
					if (byColorIndex & 1) ++pBmp->dwPos;
					break;
			}
		}
	} while (bDecoding);
	return FALSE;
}

