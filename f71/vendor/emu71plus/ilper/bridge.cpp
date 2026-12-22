/*
 * C interface to the ILPer-derived HP-IL disk drive in Emu71+.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "Ildrive.h"
#include <new>

struct HPILDRIVE
{
	CIldrive device;
	HPILDRIVE(const char *id,uint8_t defaddr,HPILDRIVE_MEDIA *media,bool autoExtAddr,
	          HPILDRIVE_TRACE trace,void *traceContext)
		: device(id,defaddr,media,autoExtAddr,trace,traceContext) { }
};

extern "C" HPILDRIVE *HpilDriveCreate(const char *id,uint8_t defaddr,HPILDRIVE_MEDIA *media,
                                      int autoExtAddr,HPILDRIVE_TRACE trace,void *traceContext)
{
	try
	{
		return new HPILDRIVE(id,defaddr,media,autoExtAddr != 0,trace,traceContext);
	}
	catch (const std::bad_alloc&)
	{
		return NULL;
	}
}

extern "C" void HpilDriveDestroy(HPILDRIVE *drive)
{
	delete drive;
}

extern "C" uint16_t HpilDriveFrame(HPILDRIVE *drive,uint16_t frame)
{
	return drive->device.Device(frame);
}

extern "C" void HpilDriveResetLoop(HPILDRIVE *drive)
{
	drive->device.ResetLoop();
}

extern "C" void HpilDriveSetMedia(HPILDRIVE *drive,HPILDRIVE_MEDIA *media)
{
	drive->device.SetMedia(media);
}
