# Skins drawn from a `.face` file

A KML script of Emu71+ names a picture (`Bitmap`) and says where on it the
display, the annunciators and the keys lie. A script can name
a *face* instead: a text file in Nonpareil's `.face` format, which draws the
calculator with rectangles, curves and text. Nothing in it has a size of its
own, so the emulator draws it again for every size of the window instead of
stretching a picture.

The face format came in two phases. The first brought the format, the KML command
and the drawing, with one hand-made face to show and to measure them. The
second brings a face for users: `skins/real71b-xl`, Eric Rechlin's "Real HP
71B" drawn from a `.face` file, whole or without its bezel. `SCALING.md`
describes the window a skin is shown in; this says what is different for a
face.

## A script for a face

The Global block names the file, as it names a `Bitmap`:

    Global
        Title  "Eric's Real HP-71B"
        Author "Eric Rechlin"
        Rom    "HP71B.ROM"
        Face   "real71b-adaptive.face"
    End

The file lies beside the script, with the fonts it names. These blocks and
commands are not needed, and are ignored when they are there:

- `Background`: the size of the script is the size of the face.
- `Zoomxy`, `Offset` and the rest of the `Lcd` block, except its colors: the
  face has the display.
- `Annunciator`: the face has them.
- The rectangles of a `Button` block: a key lies where the face puts it. A
  block is still needed for what the key does (`Type`, `OutIn`, `Map` ...).
  `Button 101` is `key 101` of the face.

The script keeps the `Lcd` colors: the ink by contrast (`Color 1` to `16`)
is the ink of the dots and of the annunciators, and `Color 26` to `31` the
glass by contrast, as real71b-xl.kml has them. The face gives the color of
its glass where nothing is drawn, and its own colors to everything else.

A key of the face without a `Button` block is drawn and can be pressed, but
sends no key. A `Button` block whose number is no key of the face is dropped.
The KML log says so, a line per key and per block.

A face that does not describe this calculator's display (below) is not
loaded: the script fails, and the KML log says why.

**`Compact`** is a command of the Global block, after `Face` and before
`End`. The face may name a rectangle that holds its display and every key of
it (`compact X Y W H`, below): with the command the window shows that
rectangle as the complete client area. The Compact layout directives below
can also hide or move artwork and remove a band of the face. The final
client size sets the basis for zooming the compact view.

**`FacePixels WIDTH HEIGHT`** in the Global block sets the LCD pixel aspect
for a dot-matrix face. Give it two positive integers in width:height order.
Emu71+ reduces the pair and sizes the face uniformly so the new 1x matrix
fits inside the glass on both axes. The matrix is centered in the glass.
Omit the command to use the proportions implied by the face's `display`
and `matrix` lines.

**`Terminal COLS ROWS`** in the Global block, after `Face`, displays the
built-in HP-IL video device in the glass. The device uses ILVideo80's
HP-92198 engine and reports accessory ID 50. The HP-71B addresses it along
with the other devices on the loop and selects it with `DISPLAY IS DISPLAY`.
KML can set a grid of 1 to 132 columns and 1 to 66 rows. The packaged
`real71b-terminal.kml` uses 80 × 25.

The display handles cursor motion and addressing, line feeds, editing
commands, inverse video, and Roman-8. A cursor address (`ESC %`) outside
the active grid leaves the cursor in place. A replace cursor inverts its
cell. An insert cursor shows a left arrow. In the Large Screen renderer
the host centers the grid in the glass, using the user's selected font.
KML can set the foreground and background with two RGB triplets in
`TerminalColors`. See the [Large Screen guide](LARGE-SCREEN.md).

For a variant, copy the KML and change its title and `FacePixels` line.
Add `Compact` after `Face` to offer a compact view with the same pixel
aspect. The six Real HP 71B scripts in `skins/real71b-xl` share the Global
settings, LCD colors, buttons, keyboard mappings, artwork and fonts via
`Include`. The 7:9 scripts take their ratio from the face, and the 4:5 and
1:1 scripts each give their own `FacePixels` pair. Square displays such as
those in Emu28 and Emu48 use 1:1. The square, 2:3 and 3:4 dot-matrix displays
in Emu42 can use the same scheme, including a 1:1 variant for a taller ratio.

## Alternate orientations on Windows

A KML can name both layouts in its Global block. For example, the 4:5 Compact entry uses

    Face          "real71b-adaptive.face"
    AlternateFace "real71b-adaptive-portrait.face"
    Compact
    FacePixels 4 5

On first use, the script opens with its `Face`. A portrait-first entry can reverse the two filenames. Both layouts use the same ROM, key codes, annunciator numbers, LCD matrix and source dot size. `Compact` applies to both. Emu71+ checks the partner at load time. If a partner is missing or incompatible, the primary face still opens and the KML log gives the reason.

With **Allow Scaling** enabled, a landscape face switches when the client height exceeds 110% of its width. A portrait face switches when the width exceeds 110% of its height. The band between these thresholds keeps the current face through small movements around square.

**View › Rotate Calculator** appears in the main and context menus when the skin has a usable rotation partner. It works in fixed-size and resizable windows. It keeps the selected zoom when the new shape fits. Turning back restores a zoom that was temporarily reduced to fit the monitor. Each KML entry remembers its last orientation.

## The format

The statements are Nonpareil's (`face/face.h` has them): `face`, `size`,
`font`, `color`, `background`, and the items `rect`, `ellipse`, `line`,
`path` and `text`, with `display`, `key`, `annunciator`, `when` and `tag`.
The shared Nonpareil parser supports these Saturn statements and optional fields:

- `matrix COLS ROWS`: the display is a dot matrix. Such a face is required:
  the HP 71B has 132 x 8 dots.
- `when key CODE STATE item ...`: the artwork of a pressed key. The key
  declares a `cover` that holds every such item.
- `annunciator N X Y W H SIZE [regular|bold|medium] [yscale FACTOR] "TEXT"`:
  the optional `yscale` scales the glyphs vertically about the cap-height
  center. It ranges from 0.25 to 4 and defaults to 1.
- `gradient C1 C2 [horizontal|vertical]` on a `rect` or an `ellipse`: a
  gradient along x, where the bitmap shades a bezel from side to side.
- `yscale FACTOR` on `text`, after any weight and before any `uniform` anchor,
  scales the glyphs vertically about the cap-height center. The factor ranges
  from 0.25 to 4 and defaults to 1. Glyph widths and advances stay the same.
- `key` takes the numbers of the KML buttons, up to six digits.
- `aspect free` lets the face fill the client area at any aspect ratio. The
  window's Lock Proportions setting still controls its resize behavior.
- `key CODE X Y W H cover X Y W H travel DY` offsets the key's
  `when key CODE 1` artwork vertically by `DY` design pixels. A negative
  value moves it up and a positive value moves it down. The default is -5.
  Set travel to 0 for artwork drawn at its pressed position.
  The cover must enclose the resting artwork and the pressed artwork after
  translation. The hit box stays put.

**Annunciators are numbered from 1 on a face with a matrix**, as the
`Annunciator` blocks of a KML script are: `annunciator 6` is `Annunciator 6`
of the script, "USER". A face with a digit block keeps Nonpareil's numbering
from 0, and its files read as before, pixel for pixel (`face/VENDOR.md`).

Nonpareil's `tools/face-svg` reads and writes the Saturn statements once it
has the patch that goes with this issue (`logs/face-svg-saturn.patch` beside
this report); `real71b-adaptive.face` goes through it and comes back as written,
blank lines aside.

### Shared anchors during non-uniform stretching

`stretch-anchor X Y` assigns one design-space anchor to subsequent artwork.
`stretch-anchor none` restores individual placement. The directive applies to
rectangles, ellipses, lines, paths and text, including conditional key artwork.
Hit areas, caps drawn outside the group and display geometry keep their
usual layout. A Compact group move and pressed-key travel still apply.

When the viewport is stretched, members use the existing `uniform X Y`
transform about the shared point. A uniform zoom of either the design canvas
or the KML's rounded FacePixels canvas keeps each member's authored transform.
The two viewport dimensions may each round by half a pixel. This preserves the
original raster rounding at natural zoom sizes.

## Compact layout

All coordinates are in full-face design pixels. The KML's `Compact` command
activates these directives. The full view keeps the geometry, artwork and
draw order from the ordinary statements. Emu71+ supports the layout extensions
below.

| Directive | Meaning |
|---|---|
| `compact X Y W H` | Declares the rectangular crop. The display and every key hit box must fit after any compact moves. A crop alone still works. |
| `compact-group NAME` | Assigns subsequent drawings, keys, the display and matrix annunciators to a named group. Use `compact-group none` to return to ungrouped elements. A group can resume later in the file. Names contain letters, digits, hyphens or underscores, up to 31 characters. A face can declare up to 64 groups. |
| `compact-hide NAME` | Hides the named artwork group. The group must already have been declared and contain only artwork among the groupable elements. |
| `compact-move NAME DX DY` | Translates a declared group by signed offsets. Positive values go right and down. The artwork keeps its size and draw order. A group accepts one hide or move directive. |
| `compact-collapse x\|y START LENGTH` | Removes a vertical band along x or a horizontal band along y, then joins the two sides. At most one band per axis. The positive-length band must fit inside the crop and leave at least 64 design pixels on its axis. |

The resolver moves and hides groups first, then applies the crop and
removes the bands. Artwork that crosses a band is clipped at the join,
with curves, strokes and gradients retaining their scale on either side.
The LCD, annunciator boxes, key hit boxes and key covers must clear the
bands. They keep their dimensions as the rest of the face shifts around
them. A key's `when key` artwork follows the key's group automatically,
including the signed travel on press. Group the display and any matching
artwork together. Matrix annunciators can move with that group or have
their own group. On a face with digits, the digits and their annunciators
follow the display. Slide switch and paper geometry can shift with a
collapse. Invalid instructions report an error in the KML log.

The Real HP 71B groups the separator, LCD, nameplate and lower edge of
the card reader. All three compact Adaptive KMLs use the same layout.

```text
compact 140 128 2110 1005
compact-hide separator
compact-move lcd 0 15
compact-move nameplate 0 15
compact-move reader-foot 0 -40
compact-collapse y 361 118
```

This produces a 2110 × 887 design. The LCD and its annunciators move
together, and the keyboard and its hit boxes follow the band removal.
Default, maximum and whole-dot zoom levels use the resulting geometry
and the LCD pixel aspect selected by the KML.

## How it is shown

**The display.** `display X Y W H` gives the glass, in design pixels, and
`matrix COLS ROWS` gives the dot count. The default source dot size is
`W / COLS` wide and `H / ROWS` tall, in whole design pixels.
`real71b-adaptive.face` gives 924 × 72 and 132 × 8 respectively, yielding 7 × 9
per dot. The emulator draws the dots over the face from the calculator's
display registers.

**Zoom standard for vector faces.** In **View › Zoom**, 1x is the smallest
zoom that draws a dot at the skin's pixel aspect using whole device pixels.
Divide the source dot width and height by their greatest common divisor
to find the dimensions at 1x. A 7:9, 4:5 or 1:1 dot is 7 × 9, 4 × 5 or 1 × 1
at 1x. For the 17B family, 8 × 12 reduces to 2 × 3 at 1x, and the 8 × 12
size is called 4x. For the 14B family, 12 × 16 reduces to 3 × 4 at 1x, and
the 12 × 16 size is also called 4x. Fractional levels can still fit a large
face on a small desktop. The bitmap KML labels remain relative to the
bitmap size.

**The window that cannot be scaled** (Allow Scaling off) takes the face as it
takes a bitmap. `FACEWIN.C` draws it once into the main bitmap at its source
size, with the script's `Scale` applied when specified. Below the face it
draws each pressed key and each annunciator on white. The fixed window
uses these strips as it does for a bitmap skin.

**The window that can be scaled** does not stretch that picture.
For each size of the client area, `FACE.C` resolves the face to the size and
rasterizes it once, and keeps the picture: 4.6 MB for min71 at 2x, 12 MB for
real71b-xl at 1x and 45 MB at 2x. A repaint of any rectangle of the window
then:

1. copies the rows of the rectangle from that picture;
2. draws the LCD dots that lie in it, each with exactly the area it covers;
3. blends in the text of the annunciators that are on;
4. copies the pressed artwork of the keys that are held.

Nothing in those four steps resamples, allocates or makes a GDI object, and
the third and fourth step are passed over when nothing is on or held. So a
frame of the LCD costs the LCD rectangle and nothing more, however large the
face: this is what keeps a flickering display cheap, where a bitmap skin
resamples the LCD rectangle from its picture on every frame.

The rectangle of a key, of an annunciator and of the display are in client
pixels, so the mouse and the repaint code of the scaled window find them as they find
those of a bitmap script. If the script has a `Color` command, the shape of
the window is cut from the source face by the rule that cuts it from a
transparent bitmap. With `Compact`, all of that is done for the rectangle the
face names: `np_face_design_width()` and `np_face_design_height()` give its
size, and the face is resolved as if the corner of it were the origin.

With Lock Proportions off, the Real HP 71B skin uses `aspect free` in both
views. The geometry follows the horizontal and vertical scales. Glyphs
scale by the smaller of the two factors, and the HP mark, wordmark and
their embossing share a `uniform AX AY` anchor so their proportions and
spacing follow the same rule. The LCD dot matrix scales by the smaller
factor too and stays centered in the stretched glass.

**A pressed key.** One with `when key` items shows them, drawn as the face
draws everything, once per size at its first press. Any other key is pressed
as Nonpareil presses one: half the brightness.

**An annunciator.** Its text is rasterized once per size, in the weight it
names, and blended in the ink color while the calculator sets it. A bitmap
skin may draw something while an annunciator is off; a face shows nothing
then but what it draws there.

## The skin that ships

`skins/real71b-xl/README.md` says what is in the directory and how the face is
made; `FONTS.md` there where its fonts come from and under what license.
In short: the geometry is the `real71b-xl.kml`; everything else
`make_face.py` measures on his `real71b-xl.png` and writes as 1,054 items:
the bands of the case as gradients, the keys with their legends as text, and
lettering no font has as paths traced from the bitmap. Each of the 55 keys is
drawn twice, as it rests and as it lies pressed. The face and its fonts
occupy 109 KB. The bitmap occupies 2.8 MB.

Set beside the bitmap, the mean difference of a pixel is 10 of 255, and 84 %
of the pixels differ by less than 16, at 1x and at 2x alike: the bitmap is a
photograph, and what differs is its grain and its lettering, which is wider
than TeX Gyre Heros (`skins/real71b-xl/README.md`, Lettering).

## Zoom

In the resizable window, View › Zoom offers the whole-dot multiples that
fit the full rectangle of the window's current monitor, including the frame
and menu at the current DPI. Resize snapping uses the same upper limit. The
menu also retains the fitting fractional presets below 1x.

Zoom Default and the first opening of a skin use the largest whole-dot zoom
whose outer window fits within two thirds of the monitor width for landscape
faces or two thirds of its height for portrait faces. If none qualifies, the
face uses the largest size up to 1x that fits the full width and 90% of the
height. A zoom saved for the skin is used on reopening when it still fits.
Every size rasterizes the face again. At a fractional zoom, the renderer can
draw dots with partial pixel coverage. The renderer supports client sides
from 64 to 8192 pixels.

## The size of the executable

`Emu71.exe` built with MinGW, 32 bit, the settings of `MINGW.md`:

| | without a face | with a face |
|---|---|---|
| `Emu71.exe` | 517,120 bytes | 592,896 bytes |
| growth | | 75,776 bytes, 14.6 % |

| Code | Bytes, before the linker drops what nothing calls |
|---|---|
| `face/face.c`, the format | 32,956 |
| `face/face_raster.c`, with stb_truetype | 38,568 |
| `FACE.C` and `FACEWIN.C`, Emu71+'s own | 12,724 |

These measurements describe the initial vector renderer. The linker drops unreachable sections,
including most of stb_truetype and the Voyager display painters. The face
code is compiled without unwind tables. The emulator uses MinGW's standard
`strtod` and formatting functions after a linker wrapper caused the
production executable to loop while parsing face numbers.

The vendored files are compiled with `NDEBUG`, as a release build of
Nonpareil compiles them and as the rest of the emulator is. That also keeps
the emulator from stopping: stb_truetype's rasterizer asserts that an edge
slopes one way on an edge that lies within a hair of a pixel corner, which
the x87 arithmetic of a 32-bit build rounds to both sides of it. With
`real71b-adaptive.face` that happens at a client area of 1664 x 848; the picture
is right, and with the assertion compiled in the emulator would abort.

## Speed

Measured on a shared machine; the best of several runs. The bitmap column is
a bitmap skin of the same size, resampled with Lanczos as the scaled window does.

`face_test bench` on the host, measured with the earlier crop-only
version of `real71b-adaptive.face`.

| | face, whole | face, compact | bitmap skin |
|---|---|---|---|
| read the file, check the fonts, resolve | 2.7 ms | | |
| rasterize at 1x (2391 x 1219; 2110 x 984) | 51 ms | 39 ms | |
| rasterize at 2x (4782 x 2438) | 202 ms | | |
| LCD flickering, a frame at 1x (LCD 924 x 72) | 1.03 ms | 1.09 ms | 6.3 ms; 6.7 ms |
| LCD flickering, a frame at 2x (LCD 1848 x 144) | 4.4 ms | 4.6 ms | 18.3 ms; 19.2 ms |
| repaint the whole window at 1x | 2.0 ms | 2.0 ms | 211 ms; 156 ms |
| repaint the whole window at 2x | 10 ms | 8.3 ms | 576 ms; 431 ms |
| press a key with artwork at 2x, the first time | 1.9 ms | | |

The Windows executables under Wine 10, on a virtual screen (`make facereplay`),
the best of several runs:

| | real71b-xl, a face | the same, compact | min71, a face | real71b-xl, a bitmap |
|---|---|---|---|---|
| a zoom level shown at 1x: resized, drawn and painted | 98 ms | 74 ms | 9 ms | 68 ms |
| the same at 2x | 381 ms | 277 ms | 24 ms | 188 ms |
| LCD flickering, a frame at 1x | 0.66 ms | 0.66 ms | 0.25 ms | 2.95 ms |
| LCD flickering, a frame at 2x | 2.36 ms | 2.42 ms | 0.91 ms | 10.05 ms |
| LCD flickering, a frame at 3x | | | 2.07 ms | |
| LCD flickering, a frame at 4x | | | 3.73 ms | |

The frame includes putting it on the window. A frame costs what its LCD
rectangle has in pixels, about 16 ns per pixel on the host. A level is shown
once, when it is chosen: the face is drawn again at the new size.

## Tests

All on the host, from the directory of the emulator:

- `make testface`: the format, the resolve, the rasterizer and the frame,
  with `tests/face/min71.face`, plus the shipped card reader and terminal
  layouts. The reader comparison paints only the slot and its surround.
- `make facebench`: the timings above and the host checks, using
  `skins/real71b-xl/real71b-adaptive.face`.
- `make testscalewin`: the scaled window on the host, with a face among
  its cases, `Compact` among them.
- `make facepaint`: `tests/face_paint.c`, which paints a `.face` skin as the
  window shows it (the LCD dots, the annunciators that are on, the keys that
  are pressed) as a PPM, to look at a face without a window:
  `$(OUT)/face_paint FACE OUT.ppm [W H] [--key CODE]... [--ann N]... [--compact] [--lcd FILE]`.
- `make testterminal` checks how `FACE.C` draws the HP-IL display in
  `tests/face/min71.face`. `make testhpilvideo` checks the HP-IL frame and
  display behavior. With `TERMINAL_TEST_FACE`,
  `TERMINAL_TEST_SIZE` and `TERMINAL_TEST_PPM` in the environment it also
  paints a screen of sample text in that face, at that size in WIDTHxHEIGHT,
  as a PPM.

Under Windows or Wine, `make facereplay`: `FACE_TEST_KML` names the script
and `FACE_TEST_CAPTURE` a directory for the captures (`SCALING.md`). It walks
the zoom levels, times the flickering LCD, lights an annunciator, presses a
key with artwork and, where the script has one, a key without, and checks the
pixels. For a skin other than `tests/face/min71.kml` the environment says
where they are, in design pixels of what the window shows: `FACE_TEST_ANN`
is the rectangle of annunciator 6, `FACE_TEST_KEY` the index of the `Button`
block of a key with artwork, its code and its rectangle, `FACE_TEST_PLAIN`
the same for a key without. With a `Compact` script they are in the compact
rectangle. `skins/real71b-xl` replays with
`FACE_TEST_ANN=338,243,82,25 FACE_TEST_KEY=0,401,157,1000,101,89`, both
scripts with 50 checks and no failure.

Under Wine, `make terminalreplay` builds a replay linked to the emulator's
startup and window procedure. Run `terminal_messages.exe` from an extracted
Adaptive skin package. Set `TERMINAL_TEST_KML` to `real71b-terminal.kml` and
`EMU71_HPIL_TRACE` to a writable file for HP-IL frames. Optionally set
`TERMINAL_TEST_CAPTURE` to a directory for window captures and screen text.
The replay uses File → New to install the bundled HP-IL interface and ROM.
It presses ON, waits for the HP-71B to address its loop, and types a session
including `DISPLAY IS DISPLAY`, `WIDTH 80`, `RUN`, and `LIST`. It then checks
that reopening preserves custom ports and restores the interface and ROM
if the Large Screen was saved without HP-IL.

Set `TERMINAL_SIDE_REPLAY=1` for hint clicks and reflow and the side
keyboard at every grid size. For the frame
comparison, use a virtual desktop large enough to fit the windows with a
solid `#1c6894` background. Set `TERMINAL_DESKTOP_CAPTURE=1` along with
`TERMINAL_SIDE_REPLAY=1` and `TERMINAL_TEST_CAPTURE`. After the replay, run
`python3 tests/check_terminal_frame.py "$TERMINAL_TEST_CAPTURE"` to check
the painted edges, hint spacing and full and collapsed bezel pairs.

A face as Nonpareil ships it gives the same pixels from the patched code as
from the unpatched: checked once on the host, six of its faces (the 15C and
the 16C, portrait and not, and two 35s) at six sizes each, 36 pictures, their
annunciator layers and ink boxes.

`tests/face/README.md` says what the hand-made face has and where its fonts
come from.

## What is not there yet

- A face has one display: the soft keys of the HP 71B over the LCD follow the
  whole-pixel grid of the display like those of a bitmap script. The
  annunciators inside the glass of an HP 42S or 48, and a display whose rows
  are not all driven, are not drawn.
- The colors of a `display` statement other than the glass are not used: the
  script's `Lcd` colors are.
- `tools/face-svg` of Nonpareil converts the Saturn statements with the patch
  of this issue; the other tools of Nonpareil that read a `.face` do not know
  them, and the patch is not in Nonpareil.
- The project files of Visual Studio do not build `FACE.C`, `FACEWIN.C` and
  `face/`; the MinGW build does.
- The Web and Android builds of the site have no face.
- A script with a `Terminal` command cannot change the colors of its screen,
  and its zoom levels follow the dot matrix the face needs rather than the
  cells of the screen. The annunciators keep the boxes the face gives them.
- The video device is the only device on the loop inside Emu71+: a printer or
  a drive still needs ILPer or a PIL-Box on TCP/IP.

## Where the code is

| File | What it is |
|---|---|
| `face/face.c`, `face/face.h` | Nonpareil's `.face` format and resolver, with `saturn.patch` |
| `face/face_raster.c`, `face/face_raster.h` | Nonpareil's rasterizer |
| `third_party/stb/stb_truetype.h` | the font reader of the rasterizer, as Nonpareil has it |
| `face/VENDOR.md`, `face/vendor.sh` | where the files come from and how to take a newer one |
| `FACEWIN.C`, `FACEWIN.H` | the KML side: the `Face` and `Compact` commands, and the face as the main bitmap |
| `FACE.C`, `FACE.H` | the frame of a face in the window that can be scaled |
| `SCALE.C`, `SCALEPIX.C`, `SCALEWIN.C` | the hooks: a frame may have a face, and is drawn as above |
| `skins/real71b-xl/` | the skin: its scripts, the face, the fonts, `make_face.py` that makes the face, `README.md`, `FONTS.md` |
| `tests/face_test.c`, `tests/face_paint.c`, `tests/face_messages.c` | the checks on the host, the painter of a face, the replay under Windows |
| `ilvideo/`, `TERMINAL.H` | HP-92198 device, display memory, and screen state |
| `TERMINAL.C` | Emu71/DOS keyboard translation |
| `HPILVID.C`, `HPILVID.H` | Windows adapter for frame delivery and window updates, the calculator's line while the ROM displays there, and the timer that selects a loop display again that the ROM gave up |
| `TERMFONT.H`, `third_party/spleen/` | the font of that screen, and where it comes from |
| `tests/terminal_test.c`, `tests/terminal_messages.c` | the screen and its painting on the host, the replay with the HP-IL interface under Windows |

`KML.C` discovers the packaged skins, resolves their files and reports
loading errors. `DISPLAY.C` supplies the LCD and handles the skin bitmap.

## Portable face reference

The four Saturn emulators use the same parser, layout resolver and rasterizer.
Keywords are case-sensitive. A line holds one statement. A double-quoted
string can contain spaces. A hash followed by a space or the end of the line
starts a comment. Colors accept a declared name, `#RRGGBB`, or `#RRGGBBAA`.

| Statement or clause | Meaning |
|---|---|
| `face 1`, then `size W H` | Version and design canvas. Each side is 16–4096 design units. |
| `aspect MIN MAX` or `aspect free` | Limit the horizontal-to-vertical scale ratio around 1 or allow independent scales. The default preserves proportions. |
| `font regular\|bold\|medium "file.ttf"` | Load a sibling font. Regular is required and supplies missing weights. |
| `color NAME COLOR`, `background COLOR` | Declare a palette entry and set the canvas color. |
| `rect X Y W H`, `ellipse X Y W H` | Draw a shape. Supply `fill C`, `gradient C1 C2 [vertical\|horizontal]`, or `stroke C WIDTH`. Rectangles also accept `radius R`. A texture modifies the fill. |
| `line X1 Y1 X2 Y2 WIDTH C` | Draw a stroked line. |
| `path C [texture …] [uniform AX AY] COMMANDS`, `path+ COMMANDS` | Start a filled path or continue the preceding path. Commands are absolute `M x y`, `L x y`, `Q cx cy x y`, and `C cx cy cx2 cy2 x y`. Contours close automatically. |
| `text X Y SIZE C left\|center\|right [bold\|medium] [yscale F] [uniform AX AY] "TEXT"` | Place a legend about its alignment point. Vertical scale 0.25–4 preserves its horizontal metrics. Omit the weight for regular. |
| `uniform AX AY` | Scale one shape, path, line or legend about its anchor using the smaller axis scale. |
| `stretch-anchor X Y`, `stretch-anchor none` | Group subsequent drawings around a common uniform anchor during stretch. Reset to restore individual placement. Display and key hit boxes retain their own transforms. |
| `stretch-anchor X Y compact CX CY` | Use CX and CY in the item's original design space in Compact. The group translation also moves this anchor. |
| `stretch-anchor X Y compact-x CX` | Use CX on the destination panel after the Compact group move, before cropping and collapse. The vertical anchor remains Y in item space. |
| `stretch-rounding natural\|exact` | Select the whole face's anchor activation rule. Natural treats sizes reachable by rounding a uniform zoom of the design or FacePixels source as uniform. Exact groups artwork whenever resolved axis scales differ. |
| `compact X Y W H` | Declare a crop containing the LCD and all key hits after Compact edits. KML activates it. |
| `compact-group NAME\|none` | Assign following artwork, keys, display and matrix annunciators to a group or return to ungrouped items. |
| `compact-hide NAME`, `compact-move NAME DX DY` | Hide a group's artwork or translate the group. Declare the group first. Apply one action per group. |
| `compact-collapse x\|y START LENGTH` | Remove one band per axis from the Compact layout. |
| `texture grain STRENGTH SCALE SEED [DENSITY\|adaptive]` | Seeded grain. Strength 0–32, scale 4–32, optional density 0–12. Adaptive density and spacing follow the rendered face height. |
| `texture brushed ANGLE STRENGTH SCALE SEED` | Parallel brushed bands. Angle 0–179 degrees, strength 0–32 and pitch 1–32. |
| `texture sheen STRENGTH SCALE SEED` | Seeded bright speckles. Strength 0–32 and scale 1–32. All three materials accept unsigned 32-bit seeds. |
| `signed DENSITY [fade-height H] [light-grid COLS ROWS HEX]` | Sheen suffix. Signed speckles vary in magnitude from 1 to strength. Density 0–256 divided by scale sets the selection threshold out of 256. H is 1–8192 rendered pixels. A smoothstep below H attenuates strength and density. |
| `light-grid COLS ROWS HEX` | Each axis has 2–256 samples. Encode one byte per sample in row-major hexadecimal. 80 is neutral. Bilinear interpolation across the unclipped shape and seeded stochastic rounding preserve sub-channel lighting across key repaints. Strength zero leaves the lighting visible. |
| `phase shared\|item` | Optional final suffix on brushed or sheen fills, following any signed options. Shared uses the authored seed directly. Item mixes the original drawing index into the seed before Compact filtering, so independent objects have different patterns. |
| `tag none\|frame\|panel\|legend\|display-frame\|overlay-up\|overlay-down` | Mark subsequent drawings for the compositor. Overlay-up shows with the overlay absent and overlay-down with it displayed. The Saturn window paints the overlay-absent state. |
| `display X Y W H BG FG [TOP BOTTOM [LEFT RIGHT]]` | Define the glass and optional magnification bounds. The running calculator supplies its LCD palette. |
| `matrix COLS ROWS` | Set the hardware dot grid. The display dimensions must contain whole design dots. |
| `annunciator N X Y W H SIZE [regular\|bold\|medium] [yscale F] "TEXT"` | Define LCD indicator ink and bounds. Numbering starts at 1 for a matrix, 0 for digits. The existing annunciator rasterizer uses bold ink for an explicit weight. |
| `key CODE X Y W H [cover X Y W H [travel DY]]` | Define a fixed hit area and optional pressed-art cover. Signed travel defaults to −5 design units. Use zero for art already in its pressed position. |
| `when key CODE 0\|1 ITEM` | Draw a rect, ellipse, line, path or text in the released or pressed state. Declare the key first. Its cover encloses both states. |
| `digits COUNT X Y CELLW CELLH`, `segment LETTER POINTS`, `hole LETTER POINTS` | Describe discrete digits instead of a matrix. Segment letters a–q accept polygon outlines and up to four even-odd holes. Emu42 binds discrete digits to compatible hardware. |
| `switch N X Y W H POSITIONS DEFAULT [area X Y W H]`, `switchlabel N P X Y W H` | Describe a multi-position switch, its repaint area and a hit box for a position label. |
| `when N P ITEM` | Draw a rect, ellipse or line in a switch position. Switch interaction requires a host binding. |
| `paper X Y W H`, `paperbutton X Y W H` | Reserve paper and printer-button rectangles for hosts with printer hardware. |

### KML and window controls

In the Global block, `Face "primary.face"` supplies artwork and key hits.
`AlternateFace "partner.face"` prepares a compatible opposite orientation.
The pair shares the ROM, button codes, annunciator numbers, display type and
source dot size. `Compact` after Face selects both crops. `FacePixels W H`
selects a positive integer dot-width to dot-height ratio and centers the
matrix in the glass. File paths are relative to the script.

For a usable pair, View → Rotate Calculator switches the open document in
fixed or scaled mode. In scaled mode an unlocked resize switches when the
other axis leads by more than 10%. View → Lock Orientation disables automatic
switching. Orientation and zoom are saved per KML, and the lock is an emulator
preference. Lock Proportions constrains the window. Allow Screen Pixel
Stretching controls independent LCD dot scales. Emu42 also offers Allow Digit
Spacing Stretching for its discrete-digit models.

Use `make test-face-parity` for portable clause checks. The small faces in
`tests/face/parity-*.face` can be painted individually with `make facepaint`.

For files that omit these choices, emu71 uses
`stretch-rounding natural` and unsigned brushed/sheen `phase item`.
Signed sheen defaults to shared phase in all four engines.
