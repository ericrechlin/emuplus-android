# HP-71 Android LIF interchange and acceptance

This implementation exports files from the actual MAIN chain. The drawer's
Export LIF writes them through Android's document picker; it requires a
nonempty selection and reports native/provider failures. There is no Import
LIF on Android: Edit, Load Program loads LIF files into the calculator.

## Compatibility

- BASIC71, LEX71, BIN71, KEY71 and FORTH71 use their exact nibble lengths.
- Record-oriented TEXT, DATA71 and SDATA export is not implemented in the
  Android runtime.
- Export folds names to uppercase and rejects resulting collisions (internal
  lowercase `workfile` and user `WORKFILE` are distinct firmware files).
- Exported LIF timestamps are zero; RAM flags/copy-code attributes are not
  represented.
- The snapshot stops an idle calculator with a 1.5 s bound and resumes it.

## Verification on an Android 15 emulator (November 13, 2026)

A real ROM-created `WORKFILE` contains `10 DISP 1` and `20 END`. Its MAIN span is
71 nibbles (37-nibble header plus 34-nibble payload). JNI/SAF export and independent
lifutils report `BAS71`, 17 bytes. The UI-produced volume has one track, one
surface, four blocks, directory at block 2, payload at block 3, and an end entry.
This also passed through the actual drawer and system document picker,
including disabled OK for an empty export selection.

The opt-in tests need user-supplied ROM/KML/state. They never bundle a ROM.
Older `LifRuntimeTest` methods remain diagnostic probes; run the named
methods, not the entire class against an irreplaceable document.

## Input and timer findings

The Android shim implemented `timeGetTime()` as `time(NULL)*1000`. Its one-second
steps broke the core's 512 Hz timer scheduling; real-ROM traces stalled in
DEBNCE at PC `00D2C`. It now uses monotonic milliseconds. A global/scoped 150 ms
key delay was insufficient and is not retained. Physical/pointer input keeps
its 50 ms minimum. Queued IME taps additionally wait for the ROM's KEYSAV matrix
scan, with a 750 ms budget per tap, then release keys and cancel the queue on
failure. ENTER releases without waiting for another ROM scan, because it can
start a long-running command. Each tap remains in one UI turn; the queue yields
between taps.

Real-ROM assertions passed consecutive identical keys and repeated mixed
letters/digits/shifted characters at normal and accelerated speed, cancellation
of 500 queued taps, background/resume, and subsequent `2+3` displaying `5`.

`tools/test_timer_oneshot.py` extracts this tree's actual timer implementation.
ASAN/UBSAN passes 1,000 immediate one-shots with a barrier forcing free/exit
before the creator returns. The old return reproduces heap-use-after-free;
the old whole-second clock fails the subsecond assertion. Timer threads are
detached while the list mutex is held, and the return ID is copied before
unlock. Read-only comparison references: emu-web `54c8645` and `758b5b1`.

## Save failures

Native state saves check every write count, breakpoint write and truncation.
A failed Android Save As retains the previous document handle/name. Existing
destination bytes can already have been overwritten; Save As is not atomic. Settings
append uses one AutoCloseOutputStream owner; null descriptors and append errors
propagate. The UI suppresses success and follow-up callbacks after failure.
`SaveFailureTest` uses a test-APK-only provider to exercise null/read-only
failures, settings-tail failure and descriptor ownership. It does not claim
transactional storage guarantees from arbitrary document providers.
`tools/test_state_save_failures.py` extracts the actual SaveDocument and
SaveBreakpointList bodies. ASAN/UBSAN injects errors and short counts at all 28
write sites, all allocations (one ANSI/four Unicode), and seek/truncation failure.
Restoring the three previously unchecked multiline chip-configuration writes
makes the identical test fail, as expected.

## HP-IL

`PortUiTest` checks actual invalid-port field errors and unchanged host/ports.
The native ASAN transport harness passes frame fragmentation/coalescing,
reconnection and bounded failure cases; its identity DeviceFrame is separate
from firmware acceptance.

`HpilFirmwareTest` passed with a real HP-71/82401 ROM controller and an independent
Java TCP peer on emulator loopback. After `RESET HPIL`, `CONTROL ON`, `RESTORE IO`
and `DISP DEVID$(1)`, the saved firmware display is exactly `ASTRA71`. The peer
observed AAU, AAD (`581` -> `582`), SAI (`563` -> `020`) and SDI (`562` -> ASCII
`ASTRA71` -> EOT `540`). This is actual ROM/chip/transport exchange, not the host
transport harness's identity callback. The test's peer supports only the subset
needed for addressing and identification. Printer/storage data transfers,
service requests, secondary addressing, firmware reconnect behavior and physical
PILBox/serial hardware remain unaccepted. Transport reconnect/expiry is covered
only by the separate native harness.

External ROM SHA-256 (files stay outside this repository):

- Mainframe: `0863507b7cd8a326515ede1ce29bcd66b46857b261ec852d94559ed5ccb2576f`
- 82401: `2b7f7c32e2a5a0740af49665d3b5fa004450f62a5ed14f787b813a4575090d36`

The 82401 test image was obtained from Jeff Calc's `emu71/files/rom71.zip`,
used only on the configured test device, and is not an application/test asset.

## Reproduction

Build with `:app:testDebugUnitTest :app:nativeLifTest :app:nativeSocketTest
:app:assembleDebug :app:assembleDebugAndroidTest`. Host sanitizer checks are
`python3 tools/test_timer_oneshot.py` and
`python3 tools/test_state_save_failures.py` (the HP-IL TCP transport harness
is in emu71android).

On an explicitly configured disposable emulator, install both debug APKs and
run AndroidJUnitRunner with `-e reviewConfiguredState true` and these selected
classes/methods: `HpilFirmwareTest`, `LifRuntimeTest#mixedInputFirmware`,
`LifUiTest`, `SaveFailureTest`, `PortUiTest` (all under
`org.emulator.calculator`). HP-IL needs `astra-hpilrom.bin` in the configured
folder; LIF tests need the real firmware-created WORKFILE. Tests produce separate `astra-*.e71/.lif` artifacts
and reopen their original document in `finally`.
