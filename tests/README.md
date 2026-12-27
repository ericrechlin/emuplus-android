# Tests

| Where | What | How |
|---|---|---|
| `tools/check.sh --quick` | the cores, fonts, host tests of every calculator | no phone needed |
| `tools/check.sh` | also the JVM unit tests | no phone needed |
| `tools/check.sh --full` | also the release build, the 16 KB page check and the build-folder check of the APK | no phone needed |
| `tools/device-tests` | the instrumented tests, on a phone or emulator | below |

## Device tests

```
tools/build-device-tests f28 DIR          # once per calculator (f28, f42, f48, f71)
tools/device-tests --routine --apks DIR --out NEWDIR [--serial SERIAL]
tools/device-tests --release --apks DIR --out NEWDIR
```

`--out` must be a new or empty folder. The device must be running and awake. Each scenario writes its
instrument output and its logcat there, and `summary.tsv` has one line per scenario.

**Routine** (for every day; about 30% less test time than the release set, estimated from the timings of one full run):

| Scenario | f28 | f42 | f48 | f71 |
|---|---|---|---|---|
| Save As and reload | yes | yes | yes | yes |
| About and Change KML Script items of the side menu, and the key vibration default (30 ms) | yes | yes | yes | yes |
| Close and reopen at once | yes | yes | yes | yes |
| A calculator never saved to a file is still there after the app is closed | yes | yes | yes | yes |
| A file that another app changed, or that cannot be read, is not written over; a calculator that cannot be opened is set aside | yes | yes | yes | yes |
| Android ends the app behind a window of its own, or the file refuses the save: the calculator is as it was left; a late answer only counts for its own calculator; Close waits until the file shows the save | yes | yes | yes | yes |
| The storage is full when the app is left: told on return and at the next start | yes | yes | yes | yes |
| A damaged HP-28C file of version 1.0: the original is kept first | yes | | | |
| New, a home-screen shortcut and the printer screen: what a start asks for is done once, also when Android creates the screen again | yes | yes | yes | yes |
| Virtual Keyboard leaves the calculator in view, on a phone held upright and turned to either side | yes | yes | yes | yes |
| A calculator whose faceplate is not installed opens with another one of the same calculator | | | yes | |
| Stack and Registers: a complex number of the HP-42S and a fraction of the HP 32SII, typed on the calculator | | yes | | |
| Side panel and animated printer (printing, paper, zoom with two fingers in portrait and landscape, splitter, the setting, the side it is on, the calculator's background in light and dark) | yes | yes | yes | |
| A file of another calculator, a wrong file and a damaged file | yes | yes | yes | yes |
| Saves while the calculator works: after a Paste, after each key and, on the HP 48GX, while a program reads the clock | yes | yes | yes | |
| Paste of symbols, numbers and text that is not a number | yes | yes | yes | |
| Toolbars clear of the system bars | yes | yes | | yes |
| Model list (the first start and New are one screen: 27 calculators, no versions) | yes | | | |
| Gesture traces | short pass | short pass | all 193 | all 193 |
| Frames, dark | yes | yes | yes | yes |
| Frames, light | | | | yes |
| Typing, face switch | yes | yes | yes | yes |
| Rotate, lifecycle | | | yes | yes |
| Port 2 card file: private copy, no room for one, a cut write, changed by another app | | | yes | |
| Port 2 of the HP 49 and 50g when the Flash ROM file cannot be written: closed, another faceplate, another file, a backup, the app ended | | | yes | |
| The 71's own device tests (modules, LIF, HP-IL, ports, Paste, saves during a WAIT, save failures, zoom, insets) | | | | yes |

The short pass of the traces is the groups `sloppy-tap-10`, `sloppy-tap-30`, `double-press-15`,
`two-thumbs-quick`, `two-thumbs-hold`, `near-miss-15`, `zoom`, `drawer`, `pan` and `overlay`: the
gesture code is shared by the four calculators and the 71 and 48 run all of it. Rotate and lifecycle are the
activity code, which is the same for all four. The timing measurement is not in the routine set.

**Release**: everything of the routine set on all four calculators, plus all 193 traces, the light frames,
the corners of every faceplate and the timing measurement on every calculator. Run it before any release build and say so in the report.

### Retries

A scenario that stops with "Could not launch intent" (the device was too busy to start the app in time)
runs once more. Nothing else is retried: an assertion, a bad frame or a failed trace counts the first time.
The summary lists three things separately: scenarios that passed only after a retry, scenarios that could
not start even after it (nothing was judged), and failures, each with the machine load at every attempt.

A test that skips itself (a file or an argument is missing) counts as not passed and is listed. The tests that
belong to another calculator are named and left out; `other_family` in the script lists them.
`--reversi FILE` gives the Large Screen test J-F Garnier's `REVERSI.B71`, which is not in this repository.

Exit status: 0 all passed, 1 a failure or a skipped test, 2 no failure but a scenario that could not start.

### What stays on the host

State saving without a device (`f71/tools/test_state_save_failures.py`, `f71/tools/test_load_guard.py`), the cores, the native tests and the
shared layer run in `tools/check.sh`. The one device test of saving to real provider storage
(`SaveFailureTest`) stays in both sets.
