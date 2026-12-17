#include "../../../../vendor/sha256/sha256.h"
void android_rom_hash(const unsigned char *rom, unsigned length, unsigned char *digest) {
    SHA256_CTX ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, rom, length);
    sha256_final(&ctx, digest);
}
