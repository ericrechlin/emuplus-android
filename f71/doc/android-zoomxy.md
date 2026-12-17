# KML `Zoomxy x y` on Android

The Emu71 1.19 desktop patch (kml-editor `contrib/emu71-zoomxy`)
and asked for the same in Emu71Android. The port
applies that patch's code through this project's own parser, lifecycle and LCD
pipeline: the four core files receive the identical hunks (token, lexer entry,
`InitLcd()` case, `KillKML()` reset, `ResizeMainBitmap()` scale guard, pixel
writers, bitmap height, row distance), plus one Android-only consequence:

- `app/src/main/cpp/core/{kml.h,kml.c,display.c,Emu71.h}` — the upstream patch,
  byte-for-byte hunks (CRLF and ISO-8859-1 preserved).
- `app/src/main/cpp/emu-jni.c` — `NativeLib.getScreenHeightNative()` (the LCD
  dot-grid overlay's height) divides by `nLcdyZoom` instead of `nLcdZoom`,
  falling back to the square-zoom value while the LCD bitmap does not exist
  yet. `getScreenWidth()/getScreenHeight()` need no change: they report the
  bitmap size, which `CreateLcdBitmap()` already sizes 132*x by 8*y, and the
  Java views (`LCDOverlappingView`, `MainScreenView`) derive everything from
  those.

Behaviour kept:

- `Zoom n` means x = y = n exactly (the unset `nLcdyZoom` resolves to
  `nLcdZoom` at `CreateLcdBitmap()`), so every existing skin renders
  bit-identically — verified below.
- After a skin or model change `KillKML()` resets `nLcdyZoom` to unset, so a
  Zoom-only skin following a Zoomxy skin stays square.
- `Scale m n` scales both zooms; the y zoom only when it was initialized
  (a Zoom-only skin never grows a separate y factor). A factor that scale
  rounds down to zero is clamped back to 1 on both axes (a zero-size LCD
  bitmap is never built; `Zoomxy 4 1` with `Scale 1 4` renders 1x1 dots).
- `Zoom n` after `Zoomxy x y` in the same Lcd block sets both axes again
  (the y factor returns to unset, so it resolves to the new square n).

## Verification

`tools/test_lcd_zoomxy.py` (host, no Android needed; `--sanitize` for
ASan/UBSan/LSan) builds the real `display.c` with a small platform shim
(`tests/native/zoomxy_shim.h`: no-op GDI, a guarded mask buffer) and drives
the real `CreateLcdBitmap()`/`UpdateMainDisplay()` over the real pixel
writers into the LCD mask — the bitmap the emulator blits to the screen:

- `Zoom n` (y unset), n = 1..4: mask 132n x 8n, every dot exactly n x n,
  byte-identical to `Zoomxy n n`, guard zones untouched.
- `Zoomxy 2 3`: mask 264 x 24; a single lit LCD dot is exactly 2 wide and
  3 tall on the 2/3 grid; full display lights 132*2 x 8*3.
- every zoom pair 1..10 x 1..10 lights exactly x*y per dot and stays inside
  the mask.

On-device verification: `ZoomxyInstrumentedTest` loads real KMLs through
the real parser and JNI on an emulator — square `Zoom 3` (396x24 bitmap,
132x8 native grid), `Zoomxy 2 3` (264x24 bitmap, 132x8 native grid:
`getScreenWidth()` 264, `getScreenHeight()` 24, `getScreenWidthNative()`
132, `getScreenHeightNative()` 8), the square skin reloaded afterwards
(back to 396x24), `Zoom` following `Zoomxy` in one block (square again),
and `Zoomxy 4 1` with `Scale 1 4` (both factors clamped to 1: 132x8).
To smoke by hand: copy a skin, replace its `Zoom n` with `Zoomxy 2 3`,
load it, and check the LCD dots render 2 wide by 3 tall.
