# Per-app configuration

Each app supplies `app/src/main/cpp/common-config.h`, which `win32-layer.h` includes first. Every switch defaults to off. The switches select behavior that one app's core or face integration needs. A fix that is right for every app is not a switch: it is always on.

| Switch | Effect | Emu28+ | Emu42+ | Emu48+ | Emu71+ |
|---|---|---|---|---|---|
| `COMMON_SAF_PATHS` | How a path the core joined onto a chosen SAF folder is opened: `_CHILD_DIRECT` opens `<tree>\<name>` inside the tree; `_CHILD_SETDIR` makes the tree current, then opens `<name>`, accepting `/` or `\` and refusing nested names; `_MARKER` makes `GetFullPathName()` turn the tree into `COMMON_SAF_MARKER`, which `CreateFile()` maps back | `_CHILD_DIRECT` | `_MARKER` | `_CHILD_SETDIR` | `_NONE` |
| `COMMON_SAF_MARKER` | The marker string for `_MARKER` | | `"/__emu42_saf__/"` | | |
| `COMMON_ASSET_ROOT_ALIASES` | `GetFullPathName()` maps `assets/calculators/` and `assets/photofaces/` to `adaptiveRoot` and `photoRoot` | | 1 | | |
| `COMMON_SCREEN_READBACK_BITBLT` | `BitBlt()` from the window DC into a 32-bit memory DIB reads the screen bitmap | | 1 | | |
| `COMMON_GDIFLUSH_SKIP()` | `GdiFlush()` doesn't repaint while this is true | | `ScaleIsActive()` | | |
| `COMMON_PICTURE_HOLD()`, `COMMON_PICTURE_HELD()` | While the first is true, a finished picture is not handed to the view; the second is then called without the drawing lock | | | `AndroidPictureHold()`, `AndroidPictureHeld()` | |
| `COMMON_GETDIBITS_WIN32` | `GetDIBits()` returns the number of rows and honors the caller's orientation (otherwise it returns 0, as the original layer did) | 1 | | | |
| `COMMON_GETLASTERROR_ERRNO` | `GetLastError()` returns `errno` (paired with `SetLastError` in the app) | | | 1 | |
| `COMMON_FACE_NATIVE_BGRX` | Bottom-up 32-bit DIB sections hold BGRX until first selected into a DC | | | 1 | |
| `COMMON_DIB_COLOR_TABLE_UPDATES_DIB` | `SetDIBColorTable()` updates the selected DIB's own color table, and DIB sections own a full table | | | 1 | |
| `COMMON_WCHAR_16BIT` | `WCHAR` is 16 bits, as on Windows | | | 1 | |
| `COMMON_PHOTO_ASSET_MANAGER` | `NativeLib.setPhotoAssets()`: a second asset manager, searched after the app's own | | | | 1 |
| `COMMON_ANDROID_DIALOGS` | `MessageBox()` captions by icon, and questions and reports go to the app's dialogs off the UI thread; `DestroyWindow()` asks `AndroidDialogDestroy()` first | | | | 1 |
| `COMMON_APP_NAME` | The default `MessageBox()` caption | `"Emu28+"` | `"Emu42+"` | `"Emu48+"` | `"Emu71+"` |
| `COMMON_APP_WIN32_EXTRA` | A header of the app's own Win32 declarations, included at the end of `win32-layer.h` | `"win32-plus.h"` | `"win32-plus.h"` | | `"win32-plus.h"` |
| `COMMON_APP_WINDOWS_H` | A header included only by `<windows.h>`, after `win32-layer.h` | | | `"plus-windows.h"` | |

Each app's `common-config.h` keeps its exact behavior from before the layer was shared. A switch that is on in only one app is a candidate to become a plain fix once it has been checked on a device with every app.

## Java

`Settings.loadFromStateFile()` reads through the content resolver. An app that keeps its own copy of a state file, as Emu+ does while it writes one, registers its reader once:

```java
Settings.setStateFileOpener(StateFile::openRead);
```

The settings tail (`Settings.stateFileTail()`) is saved together with the state of the core. `StateFile` first writes both to a private file. A document of a provider is written over only when that copy is complete, and the copy is removed when the document is; if the app was ended in between, the copy is opened the next time.

### Rotate Calculator

`CalculatorOrientation` needs two native calls from the app, `NativeLib.getFaceOrientation()` (0: one layout or no calculator, 1: the portrait layout is shown, 2: the landscape one) and `NativeLib.orientFace(boolean landscape)`, and whether the app's standard view is landscape:

```java
calculatorOrientation = new CalculatorOrientation(settings, new CalculatorOrientation.Face() {
    @Override public int shown() { return NativeLib.getFaceOrientation(); }
    @Override public void orient(boolean landscape) { NativeLib.orientFace(landscape); }
}, false);    // true in Emu71+: the HP-71B's standard view is landscape
```

The app calls `apply(configuration)` when a calculator is shown, after Change KML Script and in `onConfigurationChanged()`, and `rotate(configuration)` for the drawer item `nav_rotate_calculator`, which it shows when `canRotate()`. The choice is the document setting `settings_calculator_orientation` (`portrait`, `landscape`, or none).

### Fill Screen

`MainScreenView` draws the background of the LCD's window with `LcdLetterbox.draw(canvas, screen, lcd, shown, viewScaleFactorX, viewScaleFactorY)` before it draws the LCD itself in proportion.
