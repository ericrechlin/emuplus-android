// IldevBase.h: interface for the CIldevBase class.
//
//////////////////////////////////////////////////////////////////////

#if !defined(AFX_ILDEVBASE_H__0AB79F80_3B56_43A0_9DD4_8A8948CF63DD__INCLUDED_)
#define AFX_ILDEVBASE_H__0AB79F80_3B56_43A0_9DD4_8A8948CF63DD__INCLUDED_

#if _MSC_VER > 1000
#pragma once
#endif // _MSC_VER > 1000

#include <stdint.h>
#include <string>

typedef uint16_t WORD;

// C++11 keywords, which Visual C++ 6 does not know: they only make the compiler check (override) or
// know more (final), so there they are left out
#if (defined(_MSC_VER) && _MSC_VER < 1300) || defined(EMUPLUS_VC6)
#define ILPER_OVERRIDE
#define ILPER_FINAL
#else
#define ILPER_OVERRIDE override
#define ILPER_FINAL final
#endif
#include "../third_party/ilper/IL.h"

class CIldevBase : public CIL
{
public:
	CIldevBase(bool bAutoExtAddr);
	virtual ~CIldevBase() { }

	void    SetAID(uint8_t byAID);
	uint8_t    GetAID() const;
	WORD    GetAddr() const;

	void SetAutoExtAddr(bool bAutoExtAddr);	// set HP-IL auto extended address support

	bool SetActiveListener(bool bEnable);	// switch to active listener mode
	bool IsActiveListener();				// check if device is configured as active listener

	WORD Device(WORD wFrame) ILPER_OVERRIDE;

protected:
	// HP-IL data and variables
	uint8_t m_byAID;							// Accessory ID
	uint8_t m_byDEFADDR;						// default address after AAU
	std::string m_strDID;						// Device ID

	WORD m_wStatus;							// HP-IL status (always 0 here)
	uint8_t m_byAddr;							// HP-IL primary address (addressed by TAD or LAD)
											// bits 0-4 = AAD or AEP, bit 7 = 1 means auto address taken
	uint8_t m_byAddr2nd;						// HP-IL secondary address (addressed by SAD)
											// bits 0-4 = AES, bit 7 = 1 means auto address taken
	uint8_t m_byFstate;						// HP-IL state machine flags:
	// bit 7, bit 6, bit 5, bit 4:
	// 0      0      0      0    idle
	// 0      0      1      0    addressed listen in secondary address mode
	// 0      0      0      1    addressed talker in secondary address mode
	// 1      0      0      0    addressed listen
	// 0      1      0      0    addressed talker
	// bit 0 or bit 1 set        active talker
	// bit 1: SDA, SDI
	// bit 0: SST, SDI, SAI, SDA, NRD
	size_t m_byPtsdi;							// output pointer for device ID
	uint8_t m_byPtssi;							// output pointer for HP-IL status

	void ResetAddress();

private:
	bool m_bAutoExtAddr;					// HP-IL auto extended address support
	WORD m_wTalkerFrame;					// last talker frame

	// get IL status
	virtual uint8_t GetILStatus(WORD&)
	{
		return 1u;							// one byte
	}

	// implementation for clear device
	virtual void ClearDevice() { }

	// implementation for listener transfer
	virtual void InData(WORD) { }

	// implementation for talker transfer, for no response pass frame
	virtual WORD OutData(WORD wFrame) { return wFrame; }

	// hook to extend SAD command frame
	virtual WORD ClassCmdSadExt(WORD wFrame) { return wFrame; }

	// hook to extend command frames
	virtual WORD ClassCmdExt(WORD wFrame) { return wFrame; }

	WORD class_doe(WORD wFrame);			// data frames
	WORD class_cmd(WORD wFrame);			// command frames
	WORD class_rdy(WORD wFrame);			// ready frames
};

#endif // !defined(AFX_ILDEVBASE_H__0AB79F80_3B56_43A0_9DD4_8A8948CF63DD__INCLUDED_)
