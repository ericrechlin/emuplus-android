# Embedded HP-IL devices

The built-in drives use the ILPer 2.43 base device and mass storage state
machine. The [vendor directory](../third_party/ilper/) records the pinned
source and license. The compiled copies are in [ilper/](../ilper/).

## Video boundary

Build `ilvideo/Vid80Dev.cpp` as C++17 and `ilvideo/Vid80Display.c` as C,
along with the shared HP-IL base. The [ILVideo80 provenance and license](../third_party/ilvideo80/README.md) are included in the source. The C
interface in [video.h](../ilvideo/video.h) owns the device and exposes
frame delivery, address reset, host size, and display state. The host
serializes screen reads and writes. `TerminalRow` provides each visible
row of raw bytes. Render using the active grid, cursor state, and
ASCII/inverse or Roman-8 mapping, then coalesce repaint requests at the
UI boundary. The HP-92198 device clear returns to the host's selected
grid. Guest mode switches and the hard-reset escape select the hardware
dimensions inside that viewport.

## Storage boundary

Build `ilper/IldevBase.cpp`, `ilper/Ildrive.cpp`, and `ilper/bridge.cpp` as
C++17 and link the C++ standard library. Enable C++ exception handling for the
bridge to report allocation failure to C. The bridge retains the device ID
and exposes an opaque handle through [HPILDRIVE.H](../HPILDRIVE.H). It
provides creation, destruction, frame delivery, loop reset, and media
replacement. The embedding application serializes these calls with media
changes. Frame processing and the callbacks are synchronous. The Windows
adapter uses its existing drive lock.

- A slot exposes its active logical sector count and normalized geometry
  to DDT 6 and DDT 7. With an absent or blank image, it exposes the geometry
  selected for initialization. The format callback updates the descriptor
  upon successful format. A 32-bit internal record pointer prevents a write
  following sector 65535 from wrapping to the start.
- Each read or write transfers one 256-byte sector. For a compact LIF image,
  the storage layer supplies `FF` past the physical end within the logical
  geometry. Explicit seeks and writes fail outside the logical geometry.
  Prefetch beyond the last record supplies `FF` and preserves write status.
- The adapter returns HP-IL status codes through the media callbacks.
  Status 20 denotes an absent medium, 24 is an I/O or format error, 28 is
  an out-of-range record, and 29 denotes write protection. SST acknowledges
  low status bits so `INITIALIZE` can follow a failed `CAT` on an absent
  medium. A configured writable path can be formatted even while absent.
- The Windows owner keeps its Drives dialog, attach-time LIF validation,
  image creation, and journal. Its media write callback applies
  `LifFixHeader` to sector zero before writing to `IMGFILE`. Callers on
  other platforms can use `LIF.C` and `IMGFILE.C` with their own
  `IMGFILE_OPS`. Open and recover the journal before exposing an image.
  Commit in batches and on clean close using the storage layer.

For Emscripten, keep the mounted image and pending writes in synchronous
memory or in a worker-owned filesystem. Stage picked files before
attaching, and complete persistence through the platform's filesystem
boundary. When linking the existing `IMGFILE.C`, allow stack space for
its 1 MiB commit buffer and its callers. The Emscripten LIF harness uses
a 4 MiB stack. Implement the journal's flush semantics for the chosen
persistent store and export/download image bytes through the UI. Use the
same bridge in the Android NDK build. Stage content-provider streams in
app-owned storage when they lack random access or a durable flush, then
publish through the Android storage UI. Keep the platform's path handling
outside the HP-IL frame thread.

Register each attached drive in its current loop position, after the
external segment where a transport is available. Keep the existing
`HDRIVE1` and `HDRIVE2` IDs and use classic addressing for the Windows slots.
The bridge supports ILPer's optional extended addressing for controllers
that need it. Reset the loop when rebuilding its device list.

## Embedding DOSLINK

Use the pinned ILPer archive's `DosLinkDev.cpp` and `DosLinkDev.h` as the
provenance baseline and adapt `CDosLinkDev` against the same portable
`CIldevBase`. Preserve accessory ID 78, default address 29, the `DOSLINK`
ID, one byte per data frame, and EOT at EOF. Preserve the input stream's
position between talk bursts and the output stream's position between
listen bursts. Reset or close the corresponding stream on file change,
SDC/DCL, or device destruction, matching ILPer's stream lifecycle.

Give the DOSLINK bridge host callbacks for opening, reading or writing,
and closing each direction. The app stages an explicitly selected input
file, owns its working copy, and exports outgoing bytes to the destination
the user chooses. Keep browser file pickers, downloads and permission
prompts, Android content URIs, and filesystem synchronization outside
frame processing. Route the device through the shared loop next to the
built-in storage and display. On hosts where an external DOSLINK is
available, expose one DOSLINK on the loop at a time.

Verify byte-exact infile and outfile transfers, EOT, SDC/DCL rewind,
input replacement, a missing input, and write failure. Compare frames
against official ILPer and run the HP-71B `COPY :DOSLINK`, `RUN "REVERSI"`,
and `CAT ALL` sequence through the built-in device on each platform.
