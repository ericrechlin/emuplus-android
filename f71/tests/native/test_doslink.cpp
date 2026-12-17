// Host test of the DOSLINK device of Emu71+ for Android (android-doslink.cpp) on the
// HP-IL frame level: COPY :DOSLINK reads the input to its end, a second read
// gets EOT at once (the pointer stays at the end, as in ILPer), and
// HpilDoslinkClearPointer(), ILPer's "C" button, lets the input be read again
// from its start and starts the output over.
//
// Run by ./gradlew :app:nativeDoslinkTest (part of hostTests).

#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

#include "android-doslink.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

enum : uint16_t
{
	DCL = 0x414, LAD = 0x420, UNL = 0x43F, TAD = 0x440, UNT = 0x45F,
	EOT = 0x540, SDA = 0x560, AAD = 0x580
};

static uint16_t addr;

// AAD: the device takes the first free address
static void Address()
{
	uint16_t back = HpilDoslinkFrame(AAD + 1);
	CHECK(back == AAD + 2);
	addr = 1;
}

// COPY :DOSLINK: talk until EOT, every data frame goes around the loop back to the device
static std::string Read()
{
	std::string got;
	HpilDoslinkFrame(UNL);
	HpilDoslinkFrame(TAD + addr);
	uint16_t frame = HpilDoslinkFrame(SDA);
	while (frame != SDA && (frame & 0x7FE) != EOT && got.size() < 1000)
	{
		got += static_cast<char>(frame & 0xFF);
		frame = HpilDoslinkFrame(frame);
	}
	CHECK((frame & 0x7FE) == EOT || frame == SDA);
	HpilDoslinkFrame(UNT);
	return got;
}

// COPY ... TO :DOSLINK: listen to the bytes
static void Write(const std::string &bytes)
{
	HpilDoslinkFrame(UNL);
	HpilDoslinkFrame(LAD + addr);
	for (unsigned char c : bytes)
		CHECK(HpilDoslinkFrame(c) == c);
	HpilDoslinkFrame(UNL);
}

static std::string Contents(const std::string &path)
{
	std::string s;
	FILE *f = std::fopen(path.c_str(), "rb");
	if (!f) return s;
	for (int c; (c = std::fgetc(f)) != EOF; ) s += static_cast<char>(c);
	std::fclose(f);
	return s;
}

int main()
{
	char dir[] = "/tmp/doslink-test-XXXXXX";
	if (!mkdtemp(dir)) return 2;
	std::string in = std::string(dir) + "/in.txt", out = std::string(dir) + "/out.dat";
	FILE *f = std::fopen(in.c_str(), "wb");
	std::fputs("HELLO", f);
	std::fclose(f);

	CHECK(HpilDoslinkSet(in.c_str(), out.c_str()) == 1);
	HpilDoslinkInit();
	Address();

	CHECK(Read() == "HELLO");
	CHECK(Read().empty());					// the pointer is at the end: EOT at once
	HpilDoslinkClearPointer();
	CHECK(Read() == "HELLO");				// read again from the start
	CHECK(Read().empty());

	Write("AB");
	Write("CD");							// the stream stays open over listen bursts
	CHECK(Contents(out) == "ABCD");
	HpilDoslinkClearPointer();
	CHECK(Contents(out) == "ABCD");			// the file stays until the next write
	Write("EF");
	CHECK(Contents(out) == "EF");			// the output starts over

	HPILDOSLINK status;
	HpilDoslinkStatus(&status);
	CHECK(status.present == 1 && in == status.inPath && out == status.outPath);

	HpilDoslinkFrame(DCL);					// the device clear of the loop does the same
	CHECK(Read() == "HELLO");

	HpilDoslinkShutdown();
	std::remove(in.c_str());
	std::remove(out.c_str());
	rmdir(dir);
	if (failures) { std::fprintf(stderr, "doslink: %d failures\n", failures); return 1; }
	std::puts("doslink: clear pointer and frame tests passed");
	return 0;
}
