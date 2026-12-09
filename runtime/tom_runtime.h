/* TOM runtime 0.1 — inclus dans chaque programme C produit par tomc.
 * C11 standard ; aucune dépendance hors bibliothèque C et libm.
 * Sémantique : OD-001/053 (dépassement vérifié), OD-002 (division),
 * OD-040 (code de sortie), OD-058 (prélude), OD-010 (pas de GC en 0.1).
 * Erreur d'exécution : message sur stderr avec position, code de sortie 101.
 * Épuisement de la pile (POSIX) : TOM-RUN-007, code 101, sans position. */
#ifndef TOM_RUNTIME_H
#define TOM_RUNTIME_H

#if (defined(__unix__) || defined(__APPLE__)) && !defined(TOM_RT_NO_STACK_GUARD)
#define TOM_RT_STACK_GUARD 1
#if !defined(_XOPEN_SOURCE) && !defined(__APPLE__)
#define _XOPEN_SOURCE 700
#endif
#endif

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef TOM_RT_STACK_GUARD
#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

#define TOM_RT_EXIT_RUNTIME_ERROR 101

typedef uint8_t tom_unit;
#define TOM_UNIT ((tom_unit)0)

typedef struct {
    const char *ptr;
    int64_t len;
} tom_str;

#define TOM_STR(lit, n) ((tom_str){(lit), (n)})

/* Erreurs opaques (OD-065). Codes : errno, -1 fin de fichier, -2 ligne non UTF-8. */
typedef struct { int code; } tom_ioerror;
typedef struct { int code; } tom_parseerror;

/* Option et Result produits par le prélude ; tomc génère les autres
 * structures avec la même disposition (some/ok, value, error). */
typedef struct { bool ok; tom_unit value; tom_ioerror error; } tom_res__unit__ioerror;
typedef struct { bool ok; tom_str value; tom_ioerror error; } tom_res__str__ioerror;
typedef struct { bool ok; int64_t value; tom_parseerror error; } tom_res__int__parseerror;
typedef struct { bool ok; double value; tom_parseerror error; } tom_res__float__parseerror;
typedef struct { bool some; tom_str value; } tom_opt__str;

static const char *tom_rt_file = "<source>";
static int tom_rt_argc;
static char **tom_rt_argv;
static uint64_t tom_rt_rng;

static _Noreturn void tom_rt_fail(const char *code, int line, int col, const char *fmt, ...);

#include <stdarg.h>
static _Noreturn void tom_rt_fail(const char *code, int line, int col, const char *fmt, ...) {
    fflush(stdout);
    fprintf(stderr, "%s:%d:%d: erreur d'exécution[%s]: ", tom_rt_file, line, col, code);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(TOM_RT_EXIT_RUNTIME_ERROR);
}

static _Noreturn void tom_rt_unreachable(int line, int col) {
    tom_rt_fail("TOM-RUN-005", line, col, "fin de fonction atteinte sans return (erreur interne)");
}

/* ---- Int : arithmétique vérifiée (C11 pur, sans extension) ---- */

static inline int64_t tom_add_i64(int64_t a, int64_t b, int l, int c) {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de Int dans %" PRId64 " + %" PRId64, a, b);
    return a + b;
}

static inline int64_t tom_sub_i64(int64_t a, int64_t b, int l, int c) {
    if ((b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b))
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de Int dans %" PRId64 " - %" PRId64, a, b);
    return a - b;
}

static inline int64_t tom_mul_i64(int64_t a, int64_t b, int l, int c) {
    bool ovf;
    if (a == 0 || b == 0) ovf = false;
    else if (a > 0) ovf = b > 0 ? a > INT64_MAX / b : b < INT64_MIN / a;
    else ovf = b > 0 ? a < INT64_MIN / b : (a != 0 && b < INT64_MAX / a);
    if (ovf)
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de Int dans %" PRId64 " * %" PRId64, a, b);
    return a * b;
}

static inline int64_t tom_div_i64(int64_t a, int64_t b, int l, int c) {
    if (b == 0) tom_rt_fail("TOM-RUN-002", l, c, "division entière par zéro");
    if (a == INT64_MIN && b == -1)
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de Int dans %" PRId64 " / -1", a);
    return a / b; /* C11 : troncature vers zéro (OD-002) */
}

static inline int64_t tom_mod_i64(int64_t a, int64_t b, int l, int c) {
    if (b == 0) tom_rt_fail("TOM-RUN-002", l, c, "reste d'une division entière par zéro");
    if (b == -1) return 0; /* évite INT64_MIN % -1, indéfini en C ; le reste vaut 0 */
    return a % b;          /* C11 : signe du dividende (OD-002) */
}

static inline int64_t tom_neg_i64(int64_t a, int l, int c) {
    if (a == INT64_MIN) tom_rt_fail("TOM-RUN-001", l, c, "dépassement de Int dans -(%" PRId64 ")", a);
    return -a;
}

/* ---- UInt ---- */

static inline uint64_t tom_add_u64(uint64_t a, uint64_t b, int l, int c) {
    if (a > UINT64_MAX - b)
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de UInt dans %" PRIu64 " + %" PRIu64, a, b);
    return a + b;
}

static inline uint64_t tom_sub_u64(uint64_t a, uint64_t b, int l, int c) {
    if (b > a)
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de UInt dans %" PRIu64 " - %" PRIu64, a, b);
    return a - b;
}

static inline uint64_t tom_mul_u64(uint64_t a, uint64_t b, int l, int c) {
    if (a != 0 && b > UINT64_MAX / a)
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de UInt dans %" PRIu64 " * %" PRIu64, a, b);
    return a * b;
}

static inline uint64_t tom_div_u64(uint64_t a, uint64_t b, int l, int c) {
    if (b == 0) tom_rt_fail("TOM-RUN-002", l, c, "division entière par zéro");
    return a / b;
}

static inline uint64_t tom_mod_u64(uint64_t a, uint64_t b, int l, int c) {
    if (b == 0) tom_rt_fail("TOM-RUN-002", l, c, "reste d'une division entière par zéro");
    return a % b;
}

/* ---- String ---- */

static inline bool tom_str_eq(tom_str a, tom_str b) {
    return a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, (size_t)a.len) == 0);
}

/* ---- Prélude (OD-058) ---- */

static tom_str tom_b_to_string(int64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof buf, "%" PRId64, v);
    char *p = malloc((size_t)n + 1); /* pas de GC en 0.1 (OD-010) */
    if (!p) {
        fputs("tom: mémoire insuffisante\n", stderr);
        exit(TOM_RT_EXIT_RUNTIME_ERROR);
    }
    memcpy(p, buf, (size_t)n + 1);
    return (tom_str){p, n};
}

static tom_unit tom_b_assert(bool cond, tom_str msg, int l, int c) {
    if (!cond) tom_rt_fail("TOM-RUN-003", l, c, "assertion échouée : %.*s", (int)msg.len, msg.ptr);
    return TOM_UNIT;
}

static tom_res__unit__ioerror tom_b_stdout_write(tom_str s) {
    tom_res__unit__ioerror r = { .ok = true };
    if (s.len > 0 && fwrite(s.ptr, 1, (size_t)s.len, stdout) != (size_t)s.len) {
        r.ok = false;
        r.error.code = errno;
    }
    return r;
}

static bool tom_rt_utf8_valid(const unsigned char *s, size_t n) {
    size_t i = 0;
    while (i < n) {
        unsigned char c = s[i];
        size_t k;
        uint32_t v, min;
        if (c < 0x80) { i++; continue; }
        if (c >= 0xC2 && c <= 0xDF) { k = 2; v = c & 0x1Fu; min = 0x80; }
        else if (c >= 0xE0 && c <= 0xEF) { k = 3; v = c & 0x0Fu; min = 0x800; }
        else if (c >= 0xF0 && c <= 0xF4) { k = 4; v = c & 0x07u; min = 0x10000; }
        else return false;
        if (i + k > n) return false;
        for (size_t j = 1; j < k; j++) {
            if ((s[i + j] & 0xC0) != 0x80) return false;
            v = (v << 6) | (s[i + j] & 0x3Fu);
        }
        if (v < min || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF)) return false;
        i += k;
    }
    return true;
}

/* Lit une ligne de l'entrée standard, sans sa fin (LF ou CRLF). La sortie
 * standard est vidée d'abord, pour que l'invite soit visible. */
static tom_res__str__ioerror tom_b_stdin_read_line(void) {
    tom_res__str__ioerror r = { .ok = false };
    fflush(stdout);
    size_t cap = 64, n = 0;
    char *buf = malloc(cap); /* pas de GC en 0.1 (OD-010) */
    if (!buf) { r.error.code = ENOMEM; return r; }
    int c;
    bool any = false;
    while ((c = getchar()) != EOF) {
        any = true;
        if (c == '\n') break;
        if (n + 1 >= cap) {
            char *nb = realloc(buf, cap * 2);
            if (!nb) { free(buf); r.error.code = ENOMEM; return r; }
            buf = nb;
            cap *= 2;
        }
        buf[n++] = (char)c;
    }
    if (ferror(stdin)) { free(buf); r.error.code = errno ? errno : EIO; return r; }
    if (!any) { free(buf); r.error.code = -1; return r; } /* fin de fichier */
    if (n > 0 && buf[n - 1] == '\r') n--;
    if (!tom_rt_utf8_valid((const unsigned char *)buf, n)) { free(buf); r.error.code = -2; return r; }
    buf[n] = '\0';
    r.ok = true;
    r.value = (tom_str){buf, (int64_t)n};
    return r;
}

/* [espaces] [+-] chiffres [espaces] ; hors plage de Int : erreur. */
static tom_res__int__parseerror tom_b_parse_int(tom_str s) {
    tom_res__int__parseerror r = { .ok = false };
    int64_t i = 0, n = s.len;
    while (i < n && (s.ptr[i] == ' ' || s.ptr[i] == '\t')) i++;
    while (n > i && (s.ptr[n - 1] == ' ' || s.ptr[n - 1] == '\t')) n--;
    bool neg = false;
    if (i < n && (s.ptr[i] == '+' || s.ptr[i] == '-')) neg = s.ptr[i++] == '-';
    if (i >= n) { r.error.code = 1; return r; }
    uint64_t v = 0, limit = neg ? (uint64_t)INT64_MAX + 1u : (uint64_t)INT64_MAX;
    for (; i < n; i++) {
        char c = s.ptr[i];
        if (c < '0' || c > '9') { r.error.code = 1; return r; }
        unsigned d = (unsigned)(c - '0');
        if (v > (limit - d) / 10) { r.error.code = 2; return r; } /* hors plage */
        v = v * 10 + d;
    }
    r.ok = true;
    r.value = neg ? (v == (uint64_t)INT64_MAX + 1u ? INT64_MIN : -(int64_t)v) : (int64_t)v;
    return r;
}

/* ---- Conversions et chaînes (DR-03, 0.2) ---- */

static inline double tom_b_int_to_float(int64_t v) { return (double)v; }

static inline int64_t tom_b_float_to_int(double v, int l, int c) {
    if (isnan(v))
        tom_rt_fail("TOM-RUN-009", l, c, "float_to_int : NaN n'a pas d'équivalent entier");
    if (isinf(v) || v >= 9223372036854775808.0 || v < -9223372036854775808.0)
        tom_rt_fail("TOM-RUN-009", l, c, "float_to_int : %g hors de la plage de Int", v);
    return (int64_t)v; /* troncature vers zéro, valeur vérifiée dans la plage */
}

static inline uint64_t tom_b_int_to_uint(int64_t v, int l, int c) {
    if (v < 0)
        tom_rt_fail("TOM-RUN-009", l, c, "int_to_uint : %" PRId64 " est négatif", v);
    return (uint64_t)v;
}

static inline int64_t tom_b_uint_to_int(uint64_t v, int l, int c) {
    if (v > (uint64_t)INT64_MAX)
        tom_rt_fail("TOM-RUN-009", l, c, "uint_to_int : %" PRIu64 " dépasse INT64_MAX", v);
    return (int64_t)v;
}

/* Plus courte représentation décimale qui relit la même valeur (DR-03) :
 * on essaie les précisions de 1 à 17 chiffres significatifs, la première
 * qui relit la même valeur gagne. %.17g relit toujours la même valeur. */
static tom_str tom_b_float_to_string(double v) {
    const char *special = NULL;
    if (isnan(v)) special = "nan";
    else if (isinf(v)) special = v > 0 ? "inf" : "-inf";
    if (special) {
        size_t n = strlen(special);
        char *p = malloc(n + 1); /* pas de GC en 0.1 (OD-010) */
        if (!p) {
            fputs("tom: mémoire insuffisante\n", stderr);
            exit(TOM_RT_EXIT_RUNTIME_ERROR);
        }
        memcpy(p, special, n + 1);
        return (tom_str){p, (int64_t)n};
    }
    char buf[32];
    for (int prec = 1; prec <= 17; prec++) {
        int n = snprintf(buf, sizeof buf, "%.*g", prec, v);
        double back = strtod(buf, NULL);
        if (back == v && (signbit(back) != 0) == (signbit(v) != 0)) {
            char *p = malloc((size_t)n + 1);
            if (!p) {
                fputs("tom: mémoire insuffisante\n", stderr);
                exit(TOM_RT_EXIT_RUNTIME_ERROR);
            }
            memcpy(p, buf, (size_t)n + 1);
            return (tom_str){p, n};
        }
    }
    /* Inatteignable : %.17g relit toujours la même valeur. */
    fputs("tom: erreur interne dans float_to_string\n", stderr);
    exit(TOM_RT_EXIT_RUNTIME_ERROR);
}

static tom_str tom_b_uint_to_string(uint64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof buf, "%" PRIu64, v);
    char *p = malloc((size_t)n + 1); /* pas de GC en 0.1 (OD-010) */
    if (!p) {
        fputs("tom: mémoire insuffisante\n", stderr);
        exit(TOM_RT_EXIT_RUNTIME_ERROR);
    }
    memcpy(p, buf, (size_t)n + 1);
    return (tom_str){p, n};
}

static tom_str tom_b_bool_to_string(bool v) {
    const char *s = v ? "true" : "false";
    size_t n = strlen(s);
    char *p = malloc(n + 1); /* pas de GC en 0.1 (OD-010) */
    if (!p) {
        fputs("tom: mémoire insuffisante\n", stderr);
        exit(TOM_RT_EXIT_RUNTIME_ERROR);
    }
    memcpy(p, s, n + 1);
    return (tom_str){p, (int64_t)n};
}

static tom_str tom_b_concat(tom_str a, tom_str b) {
    if (a.len > INT64_MAX - b.len) {
        fputs("tom: mémoire insuffisante\n", stderr);
        exit(TOM_RT_EXIT_RUNTIME_ERROR);
    }
    int64_t n = a.len + b.len;
    char *p = malloc((size_t)n + 1); /* pas de GC en 0.1 (OD-010) */
    if (!p) {
        fputs("tom: mémoire insuffisante\n", stderr);
        exit(TOM_RT_EXIT_RUNTIME_ERROR);
    }
    if (a.len > 0) memcpy(p, a.ptr, (size_t)a.len);
    if (b.len > 0) memcpy(p + a.len, b.ptr, (size_t)b.len);
    p[n] = '\0';
    return (tom_str){p, n};
}

static inline int64_t tom_b_byte_len(tom_str s) { return s.len; }

/* ---- Opérations bit à bit sur UInt (DR-05, 0.2) ---- */

static inline uint64_t tom_b_bit_and(uint64_t a, uint64_t b) { return a & b; }
static inline uint64_t tom_b_bit_or(uint64_t a, uint64_t b) { return a | b; }
static inline uint64_t tom_b_bit_xor(uint64_t a, uint64_t b) { return a ^ b; }
static inline uint64_t tom_b_bit_not(uint64_t a) { return ~a; }

static inline uint64_t tom_b_shl(uint64_t a, uint64_t b, int l, int c) {
    if (b >= 64)
        tom_rt_fail("TOM-RUN-010", l, c, "shl : décalage %" PRIu64 " supérieur ou égal à 64", b);
    return a << b;
}

static inline uint64_t tom_b_shr(uint64_t a, uint64_t b, int l, int c) {
    if (b >= 64)
        tom_rt_fail("TOM-RUN-010", l, c, "shr : décalage %" PRIu64 " supérieur ou égal à 64", b);
    return a >> b;
}

/* [espaces] [+-]? chiffres [. chiffres] [(e|E) [+-]? chiffres] [espaces].
 * « .5 », « 5. », « nan », « inf » et l'hexadécimal sont rejetés (DR-03).
 * Débordement vers l'infini : Err (code 2, hors plage) ; dépassement
 * inférieur : Ok(0.0), avec le signe. */
static tom_res__float__parseerror tom_b_parse_float(tom_str s) {
    tom_res__float__parseerror r = { .ok = false };
    int64_t i = 0, n = s.len;
    while (i < n && (s.ptr[i] == ' ' || s.ptr[i] == '\t')) i++;
    while (n > i && (s.ptr[n - 1] == ' ' || s.ptr[n - 1] == '\t')) n--;
    int64_t start = i;
    if (i < n && (s.ptr[i] == '+' || s.ptr[i] == '-')) i++;
    int64_t digits = i;
    while (i < n && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++;
    if (i == digits) { r.error.code = 1; return r; }
    if (i < n && s.ptr[i] == '.') {
        i++;
        int64_t frac = i;
        while (i < n && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++;
        if (i == frac) { r.error.code = 1; return r; }
    }
    if (i < n && (s.ptr[i] == 'e' || s.ptr[i] == 'E')) {
        i++;
        if (i < n && (s.ptr[i] == '+' || s.ptr[i] == '-')) i++;
        int64_t exp = i;
        while (i < n && s.ptr[i] >= '0' && s.ptr[i] <= '9') i++;
        if (i == exp) { r.error.code = 1; return r; }
    }
    if (i != n) { r.error.code = 1; return r; }
    size_t len = (size_t)(n - start);
    char *buf = malloc(len + 1);
    if (!buf) {
        fputs("tom: mémoire insuffisante\n", stderr);
        exit(TOM_RT_EXIT_RUNTIME_ERROR);
    }
    memcpy(buf, s.ptr + start, len);
    buf[len] = '\0';
    double v = strtod(buf, NULL);
    free(buf);
    if (isinf(v)) { r.error.code = 2; return r; }
    r.ok = true;
    r.value = v;
    return r;
}

static int64_t tom_b_arg_count(void) { return tom_rt_argc > 1 ? tom_rt_argc - 1 : 0; }

static tom_opt__str tom_b_arg(int64_t i) {
    tom_opt__str r = { .some = false };
    if (i < 0 || i >= tom_b_arg_count()) return r;
    const char *a = tom_rt_argv[i + 1];
    size_t n = strlen(a);
    if (!tom_rt_utf8_valid((const unsigned char *)a, n)) return r; /* argument non UTF-8 */
    r.some = true;
    r.value = (tom_str){a, (int64_t)n};
    return r;
}

static inline int64_t tom_b_min(int64_t a, int64_t b) { return a < b ? a : b; }
static inline int64_t tom_b_max(int64_t a, int64_t b) { return a > b ? a : b; }

/* splitmix64 (Steele, Lea, Flood 2014). */
static uint64_t tom_rt_next(void) {
    uint64_t z = (tom_rt_rng += UINT64_C(0x9E3779B97F4A7C15));
    z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
    return z ^ (z >> 31);
}

/* Entier uniforme dans [a, b] : tirage par rejet, sans biais (OD-066). */
static int64_t tom_b_random_int(int64_t a, int64_t b, int l, int c) {
    if (a > b)
        tom_rt_fail("TOM-RUN-006", l, c, "random_int(%" PRId64 ", %" PRId64 ") : borne inférieure "
                    "supérieure à la borne supérieure", a, b);
    uint64_t span = (uint64_t)b - (uint64_t)a; /* arithmétique modulo 2^64, sans débordement */
    uint64_t x;
    if (span == UINT64_MAX) {
        x = tom_rt_next();
    } else {
        uint64_t n = span + 1, threshold = (0 - n) % n;
        do x = tom_rt_next(); while (x < threshold);
        x %= n;
    }
    uint64_t u = (uint64_t)a + x;
    /* conversion sûre de u (mod 2^64) en int64 */
    return u <= (uint64_t)INT64_MAX ? (int64_t)u : -(int64_t)(UINT64_MAX - u) - 1;
}

#ifdef TOM_RT_STACK_GUARD
/* Épuisement de la pile : le signal est traité sur une pile alternative.
 * Seules des fonctions sûres pour un gestionnaire de signal sont appelées
 * (write, _exit) ; la sortie standard non encore vidée peut être perdue. */
static char tom_rt_altstack[1 << 16];
static uintptr_t tom_rt_stack_base;
static uintptr_t tom_rt_stack_limit; /* 0 : limite inconnue ou infinie */

static void tom_rt_write_err(const char *s) {
    size_t n = strlen(s);
    while (n > 0) {
        ssize_t w = write(2, s, n);
        if (w <= 0) return;
        s += w;
        n -= (size_t)w;
    }
}

static void tom_rt_on_fault(int sig, siginfo_t *info, void *ctx) {
    (void)sig;
    (void)ctx;
    uintptr_t a = (uintptr_t)info->si_addr;
    int stack = tom_rt_stack_limit == 0 ||
                (a <= tom_rt_stack_base &&
                 tom_rt_stack_base - a <= tom_rt_stack_limit + (uintptr_t)(1u << 20));
    tom_rt_write_err(tom_rt_file ? tom_rt_file : "programme");
    if (stack)
        tom_rt_write_err(": erreur d'exécution[TOM-RUN-007]: pile d'appels épuisée "
                         "(récursion trop profonde)\n");
    else
        tom_rt_write_err(": erreur d'exécution[TOM-RUN-005]: accès mémoire invalide "
                         "(erreur interne)\n");
    _exit(TOM_RT_EXIT_RUNTIME_ERROR);
}

/* Base de la pile : le tableau argv, placé par le système au sommet de la
 * pile du fil principal (Linux, macOS, BSD). Une variable locale ne convient
 * pas : sous ASan, elle peut résider sur une pile factice. */
static void tom_rt_install_stack_guard(char **argv) {
    tom_rt_stack_base = (uintptr_t)argv;
    struct rlimit rl;
    if (getrlimit(RLIMIT_STACK, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY)
        tom_rt_stack_limit = (uintptr_t)rl.rlim_cur;
    stack_t ss;
    memset(&ss, 0, sizeof ss);
    ss.ss_sp = tom_rt_altstack;
    ss.ss_size = sizeof tom_rt_altstack;
    if (sigaltstack(&ss, NULL) != 0) return;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = tom_rt_on_fault;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
}
#endif

/* Graine : TOM_SEED si défini (entier), sinon horloge (OD-067). */
static void tom_rt_init(int argc, char **argv, const char *file) {
    tom_rt_file = file;
    tom_rt_argc = argc;
    tom_rt_argv = argv;
#ifdef TOM_RT_STACK_GUARD
    tom_rt_install_stack_guard(argv);
#endif
    const char *seed = getenv("TOM_SEED");
    if (seed && *seed) {
        tom_rt_rng = (uint64_t)strtoull(seed, NULL, 10);
    } else {
        struct timespec ts;
        if (timespec_get(&ts, TIME_UTC) == 0) ts.tv_nsec = 0, ts.tv_sec = time(NULL);
        tom_rt_rng = (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
        tom_rt_rng ^= (uint64_t)(uintptr_t)&ts; /* variation entre processus simultanés */
    }
}

static inline int64_t tom_b_abs(int64_t v, int l, int c) {
    if (v == INT64_MIN) tom_rt_fail("TOM-RUN-001", l, c, "dépassement de Int dans abs(%" PRId64 ")", v);
    return v < 0 ? -v : v;
}

/* ---- Point d'entrée ---- */

static int tom_rt_exit_code(int64_t v, int l, int c) {
    if (fflush(stdout) != 0) {
        fprintf(stderr, "%s: erreur d'écriture sur la sortie standard\n", tom_rt_file);
        return TOM_RT_EXIT_RUNTIME_ERROR;
    }
    if (v < 0 || v > 255)
        tom_rt_fail("TOM-RUN-004", l, c, "main a rendu %" PRId64 ", hors de 0..255 (OD-040)", v);
    return (int)v;
}

#endif
