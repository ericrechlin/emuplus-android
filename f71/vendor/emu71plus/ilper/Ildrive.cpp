//////////////////////////////////////////////////////////////////////
// ILPER 2.4 for Windows
// Copyright (c) 2008-2015  J-F Garnier
// Visual C++ version by Christoph Giesselink 2020
//
// Ildrive.cpp: implementation of the CIldrive class.
//
//////////////////////////////////////////////////////////////////////

// Adapted for Emu71+ from ILPer 2.43 under GPL-2.0-or-later.

#include "Ildrive.h"
#include <cassert>
#include <cstdio>
#include <cstring>

#if defined(_MSC_VER) && _MSC_VER < 1300
#define snprintf _snprintf					// the C library of Visual C++ 6
#endif

CIldrive::CIldrive(const char *id, uint8_t defaddr, HPILDRIVE_MEDIA *media, bool autoExtAddr,
                   HPILDRIVE_TRACE trace, void *traceContext)
	: CIldevBase(autoExtAddr), m_trace(trace), m_traceContext(traceContext)
{
	m_byAID = 16;							// mass storage
	m_byDEFADDR = defaddr;
	m_strDID = id;
	SetMedia(media);
}

void CIldrive::SetMedia(HPILDRIVE_MEDIA *media)
{
	m_media = media;
	m_mediaStatus = 0;
	m_byDevl = m_byDevt = 31;
	ClearDevice();
}

void CIldrive::ResetLoop()
{
	ResetAddress();
	SetMedia(m_media);
}

uint8_t CIldrive::GetILStatus(WORD& status)
{
	status = m_mediaStatus;
	m_mediaStatus &= 0xE0;					// the ROM can initialize after a failed CAT
	return 1;
}

void CIldrive::Note(const char *event, uint32_t value, unsigned status) const
{
	if (m_trace == NULL) return;
	char line[64];
	snprintf(line,sizeof(line),"%s %lu %u",event,static_cast<unsigned long>(value),status);
	m_trace(m_traceContext,line);
}

// The media adapter owns file I/O, compact image tails, and LIF header repair.
void CIldrive::rrec(bool prefetch)
{
	int status = 0;

	if (m_media == NULL || !m_media->present || m_media->read == NULL)
		status = HPIL_DRIVE_NO_MEDIUM;
	else if (m_record < m_media->sectors)
	{
		status = m_media->read(m_media,m_record,m_byBuf0);
		if (status == 0)
		{
			if (!prefetch) m_mediaStatus = 0;
			Note("read",m_record,0);
			return;
		}
	}
	else if (!prefetch)
		status = HPIL_DRIVE_SEEK;

	memset(m_byBuf0,0xFF,sizeof(m_byBuf0));
	if (!prefetch || m_mediaStatus == 0)
		m_mediaStatus = static_cast<uint8_t>(status);
	Note(status == HPIL_DRIVE_NO_MEDIUM ? "read-nomedia" :
	     m_media != NULL && m_record >= m_media->sectors ? "read-eof" : "read",
	     m_record,status);
}

void CIldrive::wrec()
{
	if (m_media == NULL || !m_media->present || m_media->write == NULL)
	{
		m_mediaStatus = HPIL_DRIVE_NO_MEDIUM;
		Note("write-nomedia",m_record,m_mediaStatus);
	}
	else if (!m_media->writable)
	{
		m_mediaStatus = HPIL_DRIVE_PROTECTED;
		Note("write-ro",m_record,m_mediaStatus);
	}
	else if (m_record >= m_media->sectors)
	{
		m_mediaStatus = HPIL_DRIVE_SEEK;
		Note("write-range",m_record,m_mediaStatus);
	}
	else
	{
		m_mediaStatus = static_cast<uint8_t>(m_media->write(m_media,m_record,m_byBuf0));
		Note("write",m_record,m_mediaStatus);
	}
}

void CIldrive::format_disc()
{
	if (m_media == NULL || m_media->format == NULL)
		m_mediaStatus = HPIL_DRIVE_NO_MEDIUM;
	else if (!m_media->writable)
		m_mediaStatus = HPIL_DRIVE_PROTECTED;
	else
		m_mediaStatus = static_cast<uint8_t>(m_media->format(m_media));
	Note(m_mediaStatus == HPIL_DRIVE_PROTECTED ? "format-ro" : "format",
	     m_media != NULL ? m_media->sectors : 0,m_mediaStatus);
}

uint32_t CIldrive::LastSectorNo() const
{
	return m_media != NULL && m_media->sectors != 0 ? m_media->sectors - 1 : 0;
}

void CIldrive::seekRecord()
{
	if (m_media == NULL || !m_media->present)
		m_mediaStatus = HPIL_DRIVE_NO_MEDIUM;
	else if (m_wPe0 > LastSectorNo())
		m_mediaStatus = HPIL_DRIVE_SEEK;
	else
	{
		m_record = m_wPe0;
		m_mediaStatus = 0;
	}
	Note("seek",m_wPe0,m_mediaStatus);
}

// ******************************************
// copybuf()
//
// copy buffer 0 to buffer 1
// ******************************************

void CIldrive::copybuf()
{
	size_t i;

	m_lOc = 0;

	assert(sizeof(m_byBuf1) == sizeof(m_byBuf0));

	for (i = 0; i < sizeof(m_byBuf1); ++i)
	{
		m_byBuf1[i] = m_byBuf0[i];
	}
	return;
}

// ******************************************
// exchbuf()
//
// exchange buffers 0 and 1
// ******************************************

void CIldrive::exchbuf()
{
	uint8_t byVal;
	size_t i;

	m_lOc = 0;

	assert(sizeof(m_byBuf1) == sizeof(m_byBuf0));

	for (i = 0; i < sizeof(m_byBuf1); ++i)
	{
		byVal		= m_byBuf1[i];
		m_byBuf1[i] = m_byBuf0[i];
		m_byBuf0[i] = byVal;
	}
	return;
}

// ******************************************
// ClearDevice()
//
// Clear drive, reset internal pointers
// ******************************************

void CIldrive::ClearDevice()
{
	m_byFlpwr = 0;
	m_byPtout = 0;
	m_wPe0 = 0;
	m_bFpt = false;							// reset DDL4 partial sequence
	m_record = 0;								// record pointer = 0
	m_lOc = 0;								// byte pointer = 0

	memset(m_byBuf0,0xFF,sizeof(m_byBuf0));	// invalidate sector buffers
	memset(m_byBuf1,0xFF,sizeof(m_byBuf1));	// with HP41 as controller this buffer contains
											// normally a part of the DIR as cache
	return;
}

// ******************************************
// InData(WORD wFrame)
//
// receive data to disc according to DDL cmd
// ******************************************

void CIldrive::InData(WORD wFrame)
{
	switch (m_byDevl)
	{
	case 0:
	case 2:
	case 6:
		m_byBuf0[m_lOc] = wFrame & 255;
		m_lOc++;
		if (m_lOc > 255)
		{
			m_lOc = 0;
			wrec();
			m_record++;
			if (m_byFlpwr != 0)
				rrec(true);
		}
		else
		{
			if ((wFrame & 0x200) != 0)
			{
				// END
				wrec();
				if (m_byFlpwr == 0) m_record++;
			}
		}
		break;
	case 1:
		m_byBuf1[m_lOc] = wFrame & 255;
		m_lOc++;
		if (m_lOc > 255)
			m_lOc = 0;
		break;
	case 3:
		m_lOc = wFrame & 255;
		break;
	case 4:
		wFrame = wFrame & 255;
		if (m_bFpt)
		{
			m_wPe0 = m_wPe0 & 0xFF00;
			m_wPe0 = m_wPe0 | wFrame;
			seekRecord();
			m_bFpt = false;
		}
		else
		{
			m_wPe0 = m_wPe0 & 255;
			m_wPe0 = m_wPe0 | (wFrame << 8);
			m_bFpt = true;
		}
		break;
	}
	return;
}

// ******************************************
// OutData()
//
// send data from disc according to DDT cmd
// ******************************************

WORD CIldrive::OutData(WORD wFrame)
{
	if (wFrame == 0x560)	// initial SDA
	{
		m_byPtout = 0;
	}

	switch (m_byDevt)
	{
	case 0:
	case 2:
		wFrame = m_byBuf0[m_lOc];
		m_lOc++;
		if (m_lOc > 255)
		{
			m_lOc = 0;
			rrec(true);
			m_record++;
		}
		break;
	case 1:
		wFrame = m_byBuf1[m_lOc];
		m_lOc++;
		if (m_lOc > 255)
		{
			m_lOc = 0;
			m_byDevt = 15;					// send EOT on the next SDA
		}
		break;
	case 3:
		switch (m_byPtout)
		{
			case 0:
				wFrame = (m_record >> 8) & 255;
				m_byPtout++;
				break;
			case 1:
				wFrame = m_record & 255;
				m_byPtout++;
				break;
			case 2:
				wFrame = static_cast<WORD>(m_lOc) & 255;
				m_byPtout++;
				break;
			default:
				wFrame = 0x540; 			// EOT
				break;
		}
		break;
	case 6:
		if (m_byPtout < 12)
		{
			const uint32_t geometry[3] = {
				m_media != NULL ? m_media->tracks : 0,
				m_media != NULL ? m_media->surfaces : 0,
				m_media != NULL ? m_media->blocks : 0
			};
			wFrame = (geometry[m_byPtout / 4] >> (24 - 8 * (m_byPtout % 4))) & 255;
			m_byPtout++;
		}
		else
		{
			wFrame = 0x540; 				// EOT
		}
		break;
	case 7:
		switch (m_byPtout)
		{
			case 0:
				wFrame = LastSectorNo() >> 8;
				m_byPtout++;
				break;
			case 1:
				wFrame = LastSectorNo() & 255;
				m_byPtout++;
				break;
			default:
				wFrame = 0x540; 			// EOT
		}
		break;
	default:
		wFrame = 0x540; 					// EOT
	}
	return wFrame;
}

// ******************************************
// ClassCmdExt(WORD wFrame)
//
// add DDL and DDT commands
// ******************************************

WORD CIldrive::ClassCmdExt(WORD wFrame)
{
	WORD n = wFrame & 0xFF;

	switch (n >> 5)
	{
	case 5: // DDL
		n = n & 31;
		if ((m_byFstate & 0xC0) == 0x80)
		{
			m_byDevl = static_cast<uint8_t>(n);
			Note("ddl",n,0);
			switch (n)
			{
			case 0:
			case 1:
				m_byFlpwr = 0;
				break;
			case 2:
				m_lOc = 0;
				m_byFlpwr = 0;
				break;
			case 4:
				m_byFlpwr = 0;
				m_bFpt = false;
				break;
			case 5:
				format_disc();
				break;
			case 6:
				m_byFlpwr = 0x80;
				rrec();
				break;
			case 7:
				m_bFpt = false;
				m_record = 0;
				m_lOc = 0;
				break;
			case 8:
				wrec();
				if (m_byFlpwr == 0) m_record++;
				break;
			case 9:
				copybuf();
				break;
			case 10:
				exchbuf();
				break;
			}
		}
		break;
	case 6: // DDT
		n = n & 31;
		if ((m_byFstate & 0x40) == 0x40)
		{
			m_byDevt = static_cast<uint8_t>(n);
			Note("ddt",n,0);
			switch (n)
			{
			case 0:
				m_byFlpwr = 0;
				break;
			case 2:
				rrec();
				m_lOc = 0;
				m_byFlpwr = 0;
				m_record++;
				break;
			case 4:
				exchbuf();
				break;
			}
		}
		break;
	}
	return wFrame;
}
