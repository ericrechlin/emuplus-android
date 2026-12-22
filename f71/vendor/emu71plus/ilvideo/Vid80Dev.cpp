/*
 * HP-92198 loop device, adapted from ILVideo80 1.31 (Vid80Dev.cpp).
 * Copyright (C) HP-IL engine by J-F Garnier. GPL-2.0-or-later.
 */
#include <new>
#include "../ilper/IldevBase.h"
#include "video.h"

struct IlVideo : CIldevBase
{
	Terminal screen;
	int hostCols, hostRows;

	IlVideo(int cols, int rows) : CIldevBase(true)
	{
		m_byAID = 50;
		m_byDEFADDR = 31;
		m_strDID = "MC00701A\r\n";
		TerminalInit(&screen,cols,rows);
		hostCols = screen.cols;
		hostRows = screen.rows;
	}

	using CIldevBase::ResetAddress;

	WORD Frame(WORD frame, int *listened)
	{
		// The interpreter's write path can deliver listener bytes directly.
		// Leave commands and talker transfers to the shared device.
		const bool listenerData = frame < 0x400 && (m_byFstate & 0xc0) == 0x80;
		if (listened) *listened = listenerData;
		if (listenerData)
		{
			InData(frame);
			return frame;
		}
		return Device(frame);
	}

private:
	uint8_t GetILStatus(WORD &status) ILPER_OVERRIDE
	{
		status = 0x8000 | (screen.insert ? 0x10 : 0)
		       | (!screen.cursorOn ? 0x08 : 0) | (screen.pal ? 0x04 : 0)
		       | (screen.roman8 ? 0x02 : 0) | (screen.cols == 40 ? 0x01 : 0);
		return 2;
	}

	void ClearDevice() ILPER_OVERRIDE
	{
		// Clear and reset the video switches at the current host grid size.
		TerminalResize(&screen,hostCols,hostRows);
		screen.pal = screen.roman8 = screen.monitor = screen.insertMode = 0;
		TerminalClear(&screen);
	}

	void InData(WORD frame) ILPER_OVERRIDE
	{
		TerminalChar(&screen,static_cast<uint8_t>(frame));
	}
};

IlVideo *IlVideoCreate(int cols, int rows)
{
	try { return new IlVideo(cols,rows); }
	catch (const std::bad_alloc &) { return NULL; }
}

void IlVideoDestroy(IlVideo *video) { delete video; }
void IlVideoResetAddress(IlVideo *video) { video->ResetAddress(); }
Terminal *IlVideoScreen(IlVideo *video) { return &video->screen; }

void IlVideoResize(IlVideo *video, int cols, int rows)
{
	TerminalResize(&video->screen,cols,rows);
	video->hostCols = video->screen.cols;
	video->hostRows = video->screen.rows;
}

uint16_t IlVideoFrame(IlVideo *video, uint16_t frame, int *listened)
{
	return video->Frame(frame,listened);
}
