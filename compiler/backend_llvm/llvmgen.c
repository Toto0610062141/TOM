/* TOM — passe 6 (bis) : backend LLVM (0.6, OD-078). Voir llvmgen.h.
 *
 * Disposition des enums utilisateur (interne, ne traverse jamais la
 * frontière du runtime — le prélude ne manipule aucun enum) :
 *   { i8, [7 x i8], [K x i64] }  si le variant le plus large a des
 *   charges (K = taille utile des charges arrondie aux mots de 8
 *   octets, charges rangées à partir de l'octet 8, chacune à son
 *   alignement naturel) ; { i8, [7 x i8] } sinon. Le discriminant est
 *   l'indice du variant (comme get.tag de l'IR) ; pour Option/Result,
 *   le discriminant vaut 1 pour Some/Ok et 0 pour None/Err, calqué sur
 *   les champs booléens some/ok du runtime.
 *
 * Fermetures : la valeur est { ptr, ptr } = { adaptateur, env }.
 * L'adaptateur d'une lambda alloue rien : il reçoit l'environnement en
 * premier paramètre, en extrait les captures (rangées dans un struct
 * anonyme alloué par malloc à la construction) et appelle la fonction
 * IR de la lambda, dont les paramètres %cN sont les captures. Pour un
 * wrapper de fonction nommée (ou de builtin), l'adaptateur ignore
 * l'environnement (toujours null) et transmet les arguments.
 *
 * Appels du runtime : les déclarations ci-dessous reproduisent les
 * coercitions d'ABI de clang-18 sur x86-64 pour les structures du
 * prélude — Result[Unit, IoError] (8 octets, tout entier) est rendu
 * comme un i64 ; les Result de 24 octets sont rendus par pointeur
 * caché (sret) ; Option[String] (16 octets) est rendu comme le type
 * littéral { i8, ptr } ; les paramètres _Bool du runtime sont des i1.
 * Les dispositions { i8, T } / { i8, T, E } de nos Option/Result
 * coïncident octet pour octet avec les typedef du runtime. */
#define _POSIX_C_SOURCE 200809L
#include "llvmgen.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Cible LLVM : le data-layout et le triple doivent suivre la machine
 * qui assemble le bitcode. Sur Apple Silicon, reprendre ceux de clang
 * (oracle : clang -emit-llvm -S) ; sinon conserver la cible x86-64
 * historique du backend. */
#if defined(__APPLE__) && defined(__aarch64__)
#define TOM_LLVM_AAPCS64 1
#define TOM_LLVM_DATALAYOUT "e-m:o-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-n32:64-S128-Fn32"
#define TOM_LLVM_TRIPLE "arm64-apple-macosx"
/* AAPCS64 : le pointeur de retour structure passe par x8 et doit donc
 * porter l'attribut sret dans l'IR, contrairement à System V x86-64. */
#define TOM_LLVM_SRET_PTR_ERR "ptr sret({ i8, ptr, i32 })"
#define TOM_LLVM_SRET_INT_ERR "ptr sret({ i8, i64, i32 })"
#define TOM_LLVM_SRET_FLOAT_ERR "ptr sret({ i8, double, i32 })"
#define TOM_LLVM_ARG_RET "[2 x i64]"
#else
#define TOM_LLVM_DATALAYOUT "e-m:e-p270:32:32-p271:32:32-p272:64:64-i64:64-i128:128-f80:128-n8:16:32:64-S128"
#define TOM_LLVM_TRIPLE "x86_64-pc-linux-gnu"
#define TOM_LLVM_SRET_PTR_ERR "ptr"
#define TOM_LLVM_SRET_INT_ERR "ptr"
#define TOM_LLVM_SRET_FLOAT_ERR "ptr"
#define TOM_LLVM_ARG_RET "{ i8, ptr }"
#endif

/* ------------------------------------------------------------------ */
/* Chaînes dynamiques                                                  */

typedef struct {
    char *buf;
    size_t len, cap;
} Str;

static void str_init(Str *s) {
    s->cap = 256;
    s->len = 0;
    s->buf = malloc(s->cap);
    if (!s->buf) exit(70);
    s->buf[0] = '\0';
}
static void str_reserve(Str *s, size_t extra) {
    if (s->len + extra + 1 <= s->cap) return;
    while (s->len + extra + 1 > s->cap) s->cap *= 2;
    char *nb = realloc(s->buf, s->cap);
    if (!nb) exit(70);
    s->buf = nb;
}
static void str_addn(Str *s, const char *p, size_t n) {
    str_reserve(s, n);
    memcpy(s->buf + s->len, p, n);
    s->len += n;
    s->buf[s->len] = '\0';
}
static void str_add(Str *s, const char *p) { str_addn(s, p, strlen(p)); }
static void str_addf(Str *s, const char *fmt, ...) {
    char tmp[2048];
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (w < 0) return;
    if ((size_t)w < sizeof tmp) {
        str_addn(s, tmp, (size_t)w);
        return;
    }
    size_t n = (size_t)w + 1;
    char *big = malloc(n);
    if (!big) exit(70);
    va_start(ap, fmt);
    vsnprintf(big, n, fmt, ap);
    va_end(ap);
    str_addn(s, big, (size_t)w);
    free(big);
}
static void str_free(Str *s) {
    free(s->buf);
    s->buf = NULL;
    s->len = s->cap = 0;
}
static char *xstrndup(const char *p, size_t n) {
    char *d = malloc(n + 1);
    if (!d) exit(70);
    memcpy(d, p, n);
    d[n] = '\0';
    return d;
}
static char *xstrdup(const char *p) { return xstrndup(p, strlen(p)); }

/* ------------------------------------------------------------------ */
/* Types TOM (analysés depuis leur forme textuelle canonique)          */

typedef enum {
    TK_INT, TK_UINT, TK_FLOAT, TK_BOOL, TK_STRING, TK_UNIT, TK_BYTE,
    TK_IOERR, TK_PARSEERR, TK_OPTION, TK_RESULT, TK_ARRAY, TK_FUNC, TK_USER,
    TK_CSTRING /* 1.3 (FFI-E-16) : « const char * » — un pointeur */
} TKind;

typedef struct TType TType;
struct TType {
    TKind kind;
    char *text; /* forme canonique (sous-chaîne normalisée) */
    TType *a, *b;              /* Option/Array : a ; Result : a, b */
    TType **params;            /* Func */
    size_t nparams;
    TType *ret;                /* Func */
    char *user_base;           /* User : nom sans module (« Point ») */
    char *user_mod;            /* User : module affiché ou NULL */
    TType **args;              /* User : arguments de type */
    size_t nargs;
    int decl;                  /* User : indice de déclaration, -1 */
};

typedef struct {
    char *mangled; /* nom manglé complet (« user__mod__point ») */
    bool is_enum;
    bool is_opaque;        /* 1.3 : « type @… = opaque » (extern type) */
    bool is_extern_struct; /* 1.3 : « type @… = extern struct {…} » */
    /* struct */
    TType **fields;
    size_t nfields;
    /* enum */
    char **vnames;
    TType ***charges;
    size_t *ncharges;
    size_t nvars;
    long payload_end; /* fin des charges la plus lointaine (8 si aucune) */
} UDecl;

typedef struct {
    const TomIrModule *m;
    UDecl *decls;
    size_t ndecls;
    Str types;   /* définitions de types nommés */
    Str globals; /* constantes de chaînes */
    Str decls_rt;/* déclarations des fonctions du runtime / libm */
    Str funcs;   /* fonctions du programme + @main */
    Str helpers; /* aides générées (égalité, retain/release, ops…) */
    int nstr;    /* compteur de constantes de chaînes */
    int nhelper; /* compteur d'unicité des étiquettes d'aides */
    bool failed;
    const char *dbg_line; /* dernière instruction traitée (diagnostic) */
    const char *dbg_fail; /* première instruction en échec (diagnostic) */
    /* Registre des aides déjà générées (clés textuelles). */
    char **gen_keys;
    size_t nkeys, capkeys;
    /* Adaptateurs de fermetures : nom IR de la fonction cible. */
    char **clo_targets;
    size_t nclo, capclo;
    /* 1.3 niveau C (FFI-G-02) : cibles de fermetures utilisées comme
     * callbacks C — un trampoline « @tom_cb_<cible> » est émis par
     * cible (registre rempli par les sites d'appel « extern »). */
    char **cb_targets;
    size_t ncb, capcb;
    bool shared; /* 1.3 niveau C (FFI-G-11) : aucun « main » émis */
} Gen;

static void gen_cb_add(Gen *g, const char *target) {
    for (size_t i = 0; i < g->ncb; i++)
        if (!strcmp(g->cb_targets[i], target)) return;
    if (g->ncb == g->capcb) {
        g->capcb = g->capcb ? g->capcb * 2 : 8;
        g->cb_targets = realloc(g->cb_targets, g->capcb * sizeof *g->cb_targets);
        if (!g->cb_targets) exit(70);
    }
    g->cb_targets[g->ncb++] = xstrdup(target);
}

static bool gen_key_seen(Gen *g, const char *key) {
    for (size_t i = 0; i < g->nkeys; i++)
        if (!strcmp(g->gen_keys[i], key)) return true;
    return false;
}
static void gen_key_add(Gen *g, const char *key) {
    if (g->nkeys == g->capkeys) {
        g->capkeys = g->capkeys ? g->capkeys * 2 : 32;
        g->gen_keys = realloc(g->gen_keys, g->capkeys * sizeof *g->gen_keys);
        if (!g->gen_keys) exit(70);
    }
    g->gen_keys[g->nkeys++] = xstrdup(key);
}

/* 0.6 (OD-079) : registre des externs d'en-tête IR (définitions plus
 * bas, avant tom_llvmgen) — consulté par la traduction des appels. */
static bool ext_unitret(const char *name);
/* 1.3 (FFI-D) : registre des signatures TOM des extern d'en-tête. */
static long ext_find(const char *name);
static TType ***g_ext_params;
static size_t *g_ext_nparams;
static TType **g_ext_ret;
/* 1.3 niveau B : mode de propriété (TomFfiMode) de chaque paramètre,
 * lu dans l'en-tête IR (« mut » / « owned » / « out » devant le type). */
static int **g_ext_modes;

/* Analyse d'un type : curseur sur la chaîne. */
typedef struct {
    const char *p;
    bool ok;
} TParse;

static void tp_skip(TParse *t) {
    while (*t->p == ' ') t->p++;
}
/* Découpe une liste séparée par des virgules au niveau supérieur
 * (crochets et parenthèses équilibrés) : rend les bornes de chaque
 * élément dans la chaîne d'origine. */
static size_t split_top(const char *s, size_t n, const char **starts, size_t *lens, size_t cap) {
    size_t count = 0;
    int depth = 0;
    size_t start = 0;
    for (size_t i = 0; i <= n; i++) {
        char c = i < n ? s[i] : ',';
        if (c == '[' || c == '(') depth++;
        else if (c == ']' || c == ')') depth--;
        else if (c == ',' && depth == 0) {
            if (count < cap) {
                starts[count] = s + start;
                lens[count] = i - start;
            }
            count++;
            start = i + 1;
        }
    }
    return count;
}

static TType *tp_type(TParse *t);

/* Arène des TType : tout nœud créé par new_ttype y est enregistré et
 * libéré en fin de tom_llvmgen (le backend ne doit rien laisser fuiter,
 * cf. la cible sanitize). */
static TType **tt_arena;
static size_t tt_arena_n, tt_arena_cap;

static TType *new_ttype(TKind k, const char *start, const char *end) {
    TType *tt = calloc(1, sizeof *tt);
    if (!tt) exit(70);
    if (tt_arena_n == tt_arena_cap) {
        tt_arena_cap = tt_arena_cap ? tt_arena_cap * 2 : 256;
        tt_arena = realloc(tt_arena, tt_arena_cap * sizeof *tt_arena);
        if (!tt_arena) exit(70);
    }
    tt_arena[tt_arena_n++] = tt;
    tt->kind = k;
    tt->decl = -1;
    /* Normalise : retire les espaces de tête/queue. */
    while (start < end && *start == ' ') start++;
    while (end > start && end[-1] == ' ') end--;
    tt->text = xstrndup(start, (size_t)(end - start));
    return tt;
}

static TType *tp_type(TParse *t) {
    tp_skip(t);
    const char *start = t->p;
    if (!strncmp(t->p, "fn(", 3)) {
        t->p += 2; /* sur '(' */
        /* Trouve la parenthèse fermante correspondante. */
        int depth = 0;
        const char *q = t->p;
        do {
            if (*q == '(') depth++;
            else if (*q == ')') depth--;
            q++;
        } while (*q && depth > 0);
        if (depth != 0) { t->ok = false; return new_ttype(TK_INT, start, start); }
        const char *params_end = q - 1;
        const char *starts[32];
        size_t lens[32];
        size_t np = 0;
        if (params_end > t->p + 1)
            np = split_top(t->p + 1, (size_t)(params_end - (t->p + 1)), starts, lens, 32);
        t->p = q;
        tp_skip(t);
        if (strncmp(t->p, "->", 2)) { t->ok = false; return new_ttype(TK_INT, start, start); }
        t->p += 2;
        TType *ret = tp_type(t);
        TType *tt = new_ttype(TK_FUNC, start, t->p);
        tt->ret = ret;
        tt->nparams = np;
        tt->params = calloc(np ? np : 1, sizeof *tt->params);
        if (!tt->params) exit(70);
        for (size_t i = 0; i < np; i++) {
            /* borne : analyse limitée au segment */
            char *seg = xstrndup(starts[i], lens[i]);
            TParse sp = {seg, true};
            tt->params[i] = tp_type(&sp);
            if (!sp.ok) t->ok = false;
            free(seg);
        }
        return tt;
    }
    /* Identifiant (peut contenir des points : module.Nom ; le nom de
     * module vient du nom de fichier, qui peut contenir des tirets :
     * « repro-llvm-ctx.C »). */
    const char *q = t->p;
    while (isalnum((unsigned char)*q) || *q == '_' || *q == '.' || *q == '-') q++;
    if (q == t->p) { t->ok = false; return new_ttype(TK_INT, start, start); }
    char *ident = xstrndup(t->p, (size_t)(q - t->p));
    t->p = q;
    TType **args = NULL;
    size_t nargs = 0;
    bool has_args = false;
    tp_skip(t);
    if (*t->p == '[') {
        has_args = true;
        int depth = 0;
        const char *r = t->p;
        do {
            if (*r == '[') depth++;
            else if (*r == ']') depth--;
            r++;
        } while (*r && depth > 0);
        if (depth != 0) { t->ok = false; free(ident); return new_ttype(TK_INT, start, start); }
        const char *starts[32];
        size_t lens[32];
        nargs = split_top(t->p + 1, (size_t)(r - 1 - (t->p + 1)), starts, lens, 32);
        args = calloc(nargs ? nargs : 1, sizeof *args);
        if (!args) exit(70);
        for (size_t i = 0; i < nargs; i++) {
            char *seg = xstrndup(starts[i], lens[i]);
            TParse sp = {seg, true};
            args[i] = tp_type(&sp);
            if (!sp.ok) t->ok = false;
            free(seg);
        }
        t->p = r;
    }
    const char *end = t->p;
    TKind base = TK_USER;
    bool is_base = true;
    if (!has_args) {
        if (!strcmp(ident, "Int")) base = TK_INT;
        else if (!strcmp(ident, "UInt")) base = TK_UINT;
        else if (!strcmp(ident, "Float")) base = TK_FLOAT;
        else if (!strcmp(ident, "Bool")) base = TK_BOOL;
        else if (!strcmp(ident, "Byte")) base = TK_BYTE;
        else if (!strcmp(ident, "CString")) base = TK_CSTRING;
        else if (!strcmp(ident, "String")) base = TK_STRING;
        else if (!strcmp(ident, "Unit")) base = TK_UNIT;
        else if (!strcmp(ident, "IoError")) base = TK_IOERR;
        else if (!strcmp(ident, "ParseError")) base = TK_PARSEERR;
        else is_base = false;
    } else {
        is_base = false;
    }
    if (is_base) {
        free(ident);
        free(args);
        return new_ttype(base, start, end);
    }
    if (has_args && !strcmp(ident, "Option") && nargs == 1) {
        TType *tt = new_ttype(TK_OPTION, start, end);
        tt->a = args[0];
        free(args);
        free(ident);
        return tt;
    }
    if (has_args && !strcmp(ident, "Result") && nargs == 2) {
        TType *tt = new_ttype(TK_RESULT, start, end);
        tt->a = args[0];
        tt->b = args[1];
        free(args);
        free(ident);
        return tt;
    }
    if (has_args && !strcmp(ident, "Array") && nargs == 1) {
        TType *tt = new_ttype(TK_ARRAY, start, end);
        tt->a = args[0];
        free(args);
        free(ident);
        return tt;
    }
    TType *tt = new_ttype(TK_USER, start, end);
    tt->args = args;
    tt->nargs = nargs;
    const char *dot = strrchr(ident, '.');
    if (dot) {
        tt->user_mod = xstrndup(ident, (size_t)(dot - ident));
        tt->user_base = xstrdup(dot + 1);
    } else {
        tt->user_base = xstrdup(ident);
    }
    free(ident);
    return tt;
}

static TType *parse_type_str(const char *s, bool *ok) {
    /* Un suffixe de position « @L:C » peut suivre le type dans le texte
     * des instructions : il ne fait pas partie du type. */
    const char *at = s ? strstr(s, " @") : NULL;
    char *cut = NULL;
    if (at) {
        cut = xstrndup(s, (size_t)(at - s));
        s = cut;
    }
    TParse t = {s, true};
    TType *tt = tp_type(&t);
    tp_skip(&t);
    if (*t.p) t.ok = false;
    if (ok) *ok = t.ok;
    free(cut);
    return tt;
}

/* Mangle d'un type selon les conventions du backend C11 (prelude.c),
 * pour retrouver la déclaration utilisateur d'un type nommé et pour
 * nommer les aides de façon stable. */
static void type_mangle(TType *t, Str *out);
static void mangle_into(TType *t, Str *out) {
    switch (t->kind) {
    case TK_INT: str_add(out, "int"); break;
    case TK_UINT: str_add(out, "uint"); break;
    case TK_FLOAT: str_add(out, "float"); break;
    case TK_BOOL: str_add(out, "bool"); break;
    case TK_BYTE: str_add(out, "byte"); break;
    case TK_CSTRING: str_add(out, "cstr"); break;
    case TK_STRING: str_add(out, "str"); break;
    case TK_UNIT: str_add(out, "unit"); break;
    case TK_IOERR: str_add(out, "ioerror"); break;
    case TK_PARSEERR: str_add(out, "parseerror"); break;
    case TK_OPTION: str_add(out, "opt__"); mangle_into(t->a, out); break;
    case TK_RESULT:
        str_add(out, "res__");
        mangle_into(t->a, out);
        str_add(out, "__");
        mangle_into(t->b, out);
        break;
    case TK_ARRAY: str_add(out, "arr__"); mangle_into(t->a, out); break;
    case TK_FUNC: {
        str_add(out, "fn");
        for (size_t i = 0; i < t->nparams; i++) {
            str_add(out, "__");
            mangle_into(t->params[i], out);
        }
        str_add(out, "__ret_");
        mangle_into(t->ret, out);
        break;
    }
    case TK_USER: {
        str_add(out, "user__");
        /* Module réel inconnu depuis le texte IR (alias possible) : on
         * ne met que le nom de base en minuscules et les arguments,
         * qui servent de suffixe de recherche dans les déclarations. */
        for (const char *p = t->user_base; *p; p++) {
            char c = *p;
            if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            str_addn(out, &c, 1);
        }
        for (size_t i = 0; i < t->nargs; i++) {
            str_add(out, "__");
            mangle_into(t->args[i], out);
        }
        break;
    }
    }
}
static void type_mangle(TType *t, Str *out) { mangle_into(t, out); }

/* Clé courte et stable pour nommer une aide : mangle + empreinte. */
static void type_key(TType *t, char *buf, size_t cap) {
    Str s;
    str_init(&s);
    type_mangle(t, &s);
    unsigned long h = 5381;
    for (const char *p = t->text; *p; p++) h = h * 33u + (unsigned char)*p;
    snprintf(buf, cap, "%s_%lx", s.buf, h & 0xfffffful);
    str_free(&s);
}

/* ------------------------------------------------------------------ */
/* Déclarations de types utilisateur                                   */

/* Analyse une déclaration « type @M = struct { … } » / « enum { … } ». */
static void parse_decl(Gen *g, const TomIrTypeDecl *td) {
    UDecl *d = calloc(1, sizeof *d);
    if (!d) exit(70);
    d->mangled = xstrdup(td->name);
    d->payload_end = 8;
    const char *txt = td->text;
    /* 1.3 : « = opaque » (extern type) — aucun champ, aucune
     * disposition ; « = extern struct {…} » — champs comme un struct,
     * valeur = pointeur de boîte. */
    if (strstr(txt, "= opaque")) {
        d->is_opaque = true;
        d->nfields = 0;
        d->fields = calloc(1, sizeof *d->fields);
        if (!d->fields) exit(70);
        g->decls[g->ndecls++] = *d;
        free(d);
        return;
    }
    d->is_extern_struct = strstr(txt, "= extern struct") != NULL;
    const char *brace = strchr(txt, '{');
    const char *close = strrchr(txt, '}');
    if (!brace || !close || close < brace) { g->failed = true; return; }
    char *inner = xstrndup(brace + 1, (size_t)(close - brace - 1));
    d->is_enum = strstr(txt, "= enum") != NULL;
    const char *starts[64];
    size_t lens[64];
    size_t n = split_top(inner, strlen(inner), starts, lens, 64);
    if (!d->is_enum) {
        d->nfields = n;
        d->fields = calloc(n ? n : 1, sizeof *d->fields);
        if (!d->fields) exit(70);
        for (size_t i = 0; i < n; i++) {
            /* « nom: Type » : le type suit le premier ':'. */
            const char *colon = memchr(starts[i], ':', lens[i]);
            if (!colon) { g->failed = true; free(inner); return; }
            char *seg = xstrndup(colon + 1, (size_t)(starts[i] + lens[i] - (colon + 1)));
            bool ok = true;
            d->fields[i] = parse_type_str(seg, &ok);
            if (!ok) g->failed = true;
            free(seg);
        }
    } else {
        d->nvars = n;
        d->vnames = calloc(n ? n : 1, sizeof *d->vnames);
        d->charges = calloc(n ? n : 1, sizeof *d->charges);
        d->ncharges = calloc(n ? n : 1, sizeof *d->ncharges);
        if (!d->vnames || !d->charges || !d->ncharges) exit(70);
        for (size_t i = 0; i < n; i++) {
            char *seg0 = xstrndup(starts[i], lens[i]);
            char *seg = seg0;
            while (*seg == ' ') seg++;
            /* Nom du variant : identifiant initial. */
            size_t k = 0;
            while (isalnum((unsigned char)seg[k]) || seg[k] == '_') k++;
            d->vnames[i] = xstrndup(seg, k);
            if (seg[k] == '(') {
                const char *cs[32];
                size_t cl[32];
                const char *pend = strrchr(seg, ')');
                size_t nc = split_top(seg + k + 1, (size_t)(pend - (seg + k + 1)), cs, cl, 32);
                d->ncharges[i] = nc;
                d->charges[i] = calloc(nc ? nc : 1, sizeof *d->charges[i]);
                if (!d->charges[i]) exit(70);
                for (size_t j = 0; j < nc; j++) {
                    char *cseg = xstrndup(cs[j], cl[j]);
                    bool ok = true;
                    d->charges[i][j] = parse_type_str(cseg, &ok);
                    if (!ok) g->failed = true;
                    free(cseg);
                }
            }
            free(seg0);
        }
    }
    free(inner);
    g->decls[g->ndecls++] = *d;
    free(d);
}

/* Retrouve la déclaration d'un type utilisateur : le mangle complet
 * est « user__<module assaini>__<base minuscule>[__args] » ; le texte
 * IR ne donne que le module affiché (parfois un alias, ex. « time »
 * pour std_time). On cherche donc par suffixe « __<base>[__args] »,
 * en préférant, à égalité, le module dont la fin correspond au module
 * affiché. */
static int resolve_decl(Gen *g, TType *t) {
    if (t->decl >= 0) return t->decl;
    Str suf;
    str_init(&suf);
    str_add(&suf, "__");
    for (const char *p = t->user_base; *p; p++) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        str_addn(&suf, &c, 1);
    }
    for (size_t i = 0; i < t->nargs; i++) {
        str_add(&suf, "__");
        type_mangle(t->args[i], &suf);
    }
    int best = -1;
    int best_score = -1;
    for (size_t i = 0; i < g->ndecls; i++) {
        const char *mg = g->decls[i].mangled;
        size_t ml = strlen(mg), sl = suf.len;
        if (ml < sl || strcmp(mg + ml - sl, suf.buf)) continue;
        int score = 0;
        if (t->user_mod) {
            /* Le segment module du mangle est entre « user__ » et le
             * suffixe : +1 s'il se termine par le module affiché. */
            Str modsan;
            str_init(&modsan);
            for (const char *p = t->user_mod; *p; p++) {
                char c = *p;
                if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
                else if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) c = '_';
                str_addn(&modsan, &c, 1);
            }
            size_t seglen = ml - sl - 6; /* sans « user__ » ni suffixe */
            if (seglen >= modsan.len &&
                !memcmp(mg + 6 + seglen - modsan.len, modsan.buf, modsan.len))
                score = 1;
            str_free(&modsan);
        }
        if (score > best_score) {
            best_score = score;
            best = (int)i;
        }
    }
    str_free(&suf);
    t->decl = best;
    if (best < 0) g->failed = true;
    return best;
}

/* ------------------------------------------------------------------ */
/* Types LLVM, tailles et alignements (plateforme x86-64)              */

static void llvm_type_into(Gen *g, TType *t, Str *out) {
    switch (t->kind) {
    case TK_INT: case TK_UINT: str_add(out, "i64"); break;
    case TK_FLOAT: str_add(out, "double"); break;
    case TK_BOOL: case TK_UNIT: case TK_BYTE: str_add(out, "i8"); break; /* Byte : i8 (FFI-C-08) */
    case TK_STRING: case TK_ARRAY: case TK_CSTRING: str_add(out, "ptr"); break;
    case TK_IOERR: case TK_PARSEERR: str_add(out, "i32"); break;
    case TK_OPTION:
        str_add(out, "{ i8, ");
        llvm_type_into(g, t->a, out);
        str_add(out, " }");
        break;
    case TK_RESULT:
        str_add(out, "{ i8, ");
        llvm_type_into(g, t->a, out);
        str_add(out, ", ");
        llvm_type_into(g, t->b, out);
        str_add(out, " }");
        break;
    case TK_FUNC: str_add(out, "{ ptr, ptr }"); break;
    case TK_USER: {
        int di = resolve_decl(g, t);
        if (di < 0) { str_add(out, "i64"); break; }
        /* 1.3 : opaque et « extern struct » valent un pointeur (le
         * type nommé %ty.… d'un « extern struct » ne sert qu'aux GEP
         * de champs, via mirror_ty_str). */
        if (g->decls[di].is_opaque || g->decls[di].is_extern_struct) {
            str_add(out, "ptr");
            break;
        }
        str_addf(out, "%%ty.%s", g->decls[di].mangled);
        break;
    }
    }
}
static long align_up(long v, long a) { return a <= 1 ? v : (v + a - 1) / a * a; }

static void llvm_ty_str(Gen *g, TType *t, char *buf, size_t cap);

/* 1.3 (FFI) : déclaration d'un type utilisateur, ou NULL. */
static UDecl *decl_of_type(Gen *g, TType *t) {
    if (!t || t->kind != TK_USER) return NULL;
    int di = resolve_decl(g, t);
    return di >= 0 ? &g->decls[di] : NULL;
}

static bool type_is_extern_struct(Gen *g, TType *t) {
    UDecl *d = decl_of_type(g, t);
    return d && d->is_extern_struct;
}

/* Nom du type LLVM miroir d'un « extern struct » (« %ty.<mangle> ») :
 * la disposition des champs, utilisée par les GEP — distinct de la
 * valeur TOM du type, qui est un pointeur. */
static void mirror_ty_str(Gen *g, TType *t, char *buf, size_t cap) {
    UDecl *d = decl_of_type(g, t);
    snprintf(buf, cap, "%%ty.%s", d ? d->mangled : "i8");
}

/* Type LLVM d'un champ d'« extern struct » : un champ imbriqué y est
 * par valeur (type miroir nommé), tout autre champ suit llvm_ty_str. */
static void field_ty_str(Gen *g, TType *t, char *buf, size_t cap) {
    if (type_is_extern_struct(g, t)) {
        mirror_ty_str(g, t, buf, cap);
        return;
    }
    llvm_ty_str(g, t, buf, cap);
}

static void size_align(Gen *g, TType *t, long *sz, long *al);

/* Disposition d'une suite de champs : (taille, alignement). */
static void layout_of(Gen *g, TType **ts, size_t n, long *sz, long *al) {
    long off = 0, ma = 1;
    for (size_t i = 0; i < n; i++) {
        long s, a;
        size_align(g, ts[i], &s, &a);
        off = align_up(off, a);
        off += s;
        if (a > ma) ma = a;
    }
    *sz = align_up(off, ma);
    *al = ma;
}

/* Décalage de la charge j du variant v d'un enum (base 8). */
static long charge_offset(Gen *g, UDecl *d, size_t v, size_t j) {
    long off = 8;
    for (size_t i = 0; i <= j; i++) {
        long s, a;
        size_align(g, d->charges[v][i], &s, &a);
        off = align_up(off, a);
        if (i == j) return off;
        off += s;
    }
    return off;
}

static void size_align(Gen *g, TType *t, long *sz, long *al) {
    switch (t->kind) {
    case TK_INT: case TK_UINT: case TK_FLOAT: case TK_STRING: case TK_ARRAY:
    case TK_CSTRING:
        *sz = 8; *al = 8; return;
    case TK_BOOL: case TK_UNIT: case TK_BYTE: *sz = 1; *al = 1; return;
    case TK_IOERR: case TK_PARSEERR: *sz = 4; *al = 4; return;
    case TK_OPTION: {
        TType *fs[2] = {NULL, t->a};
        /* champ 0 : i8 */
        long s2, a2;
        size_align(g, t->a, &s2, &a2);
        long off = align_up(1, a2) + s2;
        *al = a2 > 1 ? a2 : 1;
        *sz = align_up(off, *al);
        (void)fs;
        return;
    }
    case TK_RESULT: {
        TType *fs[2] = {t->a, t->b};
        long off = 1, ma = 1;
        for (int i = 0; i < 2; i++) {
            long s, a;
            size_align(g, fs[i], &s, &a);
            off = align_up(off, a) + s;
            if (a > ma) ma = a;
        }
        *al = ma;
        *sz = align_up(off, ma);
        return;
    }
    case TK_FUNC: *sz = 16; *al = 8; return;
    case TK_USER: {
        int di = resolve_decl(g, t);
        if (di < 0) { *sz = 8; *al = 8; return; }
        UDecl *d = &g->decls[di];
        /* 1.3 : la valeur d'un opaque ou d'un « extern struct » est
         * un pointeur (8/8) ; la taille du miroir est celle que LLVM
         * calcule pour le type nommé, jamais demandée ici. */
        if (d->is_opaque || d->is_extern_struct) { *sz = 8; *al = 8; return; }
        if (!d->is_enum) {
            layout_of(g, d->fields, d->nfields, sz, al);
            if (*sz == 0) { *sz = 1; *al = 1; }
            return;
        }
        long end = 8;
        for (size_t v = 0; v < d->nvars; v++) {
            if (d->ncharges[v] == 0) continue;
            long last = charge_offset(g, d, v, d->ncharges[v] - 1);
            long s, a;
            size_align(g, d->charges[v][d->ncharges[v] - 1], &s, &a);
            if (last + s > end) end = last + s;
        }
        if (end <= 8) { *sz = 8; *al = 1; return; }
        *sz = align_up(end, 8);
        *al = 8;
        return;
    }
    }
    *sz = 8; *al = 8;
}

static long type_size(Gen *g, TType *t) {
    long s, a;
    size_align(g, t, &s, &a);
    return s;
}

/* Le type contient-il une composante à compteur de références ?
 * (Même règle que le backend C11 : String, Array, composites qui en
 * contiennent ; la récursion passe toujours par Array, qui tranche.) */
static bool has_refcount(Gen *g, TType *t, int depth) {
    if (depth > 64) return false;
    switch (t->kind) {
    case TK_STRING: case TK_ARRAY: return true;
    case TK_OPTION: return has_refcount(g, t->a, depth + 1);
    case TK_RESULT:
        return has_refcount(g, t->a, depth + 1) || has_refcount(g, t->b, depth + 1);
    case TK_USER: {
        int di = resolve_decl(g, t);
        if (di < 0) return false;
        UDecl *d = &g->decls[di];
        /* 1.3 : opaque jamais géré ; boîte d'« extern struct » à
         * compteur (ses champs n'ont pas de composante à compteur). */
        if (d->is_opaque) return false;
        if (d->is_extern_struct) return true;
        if (!d->is_enum) {
            for (size_t i = 0; i < d->nfields; i++)
                if (has_refcount(g, d->fields[i], depth + 1)) return true;
            return false;
        }
        for (size_t v = 0; v < d->nvars; v++)
            for (size_t i = 0; i < d->ncharges[v]; i++)
                if (has_refcount(g, d->charges[v][i], depth + 1)) return true;
        return false;
    }
    default: return false;
    }
}
static bool refcounted(Gen *g, TType *t) { return has_refcount(g, t, 0); }

/* ------------------------------------------------------------------ */
/* Constantes de chaînes LLVM                                          */

/* Échappe des octets en constante LLVM c"…". */
static void llvm_cstr(Str *out, const unsigned char *p, size_t n) {
    str_add(out, "c\"");
    for (size_t i = 0; i < n; i++) {
        unsigned char c = p[i];
        if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') {
            char b[2] = {(char)c, '\0'};
            str_add(out, b);
        } else {
            str_addf(out, "\\%02X", c);
        }
    }
    str_add(out, "\\00\"");
}

/* Enregistre une constante globale de chaîne ; rend son nom (@.str.N). */
static const char *str_global(Gen *g, const unsigned char *p, size_t n, char *namebuf,
                              size_t cap) {
    int id = g->nstr++;
    snprintf(namebuf, cap, "@.str.%d", id);
    str_addf(&g->globals, "@.str.%d = private unnamed_addr constant [%zu x i8] ", id, n + 1);
    llvm_cstr(&g->globals, p, n);
    str_add(&g->globals, "\n");
    return namebuf;
}

/* Décode un littéral de chaîne de l'IR (échappements C : \ooo, \", \\,
 * et lettres simples) en octets ; s pointe après le guillemet ouvrant,
 * la longueur décodée va dans *outlen ; rend la position après le
 * guillemet fermant. */
static const char *decode_ir_string(const char *s, unsigned char *out, size_t *outlen) {
    size_t n = 0;
    while (*s && *s != '"') {
        unsigned char c = (unsigned char)*s;
        if (c == '\\') {
            s++;
            if (*s >= '0' && *s <= '7') {
                unsigned v = 0;
                int k = 0;
                while (k < 3 && *s >= '0' && *s <= '7') {
                    v = v * 8 + (unsigned)(*s - '0');
                    s++;
                    k++;
                }
                out[n++] = (unsigned char)v;
            } else if (*s == 'n') { out[n++] = '\n'; s++; }
            else if (*s == 't') { out[n++] = '\t'; s++; }
            else if (*s == 'r') { out[n++] = '\r'; s++; }
            else { out[n++] = (unsigned char)*s; s++; }
        } else {
            out[n++] = c;
            s++;
        }
    }
    if (*s == '"') s++;
    *outlen = n;
    return s;
}

/* ------------------------------------------------------------------ */
/* Contexte d'émission d'une fonction                                  */

typedef struct {
    Gen *g;
    Str *out;
    Str *hoist; /* 1.2 (audit, point 6a) : si non NULL, les lignes
                 * « %x = alloca … » émises par emitf y sont détournées
                 * pour être réinsérées dans le bloc d'entrée de la
                 * fonction (un alloca exécuté en boucle consomme la
                 * pile à chaque itération : TOM-RUN-007 / stack-overflow
                 * sur a_push au-delà de ~600 000 poussées). */
    bool push_owned; /* prochain array_push : variante avec transfert
                      * de propriété (patron accumulateur reconnu) */
    int tmp; /* compteur des temporaires %xN propres au backend */
    char **regnames;
    TType **regtypes;
    char **regclos; /* 1.3 niveau C : cible de la fermeture construite
                     * dans ce registre (« closure @cible »), ou NULL —
                     * sert à résoudre le trampoline d'un argument
                     * callback d'appel « extern » (FFI-G-02) */
    size_t nregs, capregs;
} Fn;

static void fn_init(Fn *f, Gen *g, Str *out) {
    memset(f, 0, sizeof *f);
    f->g = g;
    f->out = out;
}
static void fn_free(Fn *f) {
    for (size_t i = 0; i < f->nregs; i++) {
        free(f->regnames[i]);
        free(f->regclos[i]);
    }
    free(f->regnames);
    free(f->regtypes);
    free(f->regclos);
}
static void fn_reg(Fn *f, const char *name, TType *t) {
    for (size_t i = 0; i < f->nregs; i++)
        if (!strcmp(f->regnames[i], name)) {
            f->regtypes[i] = t;
            return;
        }
    if (f->nregs == f->capregs) {
        f->capregs = f->capregs ? f->capregs * 2 : 32;
        f->regnames = realloc(f->regnames, f->capregs * sizeof *f->regnames);
        f->regtypes = realloc(f->regtypes, f->capregs * sizeof *f->regtypes);
        f->regclos = realloc(f->regclos, f->capregs * sizeof *f->regclos);
        if (!f->regnames || !f->regtypes || !f->regclos) exit(70);
    }
    f->regnames[f->nregs] = xstrdup(name);
    f->regtypes[f->nregs] = t;
    f->regclos[f->nregs] = NULL;
    f->nregs++;
}
/* 1.3 niveau C : associe un registre à la cible de sa fermeture. */
static void fn_reg_clo(Fn *f, const char *name, const char *target) {
    for (size_t i = 0; i < f->nregs; i++)
        if (!strcmp(f->regnames[i], name)) {
            free(f->regclos[i]);
            f->regclos[i] = xstrdup(target);
            return;
        }
}
static const char *fn_clo(Fn *f, const char *name) {
    for (size_t i = 0; i < f->nregs; i++)
        if (!strcmp(f->regnames[i], name)) return f->regclos[i];
    return NULL;
}
static TType *fn_type(Fn *f, const char *name) {
    for (size_t i = 0; i < f->nregs; i++)
        if (!strcmp(f->regnames[i], name)) return f->regtypes[i];
    return NULL;
}
/* Nouveau temporaire %xN (tampon tournant : copier avant l'appel suivant). */
static char *fn_tmp(Fn *f, char *buf, size_t cap) {
    snprintf(buf, cap, "%%x%d", ++f->tmp);
    return buf;
}
static void emitf(Fn *f, const char *fmt, ...) {
    char tmp[4096];
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (w < 0) return;
    /* 1.2 (point 6a) : détournement des alloca vers le tampon de
     * hoisting quand la fonction en cours en possède un. Tous les
     * alloca émis sont à taille statique (type seul, aucun opérande
     * de comptage) : les placer dans le bloc d'entrée, qui domine
     * tous les blocs, préserve la sémantique et borne la pile. */
    Str *dst = f->out;
    const char *text = tmp;
    char *big = NULL;
    if ((size_t)w >= sizeof tmp) {
        size_t n = (size_t)w + 1;
        big = malloc(n);
        if (!big) exit(70);
        va_start(ap, fmt);
        vsnprintf(big, n, fmt, ap);
        va_end(ap);
        text = big;
    }
    if (f->hoist && strstr(text, " = alloca ")) dst = f->hoist;
    str_add(dst, "  ");
    str_add(dst, text);
    str_add(dst, "\n");
    free(big);
}
static void llvm_ty_str(Gen *g, TType *t, char *buf, size_t cap) {
    Str s;
    str_init(&s);
    llvm_type_into(g, t, &s);
    snprintf(buf, cap, "%s", s.buf);
    str_free(&s);
}

/* ------------------------------------------------------------------ */
/* Aides générées : égalité, retain/release, opérations fonctionnelles */

static void gen_eq_helper(Gen *g, TType *t);
static void gen_retain_helper(Gen *g, TType *t, bool release);
static void gen_arr_cb(Gen *g, TType *elem, bool release);

static void eq_helper_name(TType *t, char *buf, size_t cap) {
    char key[1024];
    type_key(t, key, sizeof key);
    snprintf(buf, cap, "@tom_eq_%s", key);
}
static void retain_helper_name(TType *t, bool release, char *buf, size_t cap) {
    char key[1024];
    type_key(t, key, sizeof key);
    snprintf(buf, cap, "@tom_%s_%s", release ? "release" : "retain", key);
}
static void arr_cb_name(TType *elem, bool release, char *buf, size_t cap) {
    char key[1024];
    type_key(elem, key, sizeof key);
    snprintf(buf, cap, "@tom_arrcb_%s_%s", release ? "release" : "retain", key);
}

/* Émet l'égalité de deux valeurs SSA de type t ; rend un temporaire i1. */
static char *emit_eq_value(Fn *f, const char *a, const char *b, TType *t, char *res,
                           size_t cap) {
    Gen *g = f->g;
    char tb[32];
    switch (t->kind) {
    case TK_INT: case TK_UINT: case TK_IOERR: case TK_PARSEERR: {
        const char *w = (t->kind == TK_IOERR || t->kind == TK_PARSEERR) ? "i32" : "i64";
        emitf(f, "%s = icmp eq %s %s, %s", fn_tmp(f, tb, sizeof tb), w, a, b);
        break;
    }
    case TK_FLOAT:
        emitf(f, "%s = fcmp oeq double %s, %s", fn_tmp(f, tb, sizeof tb), a, b);
        break;
    case TK_BOOL: case TK_UNIT: case TK_BYTE:
        emitf(f, "%s = icmp eq i8 %s, %s", fn_tmp(f, tb, sizeof tb), a, b);
        break;
    case TK_STRING:
        emitf(f, "%s = call i1 @tom_str_eq(ptr %s, ptr %s)", fn_tmp(f, tb, sizeof tb), a, b);
        break;
    default: {
        char hn[1200];
        eq_helper_name(t, hn, sizeof hn);
        gen_eq_helper(g, t);
        char lt[1024];
        llvm_ty_str(g, t, lt, sizeof lt);
        emitf(f, "%s = call i1 %s(%s %s, %s %s)", fn_tmp(f, tb, sizeof tb), hn, lt, a, lt, b);
        break;
    }
    }
    snprintf(res, cap, "%s", tb);
    return res;
}

/* retain/release d'une valeur SSA (instruction retain/release de l'IR
 * et composantes chargées). */
static void emit_ref_value(Fn *f, const char *val, TType *t, bool release) {
    Gen *g = f->g;
    if (!refcounted(g, t)) return;
    if (t->kind == TK_STRING) {
        if (release) emitf(f, "call void @tom_str_release(ptr %s)", val);
        else emitf(f, "call ptr @tom_str_retain(ptr %s)", val);
        return;
    }
    if (t->kind == TK_ARRAY) {
        if (release) emitf(f, "call void @tom_arr_release(ptr %s)", val);
        else emitf(f, "call ptr @tom_arr_retain(ptr %s)", val);
        return;
    }
    /* Composite : l'aide prend un pointeur sur la valeur. */
    char hn[1200];
    retain_helper_name(t, release, hn, sizeof hn);
    gen_retain_helper(g, t, release);
    char lt[1024], tb[32], tb2[32];
    llvm_ty_str(g, t, lt, sizeof lt);
    emitf(f, "%s = alloca %s", fn_tmp(f, tb, sizeof tb), lt);
    emitf(f, "store %s %s, ptr %s", lt, val, tb);
    (void)tb2;
    emitf(f, "call void %s(ptr %s)", hn, tb);
}

/* retain/release de la valeur de type t rangée à l'adresse addr. */
static void emit_ref_at(Fn *f, const char *addr, TType *t, bool release) {
    Gen *g = f->g;
    if (!refcounted(g, t)) return;
    if (t->kind == TK_STRING || t->kind == TK_ARRAY) {
        char tb[32];
        emitf(f, "%s = load ptr, ptr %s", fn_tmp(f, tb, sizeof tb), addr);
        emit_ref_value(f, tb, t, release);
        return;
    }
    char hn[1200];
    retain_helper_name(t, release, hn, sizeof hn);
    gen_retain_helper(g, t, release);
    emitf(f, "call void %s(ptr %s)", hn, addr);
}

/* Corps d'une aide retain/release d'un type composite : parcourt les
 * composantes à compteur (Option : la charge si Some ; Result : la
 * charge utile selon le discriminant ; struct : chaque champ ; enum :
 * les charges du variant courant). */
static void gen_retain_helper(Gen *g, TType *t, bool release) {
    char key[1200];
    snprintf(key, sizeof key, "%s:%s", release ? "release" : "retain", t->text);
    if (gen_key_seen(g, key)) return;
    gen_key_add(g, key);
    char hn[1200];
    retain_helper_name(t, release, hn, sizeof hn);
    char lt[1024];
    llvm_ty_str(g, t, lt, sizeof lt);
    Str localbuf;
    str_init(&localbuf);
    Str *out = &localbuf;
    str_addf(out, "define private void %s(ptr %%p) {\nentry:\n", hn);
    Fn f;
    fn_init(&f, g, out);
    char tb[32], tb2[32], tb3[32];
    if (t->kind == TK_OPTION) {
        emitf(&f, "%s = getelementptr %s, ptr %%p, i32 0, i32 0", fn_tmp(&f, tb, sizeof tb), lt);
        emitf(&f, "%s = load i8, ptr %s", fn_tmp(&f, tb2, sizeof tb2), tb);
        int lbl = ++g->nhelper;
        emitf(&f, "%s = icmp ne i8 %s, 0", fn_tmp(&f, tb3, sizeof tb3), tb2);
        str_addf(out, "  br i1 %s, label %%rr.%d.some, label %%rr.%d.end\n", tb3, lbl, lbl);
        str_addf(out, "rr.%d.some:\n", lbl);
        char pb[32];
        emitf(&f, "%s = getelementptr %s, ptr %%p, i32 0, i32 1", fn_tmp(&f, pb, sizeof pb), lt);
        emit_ref_at(&f, pb, t->a, release);
        str_addf(out, "  br label %%rr.%d.end\n", lbl);
        str_addf(out, "rr.%d.end:\n", lbl);
        str_add(out, "  ret void\n}\n\n");
    } else if (t->kind == TK_RESULT) {
        emitf(&f, "%s = getelementptr %s, ptr %%p, i32 0, i32 0", fn_tmp(&f, tb, sizeof tb), lt);
        emitf(&f, "%s = load i8, ptr %s", fn_tmp(&f, tb2, sizeof tb2), tb);
        int lbl = ++g->nhelper;
        emitf(&f, "%s = icmp ne i8 %s, 0", fn_tmp(&f, tb3, sizeof tb3), tb2);
        str_addf(out, "  br i1 %s, label %%rr.%d.ok, label %%rr.%d.err\n", tb3, lbl, lbl);
        str_addf(out, "rr.%d.ok:\n", lbl);
        if (refcounted(g, t->a)) {
            char pb[32];
            emitf(&f, "%s = getelementptr %s, ptr %%p, i32 0, i32 1", fn_tmp(&f, pb, sizeof pb),
                  lt);
            emit_ref_at(&f, pb, t->a, release);
        }
        str_addf(out, "  br label %%rr.%d.end\n", lbl);
        str_addf(out, "rr.%d.err:\n", lbl);
        if (refcounted(g, t->b)) {
            char pb[32];
            emitf(&f, "%s = getelementptr %s, ptr %%p, i32 0, i32 2", fn_tmp(&f, pb, sizeof pb),
                  lt);
            emit_ref_at(&f, pb, t->b, release);
        }
        str_addf(out, "  br label %%rr.%d.end\n", lbl);
        str_addf(out, "rr.%d.end:\n", lbl);
        str_add(out, "  ret void\n}\n\n");
    } else if (t->kind == TK_USER) {
        int di = resolve_decl(g, t);
        UDecl *d = di >= 0 ? &g->decls[di] : NULL;
        if (d && d->is_extern_struct) {
            /* 1.3 (FFI-E-10) : %p pointe sur la valeur TOM, qui est le
             * pointeur de boîte ; retain/free portent sur la boîte. */
            emitf(&f, "%s = load ptr, ptr %%p", fn_tmp(&f, tb, sizeof tb));
            if (release) emitf(&f, "call void @tom_ffi_free(ptr %s)", tb);
            else emitf(&f, "%s = call ptr @tom_ffi_retain(ptr %s)", fn_tmp(&f, tb2, sizeof tb2), tb);
            str_add(out, "  ret void\n}\n\n");
        } else if (d && !d->is_enum) {
            for (size_t i = 0; i < d->nfields; i++) {
                if (!refcounted(g, d->fields[i])) continue;
                char pb[32];
                emitf(&f, "%s = getelementptr %s, ptr %%p, i32 0, i32 %zu",
                      fn_tmp(&f, pb, sizeof pb), lt, i);
                emit_ref_at(&f, pb, d->fields[i], release);
            }
            str_add(out, "  ret void\n}\n\n");
        } else if (d) {
            emitf(&f, "%s = load i8, ptr %%p", fn_tmp(&f, tb, sizeof tb));
            int lbl = ++g->nhelper;
            str_addf(out, "  switch i8 %s, label %%rr.%d.end [", tb, lbl);
            bool any = false;
            for (size_t v = 0; v < d->nvars; v++) {
                bool has = false;
                for (size_t j = 0; j < d->ncharges[v]; j++)
                    if (refcounted(g, d->charges[v][j])) has = true;
                if (!has) continue;
                any = true;
                str_addf(out, " i8 %zu, label %%rr.%d.v%zu", v, lbl, v);
            }
            str_add(out, " ]\n");
            for (size_t v = 0; v < d->nvars; v++) {
                bool has = false;
                for (size_t j = 0; j < d->ncharges[v]; j++)
                    if (refcounted(g, d->charges[v][j])) has = true;
                if (!has) continue;
                str_addf(out, "rr.%d.v%zu:\n", lbl, v);
                for (size_t j = 0; j < d->ncharges[v]; j++) {
                    if (!refcounted(g, d->charges[v][j])) continue;
                    long off = charge_offset(g, d, v, j);
                    char pb[32];
                    emitf(&f, "%s = getelementptr i8, ptr %%p, i64 %ld",
                          fn_tmp(&f, pb, sizeof pb), off);
                    emit_ref_at(&f, pb, d->charges[v][j], release);
                }
                str_addf(out, "  br label %%rr.%d.end\n", lbl);
            }
            (void)any;
            str_addf(out, "rr.%d.end:\n", lbl);
            str_add(out, "  ret void\n}\n\n");
        } else {
            str_add(out, "  ret void\n}\n\n");
        }
    } else {
        str_add(out, "  ret void\n}\n\n");
    }
    fn_free(&f);
    if (localbuf.buf) str_add(&g->helpers, localbuf.buf);
    str_free(&localbuf);
}

/* Rappel de retain/release d'un élément de tableau (tom_arr_new /
 * tom_arr_push attendent des pointeurs de fonction ptr -> void). */
static void gen_arr_cb(Gen *g, TType *elem, bool release) {
    char key[1200];
    snprintf(key, sizeof key, "arrcb:%s:%s", release ? "release" : "retain", elem->text);
    if (gen_key_seen(g, key)) return;
    gen_key_add(g, key);
    char hn[1200];
    arr_cb_name(elem, release, hn, sizeof hn);
    Str localbuf;
    str_init(&localbuf);
    Str *out = &localbuf;
    str_addf(out, "define private void %s(ptr %%p) {\nentry:\n", hn);
    Fn f;
    fn_init(&f, g, out);
    emit_ref_at(&f, "%p", elem, release);
    str_add(out, "  ret void\n}\n\n");
    fn_free(&f);
    if (localbuf.buf) str_add(&g->helpers, localbuf.buf);
    str_free(&localbuf);
}

/* Nom du rappel d'élément pour tom_arr_new, ou « null ». */
static void arr_cb_ref(Gen *g, TType *elem, bool release, char *buf, size_t cap) {
    if (!refcounted(g, elem)) {
        snprintf(buf, cap, "null");
        return;
    }
    gen_arr_cb(g, elem, release);
    arr_cb_name(elem, release, buf, cap);
}

/* Corps d'une aide d'égalité profonde (OD-073) pour un type composite
 * ou un tableau ; les scalaires et String sont traités en ligne par
 * emit_eq_value. */
static void gen_eq_helper(Gen *g, TType *t) {
    char key[1200];
    snprintf(key, sizeof key, "eq:%s", t->text);
    if (gen_key_seen(g, key)) return;
    gen_key_add(g, key);
    char hn[1200];
    eq_helper_name(t, hn, sizeof hn);
    char lt[1024];
    llvm_ty_str(g, t, lt, sizeof lt);
    Str localbuf;
    str_init(&localbuf);
    Str *out = &localbuf;
    str_addf(out, "define private i1 %s(%s %%a, %s %%b) {\nentry:\n", hn, lt, lt);
    Fn f;
    fn_init(&f, g, out);
    char tb[32], tb2[32], tb3[32], tb4[32];
    int lbl = ++g->nhelper;
    if (t->kind == TK_ARRAY) {
        /* Longueurs, puis éléments un à un (tom_arr_at borne déjà). */
        emitf(&f, "%s = alloca i64", fn_tmp(&f, tb, sizeof tb));
        emitf(&f, "store i64 0, ptr %s", tb);
        emitf(&f, "%s = call i64 @tom_arr_len(ptr %%a)", fn_tmp(&f, tb2, sizeof tb2));
        emitf(&f, "%s = call i64 @tom_arr_len(ptr %%b)", fn_tmp(&f, tb3, sizeof tb3));
        emitf(&f, "%s = icmp ne i64 %s, %s", fn_tmp(&f, tb4, sizeof tb4), tb2, tb3);
        str_addf(out, "  br i1 %s, label %%eq.%d.false, label %%eq.%d.loop\n", tb4, lbl, lbl);
        str_addf(out, "eq.%d.loop:\n", lbl);
        char ti[32], tc[32], tp1[32], tp2[32], te1[32], te2[32], tinc[32], tlast[32];
        emitf(&f, "%s = load i64, ptr %s", fn_tmp(&f, ti, sizeof ti), tb);
        emitf(&f, "%s = icmp sge i64 %s, %s", fn_tmp(&f, tc, sizeof tc), ti, tb2);
        str_addf(out, "  br i1 %s, label %%eq.%d.true, label %%eq.%d.body\n", tc, lbl, lbl);
        str_addf(out, "eq.%d.body:\n", lbl);
        char elt[1024];
        llvm_ty_str(g, t->a, elt, sizeof elt);
        emitf(&f, "%s = call ptr @tom_arr_at(ptr %%a, i64 %s, i32 0, i32 0)",
              fn_tmp(&f, tp1, sizeof tp1), ti);
        emitf(&f, "%s = call ptr @tom_arr_at(ptr %%b, i64 %s, i32 0, i32 0)",
              fn_tmp(&f, tp2, sizeof tp2), ti);
        emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, te1, sizeof te1), elt, tp1);
        emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, te2, sizeof te2), elt, tp2);
        char eqr[32];
        emit_eq_value(&f, te1, te2, t->a, eqr, sizeof eqr);
        str_addf(out, "  br i1 %s, label %%eq.%d.next, label %%eq.%d.false\n", eqr, lbl, lbl);
        str_addf(out, "eq.%d.next:\n", lbl);
        emitf(&f, "%s = add i64 %s, 1", fn_tmp(&f, tinc, sizeof tinc), ti);
        emitf(&f, "store i64 %s, ptr %s", tinc, tb);
        str_addf(out, "  br label %%eq.%d.loop\n", lbl);
        str_addf(out, "eq.%d.true:\n  ret i1 1\n", lbl);
        str_addf(out, "eq.%d.false:\n  ret i1 0\n}\n\n", lbl);
        (void)tlast;
    } else if (t->kind == TK_OPTION) {
        emitf(&f, "%s = extractvalue %s %%a, 0", fn_tmp(&f, tb, sizeof tb), lt);
        emitf(&f, "%s = extractvalue %s %%b, 0", fn_tmp(&f, tb2, sizeof tb2), lt);
        emitf(&f, "%s = icmp ne i8 %s, %s", fn_tmp(&f, tb3, sizeof tb3), tb, tb2);
        str_addf(out, "  br i1 %s, label %%eq.%d.false, label %%eq.%d.chk\n", tb3, lbl, lbl);
        str_addf(out, "eq.%d.chk:\n", lbl);
        emitf(&f, "%s = icmp eq i8 %s, 0", fn_tmp(&f, tb4, sizeof tb4), tb);
        str_addf(out, "  br i1 %s, label %%eq.%d.true, label %%eq.%d.val\n", tb4, lbl, lbl);
        str_addf(out, "eq.%d.val:\n", lbl);
        char va[32], vb[32];
        emitf(&f, "%s = extractvalue %s %%a, 1", fn_tmp(&f, va, sizeof va), lt);
        emitf(&f, "%s = extractvalue %s %%b, 1", fn_tmp(&f, vb, sizeof vb), lt);
        char eqr[32];
        emit_eq_value(&f, va, vb, t->a, eqr, sizeof eqr);
        str_addf(out, "  ret i1 %s\n", eqr);
        str_addf(out, "eq.%d.true:\n  ret i1 1\n", lbl);
        str_addf(out, "eq.%d.false:\n  ret i1 0\n}\n\n", lbl);
    } else if (t->kind == TK_RESULT) {
        emitf(&f, "%s = extractvalue %s %%a, 0", fn_tmp(&f, tb, sizeof tb), lt);
        emitf(&f, "%s = extractvalue %s %%b, 0", fn_tmp(&f, tb2, sizeof tb2), lt);
        emitf(&f, "%s = icmp ne i8 %s, %s", fn_tmp(&f, tb3, sizeof tb3), tb, tb2);
        str_addf(out, "  br i1 %s, label %%eq.%d.false, label %%eq.%d.chk\n", tb3, lbl, lbl);
        str_addf(out, "eq.%d.chk:\n", lbl);
        emitf(&f, "%s = icmp eq i8 %s, 0", fn_tmp(&f, tb4, sizeof tb4), tb);
        str_addf(out, "  br i1 %s, label %%eq.%d.err, label %%eq.%d.val\n", tb4, lbl, lbl);
        str_addf(out, "eq.%d.val:\n", lbl);
        char va[32], vb[32], eqr[32];
        emitf(&f, "%s = extractvalue %s %%a, 1", fn_tmp(&f, va, sizeof va), lt);
        emitf(&f, "%s = extractvalue %s %%b, 1", fn_tmp(&f, vb, sizeof vb), lt);
        emit_eq_value(&f, va, vb, t->a, eqr, sizeof eqr);
        str_addf(out, "  ret i1 %s\n", eqr);
        str_addf(out, "eq.%d.err:\n", lbl);
        emitf(&f, "%s = extractvalue %s %%a, 2", fn_tmp(&f, va, sizeof va), lt);
        emitf(&f, "%s = extractvalue %s %%b, 2", fn_tmp(&f, vb, sizeof vb), lt);
        emit_eq_value(&f, va, vb, t->b, eqr, sizeof eqr);
        str_addf(out, "  ret i1 %s\n", eqr);
        str_addf(out, "eq.%d.false:\n  ret i1 0\n}\n\n", lbl);
    } else if (t->kind == TK_USER) {
        int di = resolve_decl(g, t);
        UDecl *d = di >= 0 ? &g->decls[di] : NULL;
        if (d && d->is_opaque) {
            /* 1.3 (FFI-E-04) : comparaison des pointeurs. */
            emitf(&f, "%s = icmp eq ptr %%a, %%b", fn_tmp(&f, tb, sizeof tb));
            str_addf(out, "  ret i1 %s\n", tb);
            str_addf(out, "eq.%d.false:\n  ret i1 0\n}\n\n", lbl);
        } else if (d && d->is_extern_struct) {
            /* 1.3 : %a et %b sont des pointeurs de boîte (ou de champ
             * imbriqué) ; les champs se lisent par GEP + load sur le
             * type miroir, un champ imbriqué se compare par son
             * pointeur de champ (même disposition). */
            char mt[1024];
            mirror_ty_str(g, t, mt, sizeof mt);
            str_addf(out, "  br label %%eq.%d.f0\n", lbl);
            for (size_t i = 0; i < d->nfields; i++) {
                str_addf(out, "eq.%d.f%zu:\n", lbl, i);
                char pa[32], pb[32], va[32], vb[32];
                emitf(&f, "%s = getelementptr %s, ptr %%a, i32 0, i32 %zu",
                      fn_tmp(&f, pa, sizeof pa), mt, i);
                emitf(&f, "%s = getelementptr %s, ptr %%b, i32 0, i32 %zu",
                      fn_tmp(&f, pb, sizeof pb), mt, i);
                char eqr[32];
                if (type_is_extern_struct(g, d->fields[i])) {
                    emit_eq_value(&f, pa, pb, d->fields[i], eqr, sizeof eqr);
                } else {
                    char flt[1024];
                    field_ty_str(g, d->fields[i], flt, sizeof flt);
                    emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, va, sizeof va), flt, pa);
                    emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, vb, sizeof vb), flt, pb);
                    emit_eq_value(&f, va, vb, d->fields[i], eqr, sizeof eqr);
                }
                if (i + 1 < d->nfields)
                    str_addf(out, "  br i1 %s, label %%eq.%d.f%zu, label %%eq.%d.false\n", eqr,
                             lbl, i + 1, lbl);
                else
                    str_addf(out, "  ret i1 %s\n", eqr);
            }
            if (d->nfields == 0) str_addf(out, "eq.%d.f0:\n  ret i1 1\n", lbl);
            str_addf(out, "eq.%d.false:\n  ret i1 0\n}\n\n", lbl);
        } else if (d && !d->is_enum) {
            /* ET de l'égalité des champs, court-circuité par blocs. */
            str_addf(out, "  br label %%eq.%d.f0\n", lbl);
            for (size_t i = 0; i < d->nfields; i++) {
                str_addf(out, "eq.%d.f%zu:\n", lbl, i);
                char va[32], vb[32];
                emitf(&f, "%s = extractvalue %s %%a, %zu", fn_tmp(&f, va, sizeof va), lt, i);
                emitf(&f, "%s = extractvalue %s %%b, %zu", fn_tmp(&f, vb, sizeof vb), lt, i);
                char eqr[32];
                emit_eq_value(&f, va, vb, d->fields[i], eqr, sizeof eqr);
                if (i + 1 < d->nfields)
                    str_addf(out, "  br i1 %s, label %%eq.%d.f%zu, label %%eq.%d.false\n", eqr,
                             lbl, i + 1, lbl);
                else
                    str_addf(out, "  ret i1 %s\n", eqr);
            }
            if (d->nfields == 0) str_addf(out, "eq.%d.f0:\n  ret i1 1\n", lbl);
            str_addf(out, "eq.%d.false:\n  ret i1 0\n}\n\n", lbl);
        } else if (d) {
            emitf(&f, "%s = extractvalue %s %%a, 0", fn_tmp(&f, tb, sizeof tb), lt);
            emitf(&f, "%s = extractvalue %s %%b, 0", fn_tmp(&f, tb2, sizeof tb2), lt);
            emitf(&f, "%s = icmp ne i8 %s, %s", fn_tmp(&f, tb3, sizeof tb3), tb, tb2);
            str_addf(out, "  br i1 %s, label %%eq.%d.false, label %%eq.%d.sw\n", tb3, lbl, lbl);
            str_addf(out, "eq.%d.sw:\n", lbl);
            str_addf(out, "  switch i8 %s, label %%eq.%d.true [", tb, lbl);
            for (size_t v = 0; v < d->nvars; v++)
                if (d->ncharges[v] > 0)
                    str_addf(out, " i8 %zu, label %%eq.%d.v%zu", v, lbl, v);
            str_add(out, " ]\n");
            for (size_t v = 0; v < d->nvars; v++) {
                if (d->ncharges[v] == 0) continue;
                str_addf(out, "eq.%d.v%zu:\n", lbl, v);
                /* Charges via des emplacements temporaires. */
                char pa[32], pb[32];
                emitf(&f, "%s = alloca %s", fn_tmp(&f, pa, sizeof pa), lt);
                emitf(&f, "store %s %%a, ptr %s", lt, pa);
                emitf(&f, "%s = alloca %s", fn_tmp(&f, pb, sizeof pb), lt);
                emitf(&f, "store %s %%b, ptr %s", lt, pb);
                str_addf(out, "  br label %%eq.%d.v%zu.c0\n", lbl, v);
                for (size_t j = 0; j < d->ncharges[v]; j++) {
                    str_addf(out, "eq.%d.v%zu.c%zu:\n", lbl, v, j);
                    long off = charge_offset(g, d, v, j);
                    char ca[32], cb[32], va[32], vb[32];
                    emitf(&f, "%s = getelementptr i8, ptr %s, i64 %ld",
                          fn_tmp(&f, ca, sizeof ca), pa, off);
                    emitf(&f, "%s = getelementptr i8, ptr %s, i64 %ld",
                          fn_tmp(&f, cb, sizeof cb), pb, off);
                    char ct[1024];
                    llvm_ty_str(g, d->charges[v][j], ct, sizeof ct);
                    emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, va, sizeof va), ct, ca);
                    emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, vb, sizeof vb), ct, cb);
                    char eqr[32];
                    emit_eq_value(&f, va, vb, d->charges[v][j], eqr, sizeof eqr);
                    if (j + 1 < d->ncharges[v])
                        str_addf(out, "  br i1 %s, label %%eq.%d.v%zu.c%zu, label %%eq.%d.false\n",
                                 eqr, lbl, v, j + 1, lbl);
                    else
                        str_addf(out, "  ret i1 %s\n", eqr);
                }
            }
            str_addf(out, "eq.%d.true:\n  ret i1 1\n", lbl);
            str_addf(out, "eq.%d.false:\n  ret i1 0\n}\n\n", lbl);
        } else {
            str_add(out, "  ret i1 1\n}\n\n");
        }
    } else {
        str_add(out, "  ret i1 1\n}\n\n");
    }
    fn_free(&f);
    if (localbuf.buf) str_add(&g->helpers, localbuf.buf);
    str_free(&localbuf);
}

/* ------------------------------------------------------------------ */
/* Appels de fermetures                                                */

/* Type LLVM d'une signature de fonction TOM : « ret (ptr, p0, …) ». */
static void fn_sig_str(Gen *g, TType *fnty, Str *out) {
    llvm_type_into(g, fnty->ret, out);
    str_add(out, " (ptr");
    for (size_t i = 0; i < fnty->nparams; i++) {
        str_add(out, ", ");
        llvm_type_into(g, fnty->params[i], out);
    }
    str_add(out, ")");
}

/* Appelle la fermeture clos (valeur { ptr, ptr }) et range le résultat
 * dans le registre dest. args : registres SSA des arguments. */
static void emit_call_closure(Fn *f, TType *fnty, const char *clos, char **args, const char *dest) {
    Gen *g = f->g;
    char tf[32], te[32];
    emitf(f, "%s = extractvalue { ptr, ptr } %s, 0", fn_tmp(f, tf, sizeof tf), clos);
    emitf(f, "%s = extractvalue { ptr, ptr } %s, 1", fn_tmp(f, te, sizeof te), clos);
    Str sig, call;
    str_init(&sig);
    str_init(&call);
    fn_sig_str(g, fnty, &sig);
    str_addf(&call, "call %s %s(ptr %s", sig.buf, tf, te);
    for (size_t i = 0; i < fnty->nparams; i++) {
        char at[1024];
        llvm_ty_str(g, fnty->params[i], at, sizeof at);
        str_addf(&call, ", %s %s", at, args[i]);
    }
    str_add(&call, ")");
    emitf(f, "%s = %s", dest, call.buf);
    str_free(&sig);
    str_free(&call);
}

/* ------------------------------------------------------------------ */
/* Opérations fonctionnelles (OD-076) : aides par spécialisation      */

/* Corps commun des aides sur les tableaux : boucle d'indice sur
 * l'entrée ; le corps de boucle est émis par l'appelant entre les
 * étiquettes op.<lbl>.body et op.<lbl>.next. */
typedef struct {
    Fn f;
    int lbl;
    char idx[32];  /* emplacement de l'indice */
    char i[32];    /* indice courant */
    char elem[32]; /* élément courant */
} ArrayLoop;

static void op_helper_name(const char *op, TType *a0, TType *fnty, char *buf, size_t cap) {
    Str s;
    str_init(&s);
    str_add(&s, op);
    str_add(&s, "|");
    str_add(&s, a0->text);
    if (fnty) {
        str_add(&s, "|");
        str_add(&s, fnty->text);
    }
    unsigned long h = 5381;
    for (const char *p = s.buf; *p; p++) h = h * 33u + (unsigned char)*p;
    /* Nom lisible : op + mangle du type d'entrée. */
    Str mg;
    str_init(&mg);
    type_mangle(a0, &mg);
    snprintf(buf, cap, "@tom_op_%s__%s_%lx", op, mg.buf, h & 0xfffffful);
    str_free(&mg);
    str_free(&s);
}

/* Génère (une fois) l'aide d'une opération fonctionnelle et rend son
 * nom. fnty est NULL pour les unwrap_or (pas de fonction). */
static const char *gen_op_helper(Gen *g, const char *op, TType *a0, TType *fnty, char *namebuf,
                                 size_t cap) {
    char key[2400];
    snprintf(key, sizeof key, "op:%s:%s:%s", op, a0->text, fnty ? fnty->text : "-");
    op_helper_name(op, a0, fnty, namebuf, cap);
    if (gen_key_seen(g, key)) return namebuf;
    gen_key_add(g, key);
    Str localbuf;
    str_init(&localbuf);
    Str *out = &localbuf;
    Fn f;
    fn_init(&f, g, out);
    int lbl = ++g->nhelper;
    char tb[32], tb2[32], tb3[32];
    char a0lt[1024];
    llvm_ty_str(g, a0, a0lt, sizeof a0lt);
    if (!strcmp(op, "unwrap_or_option") || !strcmp(op, "unwrap_or_result")) {
        TType *val = a0->a;
        char vlt[1024];
        llvm_ty_str(g, val, vlt, sizeof vlt);
        str_addf(out, "define private %s %s(%s %%v, %s %%def) {\nentry:\n", vlt, namebuf, a0lt,
                 vlt);
        emitf(&f, "%s = extractvalue %s %%v, 0", fn_tmp(&f, tb, sizeof tb), a0lt);
        emitf(&f, "%s = icmp ne i8 %s, 0", fn_tmp(&f, tb2, sizeof tb2), tb);
        str_addf(out, "  br i1 %s, label %%op.%d.val, label %%op.%d.def\n", tb2, lbl, lbl);
        str_addf(out, "op.%d.val:\n", lbl);
        emitf(&f, "%s = extractvalue %s %%v, 1", fn_tmp(&f, tb3, sizeof tb3), a0lt);
        str_addf(out, "  ret %s %s\n", vlt, tb3);
        str_addf(out, "op.%d.def:\n  ret %s %%def\n}\n\n", lbl, vlt);
        fn_free(&f);
        if (localbuf.buf) str_add(&g->helpers, localbuf.buf);
        str_free(&localbuf);
        return namebuf;
    }
    /* Toutes les autres opérations prennent (valeur, fermeture). */
    TType *ret = NULL;
    bool is_map = !strcmp(op, "map_option") || !strcmp(op, "map_result") || !strcmp(op, "map_array");
    bool is_flat = !strcmp(op, "flat_map_option") || !strcmp(op, "flat_map_result") ||
                   !strcmp(op, "flat_map_array");
    if (!strcmp(op, "map_option") || !strcmp(op, "flat_map_option") ||
        !strcmp(op, "filter_option")) {
        /* Construit Option[U] textuellement. */
        char buf[1024];
        TType *u = is_flat ? fnty->ret->a : (is_map ? fnty->ret : a0->a);
        snprintf(buf, sizeof buf, "Option[%s]", u->text);
        bool ok = true;
        ret = parse_type_str(buf, &ok);
        if (!ok) g->failed = true;
    } else if (!strcmp(op, "map_result") || !strcmp(op, "flat_map_result")) {
        char buf[1024];
        TType *u = is_flat ? fnty->ret->a : fnty->ret;
        snprintf(buf, sizeof buf, "Result[%s, %s]", u->text, a0->b->text);
        bool ok = true;
        ret = parse_type_str(buf, &ok);
        if (!ok) g->failed = true;
    } else if (!strcmp(op, "map_error_result")) {
        char buf[1024];
        snprintf(buf, sizeof buf, "Result[%s, %s]", a0->a->text, fnty->ret->text);
        bool ok = true;
        ret = parse_type_str(buf, &ok);
        if (!ok) g->failed = true;
    } else { /* map_array, flat_map_array, filter_array : Array[…] */
        char buf[1024];
        TType *u = is_flat ? fnty->ret->a : (is_map ? fnty->ret : a0->a);
        snprintf(buf, sizeof buf, "Array[%s]", u->text);
        bool ok = true;
        ret = parse_type_str(buf, &ok);
        if (!ok) g->failed = true;
    }
    char rlt[1024];
    llvm_ty_str(g, ret, rlt, sizeof rlt);
    str_addf(out, "define private %s %s(%s %%v, { ptr, ptr } %%f) {\nentry:\n", rlt, namebuf,
             a0lt);
    if (a0->kind == TK_OPTION) {
        TType *u = is_flat ? fnty->ret->a : (is_map ? fnty->ret : a0->a);
        emitf(&f, "%s = extractvalue %s %%v, 0", fn_tmp(&f, tb, sizeof tb), a0lt);
        emitf(&f, "%s = icmp ne i8 %s, 0", fn_tmp(&f, tb2, sizeof tb2), tb);
        str_addf(out, "  br i1 %s, label %%op.%d.some, label %%op.%d.none\n", tb2, lbl, lbl);
        str_addf(out, "op.%d.none:\n", lbl);
        if (!strcmp(op, "filter_option") || is_map || is_flat) {
            /* None : Option sans charge (pointeur/poison jamais lu). */
            emitf(&f, "%s = insertvalue %s zeroinitializer, i8 0, 0", fn_tmp(&f, tb3, sizeof tb3),
                  rlt);
            str_addf(out, "  ret %s %s\n", rlt, tb3);
        }
        str_addf(out, "op.%d.some:\n", lbl);
        char val[32];
        emitf(&f, "%s = extractvalue %s %%v, 1", fn_tmp(&f, val, sizeof val), a0lt);
        if (!strcmp(op, "filter_option")) {
            char *args[1] = {val};
            char pr[32];
            fn_tmp(&f, pr, sizeof pr);
            emit_call_closure(&f, fnty, "%f", args, pr);
            emitf(&f, "%s = icmp ne i8 %s, 0", fn_tmp(&f, tb, sizeof tb), pr);
            str_addf(out, "  br i1 %s, label %%op.%d.keep, label %%op.%d.none\n", tb, lbl, lbl);
            str_addf(out, "op.%d.keep:\n  ret %s %%v\n}\n\n", lbl, rlt);
            fn_free(&f);
            if (localbuf.buf) str_add(&g->helpers, localbuf.buf);
            str_free(&localbuf);
            return namebuf;
        }
        char *args[1] = {val};
        char cr[32];
        fn_tmp(&f, cr, sizeof cr);
        emit_call_closure(&f, fnty, "%f", args, cr);
        if (is_flat) {
            str_addf(out, "  ret %s %s\n}\n\n", rlt, cr);
        } else {
            char ult[1024];
            llvm_ty_str(g, u, ult, sizeof ult);
            emitf(&f, "%s = insertvalue %s zeroinitializer, i8 1, 0", fn_tmp(&f, tb, sizeof tb),
                  rlt);
            emitf(&f, "%s = insertvalue %s %s, %s %s, 1", fn_tmp(&f, tb2, sizeof tb2), rlt, tb,
                  ult, cr);
            str_addf(out, "  ret %s %s\n}\n\n", rlt, tb2);
        }
        fn_free(&f);
        if (localbuf.buf) str_add(&g->helpers, localbuf.buf);
        str_free(&localbuf);
        return namebuf;
    }
    if (a0->kind == TK_RESULT) {
        bool is_maperr = !strcmp(op, "map_error_result");
        emitf(&f, "%s = extractvalue %s %%v, 0", fn_tmp(&f, tb, sizeof tb), a0lt);
        emitf(&f, "%s = icmp ne i8 %s, 0", fn_tmp(&f, tb2, sizeof tb2), tb);
        if (!is_maperr) {
            str_addf(out, "  br i1 %s, label %%op.%d.ok, label %%op.%d.err\n", tb2, lbl, lbl);
            str_addf(out, "op.%d.err:\n", lbl);
            char ev[32];
            emitf(&f, "%s = extractvalue %s %%v, 2", fn_tmp(&f, ev, sizeof ev), a0lt);
            emitf(&f, "%s = insertvalue %s zeroinitializer, i8 0, 0", fn_tmp(&f, tb, sizeof tb),
                  rlt);
            char elt[1024];
            llvm_ty_str(g, a0->b, elt, sizeof elt);
            emitf(&f, "%s = insertvalue %s %s, %s %s, 2", fn_tmp(&f, tb3, sizeof tb3), rlt, tb,
                  elt, ev);
            str_addf(out, "  ret %s %s\n", rlt, tb3);
            str_addf(out, "op.%d.ok:\n", lbl);
            char val[32];
            emitf(&f, "%s = extractvalue %s %%v, 1", fn_tmp(&f, val, sizeof val), a0lt);
            char *args[1] = {val};
            char cr[32];
            fn_tmp(&f, cr, sizeof cr);
            emit_call_closure(&f, fnty, "%f", args, cr);
            if (is_flat) {
                str_addf(out, "  ret %s %s\n}\n\n", rlt, cr);
            } else {
                TType *u = fnty->ret;
                char ult[1024];
                llvm_ty_str(g, u, ult, sizeof ult);
                emitf(&f, "%s = insertvalue %s zeroinitializer, i8 1, 0",
                      fn_tmp(&f, tb, sizeof tb), rlt);
                emitf(&f, "%s = insertvalue %s %s, %s %s, 1", fn_tmp(&f, tb3, sizeof tb3), rlt,
                      tb, ult, cr);
                str_addf(out, "  ret %s %s\n}\n\n", rlt, tb3);
            }
        } else {
            str_addf(out, "  br i1 %s, label %%op.%d.ok, label %%op.%d.err\n", tb2, lbl, lbl);
            str_addf(out, "op.%d.ok:\n", lbl);
            char val[32];
            emitf(&f, "%s = extractvalue %s %%v, 1", fn_tmp(&f, val, sizeof val), a0lt);
            emitf(&f, "%s = insertvalue %s zeroinitializer, i8 1, 0", fn_tmp(&f, tb, sizeof tb),
                  rlt);
            char vlt[1024];
            llvm_ty_str(g, a0->a, vlt, sizeof vlt);
            emitf(&f, "%s = insertvalue %s %s, %s %s, 1", fn_tmp(&f, tb3, sizeof tb3), rlt, tb,
                  vlt, val);
            str_addf(out, "  ret %s %s\n", rlt, tb3);
            str_addf(out, "op.%d.err:\n", lbl);
            char ev[32];
            emitf(&f, "%s = extractvalue %s %%v, 2", fn_tmp(&f, ev, sizeof ev), a0lt);
            char *args[1] = {ev};
            char cr[32];
            fn_tmp(&f, cr, sizeof cr);
            emit_call_closure(&f, fnty, "%f", args, cr);
            emitf(&f, "%s = insertvalue %s zeroinitializer, i8 0, 0", fn_tmp(&f, tb, sizeof tb),
                  rlt);
            char flt[1024];
            llvm_ty_str(g, fnty->ret, flt, sizeof flt);
            emitf(&f, "%s = insertvalue %s %s, %s %s, 2", fn_tmp(&f, tb3, sizeof tb3), rlt, tb,
                  flt, cr);
            str_addf(out, "  ret %s %s\n}\n\n", rlt, tb3);
        }
        fn_free(&f);
        if (localbuf.buf) str_add(&g->helpers, localbuf.buf);
        str_free(&localbuf);
        return namebuf;
    }
    /* Tableaux : map / flat_map / filter. */
    {
        TType *telem = a0->a;
        TType *uelem = is_flat ? fnty->ret->a : (is_map ? fnty->ret : a0->a);
        char elt[1024], ult[1024];
        llvm_ty_str(g, telem, elt, sizeof elt);
        llvm_ty_str(g, uelem, ult, sizeof ult);
        char rcb[1200], lcb[1200];
        arr_cb_ref(g, uelem, false, rcb, sizeof rcb);
        arr_cb_ref(g, uelem, true, lcb, sizeof lcb);
        char slot[32], len[32], acc[32];
        emitf(&f, "%s = alloca i64", fn_tmp(&f, slot, sizeof slot));
        emitf(&f, "store i64 0, ptr %s", slot);
        emitf(&f, "%s = alloca ptr", fn_tmp(&f, acc, sizeof acc));
        emitf(&f, "%s = call i64 @tom_arr_len(ptr %%v)", fn_tmp(&f, len, sizeof len));
        if (is_map) {
            emitf(&f, "%s = call ptr @tom_arr_new(i64 %s, i64 %ld, ptr %s, ptr %s)",
                  fn_tmp(&f, tb, sizeof tb), len, type_size(g, uelem), rcb, lcb);
            emitf(&f, "store ptr %s, ptr %s", tb, acc);
        } else {
            emitf(&f, "%s = call ptr @tom_arr_new(i64 0, i64 %ld, ptr %s, ptr %s)",
                  fn_tmp(&f, tb, sizeof tb), type_size(g, uelem), rcb, lcb);
            emitf(&f, "store ptr %s, ptr %s", tb, acc);
        }
        str_addf(out, "  br label %%op.%d.loop\n", lbl);
        str_addf(out, "op.%d.loop:\n", lbl);
        char iv[32], done[32];
        emitf(&f, "%s = load i64, ptr %s", fn_tmp(&f, iv, sizeof iv), slot);
        emitf(&f, "%s = icmp sge i64 %s, %s", fn_tmp(&f, done, sizeof done), iv, len);
        str_addf(out, "  br i1 %s, label %%op.%d.end, label %%op.%d.body\n", done, lbl, lbl);
        str_addf(out, "op.%d.body:\n", lbl);
        char ep[32], ev[32];
        emitf(&f, "%s = call ptr @tom_arr_at(ptr %%v, i64 %s, i32 0, i32 0)",
              fn_tmp(&f, ep, sizeof ep), iv);
        emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, ev, sizeof ev), elt, ep);
        char *args[1] = {ev};
        char cr[32];
        fn_tmp(&f, cr, sizeof cr);
        emit_call_closure(&f, fnty, "%f", args, cr);
        if (is_map) {
            char rp[32], cur[32];
            emitf(&f, "%s = load ptr, ptr %s", fn_tmp(&f, cur, sizeof cur), acc);
            emitf(&f, "%s = call ptr @tom_arr_at(ptr %s, i64 %s, i32 0, i32 0)",
                  fn_tmp(&f, rp, sizeof rp), cur, iv);
            emitf(&f, "store %s %s, ptr %s", ult, cr, rp);
            str_addf(out, "  br label %%op.%d.next\n", lbl);
        } else if (is_flat) {
            /* Concatène le sous-tableau par tom_arr_push successifs. */
            char sslot[32], slen[32], jv[32], jdone[32], cur[32], sep[32], sev[32], np[32];
            emitf(&f, "%s = alloca i64", fn_tmp(&f, sslot, sizeof sslot));
            emitf(&f, "store i64 0, ptr %s", sslot);
            emitf(&f, "%s = call i64 @tom_arr_len(ptr %s)", fn_tmp(&f, slen, sizeof slen), cr);
            str_addf(out, "  br label %%op.%d.inner\n", lbl);
            str_addf(out, "op.%d.inner:\n", lbl);
            emitf(&f, "%s = load i64, ptr %s", fn_tmp(&f, jv, sizeof jv), sslot);
            emitf(&f, "%s = icmp sge i64 %s, %s", fn_tmp(&f, jdone, sizeof jdone), jv, slen);
            str_addf(out, "  br i1 %s, label %%op.%d.next, label %%op.%d.ibody\n", jdone, lbl,
                     lbl);
            str_addf(out, "op.%d.ibody:\n", lbl);
            emitf(&f, "%s = call ptr @tom_arr_at(ptr %s, i64 %s, i32 0, i32 0)",
                  fn_tmp(&f, sep, sizeof sep), cr, jv);
            emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, sev, sizeof sev), ult, sep);
            emitf(&f, "%s = alloca %s", fn_tmp(&f, np, sizeof np), ult);
            emitf(&f, "store %s %s, ptr %s", ult, sev, np);
            emitf(&f, "%s = load ptr, ptr %s", fn_tmp(&f, cur, sizeof cur), acc);
            /* 1.1.2 (audit point 7) : l'accumulateur appartient à
             * l'aide (créé par tom_arr_new, jamais partagé) — la
             * variante avec transfert de propriété croît en place,
             * comme l'aide C11 (tom_arr_push_owned). */
            emitf(&f, "%s = call ptr @tom_arr_push_owned(ptr %s, ptr %s)",
                  fn_tmp(&f, tb, sizeof tb), cur, np);
            emitf(&f, "store ptr %s, ptr %s", tb, acc);
            emitf(&f, "%s = add i64 %s, 1", fn_tmp(&f, tb2, sizeof tb2), jv);
            emitf(&f, "store i64 %s, ptr %s", tb2, sslot);
            str_addf(out, "  br label %%op.%d.inner\n", lbl);
        } else { /* filter */
            emitf(&f, "%s = icmp ne i8 %s, 0", fn_tmp(&f, tb, sizeof tb), cr);
            str_addf(out, "  br i1 %s, label %%op.%d.push, label %%op.%d.next\n", tb, lbl, lbl);
            str_addf(out, "op.%d.push:\n", lbl);
            char np[32], cur[32];
            emitf(&f, "%s = alloca %s", fn_tmp(&f, np, sizeof np), elt);
            emitf(&f, "store %s %s, ptr %s", elt, ev, np);
            emitf(&f, "%s = load ptr, ptr %s", fn_tmp(&f, cur, sizeof cur), acc);
            /* 1.1.2 (audit point 7) : accumulateur propre à l'aide —
             * transfert de propriété, comme l'aide C11. */
            emitf(&f, "%s = call ptr @tom_arr_push_owned(ptr %s, ptr %s)",
                  fn_tmp(&f, tb, sizeof tb), cur, np);
            emitf(&f, "store ptr %s, ptr %s", tb, acc);
            str_addf(out, "  br label %%op.%d.next\n", lbl);
        }
        str_addf(out, "op.%d.next:\n", lbl);
        emitf(&f, "%s = add i64 %s, 1", fn_tmp(&f, tb, sizeof tb), iv);
        emitf(&f, "store i64 %s, ptr %s", tb, slot);
        str_addf(out, "  br label %%op.%d.loop\n", lbl);
        str_addf(out, "op.%d.end:\n", lbl);
        emitf(&f, "%s = load ptr, ptr %s", fn_tmp(&f, tb, sizeof tb), acc);
        str_addf(out, "  ret ptr %s\n}\n\n", tb);
    }
    fn_free(&f);
    if (localbuf.buf) str_add(&g->helpers, localbuf.buf);
    str_free(&localbuf);
    return namebuf;
}

/* ------------------------------------------------------------------ */
/* Fonctions du module IR                                              */

typedef struct {
    char *name;
    char **pnames;
    TType **ptypes;
    size_t nparams;
    TType *ret;
} FuncInfo;

static FuncInfo *g_funcs;
static size_t g_nfuncs;

static FuncInfo *find_func(const char *name) {
    for (size_t i = 0; i < g_nfuncs; i++)
        if (!strcmp(g_funcs[i].name, name)) return &g_funcs[i];
    return NULL;
}

/* Analyse l'en-tête « def @nom(%a0: T, …) -> R: ». */
static void parse_header(Gen *g, const TomIrFunc *src, FuncInfo *fi) {
    const char *h = src->header;
    fi->name = xstrdup(src->name);
    const char *lp = strchr(h, '(');
    if (!lp) { g->failed = true; return; }
    int depth = 0;
    const char *q = lp;
    do {
        if (*q == '(') depth++;
        else if (*q == ')') depth--;
        q++;
    } while (*q && depth > 0);
    const char *rp = q - 1;
    const char *starts[64];
    size_t lens[64];
    size_t np = 0;
    if (rp > lp + 1) np = split_top(lp + 1, (size_t)(rp - lp - 1), starts, lens, 64);
    fi->nparams = np;
    fi->pnames = calloc(np ? np : 1, sizeof *fi->pnames);
    fi->ptypes = calloc(np ? np : 1, sizeof *fi->ptypes);
    if (!fi->pnames || !fi->ptypes) exit(70);
    for (size_t i = 0; i < np; i++) {
        const char *colon = memchr(starts[i], ':', lens[i]);
        if (!colon) { g->failed = true; return; }
        const char *ns = starts[i];
        while (ns < colon && *ns == ' ') ns++;
        fi->pnames[i] = xstrndup(ns, (size_t)(colon - ns));
        char *seg = xstrndup(colon + 1, (size_t)(starts[i] + lens[i] - (colon + 1)));
        bool ok = true;
        fi->ptypes[i] = parse_type_str(seg, &ok);
        if (!ok) g->failed = true;
        free(seg);
    }
    const char *arrow = strstr(rp, "->");
    if (!arrow) { g->failed = true; return; }
    const char *rs = arrow + 2;
    while (*rs == ' ') rs++;
    const char *re = rs + strlen(rs);
    while (re > rs && (re[-1] == ':' || re[-1] == ' ')) re--;
    char *seg = xstrndup(rs, (size_t)(re - rs));
    bool ok = true;
    fi->ret = parse_type_str(seg, &ok);
    if (!ok) g->failed = true;
    free(seg);
}

/* ---- Faits de variant par bloc (pour get.field sur enum/Result) ----
 * Un bloc hérite des faits de ses prédécesseurs : un prédécesseur qui
 * se termine par « cbr » sur un test « eq(get.tag %v, const k) »
 * établit %v == k sur la branche vraie. L'intersection des faits de
 * tous les prédécesseurs donne les faits d'entrée du bloc. */
typedef struct {
    char *reg;
    long variant;
} Fact;

typedef struct {
    Fact *facts;
    size_t nfacts;
} FactSet;

static bool factset_has(FactSet *s, const char *reg, long v) {
    for (size_t i = 0; i < s->nfacts; i++)
        if (!strcmp(s->facts[i].reg, reg)) return s->facts[i].variant == v;
    return false;
}
static void factset_add(FactSet *s, const char *reg, long v) {
    if (factset_has(s, reg, v)) return;
    for (size_t i = 0; i < s->nfacts; i++)
        if (!strcmp(s->facts[i].reg, reg)) return; /* conflit : rien */
    s->facts = realloc(s->facts, (s->nfacts + 1) * sizeof *s->facts);
    if (!s->facts) exit(70);
    s->facts[s->nfacts].reg = xstrdup(reg);
    s->facts[s->nfacts].variant = v;
    s->nfacts++;
}
static long factset_get(FactSet *s, const char *reg) {
    for (size_t i = 0; i < s->nfacts; i++)
        if (!strcmp(s->facts[i].reg, reg)) return s->facts[i].variant;
    return -1;
}
static void factset_free(FactSet *s) {
    for (size_t i = 0; i < s->nfacts; i++) free(s->facts[i].reg);
    free(s->facts);
    s->facts = NULL;
    s->nfacts = 0;
}
static bool factset_eq(FactSet *a, FactSet *b) {
    if (a->nfacts != b->nfacts) return false;
    for (size_t i = 0; i < a->nfacts; i++)
        if (!factset_has(b, a->facts[i].reg, a->facts[i].variant)) return false;
    return true;
}

/* Registres auxiliaires d'une fonction : source d'un get.tag, valeur
 * d'une constante Int, opérandes d'un eq. */
typedef struct {
    char *reg;
    char *x, *y;
    long num;
} RegInfo;

typedef struct {
    RegInfo *items;
    size_t n, cap;
} RegInfos;

static void reginfo_add(RegInfos *r, const char *reg, const char *x, const char *y, long num) {
    if (r->n == r->cap) {
        r->cap = r->cap ? r->cap * 2 : 32;
        r->items = realloc(r->items, r->cap * sizeof *r->items);
        if (!r->items) exit(70);
    }
    r->items[r->n].reg = xstrdup(reg);
    r->items[r->n].x = x ? xstrdup(x) : NULL;
    r->items[r->n].y = y ? xstrdup(y) : NULL;
    r->items[r->n].num = num;
    r->n++;
}
static RegInfo *reginfo_find(RegInfos *r, const char *reg) {
    for (size_t i = 0; i < r->n; i++)
        if (!strcmp(r->items[i].reg, reg)) return &r->items[i];
    return NULL;
}

/* Extrait le suffixe de position « @l:c » en fin de ligne ; le retire. */
static void strip_pos(char *line, long *pl, long *pc) {
    *pl = 0;
    *pc = 0;
    size_t n = strlen(line);
    if (n < 4) return;
    size_t i = n;
    while (i > 0 && isdigit((unsigned char)line[i - 1])) i--;
    if (i == n || i < 2 || line[i - 1] != ':') return;
    size_t j = i - 1;
    while (j > 0 && isdigit((unsigned char)line[j - 1])) j--;
    if (j < 2 || line[j - 1] != '@' || line[j - 2] != ' ') return;
    *pc = strtol(line + i, NULL, 10);
    *pl = strtol(line + j, NULL, 10);
    line[j - 2] = '\0';
}

/* Sites de construction de fermetures (pour les adaptateurs). */
static TType **g_clo_fnty;
static TType ***g_clo_caps;
static size_t *g_clo_ncaps;

static void record_closure_site(Gen *g, const char *target, TType *fnty, TType **caps,
                                size_t ncaps) {
    for (size_t i = 0; i < g->nclo; i++)
        if (!strcmp(g->clo_targets[i], target)) return;
    if (g->nclo == g->capclo) {
        g->capclo = g->capclo ? g->capclo * 2 : 16;
        g->clo_targets = realloc(g->clo_targets, g->capclo * sizeof *g->clo_targets);
        g_clo_fnty = realloc(g_clo_fnty, g->capclo * sizeof *g_clo_fnty);
        g_clo_caps = realloc(g_clo_caps, g->capclo * sizeof *g_clo_caps);
        g_clo_ncaps = realloc(g_clo_ncaps, g->capclo * sizeof *g_clo_ncaps);
        if (!g->clo_targets || !g_clo_fnty || !g_clo_caps || !g_clo_ncaps) exit(70);
    }
    size_t i = g->nclo++;
    g->clo_targets[i] = xstrdup(target);
    g_clo_fnty[i] = fnty;
    g_clo_ncaps[i] = ncaps;
    g_clo_caps[i] = calloc(ncaps ? ncaps : 1, sizeof *g_clo_caps[i]);
    if (!g_clo_caps[i]) exit(70);
    for (size_t j = 0; j < ncaps; j++) g_clo_caps[i][j] = caps[j];
}

/* ------------------------------------------------------------------ */
/* Appels aux builtins du prélude                                      */

/* Émet un appel rendu par pointeur caché (sret) : alloca du résultat,
 * appel void, chargement dans le registre résultat. */
static void emit_sret_call(Fn *f, const char *decl, const char *resreg, TType *restype,
                           char **args, size_t nargs) {
    Gen *g = f->g;
    char rlt[1024], tb[32];
    llvm_ty_str(g, restype, rlt, sizeof rlt);
    emitf(f, "%s = alloca %s", fn_tmp(f, tb, sizeof tb), rlt);
    Str call;
    str_init(&call);
#ifdef TOM_LLVM_AAPCS64
    str_addf(&call, "call void %s(ptr sret(%s) %s", decl, rlt, tb);
#else
    str_addf(&call, "call void %s(ptr %s", decl, tb);
#endif
    for (size_t i = 0; i < nargs; i++) str_addf(&call, ", ptr %s", args[i]);
    str_add(&call, ")");
    emitf(f, "%s", call.buf);
    str_free(&call);
    emitf(f, "%s = load %s, ptr %s", resreg, rlt, tb);
}

/* Émet un appel dont le C est coercé en un type LLVM différent de la
 * valeur TOM (i64 pour Result[Unit, IoError], [2 x i64] pour
 * Option[String] sous AAPCS64), puis recharge la structure résultat. */
static void emit_coerced_call(Fn *f, const char *calltxt, const char *resreg, TType *restype,
                              const char *coerced) {
    Gen *g = f->g;
    char rlt[1024], tb[32], tb2[32];
    llvm_ty_str(g, restype, rlt, sizeof rlt);
    emitf(f, "%s = %s", fn_tmp(f, tb, sizeof tb), calltxt);
    emitf(f, "%s = alloca %s", fn_tmp(f, tb2, sizeof tb2), rlt);
    emitf(f, "store %s %s, ptr %s", coerced, tb, tb2);
    emitf(f, "%s = load %s, ptr %s", resreg, rlt, tb2);
}

static void emit_i64_call(Fn *f, const char *calltxt, const char *resreg, TType *restype) {
    emit_coerced_call(f, calltxt, resreg, restype, "i64");
}

static void translate_builtin(Fn *f, const char *name, char **args, TType **argtypes,
                              TType *restype, long line, long col, const char *resreg) {
    Gen *g = f->g;
    char tb[32], tb2[32];
    char rlt[1024];
    llvm_ty_str(g, restype, rlt, sizeof rlt);
    /* Opérations fonctionnelles (OD-076). */
    static const char *const ops[] = {"map_option",       "flat_map_option",  "filter_option",
                                      "map_result",       "flat_map_result",  "map_error_result",
                                      "map_array",        "flat_map_array",   "filter_array",
                                      "unwrap_or_option", "unwrap_or_result", NULL};
    for (int i = 0; ops[i]; i++) {
        if (!strcmp(name, ops[i])) {
            bool unwrap = !strncmp(name, "unwrap_or", 9);
            char hn[2400];
            gen_op_helper(g, name, argtypes[0], unwrap ? NULL : argtypes[1], hn, sizeof hn);
            char a0lt[1024];
            llvm_ty_str(g, argtypes[0], a0lt, sizeof a0lt);
            if (unwrap) {
                char vlt[1024];
                llvm_ty_str(g, argtypes[1], vlt, sizeof vlt);
                emitf(f, "%s = call %s %s(%s %s, %s %s)", resreg, rlt, hn, a0lt, args[0], vlt,
                      args[1]);
            } else {
                emitf(f, "%s = call %s %s(%s %s, { ptr, ptr } %s)", resreg, rlt, hn, a0lt,
                      args[0], args[1]);
            }
            return;
        }
    }
    if (!strcmp(name, "to_string"))
        emitf(f, "%s = call ptr @tom_b_to_string(i64 %s)", resreg, args[0]);
    else if (!strcmp(name, "assert")) {
        emitf(f, "%s = trunc i8 %s to i1", fn_tmp(f, tb, sizeof tb), args[0]);
        emitf(f, "%s = call i8 @tom_b_assert(i1 %s, ptr %s, i32 %ld, i32 %ld)", resreg, tb,
              args[1], line, col);
    } else if (!strcmp(name, "stdout_write")) {
        char call[1024];
        snprintf(call, sizeof call, "call i64 @tom_b_stdout_write(ptr %s)", args[0]);
        emit_i64_call(f, call, resreg, restype);
    } else if (!strcmp(name, "abs"))
        emitf(f, "%s = call i64 @tom_b_abs(i64 %s, i32 %ld, i32 %ld)", resreg, args[0], line, col);
    else if (!strcmp(name, "sqrt") || !strcmp(name, "sin") || !strcmp(name, "cos") ||
             !strcmp(name, "log") || !strcmp(name, "exp") || !strcmp(name, "tan") ||
             !strcmp(name, "asin") || !strcmp(name, "acos") || !strcmp(name, "atan") ||
             !strcmp(name, "floor") || !strcmp(name, "ceil") || !strcmp(name, "trunc") ||
             !strcmp(name, "round"))
        emitf(f, "%s = call double @%s(double %s)", resreg, name, args[0]);
    else if (!strcmp(name, "pow") || !strcmp(name, "atan2") || !strcmp(name, "hypot"))
        emitf(f, "%s = call double @%s(double %s, double %s)", resreg, name, args[0], args[1]);
    else if (!strcmp(name, "realtime_ns"))
        emitf(f, "%s = call i64 @tom_b_realtime_ns()", resreg);
    else if (!strcmp(name, "stdin_read_line"))
        emit_sret_call(f, "@tom_b_stdin_read_line", resreg, restype, args, 0);
    else if (!strcmp(name, "parse_int"))
        emit_sret_call(f, "@tom_b_parse_int", resreg, restype, args, 1);
    else if (!strcmp(name, "parse_float"))
        emit_sret_call(f, "@tom_b_parse_float", resreg, restype, args, 1);
    else if (!strcmp(name, "read_file"))
        emit_sret_call(f, "@tom_b_read_file", resreg, restype, args, 1);
    else if (!strcmp(name, "read_file_text"))
        emit_sret_call(f, "@tom_b_read_file_text", resreg, restype, args, 1);
    else if (!strcmp(name, "string_from_bytes"))
        emit_sret_call(f, "@tom_b_string_from_bytes", resreg, restype, args, 1);
    else if (!strcmp(name, "write_file")) {
        char call[1024];
        snprintf(call, sizeof call, "call i64 @tom_b_write_file(ptr %s, ptr %s)", args[0], args[1]);
        emit_i64_call(f, call, resreg, restype);
    } else if (!strcmp(name, "write_file_text")) {
        char call[1024];
        snprintf(call, sizeof call, "call i64 @tom_b_write_file_text(ptr %s, ptr %s)", args[0],
                 args[1]);
        emit_i64_call(f, call, resreg, restype);
    } else if (!strcmp(name, "arg_count"))
        emitf(f, "%s = call i64 @tom_b_arg_count()", resreg);
    else if (!strcmp(name, "arg")) {
#ifdef TOM_LLVM_AAPCS64
        char call[1024];
        snprintf(call, sizeof call, "call %s @tom_b_arg(i64 %s)", TOM_LLVM_ARG_RET, args[0]);
        emit_coerced_call(f, call, resreg, restype, TOM_LLVM_ARG_RET);
#else
        emitf(f, "%s = call { i8, ptr } @tom_b_arg(i64 %s)", resreg, args[0]);
#endif
    }
    else if (!strcmp(name, "random_int"))
        emitf(f, "%s = call i64 @tom_b_random_int(i64 %s, i64 %s, i32 %ld, i32 %ld)", resreg,
              args[0], args[1], line, col);
    else if (!strcmp(name, "min"))
        emitf(f, "%s = call i64 @tom_b_min(i64 %s, i64 %s)", resreg, args[0], args[1]);
    else if (!strcmp(name, "max"))
        emitf(f, "%s = call i64 @tom_b_max(i64 %s, i64 %s)", resreg, args[0], args[1]);
    else if (!strcmp(name, "int_to_float"))
        emitf(f, "%s = call double @tom_b_int_to_float(i64 %s)", resreg, args[0]);
    else if (!strcmp(name, "float_to_int"))
        emitf(f, "%s = call i64 @tom_b_float_to_int(double %s, i32 %ld, i32 %ld)", resreg, args[0],
              line, col);
    else if (!strcmp(name, "int_to_uint"))
        emitf(f, "%s = call i64 @tom_b_int_to_uint(i64 %s, i32 %ld, i32 %ld)", resreg, args[0],
              line, col);
    else if (!strcmp(name, "uint_to_int"))
        emitf(f, "%s = call i64 @tom_b_uint_to_int(i64 %s, i32 %ld, i32 %ld)", resreg, args[0],
              line, col);
    else if (!strcmp(name, "int_to_byte"))
        emitf(f, "%s = call i8 @tom_b_int_to_byte(i64 %s, i32 %ld, i32 %ld)", resreg, args[0],
              line, col);
    else if (!strcmp(name, "byte_to_int"))
        emitf(f, "%s = zext i8 %s to i64", resreg, args[0]);
    else if (!strcmp(name, "float_to_string"))
        emitf(f, "%s = call ptr @tom_b_float_to_string(double %s)", resreg, args[0]);
    else if (!strcmp(name, "uint_to_string"))
        emitf(f, "%s = call ptr @tom_b_uint_to_string(i64 %s)", resreg, args[0]);
    else if (!strcmp(name, "bool_to_string")) {
        emitf(f, "%s = trunc i8 %s to i1", fn_tmp(f, tb, sizeof tb), args[0]);
        emitf(f, "%s = call ptr @tom_b_bool_to_string(i1 %s)", resreg, tb);
    } else if (!strcmp(name, "concat"))
        emitf(f, "%s = call ptr @tom_b_concat(ptr %s, ptr %s)", resreg, args[0], args[1]);
    else if (!strcmp(name, "byte_len"))
        emitf(f, "%s = call i64 @tom_b_byte_len(ptr %s)", resreg, args[0]);
    /* 1.3 (FFI-E-16/E-17) : conversions CString. */
    else if (!strcmp(name, "cstr_to_string"))
        emitf(f, "%s = call ptr @tom_b_cstr_to_string(ptr %s)", resreg, args[0]);
    else if (!strcmp(name, "str_as_cstr"))
        emitf(f, "%s = call ptr @tom_b_str_as_cstr(ptr %s)", resreg, args[0]);
    else if (!strcmp(name, "bit_and"))
        emitf(f, "%s = call i64 @tom_b_bit_and(i64 %s, i64 %s)", resreg, args[0], args[1]);
    else if (!strcmp(name, "bit_or"))
        emitf(f, "%s = call i64 @tom_b_bit_or(i64 %s, i64 %s)", resreg, args[0], args[1]);
    else if (!strcmp(name, "bit_xor"))
        emitf(f, "%s = call i64 @tom_b_bit_xor(i64 %s, i64 %s)", resreg, args[0], args[1]);
    else if (!strcmp(name, "bit_not"))
        emitf(f, "%s = call i64 @tom_b_bit_not(i64 %s)", resreg, args[0]);
    else if (!strcmp(name, "shl"))
        emitf(f, "%s = call i64 @tom_b_shl(i64 %s, i64 %s, i32 %ld, i32 %ld)", resreg, args[0],
              args[1], line, col);
    else if (!strcmp(name, "shr"))
        emitf(f, "%s = call i64 @tom_b_shr(i64 %s, i64 %s, i32 %ld, i32 %ld)", resreg, args[0],
              args[1], line, col);
    else if (!strcmp(name, "array_new")) {
        TType *elem = restype->a;
        char rcb[1200], lcb[1200];
        arr_cb_ref(g, elem, false, rcb, sizeof rcb);
        arr_cb_ref(g, elem, true, lcb, sizeof lcb);
        emitf(f, "%s = call ptr @tom_arr_new(i64 0, i64 %ld, ptr %s, ptr %s)", resreg,
              type_size(g, elem), rcb, lcb);
    } else if (!strcmp(name, "array_len"))
        emitf(f, "%s = call i64 @tom_arr_len(ptr %s)", resreg, args[0]);
    else if (!strcmp(name, "array_push")) {
        TType *elem = argtypes[1];
        char elt[1024];
        llvm_ty_str(g, elem, elt, sizeof elt);
        emitf(f, "%s = alloca %s", fn_tmp(f, tb, sizeof tb), elt);
        emitf(f, "store %s %s, ptr %s", elt, args[1], tb);
        emitf(f, "%s = call ptr @%s(ptr %s, ptr %s)", resreg,
              f->push_owned ? "tom_arr_push_owned" : "tom_arr_push", args[0], tb);
    } else if (!strcmp(name, "string_bytes"))
        emitf(f, "%s = call ptr @tom_b_string_bytes(ptr %s)", resreg, args[0]);
    else if (!strcmp(name, "byte_at"))
        emitf(f, "%s = call i64 @tom_b_byte_at(ptr %s, i64 %s, i32 %ld, i32 %ld)", resreg, args[0],
              args[1], line, col);
    else if (!strcmp(name, "monotonic_ns"))
        emitf(f, "%s = call i64 @tom_b_monotonic_ns()", resreg);
    /* 1.4 ([prelude_1_4]) : primitives système de fichiers. Les Bool
     * du runtime sont des « bool » C, abaissés par clang en i1, d'où
     * l'extension vers le i8 des Bool TOM. */
    else if (!strcmp(name, "path_exists")) {
        emitf(f, "%s = call i1 @tom_b_path_exists(ptr %s)", fn_tmp(f, tb, sizeof tb), args[0]);
        emitf(f, "%s = zext i1 %s to i8", resreg, tb);
    } else if (!strcmp(name, "path_is_dir")) {
        emitf(f, "%s = call i1 @tom_b_path_is_dir(ptr %s)", fn_tmp(f, tb, sizeof tb), args[0]);
        emitf(f, "%s = zext i1 %s to i8", resreg, tb);
    } else if (!strcmp(name, "list_dir"))
        emit_sret_call(f, "@tom_b_list_dir", resreg, restype, args, 1);
    else if (!strcmp(name, "create_dir")) {
        char call[1024];
        snprintf(call, sizeof call, "call i64 @tom_b_create_dir(ptr %s)", args[0]);
        emit_i64_call(f, call, resreg, restype);
    } else if (!strcmp(name, "remove_file")) {
        char call[1024];
        snprintf(call, sizeof call, "call i64 @tom_b_remove_file(ptr %s)", args[0]);
        emit_i64_call(f, call, resreg, restype);
    } else if (!strcmp(name, "remove_dir")) {
        char call[1024];
        snprintf(call, sizeof call, "call i64 @tom_b_remove_dir(ptr %s)", args[0]);
        emit_i64_call(f, call, resreg, restype);
    }
    else {
        /* Tout autre builtin est hors périmètre : échec explicite
         * (TOM-BUILD-004 côté pilote), jamais de contournement. */
        g->failed = true;
    }
    (void)tb2;
}

/* ------------------------------------------------------------------ */
/* Traduction d'une fonction                                           */

/* Découpe une liste de registres « %a, %b » (sans les délimiteurs). */
static size_t parse_reg_list(const char *s, char **regs, size_t cap) {
    const char *starts[64];
    size_t lens[64];
    size_t n = 0;
    size_t slen = 0;
    if (s) {
        /* Le suffixe « : Type » éventuel ne fait pas partie des registres. */
        const char *sep = strstr(s, " : ");
        slen = sep ? (size_t)(sep - s) : strlen(s);
    }
    if (s && *s) n = split_top(s, slen, starts, lens, cap);
    for (size_t i = 0; i < n && i < cap; i++) {
        const char *p = starts[i];
        size_t l = lens[i];
        while (l && *p == ' ') { p++; l--; }
        while (l && p[l - 1] == ' ') l--;
        regs[i] = xstrndup(p, l);
    }
    return n;
}

/* Position de la parenthèse fermante correspondant à celle en open. */
static const char *match_paren(const char *open) {
    int depth = 0;
    for (const char *q = open; *q; q++) {
        if (*q == '(') depth++;
        else if (*q == ')') {
            depth--;
            if (depth == 0) return q;
        }
    }
    return NULL;
}

/* Type résultat après « : » suivant le caractère fermant donné. */
static TType *type_after(const char *close) {
    const char *colon = strstr(close, ": ");
    if (!colon) return NULL;
    bool ok = true;
    TType *t = parse_type_str(colon + 2, &ok);
    return ok ? t : NULL;
}

/* ------------------------------------------------------------------ */
/* Patron accumulateur « place = array_push(place, e) » (1.1.2)        */
/*                                                                     */
/* Point 7 de l'audit TOM-LAB : le backend C11 reconnaît ce patron     */
/* dans gen_assign (codegen.c) et émet tom_arr_push_owned sur la       */
/* place elle-même — croissance en place amortie O(1) quand la place   */
/* est propriétaire unique, copie + libération de la référence         */
/* transférée sinon. Le backend LLVM traduit l'IR instruction par      */
/* instruction et l'IR ne porte aucune information de transfert de     */
/* propriété ; mais la forme abaissée par ir_assign est entièrement    */
/* reconnaissable dans un bloc, car l'IR y est le miroir du C11 :      */
/*                                                                     */
/*   %old = load %sN / get.field …   (ancienne valeur de la place)     */
/*   %a0  = load %sN / get.field …   (même chemin, pour l'appel)       */
/*   retain %a0 …                    (référence du temporaire)         */
/*   %r = call @builtin.array_push(%a0, %e)                            */
/*   release %a0 / release %e        (audit 1.2 : releases des         */
/*                                    temporaires d'argument builtin,  */
/*                                    intercalés depuis le correctif   */
/*                                    de ir_call — voir                */
/*                                    detect_push_pattern)             */
/*   store / cascade set.field … %r  (écriture du résultat)            */
/*   release %old                    (libération de l'ancienne valeur) */
/*                                                                     */
/* Quand cette forme exacte est vérifiée (même emplacement racine,     */
/* mêmes indices de champs, mêmes types, aucune autre utilisation      */
/* des registres des deux chaînes, aucune réécriture de la place       */
/* entre les deux lectures), l'appel est émis par                      */
/* tom_arr_push_owned, et le retain du temporaire d'argument comme     */
/* le release de l'ancienne valeur sont supprimés : la référence       */
/* consommée par la variante owned est exactement celle de la place,   */
/* comme dans le backend C11. Tout écart de forme laisse l'émission    */
/* copiante inchangée (repli sûr : c'est un choix de performance,      */
/* jamais de sémantique). Les places à étapes d'index sont exclues,    */
/* comme en C11 (member_only) ; le patron doit tenir dans un seul      */
/* bloc IR : si l'évaluation de e branche, l'appel tombe dans un       */
/* autre bloc que les lectures et le patron n'est pas reconnu.         */

typedef struct {
    char *reg;     /* registre du maillon */
    char *type;    /* texte du type produit par le maillon */
    char *idx;     /* étape get.field : indice ; NULL pour la racine */
    char *slot;    /* racine seulement : emplacement chargé (%sN) */
    size_t def;    /* indice de l'instruction de définition */
    size_t retain; /* chaîne d'argument : instruction retain, ou -1 */
} PushLink;

static void push_links_free(PushLink *links, size_t n) {
    for (size_t i = 0; i < n; i++) {
        free(links[i].reg);
        free(links[i].type);
        free(links[i].idx);
        free(links[i].slot);
    }
}

/* Vrai si line est une définition « %lhs = rhs ». */
static bool line_def(const char *line, char *lhs, size_t cap, const char **rhs) {
    if (line[0] != '%') return false;
    const char *eq = strstr(line, " = ");
    if (!eq) return false;
    size_t l = (size_t)(eq - line);
    if (l == 0 || l >= cap) return false;
    memcpy(lhs, line, l);
    lhs[l] = '\0';
    if (strchr(lhs, ' ') || strchr(lhs, ',')) return false;
    *rhs = eq + 3;
    return true;
}

/* Occurrence d'un registre comme jeton entier (les registres sont
 * « %<lettre><chiffres> » : « %t1 » ne doit pas matcher « %t17 »). */
static bool reg_token_in(const char *line, const char *reg) {
    size_t rl = strlen(reg);
    if (rl == 0) return false;
    for (const char *p = line; (p = strstr(p, reg)) != NULL; p++) {
        char after = p[rl];
        bool before_ok =
            p == line || !(isalnum((unsigned char)p[-1]) || p[-1] == '%' || p[-1] == '_');
        if (before_ok && !(after >= '0' && after <= '9')) return true;
    }
    return false;
}

/* Vrai si reg n'apparaît, dans tout le bloc, qu'aux instructions
 * listées dans allowed. */
static bool reg_only_in(char **lines, size_t n, const char *reg, const size_t *allowed,
                        size_t na) {
    for (size_t q = 0; q < n; q++) {
        if (!reg_token_in(lines[q], reg)) continue;
        bool ok = false;
        for (size_t a = 0; a < na; a++)
            if (allowed[a] == q) ok = true;
        if (!ok) return false;
    }
    return true;
}

/* Remonte la chaîne d'accès produisant le registre leaf : suite de
 * get.field terminée par un load d'emplacement, entièrement définie
 * avant l'instruction before du bloc. Rend les maillons dans l'ordre
 * racine → feuille ; *pn reçoit le nombre de maillons remplis (y
 * compris en cas d'échec, pour libération par l'appelant). */
static bool trace_push_chain(char **lines, size_t before, const char *leaf, PushLink *links,
                             size_t *pn) {
    size_t cnt = 0;
    char *cur = xstrdup(leaf);
    size_t bound = before;
    *pn = 0;
    for (;;) {
        if (cnt >= 32) {
            free(cur);
            *pn = cnt;
            return false;
        }
        PushLink *lk = &links[cnt];
        memset(lk, 0, sizeof *lk);
        lk->retain = (size_t)-1;
        lk->reg = cur;
        *pn = cnt + 1;
        /* Définition unique (SSA) de cur, la plus proche sous bound. */
        const char *rhs = NULL;
        size_t di = (size_t)-1;
        for (size_t k = bound; k-- > 0;) {
            char lbuf[64];
            const char *r = NULL;
            if (line_def(lines[k], lbuf, sizeof lbuf, &r) && !strcmp(lbuf, cur)) {
                di = k;
                rhs = r;
                break;
            }
        }
        if (di == (size_t)-1) return false;
        lk->def = di;
        if (!strncmp(rhs, "load ", 5)) {
            const char *p = rhs + 5;
            const char *sp = strchr(p, ' ');
            const char *ty = strstr(rhs, " : ");
            if (!sp || sp == p || !ty) return false;
            lk->slot = xstrndup(p, (size_t)(sp - p));
            lk->type = xstrdup(ty + 3);
            /* Inverse en ordre racine → feuille. */
            for (size_t a = 0, b = cnt; a < b; a++, b--) {
                PushLink tmp = links[a];
                links[a] = links[b];
                links[b] = tmp;
            }
            return true;
        }
        if (!strncmp(rhs, "get.field ", 10)) {
            char *tmp = xstrdup(rhs + 10);
            char *colon = strstr(tmp, " : ");
            if (!colon) {
                free(tmp);
                return false;
            }
            *colon = '\0';
            char *regs[4];
            size_t nr = parse_reg_list(tmp, regs, 4);
            if (nr != 2) {
                for (size_t q = 0; q < nr; q++) free(regs[q]);
                free(tmp);
                return false;
            }
            const char *ty = strstr(rhs, " : ");
            lk->type = xstrdup(ty + 3);
            lk->idx = xstrdup(regs[1]);
            char *prev = xstrdup(regs[0]);
            for (size_t q = 0; q < nr; q++) free(regs[q]);
            free(tmp);
            cnt++;
            cur = prev;
            bound = di;
            continue;
        }
        return false;
    }
}

/* Vérifie la cascade d'écriture produite par ir_write_path pour la
 * chaîne links (racine → feuille) rangeant resreg à partir de
 * l'instruction pos : store simple (racine seule) ou set.field, avec
 * dépliage par emplacements temporaires pour les chaînes profondes.
 * En sortie : *rel = indice du « release %old » qui suit la cascade,
 * *oldreg = registre libéré, *wline = instruction qui range resreg. */
static bool verify_write_cascade(char **lines, size_t n, size_t pos, const PushLink *links,
                                 size_t nl, const char *resreg, size_t *rel, char **oldreg,
                                 size_t *wline) {
    size_t na = nl - 1; /* nombre d'étapes get.field */
    const char *slot = links[0].slot;
    char *temps[32];
    size_t ntemps = 0;
    bool ok = false;
    if (na == 0) {
        char *regs[4];
        size_t nr = 0;
        if (pos < n && !strncmp(lines[pos], "store ", 6)) {
            nr = parse_reg_list(lines[pos] + 6, regs, 4);
            ok = nr == 2 && !strcmp(regs[0], slot) && !strcmp(regs[1], resreg);
        }
        for (size_t q = 0; q < nr; q++) free(regs[q]);
        if (!ok) goto done;
        *wline = pos;
        pos++;
    } else {
        const char *cur_slot = slot;
        for (size_t i = 0; i + 1 < na; i++) {
            char expect[1200];
            char lbuf[64];
            const char *rhs = NULL;
            if (pos >= n || !line_def(lines[pos], lbuf, sizeof lbuf, &rhs)) goto done;
            snprintf(expect, sizeof expect, "load %s : %s", cur_slot, links[i].type);
            if (strcmp(rhs, expect)) goto done;
            char *lw = xstrdup(lbuf);
            pos++;
            bool match = pos < n && line_def(lines[pos], lbuf, sizeof lbuf, &rhs);
            if (match) {
                snprintf(expect, sizeof expect, "get.field %s, %s : %s", lw, links[i + 1].idx,
                         links[i + 1].type);
                match = !strcmp(rhs, expect);
            }
            free(lw);
            if (!match) goto done;
            char *lf = xstrdup(lbuf);
            pos++;
            char *regs[4];
            size_t nr = 0;
            bool sok = false;
            if (pos < n && !strncmp(lines[pos], "store ", 6)) {
                nr = parse_reg_list(lines[pos] + 6, regs, 4);
                sok = nr == 2 && !strcmp(regs[1], lf);
            }
            free(lf);
            if (sok && !strcmp(regs[0], slot)) sok = false;
            for (size_t q = 0; sok && q < ntemps; q++)
                if (!strcmp(regs[0], temps[q])) sok = false;
            if (sok) temps[ntemps++] = xstrdup(regs[0]);
            for (size_t q = 0; q < nr; q++) free(regs[q]);
            if (!sok) goto done;
            cur_slot = temps[ntemps - 1];
            pos++;
        }
        {
            char *regs[8];
            size_t nr = 0;
            if (pos < n && !strncmp(lines[pos], "set.field ", 10)) {
                nr = parse_reg_list(lines[pos] + 10, regs, 8);
                ok = nr == 3 && !strcmp(regs[0], cur_slot) && !strcmp(regs[1], links[na].idx) &&
                     !strcmp(regs[2], resreg);
            }
            for (size_t q = 0; q < nr; q++) free(regs[q]);
            if (!ok) goto done;
            *wline = pos;
            pos++;
        }
        for (size_t i = na - 1; i-- > 0;) {
            char expect[1200];
            char lbuf[64];
            const char *rhs = NULL;
            if (pos >= n || !line_def(lines[pos], lbuf, sizeof lbuf, &rhs)) goto done;
            snprintf(expect, sizeof expect, "load %s : %s", temps[i], links[i + 1].type);
            if (strcmp(rhs, expect)) goto done;
            char *lb = xstrdup(lbuf);
            pos++;
            const char *prev_slot = i == 0 ? slot : temps[i - 1];
            char *regs[8];
            size_t nr = 0;
            ok = false;
            if (pos < n && !strncmp(lines[pos], "set.field ", 10)) {
                nr = parse_reg_list(lines[pos] + 10, regs, 8);
                ok = nr == 3 && !strcmp(regs[0], prev_slot) &&
                     !strcmp(regs[1], links[i + 1].idx) && !strcmp(regs[2], lb);
            }
            free(lb);
            for (size_t q = 0; q < nr; q++) free(regs[q]);
            if (!ok) goto done;
            pos++;
        }
        ok = true;
    }
    /* Libération de l'ancienne valeur, juste après la cascade. */
    ok = false;
    if (pos < n && !strncmp(lines[pos], "release ", 8)) {
        const char *p = lines[pos] + 8;
        const char *sp = strchr(p, ' ');
        const char *ty = strstr(lines[pos], " : ");
        if (sp && sp > p && ty && !strcmp(ty + 3, links[nl - 1].type)) {
            *oldreg = xstrndup(p, (size_t)(sp - p));
            *rel = pos;
            ok = true;
        }
    }
done:
    for (size_t q = 0; q < ntemps; q++) free(temps[q]);
    return ok;
}

/* Tente de reconnaître le patron à l'instruction j (appel array_push)
 * du bloc ; en cas de succès, marque owned[j], les retain de la
 * chaîne d'argument et le release de l'ancienne valeur dans skip
 * (indices du bloc décalés de boff). */
static void detect_push_pattern(char **lines, size_t n, size_t j, size_t boff, bool *owned,
                                bool *skip) {
    char lhs[64];
    const char *rhs = NULL;
    if (!line_def(lines[j], lhs, sizeof lhs, &rhs)) return;
    if (strncmp(rhs, "call @builtin.array_push(", 25)) return;
    const char *lp = strchr(rhs, '(');
    const char *rp = lp ? match_paren(lp) : NULL;
    if (!lp || !rp) return;
    TType *rt = type_after(rp);
    if (!rt || rt->kind != TK_ARRAY) return;
    char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
    char *regs[4];
    size_t nr = parse_reg_list(argstr, regs, 4);
    free(argstr);
    if (nr != 2) {
        for (size_t q = 0; q < nr; q++) free(regs[q]);
        return;
    }
    char *a0 = regs[0];
    char *elem = regs[1];
    PushLink alinks[32], olinks[32];
    size_t na = 0, no = 0;
    size_t rel = (size_t)-1, wline = (size_t)-1;
    char *oldreg = NULL;
    if (!strcmp(a0, elem)) goto done;
    if (!trace_push_chain(lines, j, a0, alinks, &na)) goto done;
    if (strcmp(alinks[na - 1].type, rt->text)) goto done;
    /* Audit 1.2 (émetteur IR, ir_call) : un appel builtin est suivi
     * du release de ses temporaires d'argument. Pour array_push, ces
     * releases (« release %a0 », puis « release %elem » si l'élément
     * est à compteur) s'intercalent entre l'appel et la cascade
     * d'écriture : ils font partie du patron, à condition de ne
     * porter que sur les deux registres d'argument, et sont
     * supprimés comme le retain de l'argument — la variante owned
     * consomme exactement ces références (sans suppression, le
     * patron n'était plus reconnu et chaque poussée copiait le
     * tableau entier : régression de performance majeure du backend
     * LLVM, mesurée sur benches/a_push). */
    size_t postrel[2];
    size_t npostrel = 0;
    size_t postrel_a0 = (size_t)-1;
    size_t pos = j + 1;
    while (pos < n && npostrel < 2) {
        if (strncmp(lines[pos], "release ", 8)) break;
        const char *p = lines[pos] + 8;
        const char *sp = strchr(p, ' ');
        if (!sp || sp == p) break;
        char *rreg = xstrndup(p, (size_t)(sp - p));
        bool is_a0 = !strcmp(rreg, a0);
        bool is_elem = !strcmp(rreg, elem);
        free(rreg);
        if (!is_a0 && !is_elem) break;
        if (is_a0) {
            if (postrel_a0 != (size_t)-1) break;
            postrel_a0 = pos;
        }
        postrel[npostrel++] = pos++;
    }
    if (!verify_write_cascade(lines, n, pos, alinks, na, lhs, &rel, &oldreg, &wline))
        goto done;
    if (!trace_push_chain(lines, j, oldreg, olinks, &no)) goto done;
    if (no != na) goto done;
    if (strcmp(olinks[0].slot, alinks[0].slot)) goto done;
    if (strcmp(olinks[0].type, alinks[0].type)) goto done;
    for (size_t i = 1; i < na; i++)
        if (strcmp(olinks[i].idx, alinks[i].idx) || strcmp(olinks[i].type, alinks[i].type))
            goto done;
    /* La chaîne de l'ancienne valeur est entièrement émise avant
     * celle de l'argument (ir_assign : descente, puis valeur). */
    if (!(olinks[na - 1].def < alinks[0].def)) goto done;
    /* Retain de chaque maillon de la chaîne d'argument : exactement
     * une instruction « retain %reg : type », après sa définition et
     * avant la définition du maillon suivant (ou l'appel). */
    for (size_t i = 0; i < na; i++) {
        char expect[1200];
        snprintf(expect, sizeof expect, "retain %s : %s", alinks[i].reg, alinks[i].type);
        size_t limit = i + 1 < na ? alinks[i + 1].def : j;
        size_t found = (size_t)-1;
        for (size_t k = alinks[i].def + 1; k < limit; k++)
            if (!strcmp(lines[k], expect)) {
                if (found != (size_t)-1) goto done;
                found = k;
            }
        if (found == (size_t)-1) goto done;
        alinks[i].retain = found;
    }
    /* Aucune réécriture de la place entre la lecture de l'ancienne
     * valeur et l'appel. */
    for (size_t k = olinks[0].def + 1; k < j; k++) {
        const char *ln = lines[k];
        size_t off;
        if (!strncmp(ln, "store ", 6)) off = 6;
        else if (!strncmp(ln, "detach ", 7)) off = 7;
        else if (!strncmp(ln, "set.field ", 10) || !strncmp(ln, "set.index ", 10)) off = 10;
        else continue;
        char *r2[8];
        size_t m = parse_reg_list(ln + off, r2, 8);
        bool bad = m >= 1 && !strcmp(r2[0], alinks[0].slot);
        for (size_t q = 0; q < m; q++) free(r2[q]);
        if (bad) goto done;
    }
    /* Utilisations exactes des registres des deux chaînes et du
     * résultat : toute apparition hors des instructions attendues
     * invalide le patron. */
    for (size_t i = 0; i < na; i++) {
        size_t allowed[4] = {alinks[i].def, alinks[i].retain,
                             i + 1 < na ? alinks[i + 1].def : j, (size_t)-1};
        size_t nallowed = 3;
        /* Le release post-appel de l'argument (audit 1.2) est un
         * usage légitime du maillon feuille (a0). */
        if (i + 1 == na && postrel_a0 != (size_t)-1) allowed[nallowed++] = postrel_a0;
        if (!reg_only_in(lines, n, alinks[i].reg, allowed, nallowed)) goto done;
    }
    for (size_t i = 0; i < no; i++) {
        size_t allowed[2] = {olinks[i].def, i + 1 < no ? olinks[i + 1].def : rel};
        if (!reg_only_in(lines, n, olinks[i].reg, allowed, 2)) goto done;
    }
    {
        size_t allowed[2] = {j, wline};
        if (!reg_only_in(lines, n, lhs, allowed, 2)) goto done;
    }
    /* Conflit avec un patron déjà marqué sur ces instructions. */
    if (owned[boff + j] || skip[boff + rel]) goto done;
    for (size_t i = 0; i < na; i++)
        if (skip[boff + alinks[i].retain]) goto done;
    for (size_t q = 0; q < npostrel; q++)
        if (skip[boff + postrel[q]]) goto done;
    owned[boff + j] = true;
    for (size_t i = 0; i < na; i++) skip[boff + alinks[i].retain] = true;
    for (size_t q = 0; q < npostrel; q++) skip[boff + postrel[q]] = true;
    skip[boff + rel] = true;
done:
    free(oldreg);
    push_links_free(alinks, na);
    push_links_free(olinks, no);
    free(a0);
    free(elem);
}

/* Pré-passe de translate_func : reconnaît le patron accumulateur
 * dans chaque bloc et remplit owned/skip (indices globaux via boff). */
static void scan_push_patterns(const TomIrFunc *src, const size_t *boff, bool *owned,
                               bool *skip) {
    for (size_t b = 0; b < src->nblocks; b++) {
        const TomIrBlock *blk = &src->blocks[b];
        size_t n = blk->count;
        if (n == 0) continue;
        char **lines = calloc(n, sizeof *lines);
        if (!lines) exit(70);
        for (size_t j = 0; j < n; j++) {
            lines[j] = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_pos(lines[j], &pl, &pc);
        }
        for (size_t j = 0; j < n; j++)
            if (strstr(lines[j], "call @builtin.array_push("))
                detect_push_pattern(lines, n, j, boff[b], owned, skip);
        for (size_t j = 0; j < n; j++) free(lines[j]);
        free(lines);
    }
}

/* ------------------------------------------------------------------ */
/* Patron « constructeurs » : comptabilité des références des        */
/* make.struct / make.variant / make.array (2.0, correctif porté     */
/* du backend natif — même défaut, même correction).                 */
/*                                                                     */
/* Le frontal émet, pour un littéral de struct/variante :              */
/*     %t = make.struct @T(%a, %b) : T                                 */
/*     retain %t : T                                                   */
/* et pour un littéral de tableau :                                    */
/*     %t = make.array [%a, %b] : Array[E]                             */
/*     retain %a : E                                                   */
/*     retain %b : E                                                   */
/* Les références des opérandes sont CONSOMMÉES par la construction    */
/* (elles deviennent celles des champs / éléments) ; le retain qui     */
/* suit crée la référence du résultat (struct/variante) ou celle de    */
/* chaque élément (tableau). Le backend C11, qui produit le même      */
/* effet depuis l'AST, émet dans l'ordre : copies, retain du           */
/* résultat, release de chaque opérande. Sans ces releases, chaque     */
/* construction laisse une référence orpheline sur chaque opérande     */
/* à compteur — fuite proportionnelle au nombre de constructions,      */
/* invisible sur les programmes courts mais explosive sur un           */
/* programme long qui construit des structs en boucle (le              */
/* compilateur lui-même ; mesuré à l'étape 3 du chantier TOM 2.0 :    */
/* sonde à 1 538 Mio côté natif avant correction, même défaut ici).    */
/*                                                                     */
/* Cette pré-passe reconnaît le groupe et le marque : ctor[i] pour     */
/* l'instruction de construction (sa traduction émettra copies,        */
/* retain du résultat, releases des opérandes — ou, pour un            */
/* tableau, retain+release de chaque élément) et skip[] pour les      */
/* retains absorbés. Si le groupe n'a pas exactement la forme          */
/* attendue (retain du résultat absent, éléments non couverts), ou     */
/* s'il chevauche un marquage du patron accumulateur (owned/skip       */
/* déjà posés sur une de ses instructions), rien n'est marqué : la     */
/* traduction littérale historique s'applique. Les structs             */
/* « extern » (boîtes FFI) et opaques sont exclus : leur convention    */
/* de propriété est celle du FFI. */

/* Extrait chaque jeton « %nom » du segment (miroir de
 * parse_names_dyn du backend natif). */
static int parse_names_dyn(char *seg, char ***out) {
    int n = 0, cap = 0;
    char **arr = NULL;
    for (char *p = seg; *p; p++) {
        if (*p != '%') continue;
        char *start = p;
        p++;
        while (isalnum((unsigned char)*p) || *p == '_') p++;
        if (n == cap) {
            cap = cap ? cap * 2 : 8;
            arr = realloc(arr, (size_t)cap * sizeof *arr);
            if (!arr) exit(70);
        }
        arr[n++] = xstrndup(start, (size_t)(p - start));
        if (!*p) break; /* nom en fin de segment : ne jamais lire
                         * au-delà du '\0'. */
        p--;
    }
    *out = arr;
    return n;
}

static bool line_is_retain_of(const char *line, const char *lhs) {
    if (strncmp(line, "retain ", 7)) return false;
    size_t n = strlen(lhs);
    return !strncmp(line + 7, lhs, n) && !strncmp(line + 7 + n, " : ", 3);
}

static void scan_ctor_patterns(Gen *g, const TomIrFunc *src, const size_t *boff,
                               const bool *owned, bool *skip, bool *ctor) {
    for (size_t b = 0; b < src->nblocks; b++) {
        const TomIrBlock *blk = &src->blocks[b];
        size_t n = blk->count;
        if (n == 0) continue;
        char **lines = calloc(n, sizeof *lines);
        if (!lines) exit(70);
        for (size_t j = 0; j < n; j++) {
            lines[j] = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_pos(lines[j], &pl, &pc);
        }
        for (size_t j = 0; j < n; j++) {
            char *eq = strstr(lines[j], " = ");
            if (!eq || lines[j][0] != '%') continue;
            char *lhs = xstrndup(lines[j], (size_t)(eq - lines[j]));
            if (strstr(lines[j], " = make.array [")) {
                /* Éléments entre le premier '[' et le ']' de même
                 * niveau ; le groupe est reconnu si les nels
                 * instructions suivantes sont exactement les
                 * retains des éléments (chacun une fois). */
                const char *lb = strchr(lines[j], '[');
                const char *rb = NULL;
                if (lb) {
                    int depth = 1;
                    for (const char *p = lb + 1; *p; p++) {
                        if (*p == '[') depth++;
                        else if (*p == ']' && --depth == 0) { rb = p; break; }
                    }
                }
                char *lst = rb ? xstrndup(lb + 1, (size_t)(rb - (lb + 1))) : NULL;
                char **els = NULL;
                int nels = (lst && lst[0]) ? parse_names_dyn(lst, &els) : 0;
                bool ok = nels >= 1 && j + (size_t)nels < n;
                for (int e = 0; ok && e < nels; e++) {
                    bool vu = false;
                    for (int e2 = 0; e2 < nels; e2++)
                        if (line_is_retain_of(lines[j + 1 + (size_t)e2], els[e])) {
                            vu = true;
                            break;
                        }
                    if (!vu) ok = false;
                }
                /* Chevauchement avec le patron accumulateur :
                 * repli littéral. */
                if (ok && (owned[boff[b] + j] || skip[boff[b] + j])) ok = false;
                for (int e = 0; ok && e < nels; e++)
                    if (owned[boff[b] + j + 1 + (size_t)e] ||
                        skip[boff[b] + j + 1 + (size_t)e])
                        ok = false;
                if (ok) {
                    ctor[boff[b] + j] = true;
                    for (int e = 0; e < nels; e++) skip[boff[b] + j + 1 + (size_t)e] = true;
                }
                free(lst);
                for (int e = 0; e < nels; e++) free(els[e]);
                free(els);
            } else if (strstr(lines[j], " = make.struct @") ||
                       strstr(lines[j], " = make.variant ")) {
                /* Type du résultat après le dernier « : ». */
                const char *sep = NULL;
                for (const char *q = lines[j]; (q = strstr(q, " : ")) != NULL; q++)
                    sep = q;
                bool tok = true;
                TType *ty = sep ? parse_type_str(sep + 3, &tok) : NULL;
                bool exclu = !ty || !tok;
                if (ty && ty->kind == TK_USER) {
                    int di = resolve_decl(g, ty);
                    if (di < 0 || g->decls[di].is_extern_struct ||
                        g->decls[di].is_opaque)
                        exclu = true;
                }
                /* Nombre d'opérandes : liste entre parenthèses. */
                const char *lp = NULL;
                if (strstr(lines[j], " = make.variant ")) {
                    const char *gt = strstr(lines[j], ">, ");
                    lp = gt ? strchr(gt, '(') : NULL;
                } else {
                    lp = strchr(lines[j], '(');
                }
                const char *rp = lp ? match_paren(lp) : NULL;
                char *argstr = rp ? xstrndup(lp + 1, (size_t)(rp - (lp + 1))) : NULL;
                char **args = NULL;
                int nargs = (argstr && argstr[0]) ? parse_names_dyn(argstr, &args) : 0;
                if (!exclu && nargs >= 1 && j + 1 < n &&
                    line_is_retain_of(lines[j + 1], lhs) &&
                    !owned[boff[b] + j] && !skip[boff[b] + j] &&
                    !owned[boff[b] + j + 1] && !skip[boff[b] + j + 1]) {
                    ctor[boff[b] + j] = true;
                    skip[boff[b] + j + 1] = true;
                }
                free(argstr);
                for (int e = 0; e < nargs; e++) free(args[e]);
                free(args);
            }
            free(lhs);
        }
        for (size_t j = 0; j < n; j++) free(lines[j]);
        free(lines);
    }
}

static void translate_func(Gen *g, const TomIrFunc *src, FuncInfo *fi) {
    Str *out = &g->funcs;
    Fn f;
    fn_init(&f, g, out);
    /* 1.2 (point 6a) : hoisting des alloca de temporaires dans le
     * bloc d'entrée — voir le champ hoist de Fn. entry_pos reçoit
     * l'offset, dans out, juste après l'étiquette du premier bloc. */
    Str hoist;
    str_init(&hoist);
    f.hoist = &hoist;
    size_t entry_pos = 0;
    char rlt[1024];
    llvm_ty_str(g, fi->ret, rlt, sizeof rlt);
    /* En-tête LLVM. */
    Str hdr;
    str_init(&hdr);
    str_addf(&hdr, "define %s @%s(", rlt, fi->name);
    for (size_t i = 0; i < fi->nparams; i++) {
        char lt[1024];
        llvm_ty_str(g, fi->ptypes[i], lt, sizeof lt);
        str_addf(&hdr, "%s%s %s", i ? ", " : "", lt, fi->pnames[i]);
        fn_reg(&f, fi->pnames[i], fi->ptypes[i]);
    }
    str_add(&hdr, ") {\n");
    str_add(out, hdr.buf);
    str_free(&hdr);

    /* Registres auxiliaires : get.tag, constantes, eq. */
    RegInfos tags = {0}, consts = {0}, eqs = {0};
    size_t nb = src->nblocks;
    for (size_t b = 0; b < nb; b++) {
        const TomIrBlock *blk = &src->blocks[b];
        for (size_t j = 0; j < blk->count; j++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_pos(line, &pl, &pc);
            char *eq = strstr(line, " = ");
            if (eq && line[0] == '%') {
                char *lhs = xstrndup(line, (size_t)(strchr(line, ' ') - line));
                char *rhs = eq + 3;
                if (!strncmp(rhs, "get.tag ", 8)) {
                    char *v = xstrndup(rhs + 8, strcspn(rhs + 8, " "));
                    reginfo_add(&tags, lhs, v, NULL, 0);
                    free(v);
                } else if (!strncmp(rhs, "const ", 6)) {
                    const char *sep = strrchr(rhs, ':');
                    if (sep && sep > rhs + 6) {
                        char *lit = xstrndup(rhs + 6, (size_t)(sep - (rhs + 6) - 1));
                        char *endp = NULL;
                        long v = strtol(lit, &endp, 10);
                        if (endp && *endp == '\0') reginfo_add(&consts, lhs, NULL, NULL, v);
                        free(lit);
                    }
                } else if (!strncmp(rhs, "eq ", 3)) {
                    char *args = xstrdup(rhs + 3);
                    char *colon = strstr(args, " : ");
                    if (colon) *colon = '\0';
                    char *regs[4];
                    size_t nr = parse_reg_list(args, regs, 4);
                    if (nr == 2) reginfo_add(&eqs, lhs, regs[0], regs[1], 0);
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(args);
                }
                free(lhs);
            }
            free(line);
        }
    }

    /* Faits de variant d'entrée par bloc (itération jusqu'à stabilité). */
    FactSet *entry = calloc(nb ? nb : 1, sizeof *entry);
    if (!entry) exit(70);
    /* Prédécesseurs : pour chaque bloc, liste des (bloc, type d'arête,
     * condition) — recalculée à chaque passe depuis les terminateurs. */
    for (int iter = 0; iter < 200; iter++) {
        bool changed = false;
        for (size_t b = 1; b < nb; b++) {
            FactSet inter = {0};
            bool have = false;
            for (size_t p = 0; p < nb; p++) {
                const TomIrBlock *pb = &src->blocks[p];
                if (pb->count == 0) continue;
                char *term = xstrdup(pb->instrs[pb->count - 1].text);
                long pl, pc;
                strip_pos(term, &pl, &pc);
                /* Arêtes de p vers b, avec fait éventuel. */
                struct {
                    bool edge;
                    bool has_fact;
                    char vreg[64];
                    long variant;
                } edges[2];
                memset(edges, 0, sizeof edges);
                if (!strncmp(term, "br -> ", 6)) {
                    edges[0].edge = !strcmp(term + 6, src->blocks[b].label);
                } else if (!strncmp(term, "cbr ", 4)) {
                    char *arrow = strstr(term, " -> ");
                    if (arrow) {
                        char cond[64];
                        size_t cl = (size_t)(arrow - (term + 4));
                        if (cl >= sizeof cond) cl = sizeof cond - 1;
                        memcpy(cond, term + 4, cl);
                        cond[cl] = '\0';
                        char *lst = xstrdup(arrow + 4);
                        char *regs[4];
                        size_t nr = parse_reg_list(lst, regs, 4);
                        if (nr == 2) {
                            edges[0].edge = !strcmp(regs[0], src->blocks[b].label);
                            edges[1].edge = !strcmp(regs[1], src->blocks[b].label);
                            /* Fait de la branche vraie : cond = eq(tag(v), k) */
                            RegInfo *ei = reginfo_find(&eqs, cond);
                            if (ei) {
                                RegInfo *t1 = reginfo_find(&tags, ei->x);
                                RegInfo *c2 = reginfo_find(&consts, ei->y);
                                RegInfo *t2 = reginfo_find(&tags, ei->y);
                                RegInfo *c1 = reginfo_find(&consts, ei->x);
                                if (t1 && c2) {
                                    edges[0].has_fact = true;
                                    snprintf(edges[0].vreg, sizeof edges[0].vreg, "%s", t1->x);
                                    edges[0].variant = c2->num;
                                } else if (t2 && c1) {
                                    edges[0].has_fact = true;
                                    snprintf(edges[0].vreg, sizeof edges[0].vreg, "%s", t2->x);
                                    edges[0].variant = c1->num;
                                }
                            }
                        }
                        for (size_t q = 0; q < nr; q++) free(regs[q]);
                        free(lst);
                    }
                }
                free(term);
                for (int e = 0; e < 2; e++) {
                    if (!edges[e].edge) continue;
                    /* Faits sortants de p sur cette arête. */
                    FactSet out_f = {0};
                    for (size_t q = 0; q < entry[p].nfacts; q++)
                        factset_add(&out_f, entry[p].facts[q].reg, entry[p].facts[q].variant);
                    if (e == 0 && edges[0].has_fact)
                        factset_add(&out_f, edges[0].vreg, edges[0].variant);
                    if (!have) {
                        inter = out_f;
                        have = true;
                    } else {
                        FactSet nx = {0};
                        for (size_t q = 0; q < inter.nfacts; q++)
                            if (factset_has(&out_f, inter.facts[q].reg, inter.facts[q].variant))
                                factset_add(&nx, inter.facts[q].reg, inter.facts[q].variant);
                        factset_free(&inter);
                        factset_free(&out_f);
                        inter = nx;
                    }
                }
            }
            if (have && !factset_eq(&inter, &entry[b])) {
                factset_free(&entry[b]);
                entry[b] = inter;
                changed = true;
            } else {
                factset_free(&inter);
            }
        }
        if (!changed) break;
    }

    /* Patron accumulateur array_push (1.1.2) : pré-passe de
     * reconnaissance, indices d'instructions globaux à la fonction. */
    size_t *boff = calloc(nb ? nb : 1, sizeof *boff);
    bool *owned = NULL, *skip = NULL, *ctor = NULL;
    {
        size_t tot = 0;
        for (size_t b = 0; b < nb; b++) {
            boff[b] = tot;
            tot += src->blocks[b].count;
        }
        owned = calloc(tot ? tot : 1, sizeof *owned);
        skip = calloc(tot ? tot : 1, sizeof *skip);
        ctor = calloc(tot ? tot : 1, sizeof *ctor);
        if (!boff || !owned || !skip || !ctor) exit(70);
        scan_push_patterns(src, boff, owned, skip);
        /* Patron « constructeurs » (2.0) : après le patron
         * accumulateur, dont les marquages priment (chevauchement =
         * repli littéral, voir scan_ctor_patterns). */
        scan_ctor_patterns(g, src, boff, owned, skip, ctor);
    }

    /* Émission des blocs. */
    for (size_t b = 0; b < nb; b++) {
        const TomIrBlock *blk = &src->blocks[b];
        str_addf(out, "%s:\n", blk->label);
        if (b == 0) entry_pos = out->len;
        FactSet *facts = &entry[b];
        for (size_t j = 0; j < blk->count; j++) {
            char *line = xstrdup(blk->instrs[j].text);
            g->dbg_line = blk->instrs[j].text;
            long pl, pc;
            strip_pos(line, &pl, &pc);
            if (skip[boff[b] + j]) { free(line); continue; }
            char tb[32], tb2[32];
            char *eqp = (line[0] == '%') ? strstr(line, " = ") : NULL;
            if (eqp) {
                char *lhs = xstrndup(line, (size_t)(strchr(line, ' ') - line));
                char *rhs = eqp + 3;
                if (!strncmp(rhs, "alloc : ", 8)) {
                    bool ok = true;
                    TType *t = parse_type_str(rhs + 8, &ok);
                    if (!ok) g->failed = true;
                    fn_reg(&f, lhs, t);
                    char lt[1024];
                    llvm_ty_str(g, t, lt, sizeof lt);
                    emitf(&f, "%s = alloca %s", lhs, lt);
                } else if (!strncmp(rhs, "load ", 5)) {
                    char *sp = strchr(rhs + 5, ' ');
                    char *slot = xstrndup(rhs + 5, (size_t)(sp - (rhs + 5)));
                    TType *t = type_after(sp);
                    if (!t) { g->failed = true; free(lhs); free(slot); free(line); continue; }
                    fn_reg(&f, lhs, t);
                    char lt[1024];
                    llvm_ty_str(g, t, lt, sizeof lt);
                    emitf(&f, "%s = load %s, ptr %s", lhs, lt, slot);
                    free(slot);
                } else if (!strncmp(rhs, "const ", 6)) {
                    const char *sep = strstr(rhs + 6, " : ");
                    /* Dernier « : » suivi du type : les chaînes peuvent
                     * contenir « : », on cherche depuis la fin. */
                    const char *last = NULL;
                    for (const char *q = rhs + 6; (q = strstr(q, " : ")) != NULL; q++) last = q;
                    sep = last;
                    if (!sep) { g->failed = true; free(lhs); free(line); continue; }
                    char *lit = xstrndup(rhs + 6, (size_t)(sep - (rhs + 6)));
                    bool ok = true;
                    TType *t = parse_type_str(sep + 3, &ok);
                    if (!ok) g->failed = true;
                    fn_reg(&f, lhs, t);
                    if (t && t->kind == TK_STRING) {
                        unsigned char bytes[8192];
                        size_t n = 0;
                        if (lit[0] == '"') decode_ir_string(lit + 1, bytes, &n);
                        char gn[64];
                        str_global(g, bytes, n, gn, sizeof gn);
                        emitf(&f, "%s = call ptr @tom_str_lit(ptr %s, i64 %zu)", lhs, gn, n);
                    } else if (t && t->kind == TK_FLOAT) {
                        double dv = strtod(lit, NULL);
                        uint64_t bits;
                        memcpy(&bits, &dv, 8);
                        emitf(&f, "%s = bitcast i64 %" PRIu64 " to double", lhs, bits);
                    } else if (t && t->kind == TK_BYTE) {
                        emitf(&f, "%s = add i8 %lld, 0", lhs,
                              (long long)strtoll(lit, NULL, 10));
                    } else if (t && (t->kind == TK_BOOL || t->kind == TK_UNIT)) {
                        emitf(&f, "%s = add i8 %d, 0", lhs,
                              t->kind == TK_BOOL && !strcmp(lit, "true") ? 1 : 0);
                    } else if (t && t->kind == TK_UINT) {
                        emitf(&f, "%s = add i64 %llu, 0", lhs,
                              (unsigned long long)strtoull(lit, NULL, 10));
                    } else if (t && (t->kind == TK_IOERR || t->kind == TK_PARSEERR)) {
                        emitf(&f, "%s = add i32 %ld, 0", lhs, strtol(lit, NULL, 10));
                    } else {
                        emitf(&f, "%s = add i64 %lld, 0", lhs,
                              (long long)strtoll(lit, NULL, 10));
                    }
                    free(lit);
                } else if (!strncmp(rhs, "iaddn ", 6) || !strncmp(rhs, "isubn ", 6) ||
                           !strncmp(rhs, "imuln ", 6) || !strncmp(rhs, "idivn ", 6) ||
                           !strncmp(rhs, "imodn ", 6) || !strncmp(rhs, "uaddn ", 6) ||
                           !strncmp(rhs, "usubn ", 6) || !strncmp(rhs, "umuln ", 6) ||
                           !strncmp(rhs, "udivn ", 6) || !strncmp(rhs, "umodn ", 6)) {
                    /* PGO (1.2, OD-096, spec/pgo.md §4) : formes natives
                     * suffixées « n » (5 caractères) — abaissement en
                     * instruction LLVM native, aucun appel à l'aide
                     * vérifiée. Les formes vérifiées restent inchangées
                     * (branche suivante). */
                    char op[8];
                    memcpy(op, rhs, 5);
                    op[5] = '\0';
                    char *regs[4];
                    size_t nr = parse_reg_list(rhs + 6, regs, 4);
                    static const struct {
                        const char *op, *ll;
                    } ntab[] = {{"iaddn", "add"}, {"isubn", "sub"}, {"imuln", "mul"},
                                {"idivn", "sdiv"}, {"imodn", "srem"}, {"uaddn", "add"},
                                {"usubn", "sub"}, {"umuln", "mul"}, {"udivn", "udiv"},
                                {"umodn", "urem"}, {NULL, NULL}};
                    const char *llop = NULL;
                    for (int q = 0; ntab[q].op; q++)
                        if (!strcmp(op, ntab[q].op)) llop = ntab[q].ll;
                    const char *tnm = op[0] == 'i' ? "Int" : "UInt";
                    TType *t = new_ttype(op[0] == 'i' ? TK_INT : TK_UINT, tnm,
                                         tnm + strlen(tnm));
                    fn_reg(&f, lhs, t);
                    if (nr == 2 && llop)
                        emitf(&f, "%s = %s i64 %s, %s", lhs, llop, regs[0], regs[1]);
                    else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                } else if (!strncmp(rhs, "inegn ", 6)) {
                    /* PGO (1.2) : moins unaire natif — « sub i64 0, a ». */
                    char *regs[2];
                    size_t nr = parse_reg_list(rhs + 6, regs, 2);
                    fn_reg(&f, lhs, parse_type_str("Int", NULL));
                    if (nr == 1)
                        emitf(&f, "%s = sub i64 0, %s", lhs, regs[0]);
                    else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                } else if (!strncmp(rhs, "iadd ", 5) || !strncmp(rhs, "isub ", 5) ||
                           !strncmp(rhs, "imul ", 5) || !strncmp(rhs, "idiv ", 5) ||
                           !strncmp(rhs, "imod ", 5) || !strncmp(rhs, "uadd ", 5) ||
                           !strncmp(rhs, "usub ", 5) || !strncmp(rhs, "umul ", 5) ||
                           !strncmp(rhs, "udiv ", 5) || !strncmp(rhs, "umod ", 5)) {
                    char op[8];
                    memcpy(op, rhs, 4);
                    op[4] = '\0';
                    char *regs[4];
                    size_t nr = parse_reg_list(rhs + 5, regs, 4);
                    static const struct {
                        const char *op, *fn;
                    } tab[] = {{"iadd", "tom_add_i64"}, {"isub", "tom_sub_i64"},
                               {"imul", "tom_mul_i64"}, {"idiv", "tom_div_i64"},
                               {"imod", "tom_mod_i64"}, {"uadd", "tom_add_u64"},
                               {"usub", "tom_sub_u64"}, {"umul", "tom_mul_u64"},
                               {"udiv", "tom_div_u64"}, {"umod", "tom_mod_u64"}, {NULL, NULL}};
                    const char *rtfn = NULL;
                    for (int q = 0; tab[q].op; q++)
                        if (!strcmp(op, tab[q].op)) rtfn = tab[q].fn;
                    /* Le type suit les opérandes ; le registre résultat
                     * est Int ou UInt selon la première lettre. */
                    const char *tnm = op[0] == 'i' ? "Int" : "UInt";
                    TType *t = new_ttype(op[0] == 'i' ? TK_INT : TK_UINT, tnm,
                                         tnm + strlen(tnm));
                    fn_reg(&f, lhs, t);
                    if (nr == 2 && rtfn)
                        emitf(&f, "%s = call i64 @%s(i64 %s, i64 %s, i32 %ld, i32 %ld)", lhs, rtfn,
                              regs[0], regs[1], pl, pc);
                    else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                } else if (!strncmp(rhs, "ineg ", 5)) {
                    char *regs[2];
                    size_t nr = parse_reg_list(rhs + 5, regs, 2);
                    fn_reg(&f, lhs, parse_type_str("Int", NULL));
                    if (nr == 1)
                        emitf(&f, "%s = call i64 @tom_neg_i64(i64 %s, i32 %ld, i32 %ld)", lhs,
                              regs[0], pl, pc);
                    else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                } else if (!strncmp(rhs, "fadd ", 5) || !strncmp(rhs, "fsub ", 5) ||
                           !strncmp(rhs, "fmul ", 5) || !strncmp(rhs, "fdiv ", 5)) {
                    char op[8];
                    memcpy(op, rhs, 4);
                    op[4] = '\0';
                    char *regs[4];
                    size_t nr = parse_reg_list(rhs + 5, regs, 4);
                    fn_reg(&f, lhs, parse_type_str("Float", NULL));
                    if (nr == 2)
                        emitf(&f, "%s = %s double %s, %s", lhs, op, regs[0], regs[1]);
                    else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                } else if (!strncmp(rhs, "fneg ", 5)) {
                    char *regs[2];
                    size_t nr = parse_reg_list(rhs + 5, regs, 2);
                    fn_reg(&f, lhs, parse_type_str("Float", NULL));
                    if (nr == 1) emitf(&f, "%s = fneg double %s", lhs, regs[0]);
                    else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                } else if (!strncmp(rhs, "not ", 4)) {
                    char *regs[2];
                    size_t nr = parse_reg_list(rhs + 4, regs, 2);
                    fn_reg(&f, lhs, parse_type_str("Bool", NULL));
                    if (nr == 1) emitf(&f, "%s = xor i8 %s, 1", lhs, regs[0]);
                    else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                } else if (!strncmp(rhs, "cmp ", 4)) {
                    /* cmp <op> %a, %b : T -> Bool */
                    char cop[8];
                    const char *p = rhs + 4;
                    size_t cl = strcspn(p, " ");
                    if (cl >= sizeof cop) cl = sizeof cop - 1;
                    memcpy(cop, p, cl);
                    cop[cl] = '\0';
                    char *lst = xstrdup(p + cl + 1);
                    char *colon = strstr(lst, " : ");
                    if (colon) *colon = '\0';
                    char *regs[4];
                    size_t nr = parse_reg_list(lst, regs, 4);
                    bool ok = true;
                    TType *ot = colon ? parse_type_str(colon + 3, &ok) : NULL;
                    /* ot contient « T -> Bool » : ne garder que T. */
                    if (ot) {
                        char *arrow = strstr(ot->text, " -> ");
                        if (arrow) {
                            *arrow = '\0';
                            TType *nt = parse_type_str(ot->text, &ok);
                            ot = nt;
                        }
                    }
                    fn_reg(&f, lhs, parse_type_str("Bool", NULL));
                    if (nr == 2 && ot) {
                        const char *pred = NULL;
                        bool flt = ot->kind == TK_FLOAT;
                        bool uns = ot->kind == TK_UINT || ot->kind == TK_BYTE;
                        if (!strcmp(cop, "lt")) pred = flt ? "olt" : uns ? "ult" : "slt";
                        else if (!strcmp(cop, "le")) pred = flt ? "ole" : uns ? "ule" : "sle";
                        else if (!strcmp(cop, "gt")) pred = flt ? "ogt" : uns ? "ugt" : "sgt";
                        else if (!strcmp(cop, "ge")) pred = flt ? "oge" : uns ? "uge" : "sge";
                        char olt[1024];
                        llvm_ty_str(g, ot, olt, sizeof olt);
                        emitf(&f, "%s = %s %s %s %s, %s", fn_tmp(&f, tb, sizeof tb),
                              flt ? "fcmp" : "icmp", pred, olt, regs[0], regs[1]);
                        emitf(&f, "%s = zext i1 %s to i8", lhs, tb);
                    } else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(lst);
                } else if (!strncmp(rhs, "eq ", 3)) {
                    char *lst = xstrdup(rhs + 3);
                    char *colon = strstr(lst, " : ");
                    if (colon) *colon = '\0';
                    char *regs[4];
                    size_t nr = parse_reg_list(lst, regs, 4);
                    TType *ot = fn_type(&f, nr > 0 ? regs[0] : "");
                    fn_reg(&f, lhs, parse_type_str("Bool", NULL));
                    if (nr == 2 && ot) {
                        char eqr[32];
                        emit_eq_value(&f, regs[0], regs[1], ot, eqr, sizeof eqr);
                        emitf(&f, "%s = zext i1 %s to i8", lhs, eqr);
                    } else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(lst);
                } else if (!strncmp(rhs, "call @", 6)) {
                    const char *lp = strchr(rhs, '(');
                    const char *rp = lp ? match_paren(lp) : NULL;
                    if (!lp || !rp) { g->failed = true; free(lhs); free(line); continue; }
                    char *target = xstrndup(rhs + 6, (size_t)(lp - (rhs + 6)));
                    char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
                    char *regs[64];
                    size_t nr = parse_reg_list(argstr, regs, 64);
                    TType *rt = type_after(rp);
                    if (!rt) { g->failed = true; free(lhs); free(line); continue; }
                    fn_reg(&f, lhs, rt);
                    TType **atypes = calloc(nr ? nr : 1, sizeof *atypes);
                    if (!atypes) exit(70);
                    for (size_t q = 0; q < nr; q++) atypes[q] = fn_type(&f, regs[q]);
                    if (!strncmp(target, "builtin.", 8)) {
                        f.push_owned = owned[boff[b] + j];
                        translate_builtin(&f, target + 8, regs, atypes, rt, pl, pc, lhs);
                        f.push_owned = false;
                    } else {
                        FuncInfo *callee = find_func(target);
                        char clt[1024];
                        llvm_ty_str(g, rt, clt, sizeof clt);
                        Str call;
                        str_init(&call);
                        if (callee) {
                            str_addf(&call, "call %s @%s(", clt, target);
                            for (size_t q = 0; q < nr; q++) {
                                char at[1024];
                                llvm_ty_str(g, atypes[q], at, sizeof at);
                                str_addf(&call, "%s%s %s", q ? ", " : "", at, regs[q]);
                            }
                            str_add(&call, ")");
                            emitf(&f, "%s = %s", lhs, call.buf);
                        } else {
                            /* Fonction externe (FFI). 1.3 (FFI-D) : la
                             * signature TOM de l'en-tête IR (registre
                             * des extern) pilote le prototype dérivé et
                             * le marshalling du site d'appel : Array et
                             * String s'étendent en (ptr, len) via les
                             * aides du runtime, Option[opaque] passe son
                             * pointeur ou NULL, et un retour
                             * Option[opaque] se reconstruit depuis le
                             * pointeur brut. Repli historique (déclare à
                             * la demande, arguments tels quels) si
                             * l'extern n'est pas dans le registre. */
                            long ei = ext_find(target);
                            Str args;
                            str_init(&args);
                            bool optret = false;
                            /* 1.3 niveau B : paramètres « out »
                             * Option[opaque] — emplacements et
                             * temporaires pointeurs dont la valeur
                             * écrite par C est répercutée dans
                             * l'emplacement après l'appel. */
                            char wb_slot[64][32], wb_holder[64][32],
                                wb_ty[64][1024];
                            size_t nwb = 0;
                            if (ei >= 0 && g_ext_params[ei]) {
                                for (size_t q = 0; q < g_ext_nparams[ei] && q < nr; q++) {
                                    TType *pt = g_ext_params[ei][q];
                                    int mode = g_ext_modes[ei] ? g_ext_modes[ei][q]
                                                               : TOM_FFI_BORROW;
                                    if (q) str_add(&args, ", ");
                                    if (pt->kind == TK_FUNC) {
                                        /* 1.3 niveau C (FFI-G-02) :
                                         * l'argument C est le pointeur
                                         * du trampoline sans
                                         * environnement de la fermeture
                                         * construite dans ce registre
                                         * (def nommée ou lambda sans
                                         * capture — TOM-TYPE-033). */
                                        const char *ct = fn_clo(&f, regs[q]);
                                        if (!ct) {
                                            g->failed = true;
                                        } else {
                                            gen_cb_add(g, ct);
                                            str_addf(&args, "ptr @tom_cb_%s", ct);
                                        }
                                    } else if (mode == TOM_FFI_OUT) {
                                        if (pt->kind == TK_OPTION) {
                                            /* L'emplacement contient la
                                             * valeur Option { i8, ptr } ;
                                             * C attend l'adresse d'un
                                             * pointeur nu : alloca
                                             * temporaire initialisé depuis
                                             * l'emplacement, répercuté
                                             * après l'appel (miroir du
                                             * backend C11). */
                                            char olt[1024], cur[32], tg[32], vl[32],
                                                ne[32], sel[32], holder[32];
                                            llvm_ty_str(g, pt, olt, sizeof olt);
                                            emitf(&f, "%s = load %s, ptr %s",
                                                  fn_tmp(&f, cur, sizeof cur), olt,
                                                  regs[q]);
                                            emitf(&f, "%s = extractvalue %s %s, 0",
                                                  fn_tmp(&f, tg, sizeof tg), olt, cur);
                                            emitf(&f, "%s = extractvalue %s %s, 1",
                                                  fn_tmp(&f, vl, sizeof vl), olt, cur);
                                            emitf(&f, "%s = icmp ne i8 %s, 0",
                                                  fn_tmp(&f, ne, sizeof ne), tg);
                                            emitf(&f, "%s = select i1 %s, ptr %s, ptr null",
                                                  fn_tmp(&f, sel, sizeof sel), ne, vl);
                                            emitf(&f, "%s = alloca ptr",
                                                  fn_tmp(&f, holder, sizeof holder));
                                            emitf(&f, "store ptr %s, ptr %s", sel, holder);
                                            str_addf(&args, "ptr %s", holder);
                                            if (nwb < 64) {
                                                snprintf(wb_slot[nwb], 32, "%s", regs[q]);
                                                snprintf(wb_holder[nwb], 32, "%s", holder);
                                                snprintf(wb_ty[nwb], 1024, "%s", olt);
                                                nwb++;
                                            }
                                        } else {
                                            /* Scalaire, opaque ou
                                             * « extern struct » :
                                             * l'emplacement EST la
                                             * cellule à écrire (pour un
                                             * « extern struct », l'IR y a
                                             * rangé la boîte fraîche). */
                                            str_addf(&args, "ptr %s", regs[q]);
                                        }
                                    } else if (pt->kind == TK_ARRAY) {
                                        char dp[32], ln[32];
                                        emitf(&f, "%s = call ptr @tom_ffi_arr_data(ptr %s)",
                                              fn_tmp(&f, dp, sizeof dp), regs[q]);
                                        emitf(&f, "%s = call i64 @tom_arr_len(ptr %s)",
                                              fn_tmp(&f, ln, sizeof ln), regs[q]);
                                        str_addf(&args, "ptr %s, i64 %s", dp, ln);
                                    } else if (pt->kind == TK_STRING) {
                                        char dp[32], ln[32];
                                        emitf(&f, "%s = call ptr @tom_ffi_str_data(ptr %s)",
                                              fn_tmp(&f, dp, sizeof dp), regs[q]);
                                        emitf(&f, "%s = call i64 @tom_b_byte_len(ptr %s)",
                                              fn_tmp(&f, ln, sizeof ln), regs[q]);
                                        str_addf(&args, "ptr %s, i64 %s", dp, ln);
                                    } else if (pt->kind == TK_OPTION) {
                                        char olt[1024], tg[32], vl[32], ne[32], sel[32];
                                        llvm_ty_str(g, pt, olt, sizeof olt);
                                        emitf(&f, "%s = extractvalue %s %s, 0",
                                              fn_tmp(&f, tg, sizeof tg), olt, regs[q]);
                                        emitf(&f, "%s = extractvalue %s %s, 1",
                                              fn_tmp(&f, vl, sizeof vl), olt, regs[q]);
                                        emitf(&f, "%s = icmp ne i8 %s, 0",
                                              fn_tmp(&f, ne, sizeof ne), tg);
                                        emitf(&f, "%s = select i1 %s, ptr %s, ptr null",
                                              fn_tmp(&f, sel, sizeof sel), ne, vl);
                                        str_addf(&args, "ptr %s", sel);
                                    } else {
                                        char at[1024];
                                        llvm_ty_str(g, pt, at, sizeof at);
                                        str_addf(&args, "%s %s", at, regs[q]);
                                    }
                                }
                                optret = g_ext_ret[ei] &&
                                         g_ext_ret[ei]->kind == TK_OPTION;
                            } else {
                                char key[1200];
                                snprintf(key, sizeof key, "extern:%s", target);
                                if (!gen_key_seen(g, key)) {
                                    gen_key_add(g, key);
                                    Str *dc = &g->decls_rt;
                                    str_addf(dc, "declare %s @%s(", clt, target);
                                    for (size_t q = 0; q < nr; q++) {
                                        char at[1024];
                                        llvm_ty_str(g, atypes[q], at, sizeof at);
                                        str_addf(dc, "%s%s", q ? ", " : "", at);
                                    }
                                    str_add(dc, ")\n");
                                }
                                for (size_t q = 0; q < nr; q++) {
                                    char at[1024];
                                    llvm_ty_str(g, atypes[q], at, sizeof at);
                                    str_addf(&args, "%s%s %s", q ? ", " : "", at, regs[q]);
                                }
                            }
                            if (ext_unitret(target)) {
                                /* Retour Unit : l'appel C est « void » ;
                                 * le registre IR reçoit la constante
                                 * unité (i8 0). */
                                emitf(&f, "call void @%s(%s)", target, args.buf);
                                emitf(&f, "%s = add i8 0, 0", lhs);
                            } else if (optret) {
                                /* Retour Option[opaque] : pointeur brut
                                 * → valeur Option reconstruite. */
                                char raw[32], slot[32], ne2[32], tag8[32], gp[32];
                                emitf(&f, "%s = call ptr @%s(%s)",
                                      fn_tmp(&f, raw, sizeof raw), target, args.buf);
                                emitf(&f, "%s = icmp ne ptr %s, null",
                                      fn_tmp(&f, ne2, sizeof ne2), raw);
                                emitf(&f, "%s = zext i1 %s to i8",
                                      fn_tmp(&f, tag8, sizeof tag8), ne2);
                                emitf(&f, "%s = alloca %s", fn_tmp(&f, slot, sizeof slot),
                                      clt);
                                emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 0",
                                      fn_tmp(&f, gp, sizeof gp), clt, slot);
                                emitf(&f, "store i8 %s, ptr %s", tag8, gp);
                                emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 1",
                                      fn_tmp(&f, gp, sizeof gp), clt, slot);
                                emitf(&f, "store ptr %s, ptr %s", raw, gp);
                                emitf(&f, "%s = load %s, ptr %s", lhs, clt, slot);
                            } else {
                                emitf(&f, "%s = call %s @%s(%s)", lhs, clt, target, args.buf);
                            }
                            /* 1.3 niveau B : répercute les « out »
                             * Option[opaque] — le pointeur écrit par
                             * C devient None (null) ou Some dans
                             * l'emplacement de la variable. */
                            for (size_t w = 0; w < nwb; w++) {
                                char hv[32], ne3[32], tg3[32], oslot[32], gp3[32],
                                    ov[32];
                                emitf(&f, "%s = load ptr, ptr %s",
                                      fn_tmp(&f, hv, sizeof hv), wb_holder[w]);
                                emitf(&f, "%s = icmp ne ptr %s, null",
                                      fn_tmp(&f, ne3, sizeof ne3), hv);
                                emitf(&f, "%s = zext i1 %s to i8",
                                      fn_tmp(&f, tg3, sizeof tg3), ne3);
                                emitf(&f, "%s = alloca %s",
                                      fn_tmp(&f, oslot, sizeof oslot), wb_ty[w]);
                                emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 0",
                                      fn_tmp(&f, gp3, sizeof gp3), wb_ty[w], oslot);
                                emitf(&f, "store i8 %s, ptr %s", tg3, gp3);
                                emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 1",
                                      fn_tmp(&f, gp3, sizeof gp3), wb_ty[w], oslot);
                                emitf(&f, "store ptr %s, ptr %s", hv, gp3);
                                emitf(&f, "%s = load %s, ptr %s",
                                      fn_tmp(&f, ov, sizeof ov), wb_ty[w], oslot);
                                emitf(&f, "store %s %s, ptr %s", wb_ty[w], ov,
                                      wb_slot[w]);
                            }
                            str_free(&args);
                        }
                        str_free(&call);
                    }
                    free(atypes);
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(argstr);
                    free(target);
                } else if (!strncmp(rhs, "call.closure ", 13)) {
                    const char *lp = strchr(rhs, '(');
                    const char *rp = lp ? match_paren(lp) : NULL;
                    if (!lp || !rp) { g->failed = true; free(lhs); free(line); continue; }
                    char *clos = xstrndup(rhs + 13, (size_t)(lp - (rhs + 13)));
                    char *sp = strchr(clos, ' ');
                    if (sp) *sp = '\0';
                    char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
                    char *regs[64];
                    size_t nr = parse_reg_list(argstr, regs, 64);
                    TType *rt = type_after(rp);
                    TType *fnty = fn_type(&f, clos);
                    fn_reg(&f, lhs, rt);
                    if (fnty && fnty->kind == TK_FUNC) {
                        emit_call_closure(&f, fnty, clos, regs, lhs);
                    } else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(argstr);
                    free(clos);
                } else if (!strncmp(rhs, "closure @", 9)) {
                    const char *lb = strchr(rhs, '[');
                    const char *rb = lb ? strchr(lb, ']') : NULL;
                    if (!lb || !rb) { g->failed = true; free(lhs); free(line); continue; }
                    char *target = xstrndup(rhs + 9, (size_t)(lb - (rhs + 9)));
                    /* Retire la virgule finale éventuelle du nom. */
                    size_t tl = strlen(target);
                    while (tl && (target[tl - 1] == ',' || target[tl - 1] == ' ')) target[--tl] = '\0';
                    char *capstr = xstrndup(lb + 1, (size_t)(rb - lb - 1));
                    char *regs[64];
                    size_t nr = parse_reg_list(capstr, regs, 64);
                    bool ok = true;
                    TType *fnty = parse_type_str(rb + 3, &ok);
                    if (!ok || !fnty) { g->failed = true; free(lhs); free(line); continue; }
                    fn_reg(&f, lhs, fnty);
                    fn_reg_clo(&f, lhs, target);
                    TType **caps = calloc(nr ? nr : 1, sizeof *caps);
                    if (!caps) exit(70);
                    for (size_t q = 0; q < nr; q++) caps[q] = fn_type(&f, regs[q]);
                    record_closure_site(g, target, fnty, caps, nr);
                    char env[32];
                    if (nr > 0) {
                        /* Environnement : struct anonyme des captures. */
                        Str ety;
                        str_init(&ety);
                        str_add(&ety, "{ ");
                        for (size_t q = 0; q < nr; q++) {
                            if (q) str_add(&ety, ", ");
                            llvm_type_into(g, caps[q], &ety);
                        }
                        str_add(&ety, " }");
                        long esz = type_size(g, &(TType){.kind = TK_FUNC}); /* placeholder */
                        (void)esz;
                        long off = 0, ma = 1;
                        for (size_t q = 0; q < nr; q++) {
                            long s, a;
                            size_align(g, caps[q], &s, &a);
                            off = align_up(off, a) + s;
                            if (a > ma) ma = a;
                        }
                        long envsz = align_up(off, ma);
                        emitf(&f, "%s = call ptr @malloc(i64 %ld)", fn_tmp(&f, env, sizeof env),
                              envsz);
                        for (size_t q = 0; q < nr; q++) {
                            char clt2[1024], pb[32];
                            llvm_ty_str(g, caps[q], clt2, sizeof clt2);
                            emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 %zu",
                                  fn_tmp(&f, pb, sizeof pb), ety.buf, env, q);
                            emitf(&f, "store %s %s, ptr %s", clt2, regs[q], pb);
                        }
                        str_free(&ety);
                    } else {
                        snprintf(env, sizeof env, "null");
                    }
                    emitf(&f, "%s = insertvalue { ptr, ptr } undef, ptr @tom_clo_%s, 0",
                          fn_tmp(&f, tb, sizeof tb), target);
                    emitf(&f, "%s = insertvalue { ptr, ptr } %s, ptr %s, 1", lhs, tb,
                          nr > 0 ? env : "null");
                    free(caps);
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(capstr);
                    free(target);
                } else if (!strncmp(rhs, "make.struct @", 13)) {
                    const char *lp = strchr(rhs, '(');
                    const char *rp = lp ? match_paren(lp) : NULL;
                    if (!lp || !rp) { g->failed = true; free(lhs); free(line); continue; }
                    char *mname = xstrndup(rhs + 13, (size_t)(lp - (rhs + 13)));
                    char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
                    char *regs[64];
                    size_t nr = parse_reg_list(argstr, regs, 64);
                    TType *rt = type_after(rp);
                    fn_reg(&f, lhs, rt);
                    int di = -1;
                    for (size_t q = 0; q < g->ndecls; q++)
                        if (!strcmp(g->decls[q].mangled, mname)) di = (int)q;
                    if (di < 0 || !rt) { g->failed = true; }
                    else if (g->decls[di].is_extern_struct) {
                        /* 1.3 (FFI-E-09, FFI-E-11) : boîte fraîche —
                         * taille du miroir par le patron GEP sur
                         * pointeur nul, allocation zéro par
                         * tom_ffi_alloc, puis stockage des champs ;
                         * un champ imbriqué est copié par valeur
                         * depuis la boîte argument. */
                        UDecl *d = &g->decls[di];
                        char mt[1024];
                        mirror_ty_str(g, rt, mt, sizeof mt);
                        char szp[32], sz[32];
                        emitf(&f, "%s = getelementptr %s, ptr null, i32 1",
                              fn_tmp(&f, szp, sizeof szp), mt);
                        emitf(&f, "%s = ptrtoint ptr %s to i64", fn_tmp(&f, sz, sizeof sz),
                              szp);
                        emitf(&f, "%s = call ptr @tom_ffi_alloc(i64 %s)", lhs, sz);
                        for (size_t q = 0; q < nr && q < d->nfields; q++) {
                            char flt[1024], pb[32];
                            field_ty_str(g, d->fields[q], flt, sizeof flt);
                            emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 %zu",
                                  fn_tmp(&f, pb, sizeof pb), mt, lhs, q);
                            if (type_is_extern_struct(g, d->fields[q])) {
                                char lv2[32];
                                emitf(&f, "%s = load %s, ptr %s",
                                      fn_tmp(&f, lv2, sizeof lv2), flt, regs[q]);
                                emitf(&f, "store %s %s, ptr %s", flt, lv2, pb);
                            } else {
                                emitf(&f, "store %s %s, ptr %s", flt, regs[q], pb);
                            }
                        }
                    }
                    else {
                        UDecl *d = &g->decls[di];
                        char lt[1024];
                        llvm_ty_str(g, rt, lt, sizeof lt);
                        emitf(&f, "%s = alloca %s", fn_tmp(&f, tb, sizeof tb), lt);
                        for (size_t q = 0; q < nr && q < d->nfields; q++) {
                            char flt[1024], pb[32];
                            llvm_ty_str(g, d->fields[q], flt, sizeof flt);
                            emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 %zu",
                                  fn_tmp(&f, pb, sizeof pb), lt, tb, q);
                            emitf(&f, "store %s %s, ptr %s", flt, regs[q], pb);
                        }
                        emitf(&f, "%s = load %s, ptr %s", lhs, lt, tb);
                        /* Groupe constructeur reconnu (voir
                         * scan_ctor_patterns) : retain du résultat
                         * puis release de chaque opérande, dont la
                         * référence est consommée par le champ. Le
                         * retain IR qui suit est absorbé (skip). */
                        if (ctor[boff[b] + j]) {
                            emit_ref_value(&f, lhs, rt, false);
                            for (size_t q = 0; q < nr && q < d->nfields; q++)
                                emit_ref_value(&f, regs[q], d->fields[q], true);
                        }
                    }
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(argstr);
                    free(mname);
                } else if (!strncmp(rhs, "make.variant <", 14)) {
                    const char *gt = strchr(rhs + 14, '>');
                    if (!gt) { g->failed = true; free(lhs); free(line); continue; }
                    char *tstr = xstrndup(rhs + 14, (size_t)(gt - (rhs + 14)));
                    bool ok = true;
                    TType *rt = parse_type_str(tstr, &ok);
                    free(tstr);
                    const char *p = gt + 1;
                    while (*p == ' ' || *p == ',') p++;
                    const char *lp = strchr(p, '(');
                    const char *rp = lp ? match_paren(lp) : NULL;
                    if (!lp || !rp) { g->failed = true; free(lhs); free(line); continue; }
                    char *vname = xstrndup(p, (size_t)(lp - p));
                    char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
                    char *regs[64];
                    size_t nr = parse_reg_list(argstr, regs, 64);
                    fn_reg(&f, lhs, rt);
                    /* Groupe constructeur : déclaration et indice
                     * de variant retenus pour les releases
                     * d'opérandes après la construction. */
                    UDecl *ctor_d = NULL;
                    int ctor_vidx = -1;
                    char lt[1024];
                    llvm_ty_str(g, rt, lt, sizeof lt);
                    emitf(&f, "%s = alloca %s", fn_tmp(&f, tb, sizeof tb), lt);
                    if (rt && rt->kind == TK_OPTION) {
                        int tag = !strcmp(vname, "Some") ? 1 : 0;
                        emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 0",
                              fn_tmp(&f, tb2, sizeof tb2), lt, tb);
                        emitf(&f, "store i8 %d, ptr %s", tag, tb2);
                        if (tag && nr == 1) {
                            char vlt[1024];
                            llvm_ty_str(g, rt->a, vlt, sizeof vlt);
                            emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 1",
                                  fn_tmp(&f, tb2, sizeof tb2), lt, tb);
                            emitf(&f, "store %s %s, ptr %s", vlt, regs[0], tb2);
                        }
                    } else if (rt && rt->kind == TK_RESULT) {
                        int isok = !strcmp(vname, "Ok") ? 1 : 0;
                        emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 0",
                              fn_tmp(&f, tb2, sizeof tb2), lt, tb);
                        emitf(&f, "store i8 %d, ptr %s", isok, tb2);
                        if (nr == 1) {
                            TType *ct = isok ? rt->a : rt->b;
                            char vlt[1024];
                            llvm_ty_str(g, ct, vlt, sizeof vlt);
                            emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 %d",
                                  fn_tmp(&f, tb2, sizeof tb2), lt, tb, isok ? 1 : 2);
                            emitf(&f, "store %s %s, ptr %s", vlt, regs[0], tb2);
                        }
                    } else if (rt && rt->kind == TK_USER) {
                        int di = resolve_decl(g, rt);
                        UDecl *d = di >= 0 ? &g->decls[di] : NULL;
                        int vidx = -1;
                        if (d)
                            for (size_t q = 0; q < d->nvars; q++)
                                if (!strcmp(d->vnames[q], vname)) vidx = (int)q;
                        ctor_d = d;
                        ctor_vidx = vidx;
                        if (!d || vidx < 0) g->failed = true;
                        else {
                            emitf(&f, "store i8 %d, ptr %s", vidx, tb);
                            for (size_t q = 0; q < nr; q++) {
                                long off = charge_offset(g, d, (size_t)vidx, q);
                                char clt2[1024], pb[32];
                                llvm_ty_str(g, d->charges[vidx][q], clt2, sizeof clt2);
                                emitf(&f, "%s = getelementptr i8, ptr %s, i64 %ld",
                                      fn_tmp(&f, pb, sizeof pb), tb, off);
                                emitf(&f, "store %s %s, ptr %s", clt2, regs[q], pb);
                            }
                        }
                    } else g->failed = true;
                    emitf(&f, "%s = load %s, ptr %s", lhs, lt, tb);
                    /* Groupe constructeur reconnu : comme
                     * make.struct — retain du résultat puis
                     * release de chaque charge, dont la référence
                     * est consommée par la variante. */
                    if (ctor[boff[b] + j] && rt) {
                        emit_ref_value(&f, lhs, rt, false);
                        if (rt->kind == TK_OPTION) {
                            if (!strcmp(vname, "Some") && nr == 1)
                                emit_ref_value(&f, regs[0], rt->a, true);
                        } else if (rt->kind == TK_RESULT) {
                            if (nr == 1 &&
                                (!strcmp(vname, "Ok") || !strcmp(vname, "Err")))
                                emit_ref_value(&f, regs[0],
                                               !strcmp(vname, "Ok") ? rt->a : rt->b,
                                               true);
                        } else if (rt->kind == TK_USER && ctor_d && ctor_vidx >= 0) {
                            for (size_t q = 0; q < nr; q++)
                                emit_ref_value(&f, regs[q],
                                               ctor_d->charges[ctor_vidx][q], true);
                        }
                    }
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(argstr);
                    free(vname);
                } else if (!strncmp(rhs, "make.array [", 12)) {
                    /* Le ']' fermant la liste (le type suffixe en contient
                     * d'autres : chercher le premier au niveau 0). */
                    const char *rb = NULL;
                    {
                        int depth = 1;
                        for (const char *p = rhs + 12; *p; p++) {
                            if (*p == '[') depth++;
                            else if (*p == ']' && --depth == 0) { rb = p; break; }
                        }
                    }
                    if (!rb) { g->failed = true; free(lhs); free(line); continue; }
                    char *lst = xstrndup(rhs + 12, (size_t)(rb - (rhs + 12)));
                    char *regs[256];
                    size_t nr = parse_reg_list(lst, regs, 256);
                    TType *rt = type_after(rb);
                    fn_reg(&f, lhs, rt);
                    if (rt && rt->kind == TK_ARRAY) {
                        TType *elem = rt->a;
                        char rcb[1200], lcb[1200];
                        arr_cb_ref(g, elem, false, rcb, sizeof rcb);
                        arr_cb_ref(g, elem, true, lcb, sizeof lcb);
                        emitf(&f, "%s = call ptr @tom_arr_new(i64 %zu, i64 %ld, ptr %s, ptr %s)",
                              lhs, nr, type_size(g, elem), rcb, lcb);
                        char elt[1024];
                        llvm_ty_str(g, elem, elt, sizeof elt);
                        for (size_t q = 0; q < nr; q++) {
                            char pb[32];
                            emitf(&f, "%s = call ptr @tom_arr_at(ptr %s, i64 %zu, i32 0, i32 0)",
                                  fn_tmp(&f, pb, sizeof pb), lhs, q);
                            emitf(&f, "store %s %s, ptr %s", elt, regs[q], pb);
                        }
                        /* Groupe constructeur reconnu : pour
                         * chaque élément, retain (la référence du
                         * tableau, qui remplace les retains IR
                         * absorbés) puis release de l'opérande,
                         * dont la référence est consommée par
                         * l'élément. */
                        if (ctor[boff[b] + j]) {
                            for (size_t q = 0; q < nr; q++) {
                                emit_ref_value(&f, regs[q], elem, false);
                                emit_ref_value(&f, regs[q], elem, true);
                            }
                        }
                    } else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(lst);
                } else if (!strncmp(rhs, "get.tag ", 8)) {
                    char *v = xstrndup(rhs + 8, strcspn(rhs + 8, " "));
                    TType *vt = fn_type(&f, v);
                    fn_reg(&f, lhs, parse_type_str("Int", NULL));
                    if (vt) {
                        char lt[1024];
                        llvm_ty_str(g, vt, lt, sizeof lt);
                        emitf(&f, "%s = extractvalue %s %s, 0", fn_tmp(&f, tb, sizeof tb), lt, v);
                        emitf(&f, "%s = zext i8 %s to i64", lhs, tb);
                    } else g->failed = true;
                    free(v);
                } else if (!strncmp(rhs, "get.field ", 10)) {
                    char *lst = xstrdup(rhs + 10);
                    char *colon = strstr(lst, " : ");
                    if (colon) *colon = '\0';
                    char *regs[4];
                    size_t nr = parse_reg_list(lst, regs, 4);
                    TType *rt = type_after(lst + (colon ? (size_t)(colon - lst) : 0));
                    /* type_after cherche « : » : lst a été tronqué ; on
                     * relit le type depuis la ligne d'origine. */
                    if (!rt) {
                        const char *sep = strstr(rhs, " : ");
                        if (sep) {
                            bool ok = true;
                            rt = parse_type_str(sep + 3, &ok);
                            if (!ok) rt = NULL;
                        }
                    }
                    fn_reg(&f, lhs, rt);
                    TType *vt = nr > 0 ? fn_type(&f, regs[0]) : NULL;
                    long idx = nr > 1 ? strtol(regs[1], NULL, 10) : 0;
                    if (!vt || !rt) g->failed = true;
                    else if (vt->kind == TK_USER && type_is_extern_struct(g, vt)) {
                        /* 1.3 (FFI-E-12) : la valeur est le pointeur de
                         * boîte ; le champ se lit par GEP + load sur le
                         * type miroir. Un champ imbriqué (par valeur)
                         * est matérialisé en boîte copie, comme dans
                         * le backend C11. */
                        char mt[1024];
                        mirror_ty_str(g, vt, mt, sizeof mt);
                        char pb[32];
                        emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 %ld",
                              fn_tmp(&f, pb, sizeof pb), mt, regs[0], idx);
                        if (type_is_extern_struct(g, rt)) {
                            char imt[1024], szp[32], sz[32], lv2[32];
                            mirror_ty_str(g, rt, imt, sizeof imt);
                            emitf(&f, "%s = getelementptr %s, ptr null, i32 1",
                                  fn_tmp(&f, szp, sizeof szp), imt);
                            emitf(&f, "%s = ptrtoint ptr %s to i64",
                                  fn_tmp(&f, sz, sizeof sz), szp);
                            emitf(&f, "%s = call ptr @tom_ffi_alloc(i64 %s)", lhs, sz);
                            emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, lv2, sizeof lv2),
                                  imt, pb);
                            emitf(&f, "store %s %s, ptr %s", imt, lv2, lhs);
                        } else {
                            char flt[1024];
                            field_ty_str(g, rt, flt, sizeof flt);
                            emitf(&f, "%s = load %s, ptr %s", lhs, flt, pb);
                        }
                    }
                    else if (vt->kind == TK_USER) {
                        int di = resolve_decl(g, vt);
                        UDecl *d = di >= 0 ? &g->decls[di] : NULL;
                        if (d && !d->is_enum) {
                            char lt[1024];
                            llvm_ty_str(g, vt, lt, sizeof lt);
                            emitf(&f, "%s = extractvalue %s %s, %ld", lhs, lt, regs[0], idx);
                        } else if (d) {
                            long var = factset_get(facts, regs[0]);
                            if (var < 0) {
                                /* Repli : variant unique dont la charge
                                 * idx a le type du résultat. */
                                int found = -1, cnt = 0;
                                for (size_t q = 0; q < d->nvars; q++) {
                                    if (idx < (long)d->ncharges[q] &&
                                        !strcmp(d->charges[q][idx]->text, rt->text)) {
                                        found = (int)q;
                                        cnt++;
                                    }
                                }
                                var = cnt == 1 ? found : 0;
                            }
                            long off = charge_offset(g, d, (size_t)var, (size_t)idx);
                            char lt[1024], clt2[1024];
                            llvm_ty_str(g, vt, lt, sizeof lt);
                            llvm_ty_str(g, rt, clt2, sizeof clt2);
                            emitf(&f, "%s = alloca %s", fn_tmp(&f, tb, sizeof tb), lt);
                            emitf(&f, "store %s %s, ptr %s", lt, regs[0], tb);
                            emitf(&f, "%s = getelementptr i8, ptr %s, i64 %ld",
                                  fn_tmp(&f, tb2, sizeof tb2), tb, off);
                            emitf(&f, "%s = load %s, ptr %s", lhs, clt2, tb2);
                        } else g->failed = true;
                    } else if (vt->kind == TK_OPTION) {
                        char lt[1024];
                        llvm_ty_str(g, vt, lt, sizeof lt);
                        emitf(&f, "%s = extractvalue %s %s, 1", lhs, lt, regs[0]);
                    } else if (vt->kind == TK_RESULT) {
                        long var = factset_get(facts, regs[0]);
                        char lt[1024];
                        llvm_ty_str(g, vt, lt, sizeof lt);
                        if (var >= 0) {
                            int field = var == 1 ? 1 : 2;
                            emitf(&f, "%s = extractvalue %s %s, %d", lhs, lt, regs[0], field);
                        } else if (!strcmp(rt->text, vt->a->text) ||
                                   !strcmp(rt->text, vt->b->text)) {
                            /* 1.2 (correctif, révélé par le hoisting
                             * 6a) : variante inconnue statiquement —
                             * l'ancien repli « field = 1 » extrayait la
                             * charge Ok même pour un Err quand les
                             * deux charges ont le même type (cas
                             * Result[String, String] des chaînes zêta
                             * « >>? ») ; le résultat ne tenait que par
                             * l'aliasing accidentel des alloca entre
                             * blocs. Sélection dynamique sur le tag :
                             * champ 1 si Ok (tag 1), champ 2 si Err,
                             * via un emplacement temporaire (même
                             * technique que les enum utilisateur). */
                            char clt[1024];
                            llvm_ty_str(g, rt, clt, sizeof clt);
                            char addr[32], tagr[32], isok[32], p1[32], p2[32], ptr[32];
                            snprintf(addr, sizeof addr, "%s", fn_tmp(&f, tb, sizeof tb));
                            emitf(&f, "%s = alloca %s", addr, lt);
                            emitf(&f, "store %s %s, ptr %s", lt, regs[0], addr);
                            snprintf(tagr, sizeof tagr, "%s", fn_tmp(&f, tb, sizeof tb));
                            emitf(&f, "%s = extractvalue %s %s, 0", tagr, lt, regs[0]);
                            snprintf(isok, sizeof isok, "%s", fn_tmp(&f, tb, sizeof tb));
                            emitf(&f, "%s = icmp eq i8 %s, 1", isok, tagr);
                            /* Les indices de champ d'un GEP de struct
                             * doivent être constants : on sélectionne
                             * le pointeur, pas l'indice. */
                            snprintf(p1, sizeof p1, "%s", fn_tmp(&f, tb, sizeof tb));
                            emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 1", p1, lt, addr);
                            snprintf(p2, sizeof p2, "%s", fn_tmp(&f, tb, sizeof tb));
                            emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 2", p2, lt, addr);
                            snprintf(ptr, sizeof ptr, "%s", fn_tmp(&f, tb, sizeof tb));
                            emitf(&f, "%s = select i1 %s, ptr %s, ptr %s", ptr, isok, p1, p2);
                            emitf(&f, "%s = load %s, ptr %s", lhs, clt, ptr);
                        } else {
                            emitf(&f, "%s = extractvalue %s %s, 1", lhs, lt, regs[0]);
                        }
                    } else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(lst);
                } else if (!strncmp(rhs, "get.index ", 10)) {
                    char *lst = xstrdup(rhs + 10);
                    char *colon = strstr(lst, " : ");
                    if (colon) *colon = '\0';
                    char *regs[4];
                    size_t nr = parse_reg_list(lst, regs, 4);
                    const char *sep = strstr(rhs, " : ");
                    TType *rt = NULL;
                    if (sep) {
                        bool ok = true;
                        rt = parse_type_str(sep + 3, &ok);
                        if (!ok) rt = NULL;
                    }
                    fn_reg(&f, lhs, rt);
                    if (nr == 2 && rt) {
                        char elt[1024];
                        llvm_ty_str(g, rt, elt, sizeof elt);
                        emitf(&f, "%s = call ptr @tom_arr_at(ptr %s, i64 %s, i32 %ld, i32 %ld)",
                              fn_tmp(&f, tb, sizeof tb), regs[0], regs[1], pl, pc);
                        emitf(&f, "%s = load %s, ptr %s", lhs, elt, tb);
                    } else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(lst);
                } else {
                    g->failed = true;
                }
                free(lhs);
            } else if (!strncmp(line, "detach ", 7)) {
                char *regs[4];
                size_t nr = parse_reg_list(line + 7, regs, 4);
                const char *sep = strstr(line, " : ");
                bool ok = true;
                TType *t = sep ? parse_type_str(sep + 3, &ok) : NULL;
                if (nr == 1 && t && ok) {
                    if (t->kind == TK_ARRAY)
                        emitf(&f, "call void @tom_arr_detach(ptr %s)", regs[0]);
                } else g->failed = true;
                for (size_t q = 0; q < nr; q++) free(regs[q]);
            } else if (!strncmp(line, "store ", 6)) {
                char *regs[4];
                size_t nr = parse_reg_list(line + 6, regs, 4);
                if (nr == 2) {
                    TType *t = fn_type(&f, regs[0]);
                    if (t) {
                        char lt[1024];
                        llvm_ty_str(g, t, lt, sizeof lt);
                        emitf(&f, "store %s %s, ptr %s", lt, regs[1], regs[0]);
                    } else g->failed = true;
                } else g->failed = true;
                for (size_t q = 0; q < nr; q++) free(regs[q]);
            } else if (!strncmp(line, "retain ", 7) || !strncmp(line, "release ", 8)) {
                bool rel = line[2] == 'l'; /* release, pas retain */
                const char *p = line + (rel ? 8 : 7);
                const char *sep = strstr(p, " : ");
                if (sep) {
                    char *reg = xstrndup(p, (size_t)(sep - p));
                    bool ok = true;
                    TType *t = parse_type_str(sep + 3, &ok);
                    if (ok && t) emit_ref_value(&f, reg, t, rel);
                    else g->failed = true;
                    free(reg);
                } else g->failed = true;
            } else if (!strncmp(line, "set.field ", 10)) {
                char *regs[8];
                size_t nr = parse_reg_list(line + 10, regs, 8);
                if (nr == 3) {
                    TType *st = fn_type(&f, regs[0]);
                    TType *vt = fn_type(&f, regs[2]);
                    long idx = strtol(regs[1], NULL, 10);
                    if (st && vt && type_is_extern_struct(g, st)) {
                        /* 1.3 (FFI-E-12) : l'emplacement contient le
                         * pointeur de boîte ; le champ s'écrit par GEP
                         * sur le type miroir (un champ imbriqué est
                         * copié par valeur depuis la boîte valeur). */
                        char mt[1024], base[32], pb[32];
                        mirror_ty_str(g, st, mt, sizeof mt);
                        emitf(&f, "%s = load ptr, ptr %s", fn_tmp(&f, base, sizeof base),
                              regs[0]);
                        emitf(&f, "%s = getelementptr %s, ptr %s, i32 0, i32 %ld",
                              fn_tmp(&f, pb, sizeof pb), mt, base, idx);
                        if (type_is_extern_struct(g, vt)) {
                            char flt[1024], lv2[32];
                            field_ty_str(g, vt, flt, sizeof flt);
                            emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, lv2, sizeof lv2),
                                  flt, regs[2]);
                            emitf(&f, "store %s %s, ptr %s", flt, lv2, pb);
                        } else {
                            char vlt[1024];
                            llvm_ty_str(g, vt, vlt, sizeof vlt);
                            emitf(&f, "store %s %s, ptr %s", vlt, regs[2], pb);
                        }
                    } else if (st && vt) {
                        char lt[1024], vlt[1024];
                        llvm_ty_str(g, st, lt, sizeof lt);
                        llvm_ty_str(g, vt, vlt, sizeof vlt);
                        emitf(&f, "%s = load %s, ptr %s", fn_tmp(&f, tb, sizeof tb), lt, regs[0]);
                        emitf(&f, "%s = insertvalue %s %s, %s %s, %ld",
                              fn_tmp(&f, tb2, sizeof tb2), lt, tb, vlt, regs[2], idx);
                        emitf(&f, "store %s %s, ptr %s", lt, tb2, regs[0]);
                    } else g->failed = true;
                } else g->failed = true;
                for (size_t q = 0; q < nr; q++) free(regs[q]);
            } else if (!strncmp(line, "set.index ", 10)) {
                char *regs[8];
                size_t nr = parse_reg_list(line + 10, regs, 8);
                if (nr == 3) {
                    TType *vt = fn_type(&f, regs[2]);
                    if (vt) {
                        char vlt[1024];
                        llvm_ty_str(g, vt, vlt, sizeof vlt);
                        emitf(&f, "call void @tom_arr_detach(ptr %s)", regs[0]);
                        emitf(&f, "%s = load ptr, ptr %s", fn_tmp(&f, tb, sizeof tb), regs[0]);
                        emitf(&f, "%s = call ptr @tom_arr_at(ptr %s, i64 %s, i32 %ld, i32 %ld)",
                              fn_tmp(&f, tb2, sizeof tb2), tb, regs[1], pl, pc);
                        emitf(&f, "store %s %s, ptr %s", vlt, regs[2], tb2);
                    } else g->failed = true;
                } else g->failed = true;
                for (size_t q = 0; q < nr; q++) free(regs[q]);
            } else if (!strncmp(line, "check.contract ", 15)) {
                /* check.contract <kind>, @fn, "<clause>", %cond */
                const char *p = line + 15;
                const char *comma = strchr(p, ',');
                if (!comma) { g->failed = true; free(line); continue; }
                char *kind = xstrndup(p, (size_t)(comma - p));
                const char *q = comma + 1;
                while (*q == ' ') q++;
                const char *comma2 = strchr(q, ',');
                if (!comma2) { g->failed = true; free(kind); free(line); continue; }
                char *fnname = xstrndup(q, (size_t)(comma2 - q));
                q = comma2 + 1;
                while (*q == ' ') q++;
                unsigned char clause[8192];
                size_t clen = 0;
                const char *after = q;
                if (*q == '"') after = decode_ir_string(q + 1, clause, &clen);
                while (*after == ' ') after++;
                if (*after == ',') after++;
                while (*after == ' ') after++;
                char *cond = xstrdup(after);
                /* Nom source de la fonction : démanglage du nom IR
                 * (tom_u<k>_tom_f_<nom>[__spéc] / tom_f_<nom>). */
                const char *srcname = fnname;
                if (*srcname == '@') srcname++;
                const char *tf = strstr(srcname, "_tom_f_");
                if (tf) srcname = tf + 7;
                else if (!strncmp(srcname, "tom_f_", 6)) srcname = srcname + 6;
                char *srcdup = xstrdup(srcname);
                char *dd = strstr(srcdup, "__");
                if (dd) *dd = '\0';
                /* Message complet, octet pour octet celui du C11 :
                 * « contrat « <kind> » violé dans « <fn> » : <clause> » */
                Str msg;
                str_init(&msg);
                str_add(&msg, "contrat \xc2\xab ");
                str_add(&msg, kind);
                str_add(&msg, " \xc2\xbb viol\xc3\xa9 dans \xc2\xab ");
                str_add(&msg, srcdup);
                str_add(&msg, " \xc2\xbb : ");
                str_addn(&msg, (const char *)clause, clen);
                char gn[64];
                str_global(g, (const unsigned char *)msg.buf, msg.len, gn, sizeof gn);
                str_free(&msg);
                int lbl = ++g->nhelper;
                emitf(&f, "%s = trunc i8 %s to i1", fn_tmp(&f, tb, sizeof tb), cond);
                str_addf(out, "  br i1 %s, label %%cc.%d.ok, label %%cc.%d.fail\n", tb, lbl, lbl);
                str_addf(out, "cc.%d.fail:\n", lbl);
                emitf(&f, "call void (ptr, i32, i32, ptr, ...) @tom_rt_fail(ptr @.str.code011, "
                          "i32 %ld, i32 %ld, ptr @.str.pcts, ptr %s)",
                      pl, pc, gn);
                str_add(out, "  unreachable\n");
                str_addf(out, "cc.%d.ok:\n", lbl);
                free(srcdup);
                free(cond);
                free(fnname);
                free(kind);
            } else if (!strncmp(line, "br -> ", 6)) {
                str_addf(out, "  br label %%%s\n", line + 6);
            } else if (!strncmp(line, "cbr ", 4)) {
                char *arrow = strstr(line, " -> ");
                if (arrow) {
                    char *cond = xstrndup(line + 4, (size_t)(arrow - (line + 4)));
                    char *regs[4];
                    size_t nr = parse_reg_list(arrow + 4, regs, 4);
                    if (nr == 2) {
                        emitf(&f, "%s = trunc i8 %s to i1", fn_tmp(&f, tb, sizeof tb), cond);
                        str_addf(out, "  br i1 %s, label %%%s, label %%%s\n", tb, regs[0], regs[1]);
                    } else g->failed = true;
                    for (size_t q = 0; q < nr; q++) free(regs[q]);
                    free(cond);
                } else g->failed = true;
            } else if (!strncmp(line, "ret ", 4)) {
                if (!strcmp(line + 4, "unit")) {
                    str_add(out, "  ret i8 0\n");
                } else {
                    str_addf(out, "  ret %s %s\n", rlt, line + 4);
                }
            } else if (!strncmp(line, "unreachable", 11)) {
                emitf(&f, "call void @tom_rt_unreachable(i32 %ld, i32 %ld)", pl, pc);
                str_add(out, "  unreachable\n");
            } else {
                g->failed = true;
            }
            if (g->failed && !g->dbg_fail) g->dbg_fail = blk->instrs[j].text;
            free(line);
        }
    }
    /* 1.2 (point 6a) : réinsertion des alloca détournés en tête du
     * bloc d'entrée (ils dominent alors tous leurs usages, et ne sont
     * exécutés qu'une fois par appel). */
    if (hoist.len) {
        str_reserve(out, hoist.len);
        memmove(out->buf + entry_pos + hoist.len, out->buf + entry_pos, out->len - entry_pos);
        memcpy(out->buf + entry_pos, hoist.buf, hoist.len);
        out->len += hoist.len;
        out->buf[out->len] = '\0';
    }
    str_free(&hoist);
    str_add(out, "}\n\n");
    for (size_t q = 0; q < nb; q++) factset_free(&entry[q]);
    free(entry);
    for (size_t q = 0; q < tags.n; q++) { free(tags.items[q].reg); free(tags.items[q].x); }
    for (size_t q = 0; q < consts.n; q++) free(consts.items[q].reg);
    for (size_t q = 0; q < eqs.n; q++) { free(eqs.items[q].reg); free(eqs.items[q].x); free(eqs.items[q].y); }
    free(tags.items);
    free(consts.items);
    free(eqs.items);
    free(boff);
    free(owned);
    free(skip);
    free(ctor);
    fn_free(&f);
}

/* ------------------------------------------------------------------ */
/* Adaptateurs de fermetures                                           */

/* 1.3 niveau C : trampolines de callbacks et enveloppes d'export
 * (définitions après gen_adapters). */
static void gen_cb_trampolines(Gen *g);
static void gen_ffi_adapters(Gen *g);

static void gen_adapters(Gen *g) {
    Str *out = &g->helpers;
    for (size_t i = 0; i < g->nclo; i++) {
        const char *target = g->clo_targets[i];
        TType *fnty = g_clo_fnty[i];
        FuncInfo *callee = find_func(target);
        if (!callee) { g->failed = true; continue; }
        char rlt[1024];
        llvm_ty_str(g, fnty->ret, rlt, sizeof rlt);
        Str hdr;
        str_init(&hdr);
        str_addf(&hdr, "define private %s @tom_clo_%s(ptr %%env", rlt, target);
        for (size_t q = 0; q < fnty->nparams; q++) {
            char lt[1024];
            llvm_ty_str(g, fnty->params[q], lt, sizeof lt);
            str_addf(&hdr, ", %s %%a%zu", lt, q);
        }
        str_add(&hdr, ") {\nentry:\n");
        str_add(out, hdr.buf);
        str_free(&hdr);
        Fn f;
        fn_init(&f, g, out);
        /* Captures extraites de l'environnement. */
        size_t ncaps = g_clo_ncaps[i];
        char capregs[64][32];
        if (ncaps > 0) {
            Str ety;
            str_init(&ety);
            str_add(&ety, "{ ");
            for (size_t q = 0; q < ncaps; q++) {
                if (q) str_add(&ety, ", ");
                llvm_type_into(g, g_clo_caps[i][q], &ety);
            }
            str_add(&ety, " }");
            for (size_t q = 0; q < ncaps; q++) {
                char pb[32], lt[1024];
                llvm_ty_str(g, g_clo_caps[i][q], lt, sizeof lt);
                emitf(&f, "%s = getelementptr %s, ptr %%env, i32 0, i32 %zu",
                      fn_tmp(&f, pb, sizeof pb), ety.buf, q);
                snprintf(capregs[q], sizeof capregs[q], "%%cap%zu", q);
                emitf(&f, "%s = load %s, ptr %s", capregs[q], lt, pb);
            }
            str_free(&ety);
        }
        Str call;
        str_init(&call);
        char clt[1024];
        llvm_ty_str(g, callee->ret, clt, sizeof clt);
        str_addf(&call, "call %s @%s(", clt, target);
        bool first = true;
        for (size_t q = 0; q < ncaps; q++) {
            char lt[1024];
            llvm_ty_str(g, g_clo_caps[i][q], lt, sizeof lt);
            str_addf(&call, "%s%s %s", first ? "" : ", ", lt, capregs[q]);
            first = false;
        }
        for (size_t q = 0; q < fnty->nparams; q++) {
            char lt[1024];
            llvm_ty_str(g, fnty->params[q], lt, sizeof lt);
            str_addf(&call, "%s%s %%a%zu", first ? "" : ", ", lt, q);
            first = false;
        }
        str_add(&call, ")");
        if (fnty->ret->kind == TK_UNIT) {
            emitf(&f, "%s", call.buf);
            str_add(out, "  ret i8 0\n}\n\n");
        } else {
            char tr[32];
            emitf(&f, "%s = %s", fn_tmp(&f, tr, sizeof tr), call.buf);
            str_addf(out, "  ret %s %s\n}\n\n", clt, tr);
        }
        str_free(&call);
        fn_free(&f);
    }
    /* 1.3 niveau C : trampolines des cibles utilisées comme
     * callbacks et enveloppes des exports de l'en-tête IR. */
    gen_cb_trampolines(g);
    gen_ffi_adapters(g);
}

/* ------------------------------------------------------------------ */
/* 1.3 niveau C : trampolines de callbacks, adaptateurs d'entrée et  */
/* enveloppes d'export (FFI-G-02, FFI-G-06)                          */

/* Type LLVM d'un type TOM dans un prototype C dérivé : comme
 * llvm_ty_str, sauf Unit en retour qui devient « void ». */
static void ffi_ty_str(Gen *g, TType *t, bool is_ret, char *buf, size_t cap) {
    if (is_ret && t->kind == TK_UNIT) {
        snprintf(buf, cap, "void");
        return;
    }
    llvm_ty_str(g, t, buf, cap);
}

/* Trampolines « @tom_cb_<cible> » : fonctions C ordinaires, sans
 * environnement, qui appellent l'adaptateur de fermeture
 * « @tom_clo_<cible> » avec un environnement nul (la cible est une
 * def nommée ou une lambda sans capture, TOM-TYPE-033). */
static void gen_cb_trampolines(Gen *g) {
    Str *out = &g->helpers;
    for (size_t i = 0; i < g->ncb; i++) {
        const char *target = g->cb_targets[i];
        TType *fnty = NULL;
        for (size_t j = 0; j < g->nclo; j++)
            if (!strcmp(g->clo_targets[j], target)) fnty = g_clo_fnty[j];
        if (!fnty) {
            g->failed = true;
            continue;
        }
        char frt[1024];
        ffi_ty_str(g, fnty->ret, true, frt, sizeof frt);
        Str hdr;
        str_init(&hdr);
        str_addf(&hdr, "define private %s @tom_cb_%s(", frt, target);
        for (size_t q = 0; q < fnty->nparams; q++) {
            char lt[1024];
            llvm_ty_str(g, fnty->params[q], lt, sizeof lt);
            str_addf(&hdr, "%s%s %%a%zu", q ? ", " : "", lt, q);
        }
        str_add(&hdr, ") {\nentry:\n");
        str_add(out, hdr.buf);
        str_free(&hdr);
        Fn f;
        fn_init(&f, g, out);
        char clt[1024];
        llvm_ty_str(g, fnty->ret, clt, sizeof clt);
        Str call;
        str_init(&call);
        str_addf(&call, "call %s @tom_clo_%s(ptr null", clt, target);
        for (size_t q = 0; q < fnty->nparams; q++) {
            char lt[1024];
            llvm_ty_str(g, fnty->params[q], lt, sizeof lt);
            str_addf(&call, ", %s %%a%zu", lt, q);
        }
        str_add(&call, ")");
        if (fnty->ret->kind == TK_UNIT) {
            emitf(&f, "%s", call.buf);
            str_add(out, "  ret void\n}\n\n");
        } else {
            char tr[32];
            emitf(&f, "%s = %s", fn_tmp(&f, tr, sizeof tr), call.buf);
            str_addf(out, "  ret %s %s\n}\n\n", frt, tr);
        }
        str_free(&call);
        fn_free(&f);
    }
}

/* Analyse d'une ligne d'en-tête « export def @nom = @interne(sig) ->
 * R » : mêmes conventions que declare_header_externs (préfixes de
 * mode compris). Rend faux si la ligne est illisible. */
static bool parse_export_line(Gen *g, const char *line, char **name, char **internal,
                              TType ***pts, int **modes, size_t *npts, TType **rt) {
    const char *at = strchr(line, '@');
    const char *eq = at ? strstr(at, " = @") : NULL;
    const char *lp = eq ? strchr(eq, '(') : NULL;
    const char *rp = lp ? match_paren(lp) : NULL;
    const char *ar = rp ? strstr(rp, "->") : NULL;
    if (!at || !eq || !lp || !rp || !ar) return false;
    *name = xstrndup(at + 1, (size_t)(eq - at - 1));
    *internal = xstrndup(eq + 4, (size_t)(lp - eq - 4));
    char *retstr = xstrdup(ar + 2);
    while (*retstr == ' ') memmove(retstr, retstr + 1, strlen(retstr));
    bool ok = true;
    *rt = parse_type_str(retstr, &ok);
    free(retstr);
    if (!ok || !*rt) return false;
    *pts = NULL;
    *modes = NULL;
    *npts = 0;
    if (rp > lp + 1) {
        const char *p = lp + 1;
        while (p < rp) {
            while (p < rp && (*p == ' ' || *p == ',')) p++;
            if (p >= rp) break;
            const char *start = p;
            int depth = 0;
            while (p < rp && (depth > 0 || *p != ',')) {
                if (*p == '[' || *p == '(') depth++;
                else if (*p == ']' || *p == ')') depth--;
                p++;
            }
            char *tok = xstrndup(start, (size_t)(p - start));
            int mode = TOM_FFI_BORROW;
            if (!strncmp(tok, "mut ", 4)) {
                mode = TOM_FFI_MUT;
                memmove(tok, tok + 4, strlen(tok + 4) + 1);
            } else if (!strncmp(tok, "owned ", 6)) {
                mode = TOM_FFI_OWNED;
                memmove(tok, tok + 6, strlen(tok + 6) + 1);
            } else if (!strncmp(tok, "out ", 4)) {
                mode = TOM_FFI_OUT;
                memmove(tok, tok + 4, strlen(tok + 4) + 1);
            }
            bool pok = true;
            TType *pt = parse_type_str(tok, &pok);
            free(tok);
            if (!pok || !pt) return false;
            *pts = realloc(*pts, (*npts + 1) * sizeof **pts);
            *modes = realloc(*modes, (*npts + 1) * sizeof **modes);
            if (!*pts || !*modes) exit(70);
            (*pts)[*npts] = pt;
            (*modes)[*npts] = mode;
            (*npts)++;
        }
    }
    (void)g;
    return true;
}

/* Adaptateurs d'entrée « @tom_cbin_<k> » (un par type fonction
 * distinct rencontré dans les exports) et enveloppes d'export :
 * fonction de nom EXACTEMENT le nom TOM, au prototype dérivé, qui
 * convertit les arguments C en valeurs TOM, appelle la fonction
 * interne et convertit le retour — miroir du backend C11. */
static void gen_ffi_adapters(Gen *g) {
    const TomIrModule *m = g->m;
    Str *out = &g->helpers;
    char **cbin_texts = NULL;
    size_t ncbin = 0, capcbin = 0;
    for (size_t e = 0; e < m->nexports; e++) {
        char *name = NULL, *internal = NULL;
        TType **pts = NULL, *rt = NULL;
        int *modes = NULL;
        size_t npts = 0;
        if (!parse_export_line(g, m->exports[e], &name, &internal, &pts, &modes, &npts,
                               &rt)) {
            g->failed = true;
            free(name);
            free(internal);
            continue;
        }
        /* Adaptateurs d'entrée des paramètres callbacks. */
        int *cbin_idx = calloc(npts ? npts : 1, sizeof *cbin_idx);
        if (!cbin_idx) exit(70);
        for (size_t q = 0; q < npts; q++) {
            cbin_idx[q] = -1;
            if (pts[q]->kind != TK_FUNC) continue;
            int found = -1;
            for (size_t k = 0; k < ncbin; k++)
                if (!strcmp(cbin_texts[k], pts[q]->text)) found = (int)k;
            if (found < 0) {
                if (ncbin == capcbin) {
                    capcbin = capcbin ? capcbin * 2 : 8;
                    cbin_texts = realloc(cbin_texts, capcbin * sizeof *cbin_texts);
                    if (!cbin_texts) exit(70);
                }
                found = (int)ncbin;
                cbin_texts[ncbin++] = xstrdup(pts[q]->text);
                /* Émission de l'adaptateur : signature interne des
                 * fermetures (env = pointeur C), appel du pointeur. */
                TType *ft = pts[q];
                char irt[1024], frt[1024];
                llvm_ty_str(g, ft->ret, irt, sizeof irt);
                ffi_ty_str(g, ft->ret, true, frt, sizeof frt);
                Str hdr;
                str_init(&hdr);
                str_addf(&hdr, "define private %s @tom_cbin_%d(ptr %%env", irt, found);
                for (size_t j = 0; j < ft->nparams; j++) {
                    char lt[1024];
                    llvm_ty_str(g, ft->params[j], lt, sizeof lt);
                    str_addf(&hdr, ", %s %%a%zu", lt, j);
                }
                str_add(&hdr, ") {\nentry:\n");
                str_add(out, hdr.buf);
                str_free(&hdr);
                Fn fa;
                fn_init(&fa, g, out);
                Str call;
                str_init(&call);
                str_addf(&call, "call %s %%env(", frt);
                for (size_t j = 0; j < ft->nparams; j++) {
                    char lt[1024];
                    ffi_ty_str(g, ft->params[j], false, lt, sizeof lt);
                    str_addf(&call, "%s%s %%a%zu", j ? ", " : "", lt, j);
                }
                str_add(&call, ")");
                if (ft->ret->kind == TK_UNIT) {
                    emitf(&fa, "%s", call.buf);
                    str_add(out, "  ret i8 0\n}\n\n");
                } else {
                    char tr[32];
                    emitf(&fa, "%s = %s", fn_tmp(&fa, tr, sizeof tr), call.buf);
                    str_addf(out, "  ret %s %s\n}\n\n", irt, tr);
                }
                str_free(&call);
                fn_free(&fa);
            }
            cbin_idx[q] = found;
        }
        /* Enveloppe. */
        char frt[1024];
        ffi_ty_str(g, rt, true, frt, sizeof frt);
        Str hdr;
        str_init(&hdr);
        str_addf(&hdr, "define %s @%s(", frt, name);
        for (size_t q = 0; q < npts; q++) {
            TType *pt = pts[q];
            if (q) str_add(&hdr, ", ");
            if (modes[q] == TOM_FFI_OUT) {
                str_addf(&hdr, "ptr %%p%zu", q);
            } else if (pt->kind == TK_ARRAY || pt->kind == TK_STRING) {
                str_addf(&hdr, "ptr %%p%zu, i64 %%p%zu_len", q, q);
            } else if (pt->kind == TK_FUNC) {
                str_addf(&hdr, "ptr %%p%zu", q);
            } else {
                char ft2[1024];
                ffi_ty_str(g, pt, false, ft2, sizeof ft2);
                str_addf(&hdr, "%s %%p%zu", ft2, q);
            }
        }
        str_add(&hdr, ") {\nentry:\n");
        str_add(out, hdr.buf);
        str_free(&hdr);
        Fn f;
        fn_init(&f, g, out);
        char vreg[64][32];
        char rbuf[32] = "";
        char curblk[32] = "entry"; /* bloc courant (phi des « out ») */
        for (size_t q = 0; q < npts; q++) {
            TType *pt = pts[q];
            int mode = modes[q];
            snprintf(vreg[q], sizeof vreg[q], "%%p%zu", q);
            if (pt->kind == TK_FUNC) {
                char t1[32], t2[32];
                emitf(&f, "%s = insertvalue { ptr, ptr } undef, ptr @tom_cbin_%d, 0",
                      fn_tmp(&f, t1, sizeof t1), cbin_idx[q]);
                emitf(&f, "%s = insertvalue { ptr, ptr } %s, ptr %%p%zu, 1",
                      fn_tmp(&f, t2, sizeof t2), t1, q);
                snprintf(vreg[q], sizeof vreg[q], "%s", t2);
            } else if (mode == TOM_FFI_OUT && pt->kind == TK_OPTION) {
                char pv[32], t1[32], t2[32], ne[32], tg[32];
                emitf(&f, "%s = load ptr, ptr %%p%zu", fn_tmp(&f, pv, sizeof pv), q);
                emitf(&f, "%s = icmp ne ptr %s, null", fn_tmp(&f, ne, sizeof ne), pv);
                emitf(&f, "%s = zext i1 %s to i8", fn_tmp(&f, tg, sizeof tg), ne);
                emitf(&f, "%s = insertvalue { i8, ptr } undef, i8 %s, 0",
                      fn_tmp(&f, t1, sizeof t1), tg);
                emitf(&f, "%s = insertvalue { i8, ptr } %s, ptr %s, 1",
                      fn_tmp(&f, t2, sizeof t2), t1, pv);
                snprintf(vreg[q], sizeof vreg[q], "%s", t2);
            } else if (mode == TOM_FFI_OUT && type_is_extern_struct(g, pt)) {
                /* Boîte fraîche si *p est NULL (phi sur les deux
                 * chemins), retenue équilibrant la libération du
                 * paramètre par l'appelé. */
                char v0[32], isn[32], szp[32], sz[32], nv[32], v2[32];
                char mt[1024];
                mirror_ty_str(g, pt, mt, sizeof mt);
                emitf(&f, "%s = load ptr, ptr %%p%zu", fn_tmp(&f, v0, sizeof v0), q);
                emitf(&f, "%s = icmp eq ptr %s, null", fn_tmp(&f, isn, sizeof isn), v0);
                str_addf(out, "  br i1 %s, label %%alloc%zu, label %%cont%zu\n", isn, q,
                         q);
                str_addf(out, "alloc%zu:\n", q);
                emitf(&f, "%s = getelementptr %s, ptr null, i32 1",
                      fn_tmp(&f, szp, sizeof szp), mt);
                emitf(&f, "%s = ptrtoint ptr %s to i64", fn_tmp(&f, sz, sizeof sz), szp);
                emitf(&f, "%s = call ptr @tom_ffi_alloc(i64 %s)",
                      fn_tmp(&f, nv, sizeof nv), sz);
                str_addf(out, "  br label %%cont%zu\n", q);
                str_addf(out, "cont%zu:\n", q);
                emitf(&f, "%s = phi ptr [ %s, %%%s ], [ %s, %%alloc%zu ]",
                      fn_tmp(&f, v2, sizeof v2), v0, curblk, nv, q);
                emitf(&f, "call ptr @tom_ffi_retain(ptr %s)", v2);
                snprintf(vreg[q], sizeof vreg[q], "%s", v2);
                snprintf(curblk, sizeof curblk, "cont%zu", q);
            } else if (mode == TOM_FFI_OUT) {
                char lt[1024], vv[32];
                llvm_ty_str(g, pt, lt, sizeof lt);
                emitf(&f, "%s = load %s, ptr %%p%zu", fn_tmp(&f, vv, sizeof vv), lt, q);
                snprintf(vreg[q], sizeof vreg[q], "%s", vv);
            } else if (pt->kind == TK_ARRAY) {
                long esz = 0, eal = 0;
                size_align(g, pt->a, &esz, &eal);
                char vv[32];
                emitf(&f, "%s = call ptr @tom_ffi_arr_from(ptr %%p%zu, i64 %%p%zu_len, "
                          "i64 %ld)",
                      fn_tmp(&f, vv, sizeof vv), q, q, esz);
                if (mode == TOM_FFI_MUT) emitf(&f, "call ptr @tom_arr_retain(ptr %s)", vv);
                snprintf(vreg[q], sizeof vreg[q], "%s", vv);
            } else if (pt->kind == TK_STRING) {
                char vv[32];
                emitf(&f, "%s = call ptr @tom_ffi_str_from(ptr %%p%zu, i64 %%p%zu_len)",
                      fn_tmp(&f, vv, sizeof vv), q, q);
                if (mode == TOM_FFI_MUT) emitf(&f, "call ptr @tom_str_retain(ptr %s)", vv);
                snprintf(vreg[q], sizeof vreg[q], "%s", vv);
            } else if (pt->kind == TK_OPTION) {
                char t1[32], t2[32], ne[32], tg[32];
                emitf(&f, "%s = icmp ne ptr %%p%zu, null", fn_tmp(&f, ne, sizeof ne), q);
                emitf(&f, "%s = zext i1 %s to i8", fn_tmp(&f, tg, sizeof tg), ne);
                emitf(&f, "%s = insertvalue { i8, ptr } undef, i8 %s, 0",
                      fn_tmp(&f, t1, sizeof t1), tg);
                emitf(&f, "%s = insertvalue { i8, ptr } %s, ptr %%p%zu, 1",
                      fn_tmp(&f, t2, sizeof t2), t1, q);
                snprintf(vreg[q], sizeof vreg[q], "%s", t2);
            } else if (type_is_extern_struct(g, pt) && mode != TOM_FFI_OWNED) {
                emitf(&f, "call ptr @tom_ffi_retain(ptr %%p%zu)", q);
            }
        }
        /* Appel de la fonction interne. */
        {
            char irt[1024];
            llvm_ty_str(g, rt, irt, sizeof irt);
            Str call;
            str_init(&call);
            str_addf(&call, "call %s @%s(", irt, internal);
            for (size_t q = 0; q < npts; q++) {
                char lt[1024];
                llvm_ty_str(g, pts[q], lt, sizeof lt);
                str_addf(&call, "%s%s %s", q ? ", " : "", lt, vreg[q]);
            }
            str_add(&call, ")");
            if (rt->kind == TK_UNIT) {
                emitf(&f, "%s", call.buf);
            } else {
                emitf(&f, "%s = %s", fn_tmp(&f, rbuf, sizeof rbuf), call.buf);
            }
            str_free(&call);
        }
        /* Répercussions « mut » / « out ». */
        for (size_t q = 0; q < npts; q++) {
            TType *pt = pts[q];
            int mode = modes[q];
            if (mode == TOM_FFI_OUT) {
                if (pt->kind == TK_OPTION) {
                    char tg[32], vv[32], ne[32], sel[32];
                    emitf(&f, "%s = extractvalue { i8, ptr } %s, 0",
                          fn_tmp(&f, tg, sizeof tg), vreg[q]);
                    emitf(&f, "%s = extractvalue { i8, ptr } %s, 1",
                          fn_tmp(&f, vv, sizeof vv), vreg[q]);
                    emitf(&f, "%s = icmp ne i8 %s, 0", fn_tmp(&f, ne, sizeof ne), tg);
                    emitf(&f, "%s = select i1 %s, ptr %s, ptr null",
                          fn_tmp(&f, sel, sizeof sel), ne, vv);
                    emitf(&f, "store ptr %s, ptr %%p%zu", sel, q);
                } else {
                    char lt[1024];
                    llvm_ty_str(g, pt, lt, sizeof lt);
                    emitf(&f, "store %s %s, ptr %%p%zu", lt, vreg[q], q);
                }
            } else if (mode == TOM_FFI_MUT && pt->kind == TK_ARRAY) {
                long esz = 0, eal = 0;
                size_align(g, pt->a, &esz, &eal);
                char dp[32], nb[32];
                emitf(&f, "%s = call ptr @tom_ffi_arr_data(ptr %s)",
                      fn_tmp(&f, dp, sizeof dp), vreg[q]);
                emitf(&f, "%s = mul i64 %%p%zu_len, %ld", fn_tmp(&f, nb, sizeof nb), q,
                      esz);
                emitf(&f, "call void @llvm.memcpy.p0.p0.i64(ptr %%p%zu, ptr %s, i64 %s, "
                          "i1 false)",
                      q, dp, nb);
                emitf(&f, "call void @tom_arr_release(ptr %s)", vreg[q]);
            } else if (mode == TOM_FFI_MUT && pt->kind == TK_STRING) {
                char dp[32];
                emitf(&f, "%s = call ptr @tom_ffi_str_data(ptr %s)",
                      fn_tmp(&f, dp, sizeof dp), vreg[q]);
                emitf(&f, "call void @llvm.memcpy.p0.p0.i64(ptr %%p%zu, ptr %s, i64 "
                          "%%p%zu_len, i1 false)",
                      q, dp, q);
                emitf(&f, "call void @tom_str_release(ptr %s)", vreg[q]);
            }
        }
        if (rt->kind == TK_UNIT) {
            str_add(out, "  ret void\n}\n\n");
        } else if (rt->kind == TK_OPTION) {
            char tg[32], vv[32], ne[32], sel[32];
            Fn *fp = &f;
            emitf(fp, "%s = extractvalue { i8, ptr } %s, 0", fn_tmp(fp, tg, sizeof tg),
                  rbuf);
            emitf(fp, "%s = extractvalue { i8, ptr } %s, 1", fn_tmp(fp, vv, sizeof vv),
                  rbuf);
            emitf(fp, "%s = icmp ne i8 %s, 0", fn_tmp(fp, ne, sizeof ne), tg);
            emitf(fp, "%s = select i1 %s, ptr %s, ptr null", fn_tmp(fp, sel, sizeof sel),
                  ne, vv);
            str_addf(out, "  ret ptr %s\n}\n\n", sel);
        } else {
            str_addf(out, "  ret %s %s\n}\n\n", frt, rbuf);
        }
        fn_free(&f);
        free(cbin_idx);
        free(name);
        free(internal);
        free(pts);
        free(modes);
    }
    for (size_t k = 0; k < ncbin; k++) free(cbin_texts[k]);
    free(cbin_texts);
}

/* ------------------------------------------------------------------ */
/* Déclarations du runtime et point d'entrée                           */

static const char RT_DECLS[] =
    "declare ptr @malloc(i64)\n"
    "declare void @tom_rt_init(i32, ptr, ptr)\n"
    "declare i32 @tom_rt_exit_code(i64, i32, i32)\n"
    "declare void @tom_rt_fail(ptr, i32, i32, ptr, ...) #0\n"
    "declare void @tom_rt_unreachable(i32, i32) #0\n"
    "declare ptr @tom_str_lit(ptr, i64)\n"
    "declare ptr @tom_str_retain(ptr)\n"
    "declare void @tom_str_release(ptr)\n"
    "declare i1 @tom_str_eq(ptr, ptr)\n"
    "declare ptr @tom_arr_new(i64, i64, ptr, ptr)\n"
    "declare i64 @tom_arr_len(ptr)\n"
    "declare ptr @tom_arr_retain(ptr)\n"
    "declare void @tom_arr_release(ptr)\n"
    "declare void @tom_arr_detach(ptr)\n"
    "declare ptr @tom_arr_push(ptr, ptr)\n"
    "declare ptr @tom_arr_push_owned(ptr, ptr)\n"
    "declare ptr @tom_arr_at(ptr, i64, i32, i32)\n"
    "declare i64 @tom_add_i64(i64, i64, i32, i32)\n"
    "declare i64 @tom_sub_i64(i64, i64, i32, i32)\n"
    "declare i64 @tom_mul_i64(i64, i64, i32, i32)\n"
    "declare i64 @tom_div_i64(i64, i64, i32, i32)\n"
    "declare i64 @tom_mod_i64(i64, i64, i32, i32)\n"
    "declare i64 @tom_neg_i64(i64, i32, i32)\n"
    "declare i64 @tom_add_u64(i64, i64, i32, i32)\n"
    "declare i64 @tom_sub_u64(i64, i64, i32, i32)\n"
    "declare i64 @tom_mul_u64(i64, i64, i32, i32)\n"
    "declare i64 @tom_div_u64(i64, i64, i32, i32)\n"
    "declare i64 @tom_mod_u64(i64, i64, i32, i32)\n"
    "declare ptr @tom_b_to_string(i64)\n"
    /* 1.3 (FFI) : aides boîte et marshalling des prototypes dérivés. */
    "declare ptr @tom_ffi_alloc(i64)\n"
    "declare void @tom_ffi_free(ptr)\n"
    "declare ptr @tom_ffi_retain(ptr)\n"
    "declare ptr @tom_ffi_arr_data(ptr)\n"
    "declare ptr @tom_ffi_str_data(ptr)\n"
    /* 1.3 niveau C : conversions d'entrée des enveloppes d'export. */
    "declare ptr @tom_ffi_arr_from(ptr, i64, i64)\n"
    "declare ptr @tom_ffi_str_from(ptr, i64)\n"
    "declare void @llvm.memcpy.p0.p0.i64(ptr, ptr, i64, i1 immarg)\n"
    "declare ptr @tom_b_cstr_to_string(ptr)\n"
    "declare ptr @tom_b_str_as_cstr(ptr)\n"
    "declare i8 @tom_b_assert(i1, ptr, i32, i32)\n"
    "declare i64 @tom_b_stdout_write(ptr)\n"
    "declare i64 @tom_b_abs(i64, i32, i32)\n"
    "declare double @sqrt(double)\n"
    "declare double @sin(double)\n"
    "declare double @cos(double)\n"
    "declare double @log(double)\n"
    "declare double @pow(double, double)\n"
    /* 1.5 ([prelude_1_5], OD-100) : libm et horloge temps réel. */
    "declare double @exp(double)\n"
    "declare double @tan(double)\n"
    "declare double @asin(double)\n"
    "declare double @acos(double)\n"
    "declare double @atan(double)\n"
    "declare double @atan2(double, double)\n"
    "declare double @hypot(double, double)\n"
    "declare double @floor(double)\n"
    "declare double @ceil(double)\n"
    "declare double @trunc(double)\n"
    "declare double @round(double)\n"
    "declare i64 @tom_b_realtime_ns()\n"
    "declare void @tom_b_stdin_read_line(" TOM_LLVM_SRET_PTR_ERR ")\n"
    "declare void @tom_b_parse_int(" TOM_LLVM_SRET_INT_ERR ", ptr)\n"
    "declare void @tom_b_parse_float(" TOM_LLVM_SRET_FLOAT_ERR ", ptr)\n"
    "declare i64 @tom_b_arg_count()\n"
    "declare " TOM_LLVM_ARG_RET " @tom_b_arg(i64)\n"
    "declare i64 @tom_b_random_int(i64, i64, i32, i32)\n"
    "declare i64 @tom_b_min(i64, i64)\n"
    "declare i64 @tom_b_max(i64, i64)\n"
    "declare double @tom_b_int_to_float(i64)\n"
    "declare i64 @tom_b_float_to_int(double, i32, i32)\n"
    "declare i64 @tom_b_int_to_uint(i64, i32, i32)\n"
    "declare i64 @tom_b_uint_to_int(i64, i32, i32)\n"
    "declare i8 @tom_b_int_to_byte(i64, i32, i32)\n"
    "declare ptr @tom_b_float_to_string(double)\n"
    "declare ptr @tom_b_uint_to_string(i64)\n"
    "declare ptr @tom_b_bool_to_string(i1)\n"
    "declare ptr @tom_b_concat(ptr, ptr)\n"
    "declare i64 @tom_b_byte_len(ptr)\n"
    "declare i64 @tom_b_bit_and(i64, i64)\n"
    "declare i64 @tom_b_bit_or(i64, i64)\n"
    "declare i64 @tom_b_bit_xor(i64, i64)\n"
    "declare i64 @tom_b_bit_not(i64)\n"
    "declare i64 @tom_b_shl(i64, i64, i32, i32)\n"
    "declare i64 @tom_b_shr(i64, i64, i32, i32)\n"
    "declare void @tom_b_read_file(" TOM_LLVM_SRET_PTR_ERR ", ptr)\n"
    "declare i64 @tom_b_write_file(ptr, ptr)\n"
    "declare void @tom_b_read_file_text(" TOM_LLVM_SRET_PTR_ERR ", ptr)\n"
    "declare i64 @tom_b_write_file_text(ptr, ptr)\n"
    "declare ptr @tom_b_string_bytes(ptr)\n"
    "declare void @tom_b_string_from_bytes(" TOM_LLVM_SRET_PTR_ERR ", ptr)\n"
    "declare i64 @tom_b_byte_at(ptr, i64, i32, i32)\n"
    "declare i64 @tom_b_monotonic_ns()\n"
    "declare i1 @tom_b_path_exists(ptr)\n"
    "declare i1 @tom_b_path_is_dir(ptr)\n"
    "declare void @tom_b_list_dir(" TOM_LLVM_SRET_PTR_ERR ", ptr)\n"
    "declare i64 @tom_b_create_dir(ptr)\n"
    "declare i64 @tom_b_remove_file(ptr)\n"
    "declare i64 @tom_b_remove_dir(ptr)\n"
    "attributes #0 = { noreturn }\n";

/* 0.6 (OD-079) : fonctions externes déclarées dans l'en-tête IR
 * (« extern def @nom(...) -> R »). Elles sont déclarées dans le .ll
 * dès le départ, avec la signature de l'en-tête — en particulier un
 * retour Unit y devient « void », ce que le mécanisme de déclaration
 * à la demande du site d'appel ne peut pas deviner (il typerait le
 * résultat i8). Ce registre sert aussi à traduire les appels Unit :
 * « call void » suivi de la constante unité pour le registre IR. */
static char **g_ext_names;
static bool *g_ext_unitret;
/* 1.3 (FFI-D) : signature TOM de chaque extern de l'en-tête — les
 * sites d'appel en dérivent le marshalling (expansion Array/String,
 * marshalling Option) ; les tableaux g_ext_params / g_ext_nparams /
 * g_ext_ret sont déclarés plus haut (consultés par les appels). */
static size_t g_next;

static bool ext_unitret(const char *name) {
    for (size_t i = 0; i < g_next; i++)
        if (!strcmp(g_ext_names[i], name)) return g_ext_unitret[i];
    return false;
}

static long ext_find(const char *name) {
    for (size_t i = 0; i < g_next; i++)
        if (!strcmp(g_ext_names[i], name)) return (long)i;
    return -1;
}

/* Prototype LLVM dérivé d'un paramètre TOM d'extern (FFI-D) :
 * Array[T] et String deviennent « ptr, i64 » ; tout le reste suit
 * llvm_ty_str (Option[opaque], opaque, « extern struct », CString :
 * « ptr » ; scalaires inchangés). 1.3 niveau B : « out » devient un
 * « ptr » unique (adresse de l'emplacement à écrire) ; « mut » et
 * « owned » ne changent pas le prototype LLVM (la constance n'existe
 * pas sur les pointeurs opaques ; « owned » est un effet de
 * discipline, sans effet de code ici comme en C11). */
static void ext_param_proto(Gen *g, TType *pt, int mode, Str *dc, bool *first) {
    if (pt->kind == TK_FUNC) {
        /* 1.3 niveau C (FFI-G-01) : callback — pointeur de fonction,
         * jamais la paire de fermeture interne. */
        str_addf(dc, "%sptr", *first ? "" : ", ");
    } else if (mode == TOM_FFI_OUT) {
        str_addf(dc, "%sptr", *first ? "" : ", ");
    } else if (pt->kind == TK_ARRAY || pt->kind == TK_STRING) {
        str_addf(dc, "%sptr, i64", *first ? "" : ", ");
    } else {
        char at2[1024];
        llvm_ty_str(g, pt, at2, sizeof at2);
        str_addf(dc, "%s%s", *first ? "" : ", ", at2);
    }
    *first = false;
}

static void declare_header_externs(Gen *g) {
    const TomIrModule *m = g->m;
    for (size_t i = 0; i < m->nexterns; i++) {
        const char *line = m->externs[i];
        const char *at = strchr(line, '@');
        const char *lp = at ? strchr(at, '(') : NULL;
        const char *rp = lp ? match_paren(lp) : NULL;
        const char *ar = rp ? strstr(rp, "->") : NULL;
        if (!at || !lp || !rp || !ar) { g->failed = true; continue; }
        char *name = xstrndup(at + 1, (size_t)(lp - at - 1));
        char *retstr = xstrdup(ar + 2);
        /* Retire les espaces de tête du type de retour. */
        while (*retstr == ' ') memmove(retstr, retstr + 1, strlen(retstr));
        bool ok = true;
        TType *rt = parse_type_str(retstr, &ok);
        if (!ok || !rt) { g->failed = true; free(name); free(retstr); continue; }
        bool unitret = rt->kind == TK_UNIT;
        char clt[1024];
        if (unitret) snprintf(clt, sizeof clt, "void");
        else llvm_ty_str(g, rt, clt, sizeof clt);
        /* Paramètres TOM : découpe en tenant compte des crochets et
         * parenthèses imbriqués (Option[…], Array[…]). 1.3 niveau B :
         * un préfixe de mode (« mut » / « owned » / « out ») peut
         * précéder le type ; il est retiré du jeton et enregistré. */
        TType **pts = NULL;
        int *modes = NULL;
        size_t npts = 0;
        if (rp > lp + 1) {
            const char *p = lp + 1;
            while (p < rp) {
                while (p < rp && (*p == ' ' || *p == ',')) p++;
                if (p >= rp) break;
                const char *start = p;
                int depth = 0;
                while (p < rp && (depth > 0 || *p != ',')) {
                    if (*p == '[' || *p == '(') depth++;
                    else if (*p == ']' || *p == ')') depth--;
                    p++;
                }
                char *tok = xstrndup(start, (size_t)(p - start));
                int mode = TOM_FFI_BORROW;
                if (!strncmp(tok, "mut ", 4)) {
                    mode = TOM_FFI_MUT;
                    memmove(tok, tok + 4, strlen(tok + 4) + 1);
                } else if (!strncmp(tok, "owned ", 6)) {
                    mode = TOM_FFI_OWNED;
                    memmove(tok, tok + 6, strlen(tok + 6) + 1);
                } else if (!strncmp(tok, "out ", 4)) {
                    mode = TOM_FFI_OUT;
                    memmove(tok, tok + 4, strlen(tok + 4) + 1);
                }
                bool pok = true;
                TType *pt = parse_type_str(tok, &pok);
                free(tok);
                if (!pok || !pt) { g->failed = true; break; }
                pts = realloc(pts, (npts + 1) * sizeof *pts);
                modes = realloc(modes, (npts + 1) * sizeof *modes);
                if (!pts || !modes) exit(70);
                pts[npts] = pt;
                modes[npts] = mode;
                npts++;
            }
        }
        Str dc;
        str_init(&dc);
        str_addf(&dc, "declare %s @%s(", clt, name);
        bool first = true;
        for (size_t q = 0; q < npts; q++)
            ext_param_proto(g, pts[q], modes ? modes[q] : TOM_FFI_BORROW, &dc, &first);
        str_add(&dc, ")\n");
        str_add(&g->decls_rt, dc.buf);
        str_free(&dc);
        char key[1200];
        snprintf(key, sizeof key, "extern:%s", name);
        if (!gen_key_seen(g, key)) gen_key_add(g, key);
        g_ext_names = realloc(g_ext_names, (g_next + 1) * sizeof *g_ext_names);
        g_ext_unitret = realloc(g_ext_unitret, (g_next + 1) * sizeof *g_ext_unitret);
        g_ext_params = realloc(g_ext_params, (g_next + 1) * sizeof *g_ext_params);
        g_ext_nparams = realloc(g_ext_nparams, (g_next + 1) * sizeof *g_ext_nparams);
        g_ext_ret = realloc(g_ext_ret, (g_next + 1) * sizeof *g_ext_ret);
        g_ext_modes = realloc(g_ext_modes, (g_next + 1) * sizeof *g_ext_modes);
        if (!g_ext_names || !g_ext_unitret || !g_ext_params ||
            !g_ext_nparams || !g_ext_ret || !g_ext_modes)
            exit(70);
        g_ext_names[g_next] = name;
        g_ext_unitret[g_next] = unitret;
        g_ext_params[g_next] = pts;
        g_ext_nparams[g_next] = npts;
        g_ext_ret[g_next] = rt;
        g_ext_modes[g_next] = modes;
        g_next++;
        free(retstr);
    }
}

bool tom_llvmgen(FILE *out, const TomIrModule *m, const char *rt_file, int main_line,
                 int main_col, bool shared) {
    Gen g;
    memset(&g, 0, sizeof g);
    g.m = m;
    g.shared = shared;
    str_init(&g.types);
    str_init(&g.globals);
    str_init(&g.decls_rt);
    str_init(&g.funcs);
    str_init(&g.helpers);
    g.decls = calloc(m->ntypes ? m->ntypes : 1, sizeof *g.decls);
    if (!g.decls) exit(70);
    for (size_t i = 0; i < m->ntypes; i++) parse_decl(&g, &m->types[i]);

    /* Définitions des types nommés. */
    for (size_t i = 0; i < g.ndecls; i++) {
        UDecl *d = &g.decls[i];
        if (d->is_opaque) continue; /* 1.3 : aucun type nommé, valeur « ptr » */
        if (!d->is_enum) {
            if (d->nfields == 0) {
                str_addf(&g.types, "%%ty.%s = type { i8 }\n", d->mangled);
            } else {
                str_addf(&g.types, "%%ty.%s = type { ", d->mangled);
                for (size_t q = 0; q < d->nfields; q++) {
                    if (q) str_add(&g.types, ", ");
                    /* 1.3 : dans le miroir d'un « extern struct », un
                     * champ imbriqué est le type miroir nommé (par
                     * valeur) ; partout ailleurs llvm_type_into. */
                    if (d->is_extern_struct && type_is_extern_struct(&g, d->fields[q])) {
                        char mt[1024];
                        mirror_ty_str(&g, d->fields[q], mt, sizeof mt);
                        str_add(&g.types, mt);
                    } else {
                        llvm_type_into(&g, d->fields[q], &g.types);
                    }
                }
                str_add(&g.types, " }\n");
            }
        } else {
            long end = 8;
            TType fake = {0};
            fake.kind = TK_USER;
            fake.text = (char *)"";
            /* Retrouve la taille via un type utilisateur factice lié à
             * cette déclaration. */
            fake.decl = (int)i;
            long sz, al;
            /* size_align sur un type dont user_base est NULL échouerait :
             * on calcule directement l'extrémité des charges. */
            (void)fake;
            for (size_t v = 0; v < d->nvars; v++) {
                if (d->ncharges[v] == 0) continue;
                long last = charge_offset(&g, d, v, d->ncharges[v] - 1);
                long s, a;
                size_align(&g, d->charges[v][d->ncharges[v] - 1], &s, &a);
                if (last + s > end) end = last + s;
            }
            (void)sz;
            (void)al;
            if (end <= 8) {
                str_addf(&g.types, "%%ty.%s = type { i8, [7 x i8] }\n", d->mangled);
            } else {
                long total = align_up(end, 8);
                str_addf(&g.types, "%%ty.%s = type { i8, [7 x i8], [%ld x i64] }\n", d->mangled,
                         (total - 8) / 8);
            }
        }
    }

    /* Constantes fixes des contrats (référencées par check.contract). */
    str_add(&g.globals,
            "@.str.code011 = private unnamed_addr constant [12 x i8] c\"TOM-RUN-011\\00\"\n"
            "@.str.pcts = private unnamed_addr constant [3 x i8] c\"%s\\00\"\n");

    /* 0.6 (OD-079) : déclarations des externs de l'en-tête IR. */
    declare_header_externs(&g);

    /* Fonctions : analyse des en-têtes puis traduction. */
    g_funcs = calloc(m->nfuncs ? m->nfuncs : 1, sizeof *g_funcs);
    if (!g_funcs) exit(70);
    g_nfuncs = m->nfuncs;
    for (size_t i = 0; i < m->nfuncs; i++) parse_header(&g, &m->funcs[i], &g_funcs[i]);
    for (size_t i = 0; i < m->nfuncs; i++) translate_func(&g, &m->funcs[i], &g_funcs[i]);
    gen_adapters(&g);

    /* Point d'entrée C — absent en mode --shared (FFI-G-11). */
    if (g.shared) {
        /* Rien : la bibliothèque n'a pas de « main ». */
    } else if (m->entry) {
        char gn[64];
        str_global(&g, (const unsigned char *)rt_file, strlen(rt_file), gn, sizeof gn);
        str_addf(&g.funcs,
                 "define i32 @main(i32 %%argc, ptr %%argv) {\nentry:\n"
                 "  call void @tom_rt_init(i32 %%argc, ptr %%argv, ptr %s)\n"
                 "  %%r = call i64 @%s()\n"
                 "  %%c = call i32 @tom_rt_exit_code(i64 %%r, i32 %d, i32 %d)\n"
                 "  ret i32 %%c\n}\n",
                 gn, m->entry, main_line, main_col);
    } else {
        g.failed = true;
    }

    /* Assemblage. */
    fprintf(out, "; TOM — LLVM IR produit par le backend LLVM (OD-078)\n"
                 "; source : %s\n"
                 "target datalayout = \"%s\"\n"
                 "target triple = \"%s\"\n\n",
            m->source_name, TOM_LLVM_DATALAYOUT, TOM_LLVM_TRIPLE);
    fputs(g.types.buf, out);
    if (g.types.len) fputc('\n', out);
    fputs(g.globals.buf, out);
    if (g.globals.len) fputc('\n', out);
    fputs(RT_DECLS, out);
    fputs(g.decls_rt.buf, out);
    fputc('\n', out);
    fputs(g.funcs.buf, out);
    fputs(g.helpers.buf, out);

    /* Libération de tout ce que la génération a alloué. */
    for (size_t i = 0; i < g.ndecls; i++) {
        UDecl *d = &g.decls[i];
        free(d->mangled);
        free(d->fields);
        for (size_t v = 0; v < d->nvars; v++) {
            free(d->vnames[v]);
            free(d->charges[v]);
        }
        free(d->vnames);
        free(d->charges);
        free(d->ncharges);
    }
    free(g.decls);
    for (size_t i = 0; i < g_nfuncs; i++) {
        free(g_funcs[i].name);
        for (size_t q = 0; q < g_funcs[i].nparams; q++) free(g_funcs[i].pnames[q]);
        free(g_funcs[i].pnames);
        free(g_funcs[i].ptypes);
    }
    free(g_funcs);
    g_funcs = NULL;
    g_nfuncs = 0;
    for (size_t i = 0; i < g_next; i++) {
        free(g_ext_names[i]);
        if (g_ext_params) free(g_ext_params[i]);
        if (g_ext_modes) free(g_ext_modes[i]);
    }
    free(g_ext_names);
    free(g_ext_unitret);
    free(g_ext_params);
    free(g_ext_nparams);
    free(g_ext_ret);
    free(g_ext_modes);
    g_ext_names = NULL;
    g_ext_unitret = NULL;
    g_ext_params = NULL;
    g_ext_nparams = NULL;
    g_ext_ret = NULL;
    g_ext_modes = NULL;
    g_next = 0;
    for (size_t i = 0; i < g.nkeys; i++) free(g.gen_keys[i]);
    free(g.gen_keys);
    for (size_t i = 0; i < g.nclo; i++) {
        free(g.clo_targets[i]);
        free(g_clo_caps[i]);
    }
    free(g.clo_targets);
    free(g_clo_fnty);
    free(g_clo_caps);
    free(g_clo_ncaps);
    /* 1.3 niveau C : registre des cibles callbacks. */
    for (size_t i = 0; i < g.ncb; i++) free(g.cb_targets[i]);
    free(g.cb_targets);
    g_clo_fnty = NULL;
    g_clo_caps = NULL;
    g_clo_ncaps = NULL;
    for (size_t i = 0; i < tt_arena_n; i++) {
        TType *tt = tt_arena[i];
        free(tt->text);
        free(tt->user_base);
        free(tt->user_mod);
        free(tt->params);
        free(tt->args);
        free(tt);
    }
    free(tt_arena);
    tt_arena = NULL;
    tt_arena_n = tt_arena_cap = 0;

    bool ok = !g.failed;
    if (!ok && getenv("TOM_LLVMGEN_DEBUG") && g.dbg_line)
        fprintf(stderr, "llvmgen: échec près de : %s\n", g.dbg_fail ? g.dbg_fail : g.dbg_line);
    str_free(&g.types);
    str_free(&g.globals);
    str_free(&g.decls_rt);
    str_free(&g.funcs);
    str_free(&g.helpers);
    return ok;
}
