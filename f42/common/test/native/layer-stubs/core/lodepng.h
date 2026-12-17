// The host layer test does not link the app's PNG decoder.
enum { LCT_RGBA = 6 };
unsigned lodepng_decode_memory(unsigned char **, unsigned *, unsigned *,
                               const unsigned char *, size_t, int, unsigned);
