# The resizable KML window

With **Allow Scaling** on in the Settings dialog, the window of a KML skin can
be resized and the calculator is drawn at the size of the window. With it off,
the calculator uses its fixed size.

## Settings

The **Style** section of the Settings dialog includes the following settings.

| Setting | Default | Effect |
|---|---|---|
| Allow Scaling | off | the window gets a sizing frame, unless Show Title and Show Menu are both off: then it is borderless, as without scaling, and sized from its resize zone at a corner (see below). The other scaling settings are enabled only while it is on |
| Lock Proportions | on | the window keeps the proportions of the skin; off, every axis is free. Holding Ctrl while dragging holds the other setting for that drag |
| Scale Screen Continuously | on | the dot matrix follows the window scale. Off, it takes whole pixels per dot (see below) |
| Allow Screen Pixel Stretching | off | preserves the native LCD dot proportions when the window changes shape. Enable it to scale dots independently along each axis |
| Snap to Integer | on | while dragging, the scale catches at the whole multiples of the size of the script, and below it where a dot of the LCD takes whole pixels: every fraction of the Zoom of the script down to one pixel per dot (see below) |

The smallest window is a tenth of the skin, 32 pixel at least. The largest
has at most 16,777,216 client pixels. Maximize uses the monitor work area. With proportions locked, the
calculator is centered with black bars. With scaling off it keeps its
fixed size. The settings are
saved with the other settings, under `Emulator` as `AllowScaling`,
`LockProportions`, `ScaleScreenSmoothly`, `AllowScreenPixelStretching` and `SnapToInteger`.

### Snap to Integer

Below the size of the script, the points are the scales at which an axis of
the LCD takes whole pixels per dot. A dot takes `zoomX` by `zoomY` source
pixels in the script, from its `Zoom` or `Zoomxy` command (`Zoom n` is
`Zoomxy n n`), so they are the scales k / `zoomX` and k / `zoomY` below 1,
k = 1, 2, ..., down to one pixel per dot. From the size of the script up,
the points are its whole multiples, as before.

| Zoom of the script | Points below the size of the script | Above it |
|---|---|---|
| 1 | none | 1, 2, 3, ... |
| 2 | 1/2: one pixel per dot | 1, 2, 3, ... |
| 4 | 1/4, 1/2 and 3/4: one, two and three pixels per dot | 1, 2, 3, ... |
| 8 | 1/8 to 7/8: one to seven pixels per dot | 1, 2, 3, ... |
| Zoomxy 8 12 | every k/8 and k/12: 1/12, 1/8, 1/6, 1/4, 1/3, 3/8, 5/12, 1/2, 7/12, 5/8, 2/3, 3/4, 5/6, 7/8, 11/12 | 1, 2, 3, ... |

So a Zoom 4 screen snaps at 3/4, 1/2 and 1/4 of its size, where a dot takes
three, two and one pixel, and follows the mouse at 5/4, 3/2 and 7/4. A
point below the size of the script is reached only as far as the smallest
window allows.

Around a point the window holds it as soon as the drag reaches the band of
the point, and follows the mouse again only outside the band. On either side
of its point a band reaches 0.1, or half the distance to the next point
where the points lie nearer together than 0.2. So the whole multiples keep
their band of 0.1: with Zoom 1 the window jumps to 2x at 1.9x coming up and
at 2.1x coming down, and stays at 2x until the drag passes 2.1x resp. 1.9x.
Where the points below 1 lie dense, the bands of two neighbours meet
halfway between their points and the window is always at the nearest point:
with Zoom 8 it moves from one eighth to the next at the odd sixteenths. A
window that rests inside a band, not at its point, is snapped when the drag
enters the band from outside. With the proportions not locked every axis
snaps at the same points on its own.

With Scale Screen Continuously off the scale catches at these points below
the size of the script, and at the size of the script, also with Snap to
Integer off: a screen that takes whole pixels per dot is drawn as the script
has it only there. From the size of the script up it is so at any scale, and
below the smallest point, where a dot takes one pixel, the window follows
the mouse.

### The window without title bar and menu bar

With Allow Scaling on and Show Title and Show Menu both off, the window is
borderless, as it is without scaling: it has no sizing frame. It is sized
from its resize zone: 32 pixels of the screen at the lower right corner of
the bounding box of the window, whatever the zoom, and at most half the
window on an axis, so that a small window stays one a drag can move. The
zone takes in the transparent part of a rounded corner of the skin, and
where the skin has such a corner it reaches inward as far as that part
makes necessary, over the corner and 32 pixels of the calculator around
it. A drag that begins in the zone resizes the window from that corner as
a drag of the corner of a sizing frame does, with the same proportions and
the same snap; the pointer in the zone has the sizing cursor. A drag
anywhere else moves the window, as before, and the right click opens the
context menu as before. A key of the skin under the pointer keeps the hand
cursor, and a click on it presses the key when the button comes up; a drag
that begins there sizes the window too, as on some skins a key lies over
the whole corner. With the title bar or the menu bar shown the window has
its sizing frame, and no zone.

## Zoom levels

The preferred zoom levels of a script are, from the smallest, the scales
below its size at which a dot of the LCD takes whole pixels (see Snap to
Integer), as far as the smallest window allows, then 1x, 2x, 3x and 4x as
far as the window limit allows. A scale whose window would be below the
smallest one is no level: with `Zoomxy 8 12` the first is 1/8, as the
window of 1/12 would be smaller than a tenth of the script.

- **View, Zoom** shows the preferred levels in the menu bar and the context
  menu. Selecting a level keeps its check mark until a resize drag. After
  a drag, the closest level within one client pixel on both axes is checked.
  Zoom In and Zoom Out step to adjacent levels and are grayed at the ends.
- **Zoom Default** selects the largest preferred level up to 1x that fits
  the current monitor's work area, including the frame and menu rows.
  If even the smallest level exceeds the work area, it selects that level.
- A script whose window would not fit into the work area of the monitor,
  title bar and menu bar included, opens at the largest level whose window
  does; when none does, at the smallest one.
- The zoom a script was last shown at is kept for it in the settings, with
  the other options, under `Zoom` by a hash of the name of its file: the
  script opens at it the next time, also when the user changes the KML
  script. A script without a kept zoom opens at the scale of its `Scale`
  command, at 1:1 without one, or at the largest level whose window fits
  into the work area; never at the size of the script shown before.

Large Screen with a scalable font uses the current client size throughout
a resize. **Set Zoom** accepts a percentage, and **Zoom In** or **Zoom Out**
adjusts that size by about 10%. The view keeps the proportions of the skin
when setting a percentage. Large Screen with a bitmap font uses the
preferred zoom levels.

## What is drawn

With scaling on the KML script is used **as it was authored**. Its `Scale`
command no longer resamples the skin and rewrites the coordinates, as it does
for the fixed window: it sets the scale the window starts with, 1:1 without
the command. Everything is taken from the original bitmap, so enlarging a
window that began below 1x enlarges the original and not a reduced copy of it.

- **Copy From Down and annunciators** use the original atlas pixels. The
  renderer copies, masks or multiplies them at their destination on the 1x
  skin before sampling on the whole skin's Lanczos grid. Pressing a key with
  identical artwork leaves the same pixels on screen. Press and release
  repaint the surrounding pixels within reach of the filter.
- **The dot matrix** (71B) is drawn from its dots. A dot takes x by y source
  pixels with the `Zoomxy x y` of the script, which Emu71+ 1.20 reads, and n
  by n with `Zoom n`; the window shows it in that shape. The rectangle of the
  LCD has the size the window scale gives it, whole client pixels wherever
  the scale gives them, at whatever pixel of the window the origin of the LCD
  falls; it lies centered on the LCD of the skin as the window scales it,
  each of its edges within three quarters of a pixel at the most of its place
  there. With Scale Screen Continuously on, a dot covers as much of a pixel
  as it occupies, so its edges are even at any scale. Off, every dot is a
  square of as many whole pixels per axis as the window allows, and the
  screen lies centered in the area of the LCD with room around it until the
  next whole size fits. An axis of the window below 1x follows the window
  scale, since no whole pixel per dot fits there. The background color of
  the LCD, when the script defines one and the display is on, fills the
  screen; while the display blinks, its dark half shows the skin, as in the
  fixed window. A row of dots the calculator does not drive has no dots. A
  `.face` skin sizes its screen itself, from the size of the window
  (`FACE.md`).
- **Annunciators** lie in the skin and follow the window scale like it, each
  one as its `Opaque` command says: transparent, opaque or blend (see below).
- **Buttons** lie where the scale puts them, so their hit areas move with
  them. A button that lies at least half over the LCD rectangle follows the
  LCD instead, in drawing and in hit testing: a softkey stays on its place of
  the screen when the screen takes whole pixels. A pressed button of Type 3
  or 4, which draw over the display, takes the rectangle of the LCD as above,
  so that one which covers the LCD in the script covers every pixel of it.
  The button types keep their meaning (0 the Down artwork, 1 moved and
  framed, 3 inverted, 4 the skin without the LCD, 5 a brighter circle, any
  other black).
- A window region from the `Color` command of the script follows the scale.
  It is made of the skin at 1x: once, the pixels that differ from the color,
  with the tolerance of the script, are the kept ones; at any scale a client
  pixel is kept when at least half of it lies over kept pixels. The scaled
  image is never searched for the color: its interpolated colors can have
  it inside the calculator.

Only the rectangle that changed is composed and copied to the window: the
skin, the LCD, the annunciators that are on and the buttons that are pressed,
in that order, as `WM_PAINT` draws the fixed window.

## Annunciators: the Opaque command

The `Opaque` command of an Annunciator block takes three values, in the fixed
window and in the resizable one:

| Value | Mode | While the annunciator is shown |
|---|---|---|
| 0 | Transparent | the pixels of the sprite that differ from its upper left pixel, in the ink: the color of a lit dot, or of the screen background while the calculator has not set it |
| 1 | Opaque | a copy of the sprite |
| 2 | Blend | the sprite multiplied onto what lies below it, channel by channel: `(base * sprite + 127) / 255`. White leaves the base as it is, black gives black, a gray darkens it in proportion |

Without the command an annunciator is transparent, as before. A value above 2
comes from a script that knew only 0 and 1: it is opaque as before, and the
KML log says so.

When an annunciator changes in the fixed window, the rectangle of it is
brought up to date from its sources: the artwork, the LCD where it lies over
it, the annunciators that are shown there in the order of the script, and the
buttons that are pressed there. An annunciator is drawn whole, so the
rectangle grows to hold every annunciator that is shown in it, and every one
that overlaps one of those, as far as they reach. So drawing twice changes
nothing, switching one off reveals what is below it, a new contrast shows
through a blended one, and annunciators that overlap keep their order.

## Layout of the code

| File | Content |
|---|---|
| `SCALE.C`, `SCALEPIX.C`, `SCALE.H` | the geometry and the pixels, without Windows: the snap zones, the window sizes, the LCD layouts, the Lanczos filter, the dot matrix and the composition of a frame. Shared by the emulators |
| `SCALEWIN.C`, `SCALEWIN.H` | the Windows side: the frame of the current KML script, the back buffer, the sizing of the window, the window messages. One file for every emulator |
| `SCALEEMU.H` | names the header of this emulator and its largest dot matrix; the only file that differs between the emulators besides their own sources |
| `ANNUNC.C`, `ANNUNC.H` | the annunciators of the fixed window: their modes, and the rectangle of one of them that is brought up to date when it changes. One file for every emulator |
| `KML.C` | keeps the Opaque command of every annunciator; hands the script as authored to the frame, and draws and hit-tests through it while the window is scaled |
| `DISPLAY.C` | hands the LCD to the frame: its kind, its dots and its colors; brings a part of it up to date in the window |
| `EMU71.C`, `SETTINGS.C`, `EMU71.RC`, `RESOURCE.H` | the Style settings, their messages and the window messages |
| `FACE.C`, `FACE.H`, `FACEWIN.C`, `FACEWIN.H`, `face/` | a `.face` skin, drawn from vectors at the size of the window: the frame, its KML side, and Nonpareil's format and rasterizer as they are vendored. `FACE.md` |

All drawing goes through `csGDILock` as before, since the display task and
the mouse draw at the same time.

## Tests

`tests/scale_test.c` drives `SCALE.C` and `SCALEPIX.C`: the snap zones going
up and down, the snap points of Zoom 1, 2, 4 and 8 and of Zoomxy 8 12 and
7 9 with the edges of their bands, and only the whole multiples above the
size of the script, the window sizes at locked and free proportions, a
dragged window rectangle and the largest whole multiple for a maximized
one, the LCD layouts of the matrix and of the digits at 1x, 1.5x, 2x and
below 1x, the digits also where the LCD does not lie at the origin of the
skin, the size of the LCD at every zoom level of 1x to 6x skins from every
origin the skin allows, the pixels a part of the LCD can change, a button of
Type 3 or 4 covering the LCD, the dots with whole and fractional coverage
and in rows that are not driven, the Lanczos filter against a reference in
double precision, a small skin with a matrix, an annunciator, a softkey and
buttons of every
type, and the three annunciator modes over the skin and over the screen:
painting again, switching off, a new contrast, the order of overlapping
ones, and the blend against its formula at 1x, 2x and below 1x. And the zoom
levels: the preferred levels of a script, the level a window opens at when
its own does not fit, and for every shipped script a window at each level
by its exact ratio and by the ratio rounded to whole client pixels, with
Zoom In and Zoom Out up and down the list.

`tests/scalewin_test.c` drives `SCALEWIN.C`, the Windows side, over an
imitation of the Windows calls it makes (`tests/win`), with the window
procedure of the emulator handing it the messages, and with the records of
the `KML.H` of this emulator: an annunciator without the command takes there
the default the emulator has. It goes through the Settings dialog by its
real entry points: Allow Scaling on, the script loaded again, the first
paint of the scaled window, the display, the keys, and the annunciators in
the three modes and without the command, a dragged window, Allow Scaling
off and on again, a script with a Scale command or an annunciator bitmap, a
7-segment display, digit columns with the Offset of their Lcd block, a
transparent skin, and one whose interpolated colors hit the transparent
one, with its region at seven zooms; the menu bar, drags below and above 1
on a Zoom 4 screen and below 1 on a Zoomxy 8 12 screen; the window without
title bar and menu bar with its resize zone; and that nothing of it is
left over.

`tests/scalewin_test.c` also drags from the resize zone of the borderless
window and measures it on skins with square and rounded corners and with a
transparent margin, with the sizing cursor; and it goes through the zoom
levels: the zoom a script comes back at, the level a window opens at when
its own does not fit, the Zoom submenu over an imitation of menus with its
check mark and its grayed ends, Zoom In and Zoom Out up and down the levels
of four scripts, and another KML script, which opens at its own kept zoom
or at 1x, never at the size of the one before.

`tests/annunc_test.c` drives `ANNUNC.C` over an imitation of the GDI calls
it makes (`tests/gdi`): the three modes over the screen and over the skin, a
pressed key over an annunciator, painting again, switching off, a display
that is off, a new ink, the order of overlapping ones in whatever order they
are reported, the three modes over one another, the rectangle that is brought
up to date when they overlap, and that nothing it creates is left over. It is
built twice: with the mode an annunciator takes without the command as Emu28,
Emu42 and Emu71+ give it, transparent, and as Emu48+ gives it, opaque.

    make test       # builds and runs them on the host; prints "<n> checks, 0 failures"
    make testexe    # builds build/<toolchain>/scale_test.exe, the same tests for Windows
    make testscalewin  # the tests of SCALEWIN.C on the host, with the same output
    make testannunc # the tests of ANNUNC.C on the host, with the same output
    make testface   # the frame of a .face skin on the host, with tests/face/min71.face
    make facebench  # and first what a face of the size of real71b-xl costs (FACE.md)

Each test program returns 0 when every check passes and 1 otherwise.

These tests cover the geometry and the pixels, the annunciators of the fixed
window over an imitation of GDI, and the window side over an imitation of its
Windows calls. GDI and the window manager are compiled and linked here but
were not run: no Windows desktop was used to build this. On Windows, check
first the one thing the host cannot show: with Allow Scaling on and Show
Title and Show Menu off there is no border, a drag that starts in the lower
right corner, inside the window, resizes it, a drag elsewhere moves it, and
the right click opens the context menu. Then: a skin at 1x looks as before;
dragging a corner; a 71B skin at 1.5x with Scale Screen Continuously off; the
same skin at 1x, 1.5x and 2x; a skin while the display blinks; a key while the
screen takes whole pixels; a skin with `Color` and without title bar; Snap to
Integer with a Zoom 4 skin dragged below and above 1x; a skin with `Zoomxy`;
switching Allow Scaling off and on.
Then check annunciators with `Opaque` 0, 1 and 2 in one skin, on and off, two
of them overlapping that change one after the other.

### Replaying Windows zoom messages

Build the test executable with `make zoomreplay`. It links this emulator's
window procedure and compiled menu resources. Run it from a private copy
of the KML directory with the skin's artwork, includes and local ROM.
Use a fresh Wine prefix or a disposable Windows user profile because the
emulator reads and writes per-user settings. Set `ZOOM_TEST_KML` to the
filename of the test skin. The driver selects it in New Document, sends
menu commands and checks both menu resources after painting. Its exit
status is zero when all checks pass.

The test supports real71b-xl (with the `.kml` extension).

### Replaying the LCD rectangle

Build with `make lcdreplay`. Run `lcd_messages.exe` as the zoom replay, from
a private copy of a KML directory, and set `LCD_TEST_KML` to the file name of
its script. The script must give every color its Lcd block defines one
color of its own that the bitmap has nowhere. The driver stops the
calculator, walks the zoom levels and measures, in the painted window, the
rectangle of that color around the LCD of the script. One line per level
gives the rectangle, the size the level gives the LCD, and how far each edge
of the rectangle lies from the edge of the LCD in the skin as the background
is scaled. A level whose window would be larger than the screen is skipped.
The exit status is zero when the LCD has the whole client pixels the window
scale gives it at every level, and the size of the level wherever that is
whole. `LCD_TEST_SMOOTH=0` shows the screen in whole pixels per dot as far
as the window allows. `LCD_TEST_FRACTIONS=1/5,1/4` measures scales the Zoom
menu does not list, in a window of the client size a drag leaves at them;
`LCD_TEST_CAPTURE` names a directory for a PPM picture of each.

This needs an emulator that fills the LCD with the color of an off dot,
every row of it, as Emu48 does. Emu71+ shows the rows the calculator drives
only, so with it the replay finds no rectangle to measure, says so and
passes; the host tests cover the size of its LCD.

### Replaying a .face skin

`make facereplay` builds `face_messages.exe` the same way. Run it from a
private copy of the emulator's directory with the face, its fonts and the ROM,
set `FACE_TEST_KML` to the file name of the KML and, for captures,
`FACE_TEST_CAPTURE` to a directory (the emulator opens what its command line
names, so the directory cannot be an argument). It walks the zoom levels,
captures the client area of each as a BMP, times the flickering LCD at the
whole levels and, for a `.face` skin, an annunciator and two keys. With
`tests/face/min71.kml` they are where that face has them; with another skin
the environment says where, in design pixels of what the window shows:
`FACE_TEST_ANN=X,Y,W,H` for annunciator 6,
`FACE_TEST_KEY=BUTTON,CODE,X,Y,W,H` for a key with pressed artwork and
`FACE_TEST_PLAIN=BUTTON,CODE,X,Y,W,H` for one without (`BUTTON` is the
index of its `Button` block in the script). A window is never larger than
the screen: to reach 2x of a 2391 x 1219 skin the screen must take 4782 x
2438, which under Wine is a matter of the Xvfb the prefix is shown on.
Set `FACE_TEST_DESKTOP=W,H,DPI` to verify the face zoom menu, the largest snap
and the initial and default window sizes against a specific desktop and DPI.
`FACE.md` describes the monitor-based rules for face skins.
