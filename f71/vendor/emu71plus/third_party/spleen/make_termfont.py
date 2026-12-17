#!/usr/bin/env python3
"""Write TERMFONT.H: the printable ASCII of Spleen 8x16 as C data.

    python3 make_termfont.py spleen-8x16.bdf > ../../TERMFONT.H

Spleen is the terminal font of the HP-IL video device (TERMINAL.C, FACE.C).
Its glyphs are 8 x 16 pixels, one byte per row, the leftmost pixel in the
top bit. The header holds the characters 32 to 126, and three more: the
characters the HP-71B shows for CHR$(12) and CHR$(28), and the arrow of its
insert cursor.
"""
import hashlib
import sys

FIRST, LAST, WIDTH, HEIGHT = 32, 126, 8, 16
EXTRA = [956, 931, 8592]                        # mu, capital sigma, a left arrow


def glyphs(path):
    data = open(path, 'rb').read()
    encoding, rows, glyph = None, None, {}
    for line in data.decode('ascii').splitlines():
        words = line.split()
        if not words:
            continue
        if words[0] == 'STARTCHAR':
            encoding, rows = None, None
        elif words[0] == 'ENCODING':
            encoding = int(words[1])
        elif words[0] == 'BITMAP':
            rows = []
        elif words[0] == 'ENDCHAR':
            glyph[encoding] = rows
            rows = None
        elif rows is not None and len(words) == 1:
            rows.append(int(words[0], 16))
    return data, glyph


def table(name, glyphs, encoding_first):
    print('static const unsigned char %s[%d][TERMFONT_HEIGHT] =' % (name, len(glyphs)))
    print('\t{')
    for i, rows in enumerate(glyphs):
        assert len(rows) == HEIGHT, (encoding_first + i, rows)
        print('\t\t{%s},' % ','.join('0x%02X' % r for r in rows))
    print('\t};')
    print()


def main():
    data, glyph = glyphs(sys.argv[1])
    version = [l.split()[-1] for l in data.decode('ascii').splitlines()
               if l.startswith('COMMENT  * Spleen 8x16 ')][0]
    print('//')
    print('//   The characters 32 to 126 of Spleen 8x16 %s, and three more of its glyphs,' % version)
    print('//   Copyright (c) 2018-2026, Frederic Cambus, under the BSD 2-Clause license')
    print('//   (third_party/spleen/LICENSE). third_party/spleen/make_termfont.py writes')
    print('//   this file from spleen-8x16.bdf, whose SHA-256 is')
    print('//   %s.' % hashlib.sha256(data).hexdigest())
    print('//')
    print('//   A glyph is %d rows of %d pixels, the leftmost pixel in the top bit.' % (HEIGHT, WIDTH))
    print('//')
    print()
    print('#if !defined _TERMFONT_H')
    print('#define _TERMFONT_H')
    print()
    print('#define TERMFONT_FIRST %d\t\t\t\t\t// the character of byTermFont[0]' % FIRST)
    print('#define TERMFONT_COUNT %d' % (LAST - FIRST + 1))
    print('#define TERMFONT_EXTRA %d' % len(EXTRA))
    print('#define TERMFONT_MU    0\t\t\t\t\t\t// byTermExtra[]: the character the HP-71B shows for CHR$(12)')
    print('#define TERMFONT_SIGMA 1\t\t\t\t\t\t// the one for CHR$(28)')
    print('#define TERMFONT_ARROW 2\t\t\t\t\t\t// a left arrow: the insert cursor')
    print('#define TERMFONT_WIDTH %d' % WIDTH)
    print('#define TERMFONT_HEIGHT %d' % HEIGHT)
    print()
    print('// byTermFont[c - TERMFONT_FIRST] is the character c')
    table('byTermFont', [glyph[ch] for ch in range(FIRST, LAST + 1)], FIRST)
    print('// mu, capital sigma and a left arrow (U+03BC, U+03A3, U+2190)')
    table('byTermExtra', [glyph[enc] for enc in EXTRA], EXTRA[0])
    print('#endif')


if __name__ == '__main__':
    main()
