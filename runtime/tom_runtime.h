/* TOM runtime 0.3 — inclus dans chaque programme C produit par tomc.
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

#include <dirent.h>
#include <errno.h>
#include <stddef.h>
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#ifdef TOM_RT_STACK_GUARD
#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

/* Indications au compilateur C (gcc, clang) : branches d'erreur rares et
 * hors du chemin courant, débordements lus sur le drapeau matériel. Sans
 * elles, le code C11 pur ci-dessous s'applique, à résultat identique. */
#if defined(__GNUC__) || defined(__clang__)
#define TOM_RARE(x) __builtin_expect(!!(x), 0)
#define TOM_FROID __attribute__((cold, noinline))
#define TOM_DEBORDEMENT_MATERIEL 1
#else
#define TOM_RARE(x) (x)
#define TOM_FROID
#endif

/* mkdir portable : Windows ne connaît que _mkdir(chemin), sans mode. */
#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#define tom_rt_mkdir(p) _mkdir(p)
#else
#define tom_rt_mkdir(p) mkdir((p), 0777)
#endif

#define TOM_RT_EXIT_RUNTIME_ERROR 101

typedef uint8_t tom_unit;
#define TOM_UNIT ((tom_unit)0)

/* ---- Chaînes et tableaux à comptage de références (0.3, DR-06) ----
 * tom_str : pointeur vers un en-tête { compteur, longueur } suivi des
 * données UTF-8 (sans terminateur imposé, un octet nul est ajouté par
 * commodité après les données). Les littéraux sont immortels (compteur
 * TOM_REF_IMMORTAL, jamais libérés) ; les chaînes produites ont un
 * compteur à 1, détenu par le temporaire qui les reçoit. tom_str_retain /
 * tom_str_release partagent et libèrent (voir docs/COMPILER.md). */
#define TOM_REF_IMMORTAL ((size_t)-1)

/* Déclaration anticipée (tom_arr_at émet TOM-RUN-008) ; la définition
 * suit plus bas, après les types du prélude. */
TOM_FROID static _Noreturn void tom_rt_fail(const char *code, int line, int col, const char *fmt, ...);

typedef struct tom_str_hdr {
    size_t ref;
    int64_t len;
    char data[];
} *tom_str;

/* Littéral : objet statique en lecture seule, une seule fois par
 * occurrence, sans allocation. Le compteur immortel garantit que
 * retain/release n'écrivent jamais dedans. */
#ifdef __GNUC__
#define TOM_STR(lit, n) (__extension__({ static const struct { size_t ref; int64_t len; char data[sizeof(lit)]; } \
    tom_s = { TOM_REF_IMMORTAL, (int64_t)(n), lit }; (tom_str)(void *)&tom_s; }))
#else
#define TOM_STR(lit, n) tom_str_lit((lit), (n))
#endif

static void tom_rt_oom(void) {
    fputs("tom: mémoire insuffisante\n", stderr);
    exit(TOM_RT_EXIT_RUNTIME_ERROR);
}

static tom_str tom_str_alloc(int64_t n) {
    tom_str s = malloc(sizeof(struct tom_str_hdr) + (size_t)n + 1);
    if (!s) tom_rt_oom();
    s->ref = 1;
    s->len = n;
    s->data[n] = '\0';
    return s;
}

/* Littéral immortel : copie des données, compteur spécial, jamais libéré. */
static tom_str tom_str_lit(const char *lit, size_t n) {
    tom_str s = tom_str_alloc((int64_t)n);
    s->ref = TOM_REF_IMMORTAL;
    if (n > 0) memcpy(s->data, lit, n);
    return s;
}

static inline tom_str tom_str_retain(tom_str s) {
    if (s && s->ref != TOM_REF_IMMORTAL) s->ref++;
    return s;
}

static inline void tom_str_release(tom_str s) {
    if (s && s->ref != TOM_REF_IMMORTAL && TOM_RARE(--s->ref == 0)) free(s);
}

/* ---- Tableaux Array[T] (0.3, DR-06) ----
 * tom_arr : pointeur vers un en-tête { compteur, longueur, capacité,
 * taille d'élément, fonctions de retain/release d'un élément } suivi des
 * éléments. Les fonctions de retain/release d'élément sont fournies par
 * le code produit (une par type élément) ; NULL pour les types sans
 * composante à compteur. Sémantique de valeur par copie à l'écriture :
 * tom_arr_detach remplace le tableau partagé par une copie privée. */
typedef struct tom_arr_hdr {
    size_t ref;
    int64_t len;
    int64_t cap;
    size_t elem_size;
    void (*retain_elem)(void *);
    void (*release_elem)(void *);
    char data[];
} *tom_arr;

static tom_arr tom_arr_new(int64_t len, size_t elem_size, void (*retain)(void *),
                           void (*release)(void *)) {
    tom_arr a = malloc(sizeof(struct tom_arr_hdr) + elem_size * (size_t)(len > 0 ? len : 0));
    if (!a) tom_rt_oom();
    a->ref = 1;
    a->len = len;
    a->cap = len;
    a->elem_size = elem_size;
    a->retain_elem = retain;
    a->release_elem = release;
    return a;
}

static inline int64_t tom_arr_len(tom_arr a) { return a ? a->len : 0; }

static inline tom_arr tom_arr_retain(tom_arr a) {
    if (a && a->ref != TOM_REF_IMMORTAL) a->ref++;
    return a;
}

/* Dernière référence partie : éléments relâchés, puis bloc libéré. Hors
 * ligne, pour que tom_arr_release tienne en quelques instructions. */
TOM_FROID static void tom_arr_free(tom_arr a) {
    if (a->release_elem)
        for (int64_t i = 0; i < a->len; i++)
            a->release_elem(a->data + (size_t)i * a->elem_size);
    free(a);
}

static inline void tom_arr_release(tom_arr a) {
    if (!a || a->ref == TOM_REF_IMMORTAL || --a->ref != 0) return;
    tom_arr_free(a);
}

/* Copie à l'écriture : si le tableau est partagé (compteur > 1), le
 * remplace par une copie privée (éléments partagés par retain) et
 * libère la part de l'ancien. Sinon, ne fait rien. */
TOM_FROID static void tom_arr_detach_copy(tom_arr *slot) {
    tom_arr a = *slot;
    tom_arr n = tom_arr_new(a->cap, a->elem_size, a->retain_elem, a->release_elem);
    n->len = a->len;
    if (a->len > 0) memcpy(n->data, a->data, (size_t)a->len * a->elem_size);
    if (n->retain_elem)
        for (int64_t i = 0; i < n->len; i++)
            n->retain_elem(n->data + (size_t)i * n->elem_size);
    a->ref--;
    *slot = n;
}

static inline void tom_arr_detach(tom_arr *slot) {
    tom_arr a = *slot;
    if (!a || a->ref <= 1) return;
    tom_arr_detach_copy(slot);
}

/* array_push : rend un NOUVEAU tableau égal à a suivi de l'élément ; a
 * n'est pas modifié (sémantique de valeur). */
static tom_arr tom_arr_push(tom_arr a, const void *elem) {
    int64_t len = a ? a->len : 0;
    size_t es = a ? a->elem_size : 0;
    tom_arr n = tom_arr_new(len + 1, es, a ? a->retain_elem : NULL,
                            a ? a->release_elem : NULL);
    if (len > 0) memcpy(n->data, a->data, (size_t)len * es);
    if (n->retain_elem)
        for (int64_t i = 0; i < len; i++)
            n->retain_elem(n->data + (size_t)i * es);
    if (es > 0) memcpy(n->data + (size_t)len * es, elem, es);
    if (n->retain_elem) n->retain_elem(n->data + (size_t)len * es);
    return n;
}

/* array_push avec transfert de propriété (1.0) : comme tom_arr_push,
 * mais consomme UNE référence de « a » (celle de l'appelant). Si « a »
 * n'a qu'un seul propriétaire (ref == 1), la croissance se fait en
 * place, avec doublement de la capacité : le patron accumulateur
 * « x = array_push(x, e) » devient amorti O(1) au lieu de copier tout
 * le tableau à chaque ajout (et de fuir chaque copie intermédiaire,
 * les temporaires n'étant jamais libérés par le code produit).
 * Sinon, copie comme tom_arr_push, puis libération de la référence
 * transférée. Le résultat possède la référence consommée. */
static tom_arr tom_arr_push_owned(tom_arr a, const void *elem) {
    if (a && a->ref == 1) {
        if (a->len == a->cap) {
            int64_t ncap = a->cap > 0 ? a->cap * 2 : 8;
            tom_arr n = malloc(sizeof(struct tom_arr_hdr) + a->elem_size * (size_t)ncap);
            if (!n) tom_rt_oom();
            *n = *a;
            n->cap = ncap;
            if (a->len > 0) memcpy(n->data, a->data, (size_t)a->len * a->elem_size);
            free(a);
            a = n;
        }
        if (a->elem_size > 0)
            memcpy(a->data + (size_t)a->len * a->elem_size, elem, a->elem_size);
        if (a->retain_elem) a->retain_elem(a->data + (size_t)a->len * a->elem_size);
        a->len++;
        return a;
    }
    tom_arr r = tom_arr_push(a, elem);
    tom_arr_release(a);
    return r;
}

/* Élément vérifié : hors bornes -> TOM-RUN-008, code 101. */
static inline void *tom_arr_at(tom_arr a, int64_t i, int l, int c) {
    int64_t len = a ? a->len : 0;
    /* Comparaison non signée : couvre i < 0 et i >= len (len >= 0). */
    if (TOM_RARE((uint64_t)i >= (uint64_t)len))
        tom_rt_fail("TOM-RUN-008", l, c, "indice %" PRId64 " hors bornes (longueur %" PRId64 ")",
                    i, len);
    return a->data + (size_t)i * a->elem_size;
}

/* Erreurs opaques (OD-065). Codes : errno, -1 fin de fichier, -2 ligne non UTF-8. */
typedef struct { int code; } tom_ioerror;
typedef struct { int code; } tom_parseerror;

/* Option et Result produits par le prélude ; tomc génère les autres
 * structures avec la même disposition (some/ok, value, error). */
typedef struct { bool ok; tom_unit value; tom_ioerror error; } tom_res__unit__ioerror;
typedef struct { bool ok; tom_str value; tom_ioerror error; } tom_res__str__ioerror;
typedef struct { bool ok; int64_t value; tom_parseerror error; } tom_res__int__parseerror;
typedef struct { bool ok; double value; tom_parseerror error; } tom_res__float__parseerror;
/* Résultats des primitives 0.5 : mêmes disposition et mangling
 * (res__arr__uint__ioerror, res__str__parseerror) que les types générés. */
typedef struct { bool ok; tom_arr value; tom_ioerror error; } tom_res__arr__uint__ioerror;
typedef struct { bool ok; tom_arr value; tom_ioerror error; } tom_res__arr__str__ioerror;
typedef struct { bool ok; tom_str value; tom_parseerror error; } tom_res__str__parseerror;
typedef struct { bool some; tom_str value; } tom_opt__str;

static const char *tom_rt_file = "<source>";
static int tom_rt_argc;
static char **tom_rt_argv;
static uint64_t tom_rt_rng;

TOM_FROID static _Noreturn void tom_rt_fail(const char *code, int line, int col, const char *fmt, ...);

#include <stdarg.h>
TOM_FROID static _Noreturn void tom_rt_fail(const char *code, int line, int col, const char *fmt, ...) {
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

/* ---- Int : arithmétique vérifiée ----
 * Conditions C11 pures, ou intrinsèques équivalentes quand le compilateur
 * les offre : la multiplication vérifiée par divisions coûtait jusqu'à dix
 * fois le produit lui-même. */

static inline int64_t tom_add_i64(int64_t a, int64_t b, int l, int c) {
#ifdef TOM_DEBORDEMENT_MATERIEL
    int64_t r;
    if (TOM_RARE(__builtin_add_overflow(a, b, &r)))
#else
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
#endif
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de Int dans %" PRId64 " + %" PRId64, a, b);
    return a + b;
}

static inline int64_t tom_sub_i64(int64_t a, int64_t b, int l, int c) {
#ifdef TOM_DEBORDEMENT_MATERIEL
    int64_t r;
    if (TOM_RARE(__builtin_sub_overflow(a, b, &r)))
#else
    if ((b < 0 && a > INT64_MAX + b) || (b > 0 && a < INT64_MIN + b))
#endif
        tom_rt_fail("TOM-RUN-001", l, c, "dépassement de Int dans %" PRId64 " - %" PRId64, a, b);
    return a - b;
}

static inline int64_t tom_mul_i64(int64_t a, int64_t b, int l, int c) {
    bool ovf;
#ifdef TOM_DEBORDEMENT_MATERIEL
    int64_t r;
    ovf = __builtin_mul_overflow(a, b, &r);
#else
    if (a == 0 || b == 0) ovf = false;
    else if (a > 0) ovf = b > 0 ? a > INT64_MAX / b : b < INT64_MIN / a;
    else ovf = b > 0 ? a < INT64_MIN / b : (a != 0 && b < INT64_MAX / a);
#endif
    if (TOM_RARE(ovf))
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
#ifdef TOM_DEBORDEMENT_MATERIEL
    uint64_t r;
    if (TOM_RARE(__builtin_mul_overflow(a, b, &r)))
#else
    if (a != 0 && b > UINT64_MAX / a)
#endif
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
    if (a == b) return true;
    if (!a || !b) return false;
    return a->len == b->len && (a->len == 0 || memcmp(a->data, b->data, (size_t)a->len) == 0);
}

/* ---- Prélude (OD-058) ---- */

static tom_str tom_b_to_string(int64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof buf, "%" PRId64, v);
    tom_str s = tom_str_alloc(n);
    memcpy(s->data, buf, (size_t)n);
    return s;
}

static tom_unit tom_b_assert(bool cond, tom_str msg, int l, int c) {
    if (!cond)
        tom_rt_fail("TOM-RUN-003", l, c, "assertion échouée : %.*s", (int)msg->len, msg->data);
    return TOM_UNIT;
}

static tom_res__unit__ioerror tom_b_stdout_write(tom_str s) {
    tom_res__unit__ioerror r = { .ok = true };
    if (s->len > 0 && fwrite(s->data, 1, (size_t)s->len, stdout) != (size_t)s->len) {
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
    r.ok = true;
    r.value = tom_str_alloc((int64_t)n);
    if (n > 0) memcpy(r.value->data, buf, n);
    free(buf);
    return r;
}

/* [espaces] [+-] chiffres [espaces] ; hors plage de Int : erreur. */
static tom_res__int__parseerror tom_b_parse_int(tom_str s) {
    tom_res__int__parseerror r = { .ok = false };
    int64_t i = 0, n = s->len;
    while (i < n && (s->data[i] == ' ' || s->data[i] == '\t')) i++;
    while (n > i && (s->data[n - 1] == ' ' || s->data[n - 1] == '\t')) n--;
    bool neg = false;
    if (i < n && (s->data[i] == '+' || s->data[i] == '-')) neg = s->data[i++] == '-';
    if (i >= n) { r.error.code = 1; return r; }
    uint64_t v = 0, limit = neg ? (uint64_t)INT64_MAX + 1u : (uint64_t)INT64_MAX;
    for (; i < n; i++) {
        char c = s->data[i];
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

/* 1.3 (OD-097, FFI-C-06) : conversion vérifiée Int -> Byte ; hors de
 * [0, 255] : TOM-RUN-012. byte_to_int est totale (extension zéro). */
static inline uint8_t tom_b_int_to_byte(int64_t v, int l, int c) {
    if (v < 0 || v > 255)
        tom_rt_fail("TOM-RUN-012", l, c, "int_to_byte : %" PRId64 " hors de [0, 255]", v);
    return (uint8_t)v;
}

static inline int64_t tom_b_byte_to_int(uint8_t v) { return (int64_t)v; }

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
        tom_str s = tom_str_alloc((int64_t)n);
        memcpy(s->data, special, n);
        return s;
    }
    char buf[32];
    for (int prec = 1; prec <= 17; prec++) {
        int n = snprintf(buf, sizeof buf, "%.*g", prec, v);
        double back = strtod(buf, NULL);
        if (back == v && (signbit(back) != 0) == (signbit(v) != 0)) {
            tom_str s = tom_str_alloc(n);
            memcpy(s->data, buf, (size_t)n);
            return s;
        }
    }
    /* Inatteignable : %.17g relit toujours la même valeur. */
    fputs("tom: erreur interne dans float_to_string\n", stderr);
    exit(TOM_RT_EXIT_RUNTIME_ERROR);
}

static tom_str tom_b_uint_to_string(uint64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof buf, "%" PRIu64, v);
    tom_str s = tom_str_alloc(n);
    memcpy(s->data, buf, (size_t)n);
    return s;
}

static tom_str tom_b_bool_to_string(bool v) {
    const char *txt = v ? "true" : "false";
    size_t n = strlen(txt);
    tom_str s = tom_str_alloc((int64_t)n);
    memcpy(s->data, txt, n);
    return s;
}

static tom_str tom_b_concat(tom_str a, tom_str b) {
    if (a->len > INT64_MAX - b->len) {
        fputs("tom: mémoire insuffisante\n", stderr);
        exit(TOM_RT_EXIT_RUNTIME_ERROR);
    }
    int64_t n = a->len + b->len;
    tom_str s = tom_str_alloc(n);
    if (a->len > 0) memcpy(s->data, a->data, (size_t)a->len);
    if (b->len > 0) memcpy(s->data + a->len, b->data, (size_t)b->len);
    return s;
}

static inline int64_t tom_b_byte_len(tom_str s) { return s ? s->len : 0; }

/* ---- Fichiers, octets et horloge monotone (0.5, [prelude_0_5]) ----
 * Erreurs d'E/S : Result Err, code = errno (ou -2 si le contenu lu
 * n'est pas de l'UTF-8 valide, comme tom_b_stdin_read_line). Les
 * tableaux d'octets sont des Array[UInt] : élément uint64_t, aucun
 * retain/release d'élément (UInt n'a pas de composante à compteur). */

/* Ouvre le fichier désigné par une chaîne TOM : le chemin est recopié
 * dans un tampon terminé par un octet nul (la chaîne peut contenir un
 * octet nul, qui termine alors le chemin vu par le système). */
static FILE *tom_rt_open_file(tom_str path, const char *mode, int *err) {
    if (!path) { *err = EINVAL; return NULL; }
    char *p = malloc((size_t)path->len + 1);
    if (!p) { *err = ENOMEM; return NULL; }
    if (path->len > 0) memcpy(p, path->data, (size_t)path->len);
    p[path->len] = '\0';
    FILE *f = fopen(p, mode);
    if (!f) *err = errno ? errno : EIO;
    free(p);
    return f;
}

/* Recopie un chemin TOM dans un tampon C terminé par un octet nul
 * (même convention que tom_rt_open_file : un octet nul dans la chaîne
 * termine le chemin vu par le système). NULL si le chemin est absent
 * (EINVAL) ou si l'allocation échoue (ENOMEM) ; l'appelant libère. */
static char *tom_rt_path_cstr(tom_str path, int *err) {
    if (!path) { *err = EINVAL; return NULL; }
    char *p = malloc((size_t)path->len + 1);
    if (!p) { *err = ENOMEM; return NULL; }
    if (path->len > 0) memcpy(p, path->data, (size_t)path->len);
    p[path->len] = '\0';
    return p;
}

/* Lit tout le flux jusqu'à la fin ; en cas d'erreur, libère le tampon
 * et rend false avec *err renseigné. */
static bool tom_rt_read_all(FILE *f, unsigned char **out, size_t *out_len, int *err) {
    size_t cap = 4096, n = 0;
    unsigned char *buf = malloc(cap);
    if (!buf) { *err = ENOMEM; return false; }
    for (;;) {
        if (n == cap) {
            if (cap > SIZE_MAX / 2) { free(buf); *err = ENOMEM; return false; }
            unsigned char *nb = realloc(buf, cap * 2);
            if (!nb) { free(buf); *err = ENOMEM; return false; }
            buf = nb;
            cap *= 2;
        }
        size_t got = fread(buf + n, 1, cap - n, f);
        n += got;
        if (got == 0) {
            if (ferror(f)) {
                *err = errno ? errno : EIO;
                free(buf);
                return false;
            }
            break; /* fin de fichier */
        }
    }
    *out = buf;
    *out_len = n;
    return true;
}

/* Écrit n octets dans le fichier (créé ou tronqué) ; succès : Ok(unit). */
static tom_res__unit__ioerror tom_rt_write_all(tom_str path, const unsigned char *buf, size_t n) {
    tom_res__unit__ioerror r = { .ok = false };
    int err = 0;
    FILE *f = tom_rt_open_file(path, "wb", &err);
    if (!f) { r.error.code = err; return r; }
    if (n > 0 && fwrite(buf, 1, n, f) != n) {
        r.error.code = errno ? errno : EIO;
        fclose(f);
        return r;
    }
    if (fclose(f) != 0) { r.error.code = errno ? errno : EIO; return r; }
    r.ok = true;
    r.value = TOM_UNIT;
    return r;
}

static tom_res__arr__uint__ioerror tom_b_read_file(tom_str path) {
    tom_res__arr__uint__ioerror r = { .ok = false };
    int err = 0;
    FILE *f = tom_rt_open_file(path, "rb", &err);
    if (!f) { r.error.code = err; return r; }
    unsigned char *buf = NULL;
    size_t n = 0;
    bool good = tom_rt_read_all(f, &buf, &n, &err);
    fclose(f);
    if (!good) { r.error.code = err; return r; }
    if (n > (size_t)INT64_MAX) { free(buf); r.error.code = EFBIG; return r; }
    tom_arr a = tom_arr_new((int64_t)n, sizeof(uint64_t), NULL, NULL);
    uint64_t *elems = (uint64_t *)a->data;
    for (size_t i = 0; i < n; i++) elems[i] = (uint64_t)buf[i];
    free(buf);
    r.ok = true;
    r.value = a;
    return r;
}

static tom_res__unit__ioerror tom_b_write_file(tom_str path, tom_arr a) {
    int64_t len = tom_arr_len(a);
    if (len == 0) return tom_rt_write_all(path, NULL, 0);
    unsigned char *buf = malloc((size_t)len);
    if (!buf) {
        tom_res__unit__ioerror r = { .ok = false };
        r.error.code = ENOMEM;
        return r;
    }
    const uint64_t *elems = (const uint64_t *)a->data;
    for (int64_t i = 0; i < len; i++)
        buf[i] = (unsigned char)(elems[i] & UINT64_C(0xFF)); /* élément modulo 256 */
    tom_res__unit__ioerror r = tom_rt_write_all(path, buf, (size_t)len);
    free(buf);
    return r;
}

static tom_res__str__ioerror tom_b_read_file_text(tom_str path) {
    tom_res__str__ioerror r = { .ok = false };
    tom_res__arr__uint__ioerror bytes = tom_b_read_file(path);
    if (!bytes.ok) { r.error.code = bytes.error.code; return r; }
    tom_arr a = bytes.value;
    int64_t n = tom_arr_len(a);
    tom_str s = tom_str_alloc(n);
    const uint64_t *elems = (const uint64_t *)a->data;
    for (int64_t i = 0; i < n; i++) s->data[i] = (char)elems[i];
    tom_arr_release(a);
    if (!tom_rt_utf8_valid((const unsigned char *)s->data, (size_t)n)) {
        tom_str_release(s);
        r.error.code = -2; /* contenu non UTF-8 */
        return r;
    }
    r.ok = true;
    r.value = s;
    return r;
}

static tom_res__unit__ioerror tom_b_write_file_text(tom_str path, tom_str s) {
    if (!s) return tom_rt_write_all(path, NULL, 0);
    return tom_rt_write_all(path, (const unsigned char *)s->data, (size_t)s->len);
}

/* ---- Primitives système de fichiers (1.4, [prelude_1_4], OD-098
 * point 7) : existence, nature, listage et création/suppression de
 * répertoires. Couche POSIX élémentaire (stat, opendir/readdir, mkdir,
 * unlink, rmdir) ; les échecs sont des Err(IoError) de code errno, et
 * les interrogations rendent false sur toute erreur. */

static bool tom_b_path_exists(tom_str path) {
    int err = 0;
    char *p = tom_rt_path_cstr(path, &err);
    if (!p) return false;
    struct stat st;
    bool found = stat(p, &st) == 0;
    free(p);
    return found;
}

static bool tom_b_path_is_dir(tom_str path) {
    int err = 0;
    char *p = tom_rt_path_cstr(path, &err);
    if (!p) return false;
    struct stat st;
    bool is_dir = stat(p, &st) == 0 && S_ISDIR(st.st_mode);
    free(p);
    return is_dir;
}

/* Retenue/libération d'un élément String du tableau rendu par
 * tom_b_list_dir (mêmes corps que les aides tom_arr_retain_str /
 * tom_arr_release_str du code produit, définis ici pour que le tableau
 * soit correct même si le programme n'utilise aucun autre
 * Array[String]). */
static void tom_rt_retain_str_elem(void *p) { tom_str_retain(*(tom_str *)p); }
static void tom_rt_release_str_elem(void *p) { tom_str_release(*(tom_str *)p); }

/* Tri par ordre d'octets croissant : strcmp compare les octets comme
 * des « unsigned char » (C11 §7.24.4), ce qui est l'ordre voulu. */
static int tom_rt_cmp_names(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static tom_res__arr__str__ioerror tom_b_list_dir(tom_str path) {
    tom_res__arr__str__ioerror r = { .ok = false };
    int err = 0;
    char *p = tom_rt_path_cstr(path, &err);
    if (!p) { r.error.code = err; return r; }
    DIR *d = opendir(p);
    if (!d) {
        r.error.code = errno ? errno : EIO;
        free(p);
        return r;
    }
    free(p);
    char **names = NULL;
    size_t n = 0, cap = 0;
    int rerr = 0;
    for (;;) {
        errno = 0;
        struct dirent *de = readdir(d);
        if (!de) { rerr = errno; break; } /* errno == 0 : fin du répertoire */
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (n == cap) {
            size_t ncap = cap ? cap * 2 : 16;
            char **nn = realloc(names, ncap * sizeof *nn);
            if (!nn) { rerr = ENOMEM; break; }
            names = nn;
            cap = ncap;
        }
        size_t ln = strlen(de->d_name);
        char *copy = malloc(ln + 1);
        if (!copy) { rerr = ENOMEM; break; }
        memcpy(copy, de->d_name, ln + 1);
        names[n++] = copy;
    }
    closedir(d);
    if (rerr != 0) {
        for (size_t i = 0; i < n; i++) free(names[i]);
        free(names);
        r.error.code = rerr;
        return r;
    }
    if (n > 1) qsort(names, n, sizeof *names, tom_rt_cmp_names);
    tom_arr a = tom_arr_new((int64_t)n, sizeof(tom_str), tom_rt_retain_str_elem,
                            tom_rt_release_str_elem);
    tom_str *elems = (tom_str *)a->data;
    for (size_t i = 0; i < n; i++) {
        size_t ln = strlen(names[i]);
        tom_str s = tom_str_alloc((int64_t)ln);
        if (ln > 0) memcpy(s->data, names[i], ln);
        elems[i] = s; /* la référence neuve est transférée au tableau */
        free(names[i]);
    }
    free(names);
    r.ok = true;
    r.value = a;
    return r;
}

static tom_res__unit__ioerror tom_b_create_dir(tom_str path) {
    tom_res__unit__ioerror r = { .ok = false };
    int err = 0;
    char *p = tom_rt_path_cstr(path, &err);
    if (!p) { r.error.code = err; return r; }
    if (tom_rt_mkdir(p) != 0) {
        r.error.code = errno ? errno : EIO;
        free(p);
        return r;
    }
    free(p);
    r.ok = true;
    r.value = TOM_UNIT;
    return r;
}

static tom_res__unit__ioerror tom_b_remove_file(tom_str path) {
    tom_res__unit__ioerror r = { .ok = false };
    int err = 0;
    char *p = tom_rt_path_cstr(path, &err);
    if (!p) { r.error.code = err; return r; }
    if (unlink(p) != 0) {
        r.error.code = errno ? errno : EIO;
        free(p);
        return r;
    }
    free(p);
    r.ok = true;
    r.value = TOM_UNIT;
    return r;
}

static tom_res__unit__ioerror tom_b_remove_dir(tom_str path) {
    tom_res__unit__ioerror r = { .ok = false };
    int err = 0;
    char *p = tom_rt_path_cstr(path, &err);
    if (!p) { r.error.code = err; return r; }
    if (rmdir(p) != 0) {
        r.error.code = errno ? errno : EIO;
        free(p);
        return r;
    }
    free(p);
    r.ok = true;
    r.value = TOM_UNIT;
    return r;
}

static tom_arr tom_b_string_bytes(tom_str s) {
    int64_t n = s ? s->len : 0;
    tom_arr a = tom_arr_new(n, sizeof(uint64_t), NULL, NULL);
    uint64_t *elems = (uint64_t *)a->data;
    for (int64_t i = 0; i < n; i++) elems[i] = (uint64_t)(unsigned char)s->data[i];
    return a;
}

static tom_res__str__parseerror tom_b_string_from_bytes(tom_arr a) {
    tom_res__str__parseerror r = { .ok = false };
    int64_t n = tom_arr_len(a);
    tom_str s = tom_str_alloc(n);
    if (a) {
        const uint64_t *elems = (const uint64_t *)a->data;
        for (int64_t i = 0; i < n; i++)
            s->data[i] = (char)(elems[i] & UINT64_C(0xFF)); /* élément modulo 256 */
    }
    if (!tom_rt_utf8_valid((const unsigned char *)s->data, (size_t)n)) {
        tom_str_release(s);
        r.error.code = 1; /* format invalide, comme parse_int/parse_float */
        return r;
    }
    r.ok = true;
    r.value = s;
    return r;
}

/* Octet d'indice i : hors bornes -> TOM-RUN-008, comme tom_arr_at. */
static int64_t tom_b_byte_at(tom_str s, int64_t i, int l, int c) {
    int64_t len = s ? s->len : 0;
    if (i < 0 || i >= len)
        tom_rt_fail("TOM-RUN-008", l, c, "indice %" PRId64 " hors bornes (longueur %" PRId64 ")",
                    i, len);
    return (int64_t)(unsigned char)s->data[i];
}

/* Horloge monotone en nanosecondes (origine arbitraire). */
static int64_t tom_b_monotonic_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (int64_t)ts.tv_sec * INT64_C(1000000000) + (int64_t)ts.tv_nsec;
}

/* Horloge temps réel en nanosecondes depuis l'époque Unix (1.5,
 * [prelude_1_5], OD-100 point 2). Le produit tv_sec * 1e9 est calculé
 * en arithmétique non signée puis converti : pour les dates avant
 * l'époque, clock_gettime rend tv_sec négatif avec tv_nsec positif,
 * et le calcul doit rester exact (modulo 2^64, comme l'arithmétique
 * des pointeurs de temps du système). */
static int64_t tom_b_realtime_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return 0;
    return (int64_t)((uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec);
}

/* ---- FFI 1.3, niveau A (OD-097, spec/ffi.md §2 et §5) ----
 * Boîtes des « extern struct » : une allocation = un en-tête à compteur
 * de références (union à alignement maximal, pour que les données qui
 * suivent héritent de l'alignement maximal de la plateforme), suivi des
 * données dans la disposition C de la structure miroir déclarée par le
 * code produit. Le pointeur manipulé par TOM et par C est le pointeur
 * des DONNÉES (en-tête exclu, FFI-E-13).
 * Signature figée (ABI v1, FFI-E-09) :
 *   void *tom_ffi_alloc(int64_t size) — boîte zéro-initialisée de
 *     « size » octets de données, compteur à 1 ; rend le pointeur des
 *     données (jamais NULL : épuisement = TOM-RUN via tom_rt_oom).
 *   void tom_ffi_free(void *ptr) — relâche UNE référence de la boîte
 *     désignée par son pointeur de données ; libère l'allocation quand
 *     le compteur tombe à 0 ; NULL est un no-op. */
typedef union {
    size_t ref;
    max_align_t align;
} tom_ffi_hdr;

/* FFI-B-04 : version majeure de l'ABI FFI. Fonction publique (non
 * « static »), comme tom_ffi_alloc / tom_ffi_retain / tom_ffi_free
 * ci-dessous : en mode bibliothèque partagée (--shared, FFI-G-11),
 * elle doit exister comme symbole résoluble par l'édition de liens
 * ou dlsym, ce qu'un « static inline » ne produirait pas. */
int64_t tom_ffi_abi_version(void) { return 1; }

/* 1.3 niveau B (FFI-E-09) : les trois aides de boîtes sont PUBLIQUES
 * (non « static ») : un code C lié, compilé dans une unité de
 * traduction séparée, doit pouvoir les déclarer et les appeler —
 * c'est par « tom_ffi_free » qu'il libère une boîte reçue en mode
 * « owned ». Le runtime n'est inclus qu'une fois dans le code produit
 * (une seule unité de traduction par programme, aux deux backends :
 * le bitcode du runtime est lié, pas inclus), donc l'unicité des
 * définitions est préservée. */
void *tom_ffi_alloc(int64_t size) {
    if (size < 0) size = 0;
    tom_ffi_hdr *h = calloc(1, sizeof(tom_ffi_hdr) + (size_t)size);
    if (!h) tom_rt_oom();
    h->ref = 1;
    return (void *)(h + 1);
}

static inline tom_ffi_hdr *tom_ffi_hdr_of(void *ptr) { return ((tom_ffi_hdr *)ptr) - 1; }

void *tom_ffi_retain(void *ptr) {
    if (ptr) tom_ffi_hdr_of(ptr)->ref++;
    return ptr;
}

void tom_ffi_free(void *ptr) {
    if (!ptr) return;
    tom_ffi_hdr *h = tom_ffi_hdr_of(ptr);
    if (--h->ref == 0) free(h);
}

/* Données prêtées aux prototypes dérivés (FFI-D-02, FFI-D-03) : pointeur
 * sur les données contiguës et longueur. Un tableau vide a un pointeur
 * valide non NULL (l'allocation de l'en-tête existe) ; une valeur NULL
 * (défensive) rend un pointeur sur une chaîne vide statique. */
static inline void *tom_ffi_arr_data(void *a) {
    return a ? (void *)((tom_arr)a)->data : (void *)"";
}
static inline const char *tom_ffi_str_data(void *s) {
    return s ? ((tom_str)s)->data : "";
}

/* 1.3 niveau C (FFI-G-06) : construction d'une valeur TOM depuis des
 * données C, pour les paramètres Array[T] / String des « export
 * def » — copie dans une allocation TOM fraîche (compteur à 1,
 * détenue par l'enveloppe générée et consommée par la fonction TOM
 * appelée, selon la discipline ordinaire des paramètres). Le code C
 * appelant garde son tampon : aucune référence TOM ne le désigne
 * après l'appel (pour « mut », l'enveloppe recopie les octets dans
 * le tampon C avant de rendre la main). */
static tom_arr tom_ffi_arr_from(const void *data, int64_t len, int64_t elem_size) {
    tom_arr a = tom_arr_new(len, (size_t)elem_size, NULL, NULL);
    if (len > 0 && data) memcpy(a->data, data, (size_t)len * (size_t)elem_size);
    return a;
}

static tom_str tom_ffi_str_from(const char *data, int64_t len) {
    tom_str s = tom_str_alloc(len);
    if (len > 0 && data) memcpy(s->data, data, (size_t)len);
    return s;
}

/* Conversions FFI du prélude (FFI-E-17). cstr_to_string copie jusqu'au
 * premier NUL ; str_as_cstr rend un pointeur emprunté sur les octets de
 * la chaîne TOM (le NUL après le dernier octet est garanti). */
static tom_str tom_b_cstr_to_string(const char *p) {
    size_t n = p ? strlen(p) : 0;
    tom_str s = tom_str_alloc((int64_t)n);
    if (n > 0) memcpy(s->data, p, n);
    return s;
}

static inline const char *tom_b_str_as_cstr(tom_str s) { return s ? s->data : ""; }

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
    int64_t i = 0, n = s->len;
    while (i < n && (s->data[i] == ' ' || s->data[i] == '\t')) i++;
    while (n > i && (s->data[n - 1] == ' ' || s->data[n - 1] == '\t')) n--;
    int64_t start = i;
    if (i < n && (s->data[i] == '+' || s->data[i] == '-')) i++;
    int64_t digits = i;
    while (i < n && s->data[i] >= '0' && s->data[i] <= '9') i++;
    if (i == digits) { r.error.code = 1; return r; }
    if (i < n && s->data[i] == '.') {
        i++;
        int64_t frac = i;
        while (i < n && s->data[i] >= '0' && s->data[i] <= '9') i++;
        if (i == frac) { r.error.code = 1; return r; }
    }
    if (i < n && (s->data[i] == 'e' || s->data[i] == 'E')) {
        i++;
        if (i < n && (s->data[i] == '+' || s->data[i] == '-')) i++;
        int64_t exp = i;
        while (i < n && s->data[i] >= '0' && s->data[i] <= '9') i++;
        if (i == exp) { r.error.code = 1; return r; }
    }
    if (i != n) { r.error.code = 1; return r; }
    size_t len = (size_t)(n - start);
    char *buf = malloc(len + 1);
    if (!buf) {
        fputs("tom: mémoire insuffisante\n", stderr);
        exit(TOM_RT_EXIT_RUNTIME_ERROR);
    }
    memcpy(buf, s->data + start, len);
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
    r.value = tom_str_lit(a, n);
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
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
#ifdef TOM_RT_STACK_GUARD
    tom_rt_install_stack_guard(argv);
#endif
    const char *seed = getenv("TOM_SEED");
    if (seed && *seed) {
        tom_rt_rng = (uint64_t)strtoull(seed, NULL, 10);
    } else {
        struct timespec ts;
#ifdef _WIN32
        clock_gettime(CLOCK_REALTIME, &ts);
#else
        if (timespec_get(&ts, TIME_UTC) == 0) ts.tv_nsec = 0, ts.tv_sec = time(NULL);
#endif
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
