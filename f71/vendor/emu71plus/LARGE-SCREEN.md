# Large Screen

Choose **Eric's Real HP-71B, Large Screen** in **File → New**. The Adaptive
faceplate package includes the HP-71B and HP-IL ROMs. A new Large Screen calculator
starts with the HP-IL interface and its ROM in Port 1. The Large Screen is the
display of an HP-IL loop, so a calculator that gets a Large Screen face with
**View → Change KML Script**, or a Large Screen calculator opened without the
interface, gets it too, in the first free port from Port 1; the HP-71B then
shows "Module Pulled" until the next key, as after a change in **Edit → Port
Configuration**. Otherwise existing calculators use the port configuration
saved with their documents.

What the Large Screen shows is saved with the calculator: after **File →
Save** and **File → Open** (or when Emu71+ starts with the last calculator),
the screen is as it was, with the cursor where it was.

**Edit → Copy Screen** copies a bitmap of the big screen as the window shows
it, and **Edit → Copy Screen Text** copies its text, a line per row.

```basic
DISPLAY IS DISPLAY
WIDTH 80
```

Set `WIDTH` to suit the selected grid. The calculator's line width and the
monitor's grid are independent. **View → Large Screen** offers 40 × 25,
80 × 25, 80 × 43, 80 × 50, and 80 × 60 along with three keyboard layouts.
Partially collapsed places the number pad, cursor keys, parentheses,
END LINE, equals, space, ON, f, g, and RUN beside the screen. Every keyboard
layout accepts computer keyboard input. Changing the grid preserves cells
inside the new bounds and clamps the cursor. The HP-71B annunciators have
their own strip below the terminal.

## The internal screen

Emu71/DOS shows the display line of the HP-71B itself under the area of the
HP-IL display, in white where the display is green, and it is there at all
times. The Large Screen does the same. **View → Show Internal Screen** is
checked at first: the last row of the grid is the internal screen of the
calculator, in a color of its own, and the HP-IL display has the rows above
it, one fewer than the grid: 24 rows on an 80 × 25 grid, 59 on an 80 × 60
grid. A `DISPLAY IS *` shows what the calculator displays, as the command
line, `DISP` output, and error messages, and with `DISPLAY IS DISPLAY` the
row shows the command line being keyed in. The row holds as many characters of the
96-character display line as the grid has columns. Choose the item again to
uncheck it: the HP-IL display then has the whole grid, and the display line of
the calculator is shown only where the ROM gave the loop display up, as
described under HP-IL displays. The choice is kept with the other Large Screen
settings. The item is in the View menu of a calculator with a Large Screen
only.

To bring a LEX file or a program from the PC into this calculator, use
**File → Load Program…**, or drop the file on the window. The
[README](README.md#loading-programs) says what it takes.

## HP-IL displays

The built-in display uses the HP-92198 emulation from Christoph Giesselink
and J-F Garnier's ILVideo80. It reports accessory ID 50 and device ID
`MC00701A`. The HP-71B selects it with `DISPLAY IS DISPLAY`. It supports
inverse video, Roman-8, monitor mode, and the HP-92198 cursor and editing
commands. Programs can select 80 × 24 or 40 × 20 with the HP-92198 escape
sequences. Select a screen size in the Large Screen menu to return to your
preferred grid. The display can close the loop by itself. The **HP-IL display order** setting
controls where the built-in display appears in controller mode. **Internal
display first** places it before the TCP/IP loop. **TCP/IP displays first**
places it after the TCP/IP devices, so a compatible external display is
found first. **Internal display off** removes the built-in display.
When you change to an LCD skin, the built-in display stays on the
calculator's loop and continues receiving output while the LCD is visible.
The [disk drives](README.md#hp-il-drives) keep
their own settings and follow the displays in HP-IL controller mode.
Change the order between transfers, then run `RESET HPIL` followed by
`DISPLAY IS DISPLAY` so that the calculator addresses the loop again and
selects the first display in the new order. The HP-71B can also select a
particular device by its HP-IL address.

An HP-IL transfer can stall when the device at the other end does not finish
it, for example when ILDoslink serves a truncated file. Press **Esc** (ATTN)
to interrupt it; if the calculator does not respond, press **Esc** again. The
calculator then shows on its own display line for a moment, which the Large
Screen shows at its bottom (in the row of the internal screen, when
**Show Internal Screen** is checked, and in inverse video over the last rows
when it is not). It selects the Large Screen again by itself with
its next output, so no command is needed.

## Keyboard and fonts

**Emu71/DOS keyboard** follows the Emu71/DOS 2.45 PC key assignments.
With that mapping enabled, **Show key hints** adds function-key and navigation
legends below the display. Click a function-key column to send its unshifted
action, or hold Shift with the physical function key for its shifted action.
The emulator remembers the hint preference when you switch keyboard mappings.

| Key | Unshifted | Shift |
| --- | --- | --- |
| F1 | f | OFF |
| F2 | g | CONT |
| F3 | RUN | SST |
| F4 | USER | 1 USER |
| F5 | EDIT | FETCH |
| F6 | CAT | LIST |
| F7 | NAME | DELETE |
| F8 | COPY | PURGE |
| F9 | CALL | INPUT |
| F10 | GOSUB | PRINT |
| F11 | RETURN | DISP |
| F12 | GOTO | AUTO |

Escape is ATTN. The arrows move the cursor, Home and End jump to line
edges, and Page Up and Page Down move to the top and bottom. Insert is I/R,
Delete is -CHAR, and Backspace is BACK. Ctrl+Enter is CMDS, Ctrl+Delete or
Ctrl+Backspace is -LINE, and Ctrl+E, Ctrl+F, Ctrl+R, and Ctrl+T select EDIT,
FETCH, RUN, and SST. Ctrl+/ or Ctrl+Page Up sends the HP-71B ON-/ chord.
The loaded HP-71B ROM handles recovery. Ctrl+Z invokes the emulator's
normal exit command.

The Large Screen omits the HP-71B's LCD scroll arrows. The arrow keys
still control the calculator's cursor and LCD scrolling. The HP-71B pauses at each `CAT` or `CAT ALL` entry. If the Large Screen
shows only `workfile`, press **Down** to show the next entry or **Up** to
show the previous one. This applies to programs copied from ILDoslink
as well as other files. Press **Esc** (ATTN) to leave the catalog.

**Font** offers the Spleen and Emu71 Terminal 8x16 (from Terminus Font) bitmap fonts and three scalable
fonts: Inconsolata, JetBrains Mono, and Emu71 Terminal Code (a subset of
Cascadia Code).
**Choose TTF/OTF file** opens an installed font by path. For example, on
Windows you can browse to `C:\Windows\Fonts` or select a downloaded font.
With a scalable font selected, drag the window to resize freely or use
**View → Zoom → Set Zoom** to enter a percentage. **Zoom In** and **Zoom Out**
adjust the current size. The terminal draws outlines at the current cell
size. The two bitmap fonts use the preferred zoom steps and follow the snap
settings. Their 1× preset displays each glyph at its native 8 × 16 pixels. Missing characters use Spleen. The included
terminal fonts use the BSD 2-Clause or SIL Open Font License 1.1. The
Adaptive faceplate package includes their license texts.

## Authoring a skin

Place these commands in the KML Global block after `Face`.

| Command | Meaning |
| --- | --- |
| `Terminal 80 25` | Initial columns and rows. The emulator supports 1–132 columns and 1–66 rows. The View menu overrides the script's initial grid when the user picks a standard size. |
| `TerminalColors 231 220 194 25 26 30` | Optional foreground and background RGB triplets. Each component ranges from 0 to 255. |
| `TerminalZoom 12` | Optional number of terminal zoom units per design scale, from 1 to 64. Sets the 100% reference for scalable fonts. |
| `TerminalTallFace "real71b-terminal-tall.face"` | Optional artwork for 40 columns and grids over 25 rows. The primary face serves the wide 80 × 25 grid. |
| `TerminalSideFace 80 25 "real71b-terminal-side-80x25.face"` | Optional artwork for a grid in partial keyboard mode. Repeat for each grid with dedicated artwork. A custom grid uses the closest aspect available. |
| `TerminalCrop 414 766 160` | Optional artwork units clipped from the bottom in partial and collapsed modes, followed by the height of the removable hint strip. The partial crop is the fallback for scripts without a side face. |
| `TerminalTopCrop 90` | Optional height in artwork units to remove from the top in collapsed mode. |
| `TerminalBottomRim 64` | Optional height in artwork units of the bottom case rim to retain below the screen in collapsed mode. It must be smaller than the collapsed crop. |
| `TerminalHintOffset 40` | Distance in artwork units from the bottom of the glass to the hint strip. Defaults to 75. |

A side face can use a `compact` layout to position its artwork with hints
hidden. The renderer uses that layout in place of removing a horizontal
band from the entire face. The renderer uses the face's regular and
bold fonts and fits approximately 1:2 character cells in the glass. A
custom KML can select up to 66 rows for a high-resolution display.

[Emu71/DOS documentation and source](https://www.jeffcalc.hp41.eu/emu71/index.html)
