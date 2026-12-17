/* Large Screen keyboard translation. GPL-2.0-or-later. */
#include "TERMINAL.H"

#include "TERMKEY.H"

int TerminalDosKey(int key, int shift, int ctrl)
{
#define FUNCTION_CODES(label, code, shiftedLabel, shiftedCode) {code, shiftedCode},
	static const unsigned char functions[][2] = { TERMINAL_FUNCTION_KEYS(FUNCTION_CODES) };
#undef FUNCTION_CODES
	static const unsigned char navigation[] = {47,48,50,51,159,160,162,163,105,104};
	static const unsigned char ascii[] = {
		 49,151,152,153,137,138,139,123, 36, 37, 28, 56, 55, 42, 54, 14,
		 53, 39, 40, 41, 25, 26, 27, 11, 12, 13,140,136,166, 24,167,168,
		154,127,145,143,129,115,130,131,132,120,133,134,135,147,146,121,
		122,113,116,128,117,119,144,114,142,118,141,148,  0,149,126,  0,
		  0, 15, 33, 31, 17,  3, 18, 19, 20,  8, 21, 22, 23, 35, 34,  9,
		 10,  1,  4, 16,  5,  7, 32,  2, 30,  6, 29,124,  0,125,  0,107
	};

	if (ctrl)
	{
		switch (key)
		{
		case '\r': return 150; /* CMDS */
		case '\b': case TERMINAL_KEY_DELETE: return 107; /* -LINE */
		case 'e': case 'E': return 85;
		case 'f': case 'F': return 89;
		case 'r': case 'R': return 46;
		case 't': case 'T': return 102;
		case 'z': case 'Z': return TERMINAL_DOS_EXIT;
		case '/': case TERMINAL_KEY_PAGEUP: return TERMINAL_DOS_RECOVER;
		default: return 0;
		}
	}
	if (key >= TERMINAL_KEY_F1 && key < TERMINAL_KEY_F1 + 12)
		return functions[key - TERMINAL_KEY_F1][!!shift];
	if (key >= TERMINAL_KEY_LEFT && key <= TERMINAL_KEY_DELETE)
		return navigation[key - TERMINAL_KEY_LEFT];
	switch (key)
	{
	case '\b': return 103;
	case '\r': return 38;
	case 27: return 43;
	default:
		if (key >= 32 && key < 127) return ascii[key - 32];
		return 0;
	}
}
