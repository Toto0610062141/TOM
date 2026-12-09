/* TOM — SHA-256 pur C11 (FIPS 180-4), sans dépendance externe.
 * Implémentation directe : un seul bloc de traitement, bourrage standard
 * (octet 0x80, zéros, longueur en bits sur 64 bits big-endian).
 * Les entrées de tom_sha256 sont consommées par morceaux (streaming)
 * pour éviter de copier les contenus hashés (source, C généré, binaire). */
#include "sha256.h"

#include <stdint.h>
#include <string.h>

/* Constantes de ronde : racines cubiques des 64 premiers nombres premiers. */
static const uint32_t TOM_SHA256_K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
    0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
    0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
    0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

typedef struct {
    uint32_t h[8];           /* état courant */
    uint64_t total_len;      /* octets déjà absorbés */
    unsigned char block[64]; /* bloc partiel en cours */
    size_t block_len;        /* octets présents dans block (0..63) */
} TomSha256Ctx;

static uint32_t tom_rotr32(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}

static void tom_sha256_init(TomSha256Ctx *ctx) {
    static const uint32_t h0[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    memcpy(ctx->h, h0, sizeof h0);
    ctx->total_len = 0;
    ctx->block_len = 0;
}

/* Traite un bloc complet de 64 octets (fonction de compression). */
static void tom_sha256_compress(TomSha256Ctx *ctx, const unsigned char *p) {
    uint32_t w[64];
    for (size_t i = 0; i < 16; i++) {
        w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
               ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
    }
    for (size_t i = 16; i < 64; i++) {
        uint32_t s0 = tom_rotr32(w[i - 15], 7) ^ tom_rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = tom_rotr32(w[i - 2], 17) ^ tom_rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = ctx->h[0];
    uint32_t b = ctx->h[1];
    uint32_t c = ctx->h[2];
    uint32_t d = ctx->h[3];
    uint32_t e = ctx->h[4];
    uint32_t f = ctx->h[5];
    uint32_t g = ctx->h[6];
    uint32_t h = ctx->h[7];
    for (size_t i = 0; i < 64; i++) {
        uint32_t s1 = tom_rotr32(e, 6) ^ tom_rotr32(e, 11) ^ tom_rotr32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t temp1 = h + s1 + ch + TOM_SHA256_K[i] + w[i];
        uint32_t s0 = tom_rotr32(a, 2) ^ tom_rotr32(a, 13) ^ tom_rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t temp2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }
    ctx->h[0] += a;
    ctx->h[1] += b;
    ctx->h[2] += c;
    ctx->h[3] += d;
    ctx->h[4] += e;
    ctx->h[5] += f;
    ctx->h[6] += g;
    ctx->h[7] += h;
}

static void tom_sha256_update(TomSha256Ctx *ctx, const unsigned char *data, size_t len) {
    ctx->total_len += (uint64_t)len;
    while (len > 0) {
        size_t want = 64 - ctx->block_len;
        size_t take = len < want ? len : want;
        memcpy(ctx->block + ctx->block_len, data, take);
        ctx->block_len += take;
        data += take;
        len -= take;
        if (ctx->block_len == 64) {
            tom_sha256_compress(ctx, ctx->block);
            ctx->block_len = 0;
        }
    }
}

/* Bourrage puis écriture de l'empreinte en hexadécimal minuscule. */
static void tom_sha256_final(TomSha256Ctx *ctx, char out_hex[65]) {
    uint64_t bit_len = ctx->total_len * 8u;
    unsigned char pad = 0x80;
    tom_sha256_update(ctx, &pad, 1);
    unsigned char zero = 0;
    while (ctx->block_len != 56) {
        tom_sha256_update(ctx, &zero, 1);
    }
    /* La longueur en bits : le bourrage ci-dessus ne peut pas dépasser
     * un bloc supplémentaire, donc total_len reste la longueur d'origine
     * modulo 2^64 tant que l'entrée fait moins de 2^61 octets. */
    unsigned char len_bytes[8];
    for (size_t i = 0; i < 8; i++) {
        len_bytes[i] = (unsigned char)(bit_len >> (56u - 8u * (unsigned)i));
    }
    tom_sha256_update(ctx, len_bytes, 8);
    static const char hexd[] = "0123456789abcdef";
    for (size_t i = 0; i < 8; i++) {
        out_hex[i * 8] = hexd[(ctx->h[i] >> 28) & 0xfu];
        out_hex[i * 8 + 1] = hexd[(ctx->h[i] >> 24) & 0xfu];
        out_hex[i * 8 + 2] = hexd[(ctx->h[i] >> 20) & 0xfu];
        out_hex[i * 8 + 3] = hexd[(ctx->h[i] >> 16) & 0xfu];
        out_hex[i * 8 + 4] = hexd[(ctx->h[i] >> 12) & 0xfu];
        out_hex[i * 8 + 5] = hexd[(ctx->h[i] >> 8) & 0xfu];
        out_hex[i * 8 + 6] = hexd[(ctx->h[i] >> 4) & 0xfu];
        out_hex[i * 8 + 7] = hexd[ctx->h[i] & 0xfu];
    }
    out_hex[64] = '\0';
}

void tom_sha256(const unsigned char *data, size_t len, char out_hex[65]) {
    TomSha256Ctx ctx;
    tom_sha256_init(&ctx);
    if (len > 0) {
        tom_sha256_update(&ctx, data, len);
    }
    tom_sha256_final(&ctx, out_hex);
}
