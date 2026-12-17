// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

// The DOSLINK device of the HP-IL loop of Emu71+ for Android:
// accessory ID 78, address 29, one byte per data frame, EOT at the end of the
// file. The input is a file of the app that COPY :DOSLINK sends, the output a
// file of the app that COPY ... TO :DOSLINK writes; the Java side stages the
// first and exports the second with the Storage Access Framework. Plain C
// types: the device is C++ (android-doslink.cpp), the loop is C.

#ifndef ANDROID_DOSLINK_H
#define ANDROID_DOSLINK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
	char inPath[1024];						// the file COPY :DOSLINK sends, "" when there is none
	char outPath[1024];						// where COPY ... TO :DOSLINK writes, "" when there is none
	int present;							// the device is on the loop
	int wrote;								// bytes went to the output since it was chosen
} HPILDOSLINK;

int HpilDoslinkSet(const char *inPath, const char *outPath);	// the files of the device; 1 when they changed
void HpilDoslinkStatus(HPILDOSLINK *status);
void HpilDoslinkClearPointer(void);				// ILPer's "C": the next read and write start at the beginning
int HpilDoslinkEnabled(void);					// the device is on the loop
int HpilDoslinkPosition(void);					// 2 (last on the loop) with files, else 0 (off)
uint16_t HpilDoslinkFrame(uint16_t frame);
void HpilDoslinkInit(void);						// an HP-IL interface was mounted
void HpilDoslinkReset(void);					// SDC/DCL, or a change of the loop
void HpilDoslinkShutdown(void);					// the document goes away

#ifdef __cplusplus
}
#endif

#endif // ANDROID_DOSLINK_H
