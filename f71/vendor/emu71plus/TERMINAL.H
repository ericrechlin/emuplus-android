/* Large Screen display state and keyboard interface. GPL-2.0-or-later. */
#if !defined _TERMINAL_H
#define _TERMINAL_H

#include <stddef.h>

#define TERMINAL_MAX_COLS 132					// the largest screen
#define TERMINAL_MAX_ROWS 66
#define TERMINAL_BUFFER_ROWS (TERMINAL_MAX_ROWS + 24)

enum { TERMINAL_FULL, TERMINAL_PARTIAL, TERMINAL_COLLAPSED };
// These values are also stored in the Large Screen settings.
enum { TERMINAL_SPLEEN, TERMINAL_TERMINUS, TERMINAL_INCONSOLATA, TERMINAL_CUSTOM,
       TERMINAL_JETBRAINS_MONO, TERMINAL_CASCADIA_CODE, TERMINAL_FONT_COUNT };

typedef struct TerminalStyle
{
	unsigned ink, glass;
	int hasColors, zoom, hints, hintHeight, hintOffset, font, blinkOff;
	const unsigned char *fontData;
	size_t fontSize;
} TerminalStyle;

typedef struct Terminal
{
	int cols, rows;							// the screen, cols x rows cells
	unsigned char cells[TERMINAL_BUFFER_ROWS * TERMINAL_MAX_COLS];
	unsigned char continued[TERMINAL_BUFFER_ROWS]; // logical lines continued by automatic wrap
	int firstRow, bufferRows;
	int x, y;
	int cursorOn, insert;
	int wrap, esc, escCol;
	int insertMode, monitor, monitorChars, roman8, pal;
	unsigned serial;						// counts the changes of the screen
	int lcdRows;							// the last rows, in the colour of the internal screen of the HP-71B (0: none)
} Terminal;

/* Visual C++ 6 spells it __inline in C */
#if defined(_MSC_VER) && _MSC_VER < 1300
#define TERMINAL_INLINE static __inline
#else
#define TERMINAL_INLINE static inline
#endif

/* The rows shown by the renderer are a window into display memory. */
TERMINAL_INLINE const unsigned char *TerminalRow(const Terminal *t, int row)
{
	return t->cells + (t->firstRow + row) * t->cols;
}

#ifdef __cplusplus
extern "C" {
#endif

void TerminalInit(Terminal *t, int cols, int rows);	// the screen, blank; the cursor home, a replace cursor, shown
void TerminalResize(Terminal *t, int cols, int rows);
void TerminalClear(Terminal *t);				// the same screen: what a device clear and ESC E do
void TerminalChar(Terminal *t, int ch);
void TerminalHardReset(Terminal *t);

/* The screen in a saved calculator (FILES.C): its size in bytes, the bytes
 * written (0: the buffer is too small), and 1 when the bytes were taken */
size_t TerminalStateSize(const Terminal *t);
size_t TerminalSaveState(const Terminal *t, unsigned char *out, size_t size);
int TerminalLoadState(Terminal *t, const unsigned char *in, size_t size);

/* Host adapters pass a translated ASCII character, a named key, or F1
 * plus the zero-based function-key index. The result is an HP-71B keycode. */
enum {
	TERMINAL_KEY_F1 = 128, TERMINAL_KEY_LEFT = 144, TERMINAL_KEY_RIGHT,
	TERMINAL_KEY_UP, TERMINAL_KEY_DOWN, TERMINAL_KEY_HOME, TERMINAL_KEY_END,
	TERMINAL_KEY_PAGEUP, TERMINAL_KEY_PAGEDOWN, TERMINAL_KEY_INSERT, TERMINAL_KEY_DELETE
};
enum { TERMINAL_DOS_F = 169, TERMINAL_DOS_G, TERMINAL_DOS_RECOVER, TERMINAL_DOS_EXIT };
int TerminalDosKey(int key, int shift, int ctrl);

#ifdef __cplusplus
}
#endif

#endif
