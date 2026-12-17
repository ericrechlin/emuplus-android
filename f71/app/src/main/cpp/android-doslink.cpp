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

// DOSLINK on the HP-IL loop of Emu71+ for Android.
//
// The device follows the documented behavior of ILPer's DOSLINK device, built
// on the portable CIldevBase of the other internal devices: accessory ID 78,
// default address 29, device ID "DOSLINK", one byte per data frame and an
// EOT at the end of the file. The input stream keeps its position between
// talk bursts and the output stream between listen bursts; SDC, DCL and a
// change of the files rewind or close them.
//
// The files are files of the app. The Java side stages the file the user
// picked with the Storage Access Framework as the input, and exports the
// output file to the place the user chooses.

#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include <cstdint>
using WORD = uint16_t;
#include "ilper/IldevBase.h"
#include "android-doslink.h"

namespace {

class CDosLinkDev final : public CIldevBase
{
public:
	CDosLinkDev() : CIldevBase(false)
	{
		m_byAID = 78;						// accessory ID of DOSLINK
		m_byDEFADDR = 29;					// default address
		m_strDID = "DOSLINK";
	}

	~CDosLinkDev() override { CloseIn(); CloseOut(); }

	// the loop was reset: the addresses are those of a device that was just plugged in
	void ResetLoop()
	{
		ResetAddress();
		Rewind();
	}

	bool SetFiles(const std::string &in, const std::string &out)
	{
		bool changed = in != m_inPath || out != m_outPath;
		m_inPath = in;
		m_outPath = out;
		CloseIn();
		CloseOut();
		m_wrote = false;
		return changed;
	}

	// the C button of ILPer's DOSLINK group (IDC_CLOSEALL, CDosLinkDev::ClearDevice): both streams
	// close and keep their files, so the next COPY :DOSLINK reads from the start of the input and
	// the next COPY ... TO :DOSLINK starts the output over
	void ClearPointer() { Rewind(); }

	const std::string &InPath() const { return m_inPath; }
	const std::string &OutPath() const { return m_outPath; }
	bool Wrote() const { return m_wrote; }

private:
	std::string m_inPath, m_outPath;
	FILE *m_in = nullptr, *m_out = nullptr;
	bool m_inEof = false, m_wrote = false;

	void CloseIn() { if (m_in) { fclose(m_in); m_in = nullptr; } m_inEof = false; }

	void CloseOut()
	{
		if (m_out) { fclose(m_out); m_out = nullptr; }
	}

	// SDC, DCL, a new file: the next transfer begins at the start of the input
	// and the output file starts over
	void Rewind()
	{
		CloseIn();
		CloseOut();
	}

	void ClearDevice() override { Rewind(); }

	// the listener: COPY ... TO :DOSLINK writes the bytes. As in ILPer, the first byte opens the
	// file for writing (an earlier file of that name is gone) and the stream stays open, at its
	// position, over the listen bursts of the transfer until SDC, DCL or a change of the files
	// closes it. Every byte is flushed: the app reads the file while the stream is open (its size
	// in the dialog, the export), and the frame thread is slow enough for it.
	void InData(WORD wFrame) override
	{
		if (m_outPath.empty()) return;
		if (!m_out)
		{
			m_out = fopen(m_outPath.c_str(), "wb");
			if (!m_out) return;
		}
		if (fputc(static_cast<int>(wFrame & 0xFF), m_out) == EOF) return;
		m_wrote = true;
		fflush(m_out);
	}

	// the talker: COPY :DOSLINK reads the bytes, one per data frame, and EOT at the end
	WORD OutData(WORD wFrame) override
	{
		if (wFrame == 0x560 && m_inEof) m_inEof = false;	// a new SDA starts again behind a finished file
		if (m_inPath.empty()) return 0x540;
		if (!m_in)
		{
			m_in = fopen(m_inPath.c_str(), "rb");
			if (!m_in) return 0x540;			// a missing input: EOT at once
		}
		int ch = fgetc(m_in);
		if (ch == EOF)
		{
			m_inEof = true;
			return 0x540;					// EOT
		}
		return static_cast<WORD>(ch);
	}
};

std::mutex lock;
CDosLinkDev *device;
bool present;						// the device is on the loop

CDosLinkDev *Device()
{
	if (!device) device = new CDosLinkDev();
	return device;
}

}  // namespace

extern "C" {

int HpilDoslinkSet(const char *inPath, const char *outPath)
{
	std::lock_guard<std::mutex> guard(lock);
	bool changed = Device()->SetFiles(inPath ? inPath : "", outPath ? outPath : "");
	present = !Device()->InPath().empty() || !Device()->OutPath().empty();
	return changed ? 1 : 0;
}

void HpilDoslinkClearPointer(void)
{
	std::lock_guard<std::mutex> guard(lock);
	if (device) device->ClearPointer();
}

void HpilDoslinkStatus(HPILDOSLINK *status)
{
	std::lock_guard<std::mutex> guard(lock);
	memset(status, 0, sizeof(*status));
	if (!device) return;
	strncpy(status->inPath, device->InPath().c_str(), sizeof(status->inPath) - 1);
	strncpy(status->outPath, device->OutPath().c_str(), sizeof(status->outPath) - 1);
	status->present = present ? 1 : 0;
	status->wrote = device->Wrote() ? 1 : 0;
}

int HpilDoslinkEnabled(void)
{
	return present ? 1 : 0;
}

int HpilDoslinkPosition(void)
{
	return present ? 2 : 0;		// HPIL_VIDEO_LAST, HPIL_VIDEO_OFF
}

uint16_t HpilDoslinkFrame(uint16_t frame)
{
	std::lock_guard<std::mutex> guard(lock);
	return device ? device->Device(frame) : frame;
}

void HpilDoslinkInit(void)
{
	std::lock_guard<std::mutex> guard(lock);
	if (device) device->ResetLoop();
}

void HpilDoslinkReset(void)
{
	std::lock_guard<std::mutex> guard(lock);
	if (device) device->ResetLoop();
}

void HpilDoslinkShutdown(void)
{
	std::lock_guard<std::mutex> guard(lock);
	if (device) device->ResetLoop();			// the files stay as the user chose them; the streams are closed
}

}  // extern "C"
