# stb_truetype

`stb_truetype.h` v1.28 by Sean Barrett is used by the adaptive face
rasterizer (`native/face_raster.c`) to read TrueType fonts and rasterize glyphs.

- Source: https://github.com/nothings/stb, commit
  `9f755b604db3492df2cbeb39bf84b81e3e3932e3` ("update version numbers",
  2026-11-12). This is the last commit touching this file; it includes the
  November 2026 out-of-bounds and assert fixes.
- Upstream SHA-256 `428cfe93520f2aed5e413a220b0db5bba5b17e2ebe5a64e4a8efa9eeeb67ec5f`
- Vendored SHA-256 `b71210b7e2262a45f11b97e1f11576fa4cb8aecfc680f0e82e60b88617d56f15`
  includes the Nonpareil font bounds checks and clipped scanline correction.
- Licence: public domain (Unlicense) or MIT, at the user's choice; the text is
  at the end of the header. Both are compatible with GPL-2.0.

The face rasterizer validates font data with `face_font_validate.h` before
initializing stb_truetype.
