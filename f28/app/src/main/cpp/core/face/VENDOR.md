# Vendored face renderer

Run `face/vendor.sh --update REV` to import a Nonpareil revision and
`face/vendor.sh --check` to verify every vendored file against the pin.
The shared Saturn patch selects host limits and key-cover bounds.
The model-defaults patch retains the historical precision and texture phase.

The Makefile defines NP_FACE_EMBED to compile the portable face API. FACE.C
uses it for full frames and key tiles. FACEWIN.C binds that artwork to KML,
LCD geometry and the Windows bitmap. The renderer disables floating-point
contraction. On Win32 the separately compiled SSE2 entry points provide
binary64 rendering on supported CPUs. saturn_defaults.h records each
emulator's historical rounding, seed and precision choices for existing
faces. Explicit material phases and signed sheen use matching layout and
paint precision on SSE2 hosts.

See [FACE.md](../FACE.md) for the skin format.
