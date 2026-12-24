# Android changes to the vendored Emu48+ core

`vendor/emu48plus` is a copy of Emu48+ at the commit in `cores/cores.ini`, with the changes in `cores/emu48plus/patches`. `python3 tools/cores.py verify --upstream` checks this.

## ANNUNC.C

All changes are inside `#ifdef EMUPLUS_PORT_ANDROID`, so they don't affect the Windows build.

- **Includes:** `win32-layer.h` and a declaration of `FaceSkinActive()`.
- **`AndroidPaintFaceAnnunciators(HDC)`:** a new function. Fixed Adaptive faces keep their annunciator coverage in the face atlas. Android paints the lit annunciators into the same context as the LCD, after the LCD and before the pressed keys, using `AndroidBlendFaceMask`.
- **A moment off:** the ROMs switch the annunciator of a shift key on, off and on again when the key is pressed, and a frame drawn in between flickered. An annunciator that goes off is taken away only when it stays off (`app/src/main/cpp/annunciator-hold.h`); `AnnunciatorHoldDue` looks after it.
- **`DrawAnnunciatorFixed`:** when an Adaptive face is active, it records whether the annunciator's state, lit flag, or ink changed. It redraws the whole view (`draw()` and `mainViewUpdateCallback()`) only on a change, instead of redrawing the annunciator rectangle.

Introduced in 46cc935, b435fdd, 692625e, and 972c485.

## FACEWIN.C

Inside `#ifdef EMUPLUS_PORT_ANDROID`, in `FaceApplyKML`: the picture of the face keeps its case coverage (the part of the picture outside the rounded case is transparent) instead of being made opaque. The coverage goes in the unused byte of the DIB, inverted (0 is opaque, as on Windows), and once the DIB is filled it is converted to the premultiplied RGBA the Android canvas takes. Without it the corners outside the case were black.

The tiles of the annunciators and of the pressed keys keep that coverage too (in `BuildSkin`, for every build, as Windows clears the byte afterwards): an annunciator without it was a black box.

## KEYBOARD.C, OPCODES.C and EMU48.H

`EMUPLUS_ON_TURNS`: ON is held until the ROM has read it (`shared/cpp/key-on.inc`). `KEYBOARD.C` tells it of each press and each read, `OPCODES.C` of the end of an interrupt routine (RTI).

## KML.C and KML.H

`KillKML` calls `ResetAnnunciators` first, so that the timer of an annunciator does not draw a face that is being freed.

`KmlButtonAt(x, y)` and `KmlReleaseButton(nId)`, exported in `KML.H`, from Emu48+ `0c2c80d0d4907340738f12be585733396d66bcdc` (the same text). On a touch screen each finger holds its own key: `TouchKeys` (common/) releases only the key of a finger that lifts while others hold theirs, instead of `MouseButtonUpAt`, which releases every key. Drop this patch when the vendored core reaches that commit.

## Updating the core

`cores/README.md` says how. Then run `(cd f48 && python3 tools/skin_catalog.py --check)`.

The better long-term fix is to add a small platform hook for annunciator painting to emu48plus itself, so that `ANNUNC.C` can be vendored unchanged.
