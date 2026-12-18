# Vendored face renderer

These files are Nonpareil+'s face renderer, unchanged. Run
`face/vendor.sh --update REV` to import a Nonpareil revision and
`face/vendor.sh --check` to verify every vendored file against the pin. Do not
edit or patch them here: a change belongs in Nonpareil's `native/face*`, so
that every calculator and Face Editor draw a face the same way. What differs
between calculators is written in the face file (`stretch-rounding`,
texture `phase`).

The Makefile defines NP_FACE_EMBED to compile the portable face API. FACE.C
uses it for full frames and key tiles. FACEWIN.C binds that artwork to KML,
LCD geometry and the Windows bitmap. The renderer disables floating-point
contraction. On Win32 the separately compiled SSE2 entry points
(`face_sse2.c`, `face_raster_sse2.c`) resolve and paint on every CPU with
SSE2, with the pixels of the 64-bit build; an older CPU uses the x87 code.

See [FACE.md](../FACE.md) for the skin format.
