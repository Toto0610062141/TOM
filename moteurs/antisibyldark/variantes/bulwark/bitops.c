/* bitops.c — primitives bit à bit accélérées, liées au moteur TOM.
 *
 * Chaque primitive fait du dispatch à l'exécution : si le CPU a
 * l'extension (BMI2, POPCNT, LZCNT), la variante matérielle
 * (attribut target, compilée séparément) est appelée ; sinon une
 * boucle logicielle fait le travail. Le moteur TOM reste ainsi
 * correct partout, et rapide sur tout x86_64 récent.
 *
 * Symboles exposés (nommage = nom TOM des extern def) :
 *   c_pext(a, m), c_pdep(i, m), c_popcnt(x), c_lzcnt(x), c_ctz(x)
 */

#include <stdint.h>

#if defined(__x86_64__) || defined(__i386__)
#define ASDBIT_X86 1
#endif

#if defined(ASDBIT_X86)
#include <immintrin.h>

__attribute__((target("bmi2")))
static uint64_t pext_bmi2(uint64_t a, uint64_t m) {
    return _pext_u64(a, m);
}

__attribute__((target("bmi2")))
static uint64_t pdep_bmi2(uint64_t i, uint64_t m) {
    return _pdep_u64(i, m);
}

__attribute__((target("popcnt")))
static uint64_t popcnt_hw(uint64_t x) {
    return (uint64_t)__builtin_popcountll((unsigned long long)x);
}

__attribute__((target("lzcnt")))
static int64_t lzcnt_hw(uint64_t x) {
    return (int64_t)__builtin_ia32_lzcnt_u64(x);
}

__attribute__((target("bmi")))
static int64_t ctz_hw(uint64_t x) {
    return (int64_t)_tzcnt_u64(x);
}
#endif

static uint64_t pext_sw(uint64_t a, uint64_t m) {
    uint64_t r = 0;
    int i = 0;
    while (m) {
        if (m & 1u) {
            if (a & 1u)
                r |= 1ULL << i;
            i++;
        }
        a >>= 1;
        m >>= 1;
    }
    return r;
}

static uint64_t pdep_sw(uint64_t i, uint64_t m) {
    uint64_t r = 0;
    int j = 0;
    while (m) {
        if (m & 1u) {
            if (i & 1u)
                r |= 1ULL << j;
            i >>= 1;
        }
        m >>= 1;
        j++;
    }
    return r;
}

static uint64_t popcnt_sw(uint64_t x) {
    x = x - ((x >> 1) & 0x5555555555555555ULL);
    x = (x & 0x3333333333333333ULL) + ((x >> 2) & 0x3333333333333333ULL);
    x = (x + (x >> 4)) & 0x0F0F0F0F0F0F0F0FULL;
    return (x * 0x0101010101010101ULL) >> 56;
}

static int64_t lzcnt_sw(uint64_t x) {
    int64_t n = 0;
    if (x == 0)
        return 64;
    if ((x & 0xFFFFFFFF00000000ULL) == 0) { n += 32; x <<= 32; }
    if ((x & 0xFFFF000000000000ULL) == 0) { n += 16; x <<= 16; }
    if ((x & 0xFF00000000000000ULL) == 0) { n += 8;  x <<= 8;  }
    if ((x & 0xF000000000000000ULL) == 0) { n += 4;  x <<= 4;  }
    if ((x & 0xC000000000000000ULL) == 0) { n += 2;  x <<= 2;  }
    if ((x & 0x8000000000000000ULL) == 0) { n += 1; }
    return n;
}

static int64_t ctz_sw(uint64_t x) {
    int64_t n = 0;
    if (x == 0)
        return 64;
    while ((x & 1u) == 0) { n++; x >>= 1; }
    return n;
}

uint64_t c_pext(uint64_t a, uint64_t m) {
#if defined(ASDBIT_X86)
    if (__builtin_cpu_supports("bmi2"))
        return pext_bmi2(a, m);
#endif
    return pext_sw(a, m);
}

uint64_t c_pdep(uint64_t i, uint64_t m) {
#if defined(ASDBIT_X86)
    if (__builtin_cpu_supports("bmi2"))
        return pdep_bmi2(i, m);
#endif
    return pdep_sw(i, m);
}

uint64_t c_popcnt(uint64_t x) {
#if defined(ASDBIT_X86)
    if (__builtin_cpu_supports("popcnt"))
        return popcnt_hw(x);
#endif
    return popcnt_sw(x);
}

int64_t c_lzcnt(uint64_t x) {
#if defined(ASDBIT_X86)
    if (__builtin_cpu_supports("lzcnt"))
        return lzcnt_hw(x);
#endif
    return lzcnt_sw(x);
}

int64_t c_ctz(uint64_t x) {
#if defined(ASDBIT_X86)
    if (__builtin_cpu_supports("bmi"))
        return ctz_hw(x);
#endif
    return ctz_sw(x);
}

/* ==========================================================================
 * Couche de sortie du réseau (fusion voie_sature + voie_pdt de reseau.tom)
 * en un seul appel : même sémantique SWAR, mais les multiplications sont
 * natives (non vérifiées) — la boucle d'évaluation en fait ~256 par nœud en
 * TOM (tom_mul_i64), ce qui dominait le profil.
 * ========================================================================== */
static uint64_t sat15_c(uint64_t x) {
    uint64_t porteur = (x >> 14) & 0x0001000100010001ULL;
    uint64_t v = x & (porteur * 0x3FFFULL);
    uint64_t gros = (((v & 0x3F003F003F003F00ULL) + 0x3FFF3FFF3FFF3FFFULL) >> 14)
                    & 0x0001000100010001ULL;
    return (v | (gros * 0xFFULL)) & 0x00FF00FF00FF00FFULL;
}

int64_t c_sortie_lane(uint64_t x, uint64_t w) {
    uint64_t v = sat15_c(x);
    int64_t a = (int64_t)(v & 0xFFULL);
    int64_t b = (int64_t)((v >> 16) & 0xFFULL);
    int64_t c = (int64_t)((v >> 32) & 0xFFULL);
    int64_t d = (int64_t)(v >> 48);
    int64_t p0 = (int64_t)(w & 0xFFFULL) - 1024;
    int64_t p1 = (int64_t)((w >> 16) & 0xFFFULL) - 1024;
    int64_t p2 = (int64_t)((w >> 32) & 0xFFFULL) - 1024;
    int64_t p3 = (int64_t)(w >> 48) - 1024;
    return a * a * p0 + b * b * p1 + c * c * p2 + d * d * p3;
}

/* ==========================================================================
 * Couche de sortie complète du réseau (fusion de toute la boucle
 * d'evaluer_memo de reseau.tom) : 32 produits de lanes + mise à l'échelle
 * en centipions. Les tableaux TOM passent en lecture seule (ptr, len) ;
 * une seule traversée C remplace 32 appels FFI + 64 indexations vérifiées.
 * Sémantique identique : voies stm (rangées 0..7 du seau) puis voies
 * adverses (rangées 8..15), puis som * 360 / 4161600 + b2 * 360 / 4096
 * (divisions entières tronquées vers zéro, comme en TOM).
 * ========================================================================== */
int64_t c_eval_sortie(const uint64_t *memo, int64_t memo_len,
                      const uint64_t *poids, int64_t poids_len,
                      const int64_t *biais, int64_t biais_len,
                      int64_t seau, int64_t base, int64_t stm) {
    (void)memo_len; (void)poids_len; (void)biais_len;
    int64_t wbase = seau * 128;
    int64_t som = 0;
    for (int64_t k = 0; k < 8; k++) {
        for (int64_t j = 0; j < 8; j++) {
            som += c_sortie_lane(memo[base + stm * 64 + k * 8 + j],
                                 poids[wbase + k * 8 + j]);
            som += c_sortie_lane(memo[base + (1 - stm) * 64 + k * 8 + j],
                                 poids[wbase + 64 + k * 8 + j]);
        }
    }
    int64_t b2 = biais[seau];
    return som * 360 / 4161600 + b2 * 360 / 4096;
}
