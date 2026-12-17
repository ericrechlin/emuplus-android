/*
 *   hpildrive.h
 *
 *   This file is part of Emu71
 *
 *   A disc drive on the HP-IL loop inside Emu71+
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */

#if !defined _HPILDRIVE_H
#define _HPILDRIVE_H

// The drive is the HP-IL interface of a mass storage device and its command
// set; the medium behind it is HPILDRIVE_MEDIA. The code has no dependency on
// Windows and compiles into the tests on the host as it is.

#include <stdint.h>
#include "LIF.H"

// what read() and write() return, and what the controller reads back with SST
#define HPIL_DRIVE_NO_MEDIUM	0x14	// the medium is not there
#define HPIL_DRIVE_ERROR		0x18	// it did not take the command
#define HPIL_DRIVE_SEEK			0x1C	// a record address beyond the medium
#define HPIL_DRIVE_PROTECTED	0x1D	// the medium is write protected, or did not take the data

typedef struct HPILDRIVE_MEDIA HPILDRIVE_MEDIA;

// the medium of a drive: sectors of 256 bytes
struct HPILDRIVE_MEDIA
{
	uint32_t sectors;			// the size of the medium in sectors: what the drive tells of it (DDT 6 and DDT 7)
	int present;				// 0: there is no medium: nothing can be read or written until it is formatted
	uint32_t tracks;			// its layout, as DDT 6 gives it and the volume header keeps it
	uint32_t surfaces;
	uint32_t blocks;
	int writable;				// 0: the medium is write protected

	// A read or a write of one sector: 0, or a status byte. A format makes
	// the medium blank; it is the only way a medium that is not there comes
	// into being. The fields above are right again when it returns.
	int (*read)(HPILDRIVE_MEDIA *media,uint32_t sector,uint8_t buf[LIF_SECTOR]);
	int (*write)(HPILDRIVE_MEDIA *media,uint32_t sector,const uint8_t buf[LIF_SECTOR]);
	int (*format)(HPILDRIVE_MEDIA *media);
};

// Opaque handle to one ILPer-derived device. Serialize media changes and
// frame delivery on the caller's loop or under its drive lock.
typedef struct HPILDRIVE HPILDRIVE;
typedef void (*HPILDRIVE_TRACE)(void *context,const char *line);

#ifdef __cplusplus
extern "C" {
#endif

// The device copies id. The caller keeps media alive until detached.
HPILDRIVE *HpilDriveCreate(const char *id,uint8_t defaddr,HPILDRIVE_MEDIA *media,
                          int autoExtAddr,HPILDRIVE_TRACE trace,void *traceContext);
void HpilDriveDestroy(HPILDRIVE *drive);
uint16_t HpilDriveFrame(HPILDRIVE *drive,uint16_t frame);
void HpilDriveResetLoop(HPILDRIVE *drive);
void HpilDriveSetMedia(HPILDRIVE *drive,HPILDRIVE_MEDIA *media);

#ifdef __cplusplus
}
#endif

#endif
