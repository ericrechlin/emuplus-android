# Changelog: The layer the four calculators share

## 0.1.1

- The annunciators show on the Adaptive faceplates of the HP-28C, the HP 48 family and the HP-71B. In Emu+ 0.1 they were missing on the HP-28C and black boxes on the others.
- HP-71B: a short tap on the faceplate, ON too, is held until the calculator has taken it. Emu+ 0.1 could lose one, or type a wrong character for ON.
- HP-42S: a short press on ON could be lost, and is now always taken.
- HP-28C and HP 48 family: on a busy phone ON could be lost; it is held until the calculator has seen it.
- The calculator's timer keeps running while the display is drawn slowly. On a busy phone the HP-71B could stand still for several seconds.

## 0.1

The first public version.

- The screen, touch, keyboard, sound, settings and saved files of the four calculators, on Régis Cosnier's Win32 layer for Android.
- Two fingers zoom the calculator and the printer. Each finger on the faceplate holds its own key.
- The calculator in use is kept when the app is closed, saved to a file or not.
- The animated HP 82240B printer, the debugger, and the home-screen shortcuts.
