// Ildrive.h: interface for the CIldrive class.
//
//////////////////////////////////////////////////////////////////////

#if !defined(AFX_ILDRIVE_H__73BF8EF8_0604_49BD_A3E1_7CFEB115B352__INCLUDED_)
#define AFX_ILDRIVE_H__73BF8EF8_0604_49BD_A3E1_7CFEB115B352__INCLUDED_

#if _MSC_VER > 1000
#pragma once
#endif // _MSC_VER > 1000

#include "IldevBase.h"
#include "../HPILDRIVE.H"

class CIldrive ILPER_FINAL : public CIldevBase
{
public:
	CIldrive(const char *id, uint8_t defaddr, HPILDRIVE_MEDIA *media, bool autoExtAddr,
	         HPILDRIVE_TRACE trace, void *traceContext);
	void SetMedia(HPILDRIVE_MEDIA *media);
	void ResetLoop();

private:
	HPILDRIVE_MEDIA *m_media;
	HPILDRIVE_TRACE m_trace;
	void *m_traceContext;
	uint8_t m_mediaStatus;

	// disk management variables
	uint8_t m_byDevl;							// dev lstn
	uint8_t m_byDevt;							// dev tlker
	int m_lOc;								// byte pointer
	uint32_t m_record;								// record pointer
	WORD m_wPe0;
	bool m_bFpt;							// flag pointer
	uint8_t m_byFlpwr;							// flag partial write
	uint8_t m_byPtout;							// pointer out

	uint8_t m_byBuf0[LIF_SECTOR];			// buffer 0
	uint8_t m_byBuf1[LIF_SECTOR];			// buffer 1

	uint32_t LastSectorNo() const;
	void seekRecord();
	void rrec(bool prefetch = false);
	void wrec();
	void format_disc();
	void Note(const char *event, uint32_t value, unsigned status) const;

	uint8_t GetILStatus(WORD& status) ILPER_OVERRIDE;

	void copybuf();
	void exchbuf();

	void ClearDevice() ILPER_OVERRIDE;			// clear device
	void InData(WORD wFrame) ILPER_OVERRIDE;		// listener transfer
	WORD OutData(WORD wFrame) ILPER_OVERRIDE;		// talker transfer

	WORD ClassCmdExt(WORD wFrame) ILPER_OVERRIDE;	// drive specific DDL and DDT commands
};

#endif // !defined(AFX_ILDRIVE_H__73BF8EF8_0604_49BD_A3E1_7CFEB115B352__INCLUDED_)
