#pragma once
/* Minimal CryptoAPI adapter for the core's one-shot SHA-256 ROM guard. */
#define PROV_RSA_AES 24
#define CRYPT_VERIFYCONTEXT 1
#define CALG_SHA_256 0x800c
#define HP_HASHVAL 2
typedef int HCRYPTPROV;
typedef BYTE HCRYPTHASH[32];
void android_rom_hash(const BYTE *rom, unsigned length, BYTE *digest);
#define CryptAcquireContext(p,a,b,c,d) (*(p)=1)
#define CryptCreateHash(p,alg,k,f,h) ((alg)==CALG_SHA_256)
#define CryptHashData(h,rom,len,f) (android_rom_hash(rom,len,h), TRUE)
#define CryptGetHashParam(h,type,out,len,f) ((type)==HP_HASHVAL && *(len)==32 && memcpy(out,h,32))
#define CryptDestroyHash(h) ((void)0)
#define CryptReleaseContext(p,f) ((void)0)
