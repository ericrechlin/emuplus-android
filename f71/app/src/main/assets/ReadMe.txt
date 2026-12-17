EMU71+ FOR ANDROID

Emu71+ emulates the HP-71B. It opens a working calculator on the first
launch: the HP-71B system ROM and Eric Rechlin's Adaptive faceplates are
included, and the FORTH, HRDFORTH, HP-IL and Math module ROMs are available
in Port Configuration. The optional Emu71+ Photo Faceplates app adds the reviewer's
photographic HP-71B to the faceplate chooser.

The emulator core is Emu71+, which is based on Christoph Giesselink's Emu71
for Windows. It reads and writes the same state files (.e71).


GETTING STARTED

1. Swipe from the left edge, or tap the menu button, to open the menu.
2. The calculator is already running. Use New to start a fresh calculator,
   Change KML Script to choose another faceplate, and Port Configuration to
   plug in modules.
3. On a Large Screen faceplate, the Large Screen menu group sets the screen
   size, keyboard layout, key hints and font.
4. Edit holds Load Program, HP-IL Drives and Doslink for moving programs and
   LIF disk images in and out of the calculator. Export LIF writes files
   through Android's document picker.
5. Debugger / Disassembler shows the Saturn CPU registers, memory and code.


NOTES

- Requires Android 6.0 (API 23) or later.
- Permissions: Internet, used only for HP-IL over TCP/IP when you configure
  it in Port Configuration, and Vibrate, for key feedback. Files and folders
  are opened through Android's document picker.
- Help shows the original Emu71 for Windows help, which may not match this
  Android version in every detail.
- Custom faceplates: when you choose your own KML folder, file names in the
  KML scripts must match the files' upper and lower case exactly.


CREDITS

- Emu71: Christoph Giesselink.
- Emu71 for Android: Regis Cosnier.
- Faceplates: Eric Rechlin's Real faceplates.
- HP-IL disc drive and HP-IL video code adapted from ILPer and ILVideo80
  by J-F Garnier and Christoph Giesselink.


HP-71B ROMS

The ROM images come from https://www.hpcalc.org/other/pc/rom71.zip.
Details are in ROMS-NOTICE.txt, which is included in this app.


LICENSES

Emu71+ for Android is free software, distributed under the GNU General
Public License, version 2 or (at your option) any later version
(COPYING.txt, included in this app). The complete corresponding source code is
published with each release as Emu71Plus-source.zip.

Included third-party components and their licenses (the full texts are in
the app's calculators folder unless noted):
- Faceplate fonts: modified subsets of TeX Gyre Heros, renamed Nonpareil
  Heros 71B (GUST Font License, LPPL 1.3c; README-TeX-Gyre-Heros.txt).
- Large Screen fonts: Inconsolata (SIL OFL 1.1); a subset of JetBrains Mono
  (SIL OFL 1.1); "Emu71 Terminal Code", a modified subset of Cascadia Code
  renamed as its Reserved Font Name requires (SIL OFL 1.1); Terminus (SIL
  OFL 1.1) and Spleen (BSD 2-Clause), compiled into the app.
- stb_truetype by Sean Barrett (public domain or MIT).
- LodePNG by Lode Vandevenne (zlib license, in the source code).
- ILPer and ILVideo80 sources (GNU GPL version 2 or later).


HISTORY

Emu71 for Android 1.0 (2019) and 1.1 (2022) were released by Regis Cosnier
at https://github.com/dgis/emu71android. Emu71+ for Android continues that
code with the Emu71+ core.
