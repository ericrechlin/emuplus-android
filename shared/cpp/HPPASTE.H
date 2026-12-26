/* Clipboard symbols for HP-28C/S, HP-42S and HP-48 family. GPL-2.0-or-later.
   model is 28, 42 or 48. Pass a Unicode scalar, not the low byte of a code unit.
   Keep a symbol out of number detection: some HP-42S codes are also ASCII whitespace. */
#ifndef HPPASTE_H
#define HPPASTE_H

/* Code points above Latin-1 in the HP Roman 8 and ECMA 94 calculator
   extensions, and in the HP-42S alpha alphabet. Zero means unavailable. */
static const struct
{
	unsigned short code;
	unsigned char roman, alpha, ecma;
} hpPasteSymbols[] =
{
	{0x2192,0x8D,0x0F,0x8D}, {0x2190,0x8E,0x10,0x8E},
	{0x2193,   0,0x0E,0x8F}, {0x2191,   0,0x5E,0x90},
	{0x2264,0x89,0x09,0x89}, {0x2265,0x8A,0x0B,0x8A},
	{0x2260,0x8B,0x0C,0x8B}, {0x221A,0x83,0x02,0x83},
	{0x222B,0x84,0x03,0x84}, {0x2202,0x88,   0,0x88},
	{0x03A3,0x85,0x05,0x85}, {0x03C0,0x87,0x07,0x87},
	{0x03B1,0x8C,   0,0x8C}, {0x03BC,0x8F,0x11,0xB5},
	{0x03B3,   0,   0,0x91}, {0x03B4,   0,   0,0x92},
	{0x03B5,   0,   0,0x93}, {0x03B7,   0,   0,0x94},
	{0x03B8,   0,   0,0x95}, {0x03BB,   0,   0,0x96},
	{0x03C1,   0,   0,0x97}, {0x03C3,   0,   0,0x98},
	{0x03C4,   0,   0,0x99}, {0x03C9,   0,   0,0x9A},
	{0x0394,   0,   0,0x9B}, {0x03A0,   0,   0,0x9C},
	{0x03A9,   0,   0,0x9D}, {0x221E,   0,   0,0x9F},
	{0x2221,0xA0,0x17,0x80}, {0x2207,   0,   0,0x82},
	{0x0101,   0,   0,0x81}, {0x25B6,0x86,0x06,0x86},
	{0x2591,0x7F,0x04,0x7F}, {0x2587,0xFC,0x1F,0x9E},
	{0x240A,0x90,0x0A,   0}, {0x22A6,0x94,0x7F,   0},
	{0x2081,0x95,   0,   0}, {0x2082,0x96,   0,   0},
	{0x1D62,0x99,   0,   0}, {0x2C7C,0x9A,   0,   0},
	{0x2025,0x9B,   0,   0}, {0x2071,0x9C,   0,   0},
	{0x02B2,0x9D,   0,   0}, {0x1D4F,0x9E,   0,   0},
	{0x207F,0x9F,   0,   0}, {0x02C6,0xAA,   0,   0},
	{0x02DC,0xAC,   0,   0}, {0x20A4,0xAF,   0,   0},
	{0x0192,0xBE,   0,   0}, {0x0160,0xEB,   0,   0},
	{0x0161,0xEC,   0,   0}, {0x0178,0xEE,   0,   0},
	{0x21B5,   0,0x0D,   0}, {0x2026,   0,0x1A,   0}
};

static __inline unsigned char HpSymbolByte(unsigned int model,unsigned int i)
{
	return model == 42 ? hpPasteSymbols[i].alpha :
	       model == 28 ? hpPasteSymbols[i].roman : hpPasteSymbols[i].ecma;
}

static __inline unsigned char HpPasteByte(unsigned int model,unsigned long point)
{
	unsigned int i;

	if (point < 256) return (unsigned char)point;
	if (point == 0x2212) return '-';
	for (i = 0; i < sizeof(hpPasteSymbols)/sizeof(hpPasteSymbols[0]); ++i)
	{
		if (hpPasteSymbols[i].code == point)
		{
			unsigned char value = HpSymbolByte(model,i);
			if (value) return value;
			break;
		}
	}
	return '?';
}

static __inline unsigned long HpCopyPoint(unsigned int model,unsigned char value)
{
	unsigned int i;

	if (!value || (model == 48 && value >= 0xA0)) return value;
	for (i = 0; i < sizeof(hpPasteSymbols)/sizeof(hpPasteSymbols[0]); ++i)
		if (HpSymbolByte(model,i) == value) return hpPasteSymbols[i].code;
	return value;
}

#endif
