# Spleen 8x16

`TERMFONT.H` holds the characters 32 to 126 of the Spleen 8x16 font, and
three more of its glyphs. It is the font of the screen of the HP-IL video
device (`TERMINAL.C`, `HPILVID.C`), which `FACE.C` draws in the glass of a
skin whose script has a `Terminal` command.

- Source: Spleen 8x16 2.3.0 by Frederic Cambus,
  <https://github.com/fcambus/spleen>, commit
  `c928e9dbde74c80d89d65f506dc62a0f1e5dc41e` ("Add eighth fractions in the
  8x16 version", 2026-11-30), the last commit touching `spleen-8x16.bdf`.
- Upstream SHA-256 of `spleen-8x16.bdf`
  `f74bbf03d508791629f3b0ba37926851a7c5cd78f4fc069e7a270447d82c48dd`.
- Licence: BSD 2-Clause; the text is in [`LICENSE`](LICENSE), and its
  copyright notice is at the top of `TERMFONT.H`. It is compatible with
  GPL-2.0.

`make_termfont.py` writes `TERMFONT.H` from the BDF file:

    python3 make_termfont.py spleen-8x16.bdf > ../../TERMFONT.H

The BDF file itself is not kept here.
