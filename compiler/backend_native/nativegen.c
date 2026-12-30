/* TOM 2.0 — backend natif x86-64 (étape 2 : couverture complète ;
 * étape 3, marche A : patron accumulateur array_push porté de
 * llvmgen, avec tolérance du release intermédiaire pour les places
 * en champ de struct — voir la section « Patron accumulateur »).
 * Voir nativegen.h.
 *
 * Le texte produit ici passe ensuite par regopt.c, qui remplace les
 * cases de pile par des registres (voir regopt.h), sous System V
 * comme sous Win64. Les lignes « tom_retain » / « tom_release » et
 * les annotations « # a= s= f= » lui sont destinées.
 *
 * Modèle d'exécution : chaque valeur de l'IR (emplacement %s,
 * temporaire %t, paramètre %a/%c) vit dans une zone de pile de sa
 * fonction, de la taille exacte de son type (disposition C, miroir
 * du backend LLVM : Option = (i8, T), Result = (i8, T, E), struct et
 * enum utilisateur selon leurs déclarations). Les appels — fonctions
 * TOM, aides du runtime C, fermetures, externes FFI — suivent la
 * convention System V complète : classification par huit-octets
 * (INTEGER/SSE/MEMORY), retour par registres ou pointeur caché
 * (sret), arguments passés par la pile au-delà des registres.
 *
 * Les aides spécialisées (égalité profonde, retain/release par type,
 * rappels d'éléments de tableau, adaptateurs de fermetures,
 * trampolines de callbacks C, opérations fonctionnelles OD-076) sont
 * générées en assembleur dans le même fichier, nommées par le mangle
 * du type et une empreinte de son texte canonique : la sortie ne
 * dépend que du module IR (génération déterministe, idée Pomar).
 *
 * Les garanties du langage sont préservées par construction :
 * l'arithmétique vérifiée appelle les mêmes aides du runtime que
 * les autres backends (tom_add_i64, …) avec la position portée par
 * l'instruction ; seules les formes « n » (prouvées par la passe
 * PGO, OD-096) deviennent des instructions machine directes ; les
 * contrats passent par tom_rt_fail avec le même message que les
 * autres backends. Toute forme non couverte fait échouer la
 * génération (TOM-BUILD-006 côté pilote), jamais de silence. */
#define _POSIX_C_SOURCE 200809L
#include "nativegen.h"
#include "regopt.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* ABI cible : System V (ELF, Linux) ou Windows x64 (COFF)             */
/*                                                                      */
/* Sous Windows, l'assembleur produit doit suivre la convention         */
/* d'appel Windows x64 (registres d'arguments par position rcx/rdx/     */
/* r8/r9 ou xmm0-3, ombre de 32 octets à chaque appel, agrégats de       */
/* taille hors {1,2,4,8} octets passés par référence ou rendus par      */
/* pointeur caché) et les directives COFF (.def/.scl/.type 32/.endef,   */
/* .section .rdata,"dr"). Le chemin System V est conservé tel quel      */
/* hors Windows. Les règles Win64 appliquées ici ont été vérifiées      */
/* empiriquement contre clang (zig cc -S) : voir le journal de commit.  */
#if defined(_WIN32) && defined(__x86_64__)
#define TOM_NATWIN 1
#endif

#ifdef TOM_NATWIN
#define ABI_SHADOW 32 /* ombre réservée par l'appelant à chaque call */
#define ABI_SRET_REG "%rcx" /* pointeur caché de retour (position 0) */
#define ABI_NARG_REG 4
/* Registres d'arguments des aides générées (positions 0..3). */
#define H_ARG0 "%rcx"
#define H_ARG1 "%rdx"
#define H_ARG2 "%r8"
#define H_ARG3 "%r9"
#define H_ARG0_32 "%ecx"
#define H_ARG1_32 "%edx"
#define H_ARG2_32 "%r8d"
#define H_ARG3_32 "%r9d"
#else
#define ABI_SHADOW 0
#define ABI_SRET_REG "%rdi"
#define ABI_NARG_REG 6
#define H_ARG0 "%rdi"
#define H_ARG1 "%rsi"
#define H_ARG2 "%rdx"
#define H_ARG3 "%rcx"
#define H_ARG0_32 "%edi"
#define H_ARG1_32 "%esi"
#define H_ARG2_32 "%edx"
#define H_ARG3_32 "%ecx"
#endif

/* Numéros des registres d'argument au sens de regopt.c (rax 0,
 * rcx 1, rdx 2, rbx 3, rsp 4, rbp 5, rsi 6, rdi 7, r8 8, r9 9,
 * r10 10, r11 11), dans l'ordre des positions de l'ABI, et masques
 * d'annotation « # a= » pour un, deux ou quatre arguments. */
#ifdef TOM_NATWIN
static const int ARGNO[4] = {1, 2, 8, 9};
#else
static const int ARGNO[6] = {7, 6, 2, 1, 8, 9};
#endif
#define RO_M1 (1u << ARGNO[0])
#define RO_M2 (RO_M1 | (1u << ARGNO[1]))
#define RO_M4 (RO_M2 | (1u << ARGNO[2]) | (1u << ARGNO[3]))

/* ------------------------------------------------------------------ */
/* Chaînes dynamiques (même discipline que les autres backends)        */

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

static void str_grow(Str *s, size_t need) {
    if (s->len + need + 1 > s->cap) {
        while (s->len + need + 1 > s->cap) s->cap *= 2;
        s->buf = realloc(s->buf, s->cap);
        if (!s->buf) exit(70);
    }
}

static void str_addn(Str *s, const char *p, size_t n) {
    str_grow(s, n);
    memcpy(s->buf + s->len, p, n);
    s->len += n;
    s->buf[s->len] = '\0';
}

static void str_add(Str *s, const char *p) { str_addn(s, p, strlen(p)); }

static void str_addf(Str *s, const char *fmt, ...) {
    char tmp[8192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    str_add(s, tmp);
}

static void str_free(Str *s) {
    free(s->buf);
    s->buf = NULL;
    s->len = s->cap = 0;
}

static char *xstrndup(const char *s, size_t n) {
    char *d = malloc(n + 1);
    if (!d) exit(70);
    memcpy(d, s, n);
    d[n] = '\0';
    return d;
}

static char *xstrdup(const char *s) { return xstrndup(s, strlen(s)); }

/* ------------------------------------------------------------------ */
/* Types TOM (analysés depuis leur forme textuelle canonique)          */
/* Portage fidèle de l'analyseur du backend LLVM : mêmes règles de    */
/* disposition, mêmes mangles, même résolution des déclarations.      */

typedef enum {
    TK_INT, TK_UINT, TK_FLOAT, TK_BOOL, TK_STRING, TK_UNIT, TK_BYTE,
    TK_IOERR, TK_PARSEERR, TK_OPTION, TK_RESULT, TK_ARRAY, TK_FUNC, TK_USER,
    TK_CSTRING /* « const char * » — un pointeur */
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
    bool is_opaque;        /* « type @… = opaque » (extern type) */
    bool is_extern_struct; /* « type @… = extern struct {…} » */
    /* struct */
    TType **fields;
    size_t nfields;
    /* enum */
    char **vnames;
    TType ***charges;
    size_t *ncharges;
    size_t nvars;
} UDecl;

/* Analyse d'un type : curseur sur la chaîne. */
typedef struct {
    const char *p;
    bool ok;
} TParse;

static void tp_skip(TParse *t) {
    while (*t->p == ' ') t->p++;
}

/* Découpe une liste séparée par des virgules au niveau supérieur
 * (crochets et parenthèses équilibrés). */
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

static TType *new_ttype(TKind k, const char *start, const char *end) {
    TType *tt = calloc(1, sizeof *tt);
    if (!tt) exit(70);
    tt->kind = k;
    tt->decl = -1;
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
            char *seg = xstrndup(starts[i], lens[i]);
            TParse sp = {seg, true};
            tt->params[i] = tp_type(&sp);
            if (!sp.ok) t->ok = false;
            free(seg);
        }
        return tt;
    }
    /* Identifiant (peut contenir des points : module.Nom ; le nom de
     * module vient du nom de fichier, qui peut contenir des tirets). */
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
    /* Un suffixe de position « @L:C » peut suivre le type dans le
     * texte des instructions : il ne fait pas partie du type. */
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

/* Clé courte et stable pour nommer une aide : mangle + empreinte.
 * Le mangle est tronqué à la place disponible (l'empreinte du texte
 * complet garde la clé distinctive). */
static void type_key(TType *t, char *buf, size_t cap) {
    Str s;
    str_init(&s);
    type_mangle(t, &s);
    unsigned long h = 5381;
    for (const char *p = t->text; *p; p++) h = h * 33u + (unsigned char)*p;
    size_t ml = s.len;
    size_t room = cap > 9 ? cap - 9 : 0;
    if (ml > room) ml = room;
    snprintf(buf, cap, "%.*s_%06lx", (int)ml, s.buf ? s.buf : "", h & 0xfffffful);
    str_free(&s);
}

/* ------------------------------------------------------------------ */
/* État du générateur                                                  */

typedef struct {
    char *name; /* sans « @ » */
    TType *ret;
    TType **ptypes;
    char **pnames;
    size_t nparams;
} FuncInfo;

typedef struct {
    char *name; /* sans « @ » */
    TType *ret;
    TType **ptypes;
    int *modes; /* TomFfiMode par paramètre */
    size_t nparams;
    bool unitret;
} ExtInfo;

typedef struct {
    const TomIrModule *m;
    UDecl *decls;
    size_t ndecls;
    FuncInfo *funcs;
    size_t nfuncs;
    ExtInfo *exts;
    size_t nexts;
    Str rodata;  /* constantes .rodata (chaînes, flottants) */
    Str text;    /* fonctions du programme + main */
    Str helpers; /* aides générées (égalité, retain, adaptateurs…) */
    int nro;     /* compteur des constantes .rodata */
    int nhelper; /* compteur d'unicité des étiquettes d'aides */
    bool failed;
    const char *dbg_line; /* dernière instruction traitée (diagnostic) */
    char **gen_keys;
    size_t nkeys, capkeys;
    char **clo_targets; /* cibles dont l'adaptateur est déjà émis */
    size_t nclo, capclo;
    char **cb_targets; /* cibles dont le trampoline C est déjà émis */
    size_t ncb, capcb;
    char **cbin_texts; /* types des adaptateurs d'entrée déjà émis */
    size_t ncbin, capcbin;
    /* Allocation de registres (regopt.c) : active sous les deux
     * ABI. Les fonctions sont décrites par leur tranche de texte ;
     * celles des aides visent « helpers », recalées à l'écriture. */
    bool regopt;
    TomRegFunc *ro_fn;
    bool *ro_helper;
    size_t nrof, caprof;
} Gen;

static bool gen_key_seen(Gen *g, const char *key) {
    for (size_t i = 0; i < g->nkeys; i++)
        if (!strcmp(g->gen_keys[i], key)) return true;
    return false;
}
static void gen_key_add(Gen *g, const char *key) {
    if (gen_key_seen(g, key)) return;
    if (g->nkeys == g->capkeys) {
        g->capkeys = g->capkeys ? g->capkeys * 2 : 32;
        g->gen_keys = realloc(g->gen_keys, g->capkeys * sizeof *g->gen_keys);
        if (!g->gen_keys) exit(70);
    }
    g->gen_keys[g->nkeys++] = xstrdup(key);
}
static bool name_list_has(char **list, size_t n, const char *name) {
    for (size_t i = 0; i < n; i++)
        if (!strcmp(list[i], name)) return true;
    return false;
}
static void name_list_add(char ***list, size_t *n, size_t *cap, const char *name) {
    if (name_list_has(*list, *n, name)) return;
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 8;
        *list = realloc(*list, *cap * sizeof **list);
        if (!*list) exit(70);
    }
    (*list)[(*n)++] = xstrdup(name);
}

/* ------------------------------------------------------------------ */
/* Déclarations de types utilisateur (portage du backend LLVM)         */

/* Analyse une déclaration « type @M = struct { … } » / « enum { … } ». */
static void parse_decl(Gen *g, const TomIrTypeDecl *td) {
    UDecl *d = calloc(1, sizeof *d);
    if (!d) exit(70);
    d->mangled = xstrdup(td->name);
    const char *txt = td->text;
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
    if (!brace || !close || close < brace) { g->failed = true; free(d); return; }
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
            const char *colon = memchr(starts[i], ':', lens[i]);
            if (!colon) { g->failed = true; free(inner); free(d); return; }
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

/* Mangle complet d'un type, sous la forme exacte des noms de
 * déclarations de l'IR (« user__<module assaini>__<base>[__args] »,
 * récursivement pour les arguments) : sert à retrouver une
 * déclaration par son nom entier quand le module affiché est connu.
 * Le mangle court de mangle_into omet les modules ; il ne peut donc
 * pas nommer un type imbriqué comme Boite[Boite[T]] instancié, dont
 * le nom IR contient le module de l'argument interne. */
static void full_mangle(TType *t, Str *out) {
    switch (t->kind) {
    case TK_OPTION: str_add(out, "opt__"); full_mangle(t->a, out); break;
    case TK_RESULT:
        str_add(out, "res__");
        full_mangle(t->a, out);
        str_add(out, "__");
        full_mangle(t->b, out);
        break;
    case TK_ARRAY: str_add(out, "arr__"); full_mangle(t->a, out); break;
    case TK_FUNC: {
        str_add(out, "fn");
        for (size_t i = 0; i < t->nparams; i++) {
            str_add(out, "__");
            full_mangle(t->params[i], out);
        }
        str_add(out, "__ret_");
        full_mangle(t->ret, out);
        break;
    }
    case TK_USER: {
        str_add(out, "user__");
        if (t->user_mod) {
            for (const char *p = t->user_mod; *p; p++) {
                char c = *p;
                if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
                else if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) c = '_';
                str_addn(out, &c, 1);
            }
            str_add(out, "__");
        }
        for (const char *p = t->user_base; *p; p++) {
            char c = *p;
            if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            str_addn(out, &c, 1);
        }
        for (size_t i = 0; i < t->nargs; i++) {
            str_add(out, "__");
            full_mangle(t->args[i], out);
        }
        break;
    }
    default: mangle_into(t, out); break;
    }
}

/* Retrouve la déclaration d'un type utilisateur par suffixe manglé
 * « __<base minuscule>[__args] », en préférant le module affiché. */
static int resolve_decl(Gen *g, TType *t) {
    if (t->decl >= 0) return t->decl;
    /* D'abord le nom complet exact (module affiché connu) : il
     * distingue les types imbriqués que le suffixe court ne peut
     * pas nommer. Les alias de module (module affiché différent du
     * module réel) échouent ici et retombent sur la recherche par
     * suffixe ci-dessous, inchangée. */
    if (t->user_mod) {
        Str full;
        str_init(&full);
        full_mangle(t, &full);
        for (size_t i = 0; i < g->ndecls; i++) {
            if (!strcmp(g->decls[i].mangled, full.buf)) {
                str_free(&full);
                t->decl = (int)i;
                return t->decl;
            }
        }
        str_free(&full);
    }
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

static UDecl *decl_of_type(Gen *g, TType *t) {
    if (!t || t->kind != TK_USER) return NULL;
    int di = resolve_decl(g, t);
    return di >= 0 ? &g->decls[di] : NULL;
}

static bool type_is_extern_struct(Gen *g, TType *t) {
    UDecl *d = decl_of_type(g, t);
    return d && d->is_extern_struct;
}

/* ------------------------------------------------------------------ */
/* Dispositions (miroir exact du backend LLVM / du C)                  */

static long align_up(long v, long a) { return a <= 1 ? v : (v + a - 1) / a * a; }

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

/* Décalage du champ i d'un struct (disposition C). */
static long field_offset(Gen *g, TType **ts, size_t idx) {
    long off = 0;
    for (size_t i = 0; i <= idx; i++) {
        long s, a;
        size_align(g, ts[i], &s, &a);
        off = align_up(off, a);
        if (i == idx) return off;
        off += s;
    }
    return off;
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

/* Décalage de la charge d'un Option (champ 1). */
static long option_payload_offset(Gen *g, TType *t) {
    long s, a;
    size_align(g, t->a, &s, &a);
    return align_up(1, a);
}

/* Décalage du champ k (0 = valeur, 1 = erreur) d'un Result. */
static long result_field_offset(Gen *g, TType *t, int which) {
    long s0, a0, s1, a1;
    size_align(g, t->a, &s0, &a0);
    size_align(g, t->b, &s1, &a1);
    long off_val = align_up(1, a0);
    if (which == 0) return off_val;
    return align_up(off_val + s0, a1);
}

static void size_align(Gen *g, TType *t, long *sz, long *al) {
    switch (t->kind) {
    case TK_INT: case TK_UINT: case TK_FLOAT: case TK_STRING: case TK_ARRAY:
    case TK_CSTRING:
        *sz = 8; *al = 8; return;
    case TK_BOOL: case TK_UNIT: case TK_BYTE: *sz = 1; *al = 1; return;
    case TK_IOERR: case TK_PARSEERR: *sz = 4; *al = 4; return;
    case TK_OPTION: {
        long s2, a2;
        size_align(g, t->a, &s2, &a2);
        long off = align_up(1, a2) + s2;
        *al = a2 > 1 ? a2 : 1;
        *sz = align_up(off, *al);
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

static long type_align(Gen *g, TType *t) {
    long s, a;
    size_align(g, t, &s, &a);
    return a;
}

/* Le type contient-il une composante à compteur de références ? */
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
/* Classification System V (miroir de clang pour nos dispositions)     */
/* Rend le nombre de huit-octets (1 ou 2) et leur classe, ou 0 si le   */
/* type passe par la mémoire (taille > 16 ou fusion impossible).       */

#define CLS_NONE 0
#define CLS_INT 1
#define CLS_SSE 2

static int cls_merge(int a, int b) {
    if (a == CLS_NONE) return b;
    if (b == CLS_NONE) return a;
    if (a == CLS_INT || b == CLS_INT) return CLS_INT;
    return CLS_SSE;
}

static void classify_into(Gen *g, TType *t, long base, int cls[2], int depth) {
    if (depth > 64) { cls[0] = cls_merge(cls[0], CLS_INT); return; }
    switch (t->kind) {
    case TK_FLOAT:
        cls[base / 8] = cls_merge(cls[base / 8], CLS_SSE);
        return;
    case TK_OPTION:
        cls[base / 8] = cls_merge(cls[base / 8], CLS_INT);
        classify_into(g, t->a, base + option_payload_offset(g, t), cls, depth + 1);
        return;
    case TK_RESULT:
        cls[base / 8] = cls_merge(cls[base / 8], CLS_INT);
        classify_into(g, t->a, base + result_field_offset(g, t, 0), cls, depth + 1);
        classify_into(g, t->b, base + result_field_offset(g, t, 1), cls, depth + 1);
        return;
    case TK_FUNC:
        cls[base / 8] = cls_merge(cls[base / 8], CLS_INT);
        cls[(base + 8) / 8] = cls_merge(cls[(base + 8) / 8], CLS_INT);
        return;
    case TK_USER: {
        UDecl *d = decl_of_type(g, t);
        if (!d || d->is_opaque || d->is_extern_struct) {
            cls[base / 8] = cls_merge(cls[base / 8], CLS_INT);
            return;
        }
        if (!d->is_enum) {
            for (size_t i = 0; i < d->nfields; i++)
                classify_into(g, d->fields[i], base + field_offset(g, d->fields, i), cls,
                              depth + 1);
            if (d->nfields == 0) cls[base / 8] = cls_merge(cls[base / 8], CLS_INT);
            return;
        }
        cls[base / 8] = cls_merge(cls[base / 8], CLS_INT);
        for (size_t v = 0; v < d->nvars; v++)
            for (size_t j = 0; j < d->ncharges[v]; j++)
                classify_into(g, d->charges[v][j], base + charge_offset(g, d, v, j), cls,
                              depth + 1);
        return;
    }
    default:
        cls[base / 8] = cls_merge(cls[base / 8], CLS_INT);
        return;
    }
}

static int classify(Gen *g, TType *t, int cls[2]) {
    long sz = type_size(g, t);
    cls[0] = CLS_NONE;
    cls[1] = CLS_NONE;
    if (sz > 16) return 0;
    classify_into(g, t, 0, cls, 0);
    if (cls[0] == CLS_NONE) cls[0] = CLS_INT;
    if (sz > 8 && cls[1] == CLS_NONE) cls[1] = CLS_INT;
    return sz <= 8 ? 1 : 2;
}

/* ------------------------------------------------------------------ */
/* Constantes .rodata et littéraux                                     */

/* Enregistre des octets dans .rodata ; rend l'étiquette. Un octet nul
 * terminal est ajouté si nul_term (pour les CString). */
static void rodata_bytes(Gen *g, const unsigned char *bytes, size_t n, bool nul_term,
                         char *label, size_t cap) {
    int id = g->nro++;
    snprintf(label, cap, ".Lro%d", id);
    str_addf(&g->rodata, "%s:\n\t.byte ", label);
    size_t total = n + (nul_term ? 1u : 0u);
    for (size_t i = 0; i < total; i++) {
        unsigned char c = i < n ? bytes[i] : (unsigned char)0;
        str_addf(&g->rodata, "%s%u", i ? "," : "", (unsigned)c);
    }
    if (total == 0) str_add(&g->rodata, "0");
    str_add(&g->rodata, "\n");
}

/* Objet « chaîne littérale immortelle » complet en .rodata : l'en-tête
 * struct tom_str_hdr { size_t ref; int64_t len; char data[]; } avec
 * ref = TOM_REF_IMMORTAL ((size_t)-1), puis les octets et le nul
 * terminal — la même disposition que l'objet statique de la macro
 * TOM_STR du backend C11. retain/release n'y écrivent jamais (compteur
 * immortel) et les lectures voient les mêmes octets que le résultat de
 * tom_str_lit, sans l'allocation ni l'appel à chaque évaluation du
 * littéral (tom_str_lit fait un malloc + memcpy à chaque appel). */
static void rodata_str_obj(Gen *g, const unsigned char *bytes, size_t n,
                           char *label, size_t cap) {
    int id = g->nro++;
    snprintf(label, cap, ".Lro%d", id);
    str_addf(&g->rodata, "\t.balign 8\n%s:\n\t.quad -1\n\t.quad %zu\n\t.byte ", label, n);
    size_t total = n + 1;   /* octets du littéral + nul terminal */
    for (size_t i = 0; i < total; i++) {
        unsigned char c = i < n ? bytes[i] : (unsigned char)0;
        str_addf(&g->rodata, "%s%u", i ? "," : "", (unsigned)c);
    }
    str_add(&g->rodata, "\n");
}

/* Décode un littéral de chaîne de l'IR (échappements C) en octets ;
 * s pointe après le guillemet ouvrant ; rend la position après le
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

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n'))
        s[--n] = '\0';
    return s;
}

static const char *match_paren(const char *lp) {
    int depth = 0;
    const char *q = lp;
    do {
        if (*q == '(') depth++;
        else if (*q == ')') depth--;
        q++;
    } while (*q && depth > 0);
    return depth == 0 ? q - 1 : NULL;
}

/* ------------------------------------------------------------------ */
/* En-têtes de fonctions et registre des externes                      */

/* Analyse l'en-tête « def @nom(%a0: T, …) -> R: ». */
static void parse_header(Gen *g, const TomIrFunc *src, FuncInfo *fi) {
    const char *h = src->header;
    fi->name = xstrdup(src->name);
    const char *lp = strchr(h, '(');
    if (!lp) { g->failed = true; return; }
    const char *rp = match_paren(lp);
    if (!rp) { g->failed = true; return; }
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

static FuncInfo *find_func(Gen *g, const char *name) {
    for (size_t i = 0; i < g->nfuncs; i++)
        if (!strcmp(g->funcs[i].name, name)) return &g->funcs[i];
    return NULL;
}

/* Analyse les paramètres d'une ligne extern/export : découpe au
 * niveau supérieur, retire les préfixes de mode (« mut » / « owned »
 * / « out »). Rend false si un type est illisible. */
static bool parse_ffi_params(Gen *g, const char *lp, const char *rp, TType ***pts_out,
                             int **modes_out, size_t *n_out) {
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
            int mode = 0; /* TOM_FFI_BORROW */
            if (!strncmp(tok, "mut ", 4)) {
                mode = 1; /* TOM_FFI_MUT */
                memmove(tok, tok + 4, strlen(tok + 4) + 1);
            } else if (!strncmp(tok, "owned ", 6)) {
                mode = 2; /* TOM_FFI_OWNED */
                memmove(tok, tok + 6, strlen(tok + 6) + 1);
            } else if (!strncmp(tok, "out ", 4)) {
                mode = 3; /* TOM_FFI_OUT */
                memmove(tok, tok + 4, strlen(tok + 4) + 1);
            }
            bool pok = true;
            TType *pt = parse_type_str(tok, &pok);
            free(tok);
            if (!pok || !pt) { g->failed = true; free(pts); free(modes); return false; }
            pts = realloc(pts, (npts + 1) * sizeof *pts);
            modes = realloc(modes, (npts + 1) * sizeof *modes);
            if (!pts || !modes) exit(70);
            pts[npts] = pt;
            modes[npts] = mode;
            npts++;
        }
    }
    *pts_out = pts;
    *modes_out = modes;
    *n_out = npts;
    return true;
}

/* Modes FFI (miroir de TomFfiMode dans compiler/frontend/ast.h). */
enum { FFI_BORROW = 0, FFI_MUT = 1, FFI_OWNED = 2, FFI_OUT = 3 };

/* Remplit le registre des externes depuis les lignes « extern def »
 * de l'en-tête IR (OD-079 / FFI-D) : signature TOM complète, modes
 * de propriété niveau B. */
static void parse_externs(Gen *g) {
    const TomIrModule *m = g->m;
    g->exts = calloc(m->nexterns ? m->nexterns : 1, sizeof *g->exts);
    if (!g->exts) exit(70);
    for (size_t i = 0; i < m->nexterns; i++) {
        const char *line = m->externs[i];
        const char *at = strchr(line, '@');
        const char *lp = at ? strchr(at, '(') : NULL;
        const char *rp = lp ? match_paren(lp) : NULL;
        const char *ar = rp ? strstr(rp, "->") : NULL;
        if (!at || !lp || !rp || !ar) { g->failed = true; continue; }
        ExtInfo *e = &g->exts[g->nexts];
        e->name = xstrndup(at + 1, (size_t)(lp - at - 1));
        char *retstr = xstrdup(ar + 2);
        while (*retstr == ' ') memmove(retstr, retstr + 1, strlen(retstr));
        bool ok = true;
        e->ret = parse_type_str(retstr, &ok);
        free(retstr);
        if (!ok || !e->ret) { g->failed = true; continue; }
        e->unitret = e->ret->kind == TK_UNIT;
        if (!parse_ffi_params(g, lp, rp, &e->ptypes, &e->modes, &e->nparams)) continue;
        g->nexts++;
    }
}

static ExtInfo *find_extern(Gen *g, const char *name) {
    for (size_t i = 0; i < g->nexts; i++)
        if (!strcmp(g->exts[i].name, name)) return &g->exts[i];
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Contexte d'émission d'une fonction (IR ou synthétisée)              */

typedef struct {
    char *name;
    TType *ty;
    long disp; /* déplacement de l'octet 0 de la valeur depuis %rbp */
    bool is_const;  /* constante propagée : le slot n'est jamais écrit */
    int64_t cval;    /* valeur, tenant dans un imm32 signé (garde de la pré-passe) */
} Val;

typedef struct Ctx Ctx;
struct Ctx {
    Gen *g;
    Str *out;
    Val *vals;
    int nvals, capvals;
    int *hidx;   /* noms hachés, voir val_slot */
    size_t hcap;
    long slot_total; /* cases de 8 octets des valeurs */
    long framesize;  /* taille totale du cadre (multiple de 16) */
    long outbytes;   /* zone des arguments sortants passés par la pile */
    long scratch_size; /* zone tampon effective (0 = SCRATCH_MIN) */
    bool no_scratch;   /* translate_func uniquement : aucun usage de la zone
                        * tampon détecté en pré-passe → zone de 0 octet
                        * (les contextes synthétisés gardent la réserve
                        * forfaitaire SCRATCH_MIN) */
    int lbl;         /* compteur d'étiquettes internes */
    const char *lpref; /* préfixe d'étiquettes (« f3 », « h17 »…) */
    TType *ret_ty;
    bool ret_sret;
    int sret_idx; /* indice de la valeur « $sret », -1 sinon */
    char **clo_names;
    char **clo_targets;
    int nclo, capclo;
    bool failed;
    /* Patron accumulateur (pré-passe de translate_func) : tableaux
     * indexés par l'indice global d'instruction dans la fonction ;
     * pat_idx est posé par la boucle d'émission avant chaque
     * instruction. NULL hors de translate_func (contextes
     * synthétisés : émission copiante par défaut). */
    const bool *pat_owned;
    const bool *pat_skip;
    /* Pré-passe « constructeurs » : même indexation ; pat_ctor[i]
     * marque un make.struct / make.variant / make.array dont le
     * groupe de retains qui suit est absorbé (voir
     * scan_ctor_patterns). */
    const bool *pat_ctor;
    /* Pré-passe « emprunts » (règle E, scan_borrow_pairs) : même
     * indexation ; borrow_skip[i] marque un retain/release redondant
     * autour d'un accès emprunté (get.field / get.index), sauté à
     * l'émission. Consulté UNIQUEMENT par translate_instr — jamais par
     * les fenêtres des autres pré-passes. NULL hors de translate_func
     * (contextes synthétisés : émission copiante par défaut). */
    const bool *borrow_skip;
    /* Pré-passe « get.index mort » (scan_dead_gets) : dead_get[i]
     * marque un get.index dont le temporaire résultat n'a aucune
     * autre occurrence dans la fonction (l'ancienne valeur chargée
     * par la descente de préparation d'une affectation simple n'est
     * jamais lue). À l'émission, le contrôle de bornes reste émis —
     * TOM-RUN-008 prime sur l'évaluation de la valeur, comme en C11 —
     * seul le chargement de l'élément est sauté. NULL hors de
     * translate_func (contextes synthétisés : émission copiante par
     * défaut). */
    const bool *dead_get;
    /* Pré-passe « ret fusionné » (scan_ret_fusion) : ret_skip[i] marque
     * un « ret %t » dont le définisseur immédiat laisse déjà le
     * résultat dans %rax — emit_return saute alors le rechargement
     * depuis le slot. NULL hors de translate_func (contextes
     * synthétisés : émission copiante par défaut). */
    const bool *ret_skip;
    /* « ret fusionné », côté définisseur : pendant l'émission de
     * l'instruction marquée ret_fuse_def[pat_idx], suppress_store
     * vaut vrai et les émetteurs sautent le store du résultat dans le
     * slot (mort : %t n'a aucune autre occurrence que le ret, dont le
     * rechargement est lui aussi sauté — le résultat vit dans %rax).
     * Posé par la boucle d'émission de translate_func uniquement. */
    bool suppress_store;
    bool noret; /* l'appel émis ne revient jamais (branche d'erreur) */
    /* « cbr fusionné » (scan_cbr_fusion) : cbr_cond[i] = code de saut
     * conditionnel pour le « cbr » d'indice i (0 = pas de fusion) ;
     * defer_cmp vaut vrai pendant l'émission du définisseur certifié
     * cbr_fuse_def[pat_idx] — emit_cmp/emit_eq sautent alors la
     * matérialisation du booléen (setcc, movzbq, store), les drapeaux
     * du cmpq restant vivants jusqu'au saut du cbr. NULL / faux hors
     * translate_func. */
    const int *cbr_cond;
    bool defer_cmp;
    size_t pat_idx;
};

/* Zone tampon partagée par les émissions d'une même instruction
 * (marshalling FFI, temporaires) : jamais vivante d'une instruction
 * à l'autre. */
#define SCRATCH_MIN 1024

static void outf(Ctx *c, const char *fmt, ...) {
    char tmp[8192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    str_add(c->out, "\t");
    str_add(c->out, tmp);
    str_add(c->out, "\n");
}

static void outl(Ctx *c, const char *fmt, ...) {
    char tmp[8192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    str_add(c->out, tmp);
    str_add(c->out, "\n");
}

static void ctx_fail(Ctx *c, const char *text) {
    c->failed = true;
    c->g->failed = true;
    if (text) c->g->dbg_line = text;
}

static long nslots_of(Gen *g, TType *t) {
    long sz = type_size(g, t);
    long n = (sz + 7) / 8;
    return n < 1 ? 1 : n;
}

/* Table de hachage nom → indice de valeur (indice + 1, 0 = vide). */
static size_t val_slot(const Ctx *c, const char *name) {
    size_t h = 1469598103934665603u;
    for (const char *s = name; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211u;
    size_t i = (h ^ (h >> 29)) & (c->hcap - 1);
    while (c->hidx[i] && strcmp(c->vals[c->hidx[i] - 1].name, name)) i = (i + 1) & (c->hcap - 1);
    return i;
}
static Val *ctx_find(Ctx *c, const char *name) {
    if (!c->hcap) return NULL;
    int k = c->hidx[val_slot(c, name)];
    return k ? &c->vals[k - 1] : NULL;
}

static Val *ctx_reg(Ctx *c, const char *name, TType *ty) {
    Val *v = ctx_find(c, name);
    if (v) return v;
    if (c->nvals == c->capvals) {
        c->capvals = c->capvals ? c->capvals * 2 : 32;
        c->vals = realloc(c->vals, (size_t)c->capvals * sizeof *c->vals);
        if (!c->vals) exit(70);
    }
    v = &c->vals[c->nvals++];
    v->name = xstrdup(name);
    v->ty = ty;
    v->is_const = false;
    v->cval = 0;
    if ((size_t)c->nvals * 2 >= c->hcap) {
        free(c->hidx);
        c->hcap = c->hcap ? c->hcap * 2 : 64;
        c->hidx = calloc(c->hcap, sizeof *c->hidx);
        if (!c->hidx) exit(70);
        for (int i = 0; i < c->nvals - 1; i++) c->hidx[val_slot(c, c->vals[i].name)] = i + 1;
    }
    c->hidx[val_slot(c, name)] = c->nvals;
    long n = nslots_of(c->g, ty);
    v->disp = -(8L * (c->slot_total + n));
    c->slot_total += n;
    return v;
}

static Val *ctx_val(Ctx *c, const char *name, const char *text) {
    Val *v = ctx_find(c, name);
    if (!v) ctx_fail(c, text);
    return v;
}

static long scratch_disp(Ctx *c, long j) {
    return -c->framesize + ABI_SHADOW + c->outbytes + j;
}
static long out_disp(Ctx *c, long j) { return -c->framesize + ABI_SHADOW + j; }

/* Copie mémoire générique : de (sb, sd) vers (db, dd), « size »
 * octets. N'utilise que %r10/%r11 : les bases (%rbp, %rax, %rcx…)
 * et les autres registres sont préservés. */
static void copy_mem(Ctx *c, const char *db, long dd, const char *sb, long sd, long size) {
    if (size > 1024) { ctx_fail(c, "copie trop grande"); return; }
    long off = 0;
    while (size - off >= 8) {
        outf(c, "movq %ld(%s), %%r10", sd + off, sb);
        outf(c, "movq %%r10, %ld(%s)", dd + off, db);
        off += 8;
    }
    while (off < size) {
        outf(c, "movb %ld(%s), %%r11b", sd + off, sb);
        outf(c, "movb %%r11b, %ld(%s)", dd + off, db);
        off++;
    }
}

static void copy_val(Ctx *c, const char *dst, const char *src, const char *text) {
    Val *d = ctx_val(c, dst, text);
    Val *s = ctx_val(c, src, text);
    if (!d || !s) return;
    copy_mem(c, "%rbp", d->disp, "%rbp", s->disp, type_size(c->g, d->ty));
}

/* Met à zéro « size » octets à partir de disp(%rbp). */
static void zero_area(Ctx *c, long disp, long size) {
    outf(c, "xorl %%r10d, %%r10d");
    long off = 0;
    while (size - off >= 8) {
        outf(c, "movq %%r10, %ld(%%rbp)", disp + off);
        off += 8;
    }
    while (off < size) {
        outf(c, "movb %%r10b, %ld(%%rbp)", disp + off);
        off++;
    }
}

/* Charge un scalaire (normalisé selon sa taille) dans %rax. */
static void load_scalar_rax(Ctx *c, const char *name, const char *text) {
    Val *v = ctx_val(c, name, text);
    if (!v) return;
    switch (v->ty->kind) {
    case TK_FLOAT:
        outf(c, "movsd %ld(%%rbp), %%xmm0", v->disp);
        break;
    case TK_BOOL: case TK_BYTE: case TK_UNIT:
        outf(c, "movzbq %ld(%%rbp), %%rax", v->disp);
        break;
    case TK_IOERR: case TK_PARSEERR:
        outf(c, "movl %ld(%%rbp), %%eax", v->disp);
        outf(c, "movslq %%eax, %%rax");
        break;
    default:
        outf(c, "movq %ld(%%rbp), %%rax", v->disp);
        break;
    }
}

/* Charge une valeur scalaire dans %rax : immediate si la pré-passe
 * « constantes propagées » a enregistré la valeur (le slot n'est alors
 * jamais écrit), sinon rechargement du slot selon le type. */
static void load_val_rax(Ctx *c, Val *v, const char *text) {
    if (v->is_const) {
        outf(c, "movq $%lld, %%rax", (long long)v->cval);
        return;
    }
    load_scalar_rax(c, v->name, text);
}

/* Charge une valeur scalaire dans un registre quelconque (%rcx…) :
 * immediate si constante propagée, sinon rechargement brut du slot
 * (les usages concernés — diviseurs — sont toujours Int/UInt). */
static void load_val_reg(Ctx *c, Val *v, const char *reg) {
    if (v->is_const) outf(c, "movq $%lld, %s", (long long)v->cval, reg);
    else outf(c, "movq %ld(%%rbp), %s", v->disp, reg);
}

/* Operande source d'une instruction arithmétique : « $N » pour une
 * constante propagée, « disp(%rbp) » sinon. */
static void out_src_operand(Val *v, char *buf, size_t cap) {
    if (v->is_const) snprintf(buf, cap, "$%lld", (long long)v->cval);
    else snprintf(buf, cap, "%ld(%%rbp)", v->disp);
}

/* ------------------------------------------------------------------ */
/* Planification d'appel System V                                      */

typedef struct {
    int kind;
    const char *name; /* SRC_VAL / SRC_ADDR : nom de la valeur */
    long off;         /* décalage dans la valeur, ou octet de la zone tampon */
    long imm;         /* SRC_IMM */
    const char *sym;  /* SRC_SYM : symbole dont on prend l'adresse */
    TType *ty;
} Src;

enum { SRC_VAL, SRC_ADDR, SRC_IMM, SRC_SYM, SRC_SCRATCH, SRC_SCRATCH_ADDR };

static TType *type_named(const char *s) {
    bool ok = true;
    TType *t = parse_type_str(s, &ok);
    return t;
}
static TType *ty_int(void) {
    static TType *t;
    if (!t) t = type_named("Int");
    return t;
}
static TType *ty_ptr(void) {
    static TType *t;
    if (!t) t = type_named("CString");
    return t;
}

static Src src_val(const char *name, TType *ty) {
    Src s = {SRC_VAL, name, 0, 0, NULL, ty};
    return s;
}
static Src src_val_off(const char *name, long off, TType *ty) {
    Src s = {SRC_VAL, name, off, 0, NULL, ty};
    return s;
}
static Src src_addr(const char *name, TType *ty) {
    Src s = {SRC_ADDR, name, 0, 0, NULL, ty};
    return s;
}
static Src src_imm(long imm) {
    Src s = {SRC_IMM, NULL, 0, imm, NULL, NULL};
    s.ty = ty_int();
    return s;
}
static Src src_sym(const char *sym) {
    Src s = {SRC_SYM, NULL, 0, 0, sym, NULL};
    s.ty = ty_ptr();
    return s;
}
static Src src_scratch(long off) {
    Src s = {SRC_SCRATCH, NULL, off, 0, NULL, NULL};
    s.ty = ty_int();
    return s;
}
static Src src_scratch_addr(long off) {
    Src s = {SRC_SCRATCH_ADDR, NULL, off, 0, NULL, NULL};
    s.ty = ty_ptr();
    return s;
}

typedef struct {
    int n8;         /* 0 = passé par la pile (mémoire) */
    int cls[2];
    int greg[2];    /* indice dans GPR par huit-octet, -1 si aucun */
    int xreg[2];    /* indice XMM par huit-octet, -1 si aucun */
    long stack_off; /* décalage dans la zone sortante si mémoire */
#ifdef TOM_NATWIN
    int wkind;      /* WK_* : mode de passage Win64 */
    int wpos;       /* position de l'argument (0-based, sret compris) */
    long woff;      /* WK_BYREF : décalage du temporaire dans la zone sortante */
#endif
} APlan;

typedef struct {
    bool sret;
    int rn8;
    int rcls[2];
    APlan *args;
    int nargs;
    long stack_bytes;
    int nxmm;
#ifdef TOM_NATWIN
    int wret;       /* WR_* : mode de retour Win64 */
#endif
} CPlan;

#ifdef TOM_NATWIN
/* Win64 : les arguments entiers/ pointeurs occupent le registre de leur
 * POSITION (rcx, rdx, r8, r9) ; les flottants le xmm de même position. */
static const char *const GPR[4] = {"%rcx", "%rdx", "%r8", "%r9"};
static const char *const GPR32[4] = {"%ecx", "%edx", "%r8d", "%r9d"};
#else
static const char *const GPR[6] = {"%rdi", "%rsi", "%rdx", "%rcx", "%r8", "%r9"};
static const char *const GPR32[6] = {"%edi", "%esi", "%edx", "%ecx", "%r8d", "%r9d"};
#endif

#ifdef TOM_NATWIN
/* Classification Win64 d'un type de retour (miroir de clang, règles
 * vérifiées empiriquement par compilation de sondes C) :
 * WR_IGNORE (Unit), WR_RAX (scalaire, ou agrégat de taille 1, 2, 4 ou
 * 8 octets — rendu EN ENTIER dans rax, même à contenu flottant),
 * WR_XMM0 (Float), WR_SRET (agrégat de toute autre taille : pointeur
 * caché reçu en rcx — position 0 — et rendu dans rax). */
#define WR_IGNORE 0
#define WR_RAX 1
#define WR_XMM0 2
#define WR_SRET 3

static int win_ret_class(Gen *g, TType *t) {
    if (t->kind == TK_UNIT) return WR_IGNORE;
    if (t->kind == TK_FLOAT) return WR_XMM0;
    long sz = type_size(g, t);
    if (sz == 1 || sz == 2 || sz == 4 || sz == 8) return WR_RAX;
    return WR_SRET;
}

/* Modes de passage d'un argument Win64 à la position pos. */
#define WK_GPR 1   /* registre entier de position (rcx/rdx/r8/r9) */
#define WK_XMM 2   /* xmm de position (Float) */
#define WK_STACK 3 /* slot pile de position (décalage 8*pos zone sortante) */
#define WK_BYREF 4 /* agrégat hors {1,2,4,8} o : pointeur vers une copie */

static int win_arg_class(Gen *g, TType *t, int pos) {
    if (t->kind == TK_FLOAT) return pos < ABI_NARG_REG ? WK_XMM : WK_STACK;
    long sz = type_size(g, t);
    if (sz == 1 || sz == 2 || sz == 4 || sz == 8)
        return pos < ABI_NARG_REG ? WK_GPR : WK_STACK;
    return WK_BYREF;
}

/* Le type de retour passe-t-il par un pointeur caché ? (partagé par
 * reg_sret_if_needed et les contextes qui fixent ret_sret). */
static bool ret_is_sret(Gen *g, TType *t) {
    return win_ret_class(g, t) == WR_SRET;
}
#else
static bool ret_is_sret(Gen *g, TType *t) {
    int cls[2];
    return classify(g, t, cls) == 0;
}
#endif

static void plan_call(Gen *g, TType *ret, TType **argtys, int nargs, CPlan *p) {
    memset(p, 0, sizeof *p);
    p->args = calloc((size_t)(nargs > 0 ? nargs : 1), sizeof *p->args);
    if (!p->args) exit(70);
    p->nargs = nargs;
#ifdef TOM_NATWIN
    /* Win64 : les arguments occupent le registre (ou le slot pile) de
     * leur POSITION ; le pointeur sret éventuel prend la position 0.
     * Les agrégats hors {1,2,4,8} octets sont passés par référence :
     * l'appelant en copie les octets dans un temporaire de la zone
     * sortante (après les slots de position) et passe son adresse. */
    int wret = win_ret_class(g, ret);
    p->wret = wret;
    p->sret = wret == WR_SRET;
    int base_pos = p->sret ? 1 : 0;
    int npos = nargs + base_pos;
    /* Slots pile : position p ≥ 4 → décalage 8*(p-4) dans la zone
     * sortante (au-dessus de l'ombre de 32 octets). Les temporaires
     * byref commencent après le dernier slot pile. */
    long temp = 8L * (npos > ABI_NARG_REG ? npos - ABI_NARG_REG : 0);
    for (int i = 0; i < nargs; i++) {
        APlan *a = &p->args[i];
        int pos = base_pos + i;
        a->wpos = pos;
        a->wkind = win_arg_class(g, argtys[i], pos);
        a->greg[0] = a->greg[1] = -1;
        a->xreg[0] = a->xreg[1] = -1;
        a->n8 = 0;
        a->woff = 0;
        a->stack_off = 0;
        switch (a->wkind) {
        case WK_STACK:
            a->stack_off = 8L * (pos - ABI_NARG_REG);
            break;
        case WK_BYREF:
            a->woff = temp;
            temp += align_up(type_size(g, argtys[i]), 8);
            if (pos >= ABI_NARG_REG) a->stack_off = 8L * (pos - ABI_NARG_REG);
            break;
        default:
            break;
        }
    }
    p->stack_bytes = temp;
    return;
#endif
    int rcls[2];
    int rn8 = classify(g, ret, rcls);
    p->sret = rn8 == 0;
    if (!p->sret) {
        p->rn8 = rn8;
        p->rcls[0] = rcls[0];
        p->rcls[1] = rcls[1];
    }
    int gpr_used = p->sret ? 1 : 0; /* le pointeur sret prend %rdi */
    int xmm_used = 0;
    long stack = 0;
    for (int i = 0; i < nargs; i++) {
        TType *t = argtys[i];
        APlan *a = &p->args[i];
        int cls[2];
        int n8 = classify(g, t, cls);
        a->cls[0] = cls[0];
        a->cls[1] = cls[1];
        a->greg[0] = a->greg[1] = -1;
        a->xreg[0] = a->xreg[1] = -1;
        long sz = type_size(g, t);
        if (n8 == 0) {
            a->n8 = 0;
            a->stack_off = stack;
            stack += align_up(sz, 8);
            continue;
        }
        int gi = 0, xi = 0;
        for (int k = 0; k < n8; k++) {
            if (cls[k] == CLS_SSE) xi++;
            else gi++;
        }
        if (gpr_used + gi > 6 || xmm_used + xi > 8) {
            a->n8 = 0;
            a->stack_off = stack;
            stack += align_up(sz, 8);
            continue;
        }
        a->n8 = n8;
        for (int k = 0; k < n8; k++) {
            if (cls[k] == CLS_SSE) a->xreg[k] = xmm_used++;
            else a->greg[k] = gpr_used++;
        }
    }
    p->stack_bytes = stack;
    p->nxmm = xmm_used;
}

/* Charge le huit-octet k d'une source dans le registre entier greg. */
static void stage_gpr(Ctx *c, Src *s, int k, int greg) {
    const char *gr = GPR[greg];
    switch (s->kind) {
    case SRC_VAL: {
        Val *v = ctx_val(c, s->name, "stage");
        if (!v) return;
        long d = v->disp + s->off + 8L * k;
        /* Scalaire seul plus petit que 8 octets : chargement
         * normalisé (le reste du registre doit être propre). */
        if (k == 0 && s->off == 0 && type_size(c->g, s->ty) < 8) {
            switch (s->ty->kind) {
            case TK_BOOL: case TK_BYTE: case TK_UNIT:
                outf(c, "movzbq %ld(%%rbp), %s", d, gr);
                return;
            case TK_IOERR: case TK_PARSEERR:
                outf(c, "movl %ld(%%rbp), %s", d, GPR32[greg]);
                outf(c, "movslq %s, %s", GPR32[greg], gr);
                return;
            default: break;
            }
        }
        outf(c, "movq %ld(%%rbp), %s", d, gr);
        return;
    }
    case SRC_ADDR: {
        Val *v = ctx_val(c, s->name, "stage");
        if (!v) return;
        outf(c, "leaq %ld(%%rbp), %s", v->disp + s->off, gr);
        return;
    }
    case SRC_IMM:
        if (s->imm >= INT32_MIN && s->imm <= INT32_MAX)
            outf(c, "movq $%ld, %s", s->imm, gr);
        else
            outf(c, "movabsq $%ld, %s", s->imm, gr);
        return;
    case SRC_SYM:
        outf(c, "leaq %s(%%rip), %s", s->sym, gr);
        return;
    case SRC_SCRATCH:
        outf(c, "movq %ld(%%rbp), %s", scratch_disp(c, s->off), gr);
        return;
    case SRC_SCRATCH_ADDR:
        outf(c, "leaq %ld(%%rbp), %s", scratch_disp(c, s->off), gr);
        return;
    }
}

/* Met en place les arguments selon le plan et émet l'appel.
 * target != NULL : appel direct ; target == NULL : appel indirect
 * par %rax (déjà chargé par l'appelant — fermetures). */
static void stage_call(Ctx *c, CPlan *p, Src *srcs, const char *target) {
#ifdef TOM_NATWIN
    /* Win64 : temporaires byref d'abord (copies d'octets), puis slots
     * pile de position, puis xmm de position, puis registres entiers
     * de position. Toutes les sources sont en mémoire (slots %rbp) :
     * les destinations sont des registres distincts, sans aléa. */
    for (int i = 0; i < p->nargs; i++) {
        APlan *a = &p->args[i];
        Src *s = &srcs[i];
        if (a->wkind != WK_BYREF) continue;
        if (s->kind != SRC_VAL) { ctx_fail(c, "argument par référence non valeur"); return; }
        Val *v = ctx_val(c, s->name, "stage");
        if (!v) return;
        copy_mem(c, "%rbp", out_disp(c, a->woff), "%rbp", v->disp + s->off,
                 type_size(c->g, s->ty));
    }
    for (int i = 0; i < p->nargs; i++) {
        APlan *a = &p->args[i];
        Src *s = &srcs[i];
        switch (a->wkind) {
        case WK_STACK: {
            if (s->kind != SRC_VAL) { ctx_fail(c, "argument pile non valeur"); return; }
            Val *v = ctx_val(c, s->name, "stage");
            if (!v) return;
            copy_mem(c, "%rbp", out_disp(c, a->stack_off), "%rbp", v->disp + s->off,
                     type_size(c->g, s->ty));
            break;
        }
        case WK_BYREF:
            if (a->wpos < ABI_NARG_REG) {
                outf(c, "leaq %ld(%%rbp), %s", out_disp(c, a->woff), GPR[a->wpos]);
            } else {
                outf(c, "leaq %ld(%%rbp), %%r10", out_disp(c, a->woff));
                outf(c, "movq %%r10, %ld(%%rbp)", out_disp(c, a->stack_off));
            }
            break;
        case WK_XMM: {
            if (s->kind != SRC_VAL) { ctx_fail(c, "argument SSE non valeur"); return; }
            Val *v = ctx_val(c, s->name, "stage");
            if (!v) return;
            outf(c, "movsd %ld(%%rbp), %%xmm%d", v->disp + s->off, a->wpos);
            break;
        }
        case WK_GPR:
            stage_gpr(c, s, 0, a->wpos);
            break;
        }
    }
    if (target && c->g->regopt) {
        /* Annotation lue par regopt.c : registres de position écrits
         * (arguments entiers et adresses par référence, pointeur
         * caché en position 0), octets de la zone sortante au-dessus
         * de l'ombre, appel sans retour éventuel. */
        unsigned mask = 0;
        if (p->sret) mask |= RO_M1;
        for (int i = 0; i < p->nargs; i++) {
            APlan *a = &p->args[i];
            if ((a->wkind == WK_GPR || a->wkind == WK_BYREF) && a->wpos < ABI_NARG_REG)
                mask |= 1u << ARGNO[a->wpos];
        }
        outf(c, "call %s # a=%x s=%ld f=%d", target, mask, p->stack_bytes, c->noret ? 2 : 0);
    } else if (target) outf(c, "call %s", target);
    else outf(c, "call *%%rax");
    return;
#endif
    /* 1. Arguments par la pile (copies mémoire, registres libres). */
    for (int i = 0; i < p->nargs; i++) {
        APlan *a = &p->args[i];
        if (a->n8 != 0) continue;
        Src *s = &srcs[i];
        if (s->kind != SRC_VAL) { ctx_fail(c, "argument mémoire non valeur"); return; }
        Val *v = ctx_val(c, s->name, "stage");
        if (!v) return;
        copy_mem(c, "%rbp", out_disp(c, a->stack_off), "%rbp", v->disp + s->off,
                 type_size(c->g, s->ty));
    }
    /* 2. Huit-octets SSE. */
    for (int i = 0; i < p->nargs; i++) {
        APlan *a = &p->args[i];
        Src *s = &srcs[i];
        for (int k = 0; k < 2; k++) {
            if (a->xreg[k] < 0) continue;
            if (s->kind != SRC_VAL) { ctx_fail(c, "argument SSE non valeur"); return; }
            Val *v = ctx_val(c, s->name, "stage");
            if (!v) return;
            outf(c, "movsd %ld(%%rbp), %%xmm%d", v->disp + s->off + 8L * k, a->xreg[k]);
        }
    }
    /* 3. Huit-octets entiers. */
    for (int i = 0; i < p->nargs; i++) {
        APlan *a = &p->args[i];
        for (int k = 0; k < 2; k++)
            if (a->greg[k] >= 0) stage_gpr(c, &srcs[i], k, a->greg[k]);
    }
    /* 4. Appel (les fermetures ne sont pas variadiques : %al libre). */
    if (target && c->g->regopt) {
        /* Annotations lues par regopt.c : registres d'arguments, octets
         * de pile, appel sans retour. %al ne sert qu'aux variadiques. */
        unsigned mask = p->sret ? RO_M1 : 0;
        for (int i = 0; i < p->nargs; i++)
            for (int k = 0; k < 2; k++)
                if (p->args[i].greg[k] >= 0) mask |= 1u << ARGNO[p->args[i].greg[k]];
        if (strncmp(target, "tom_", 4)) {
            outf(c, "movl $%d, %%eax", p->nxmm);
            mask |= 1;
        }
        outf(c, "call %s # a=%x s=%ld f=%d", target, mask, p->stack_bytes, c->noret ? 2 : 0);
    } else if (target) {
        outf(c, "movl $%d, %%eax", p->nxmm);
        outf(c, "call %s", target);
    } else {
        outf(c, "call *%%rax");
    }
}

/* Range le résultat d'un appel (planifié par plan_call) dans la
 * valeur dest. Sans effet si le retour passe par sret (dest était
 * la cible) ou si le type est Unit (valeur 0 par convention). */
static void fetch_result(Ctx *c, CPlan *p, TType *ret, const char *dst, const char *text) {
    Val *d = ctx_val(c, dst, text);
    if (!d) return;
#ifdef TOM_NATWIN
    if (ret->kind == TK_UNIT) {
        outf(c, "movq $0, %ld(%%rbp)", d->disp);
        return;
    }
    if (p->sret) return; /* la destination était la cible du pointeur caché */
    if (p->wret == WR_XMM0) {
        outf(c, "movsd %%xmm0, %ld(%%rbp)", d->disp);
        return;
    }
    /* WR_RAX : scalaire ou petit agrégat rendu en entier dans rax. */
    if (type_size(c->g, ret) < 8) {
        switch (ret->kind) {
        case TK_BOOL: case TK_BYTE: case TK_UNIT:
            outf(c, "movzbq %%al, %%rax");
            break;
        case TK_IOERR: case TK_PARSEERR:
            outf(c, "movslq %%eax, %%rax");
            break;
        default:
            break;
        }
    }
    /* Ret fusionné : le résultat reste dans %rax, le store est mort. */
    if (!c->suppress_store) outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
    return;
#endif
    if (ret->kind == TK_UNIT) {
        outf(c, "movq $0, %ld(%%rbp)", d->disp);
        return;
    }
    if (p->sret) return;
    int icount = 0, xcount = 0;
    for (int k = 0; k < p->rn8; k++) {
        long dd = d->disp + 8L * k;
        if (p->rcls[k] == CLS_SSE) {
            outf(c, "movsd %%xmm%d, %ld(%%rbp)", xcount++, dd);
        } else {
            const char *reg = icount == 0 ? "%rax" : "%rdx";
            const char *reg32 = icount == 0 ? "%eax" : "%edx";
            const char *reg8 = icount == 0 ? "%al" : "%dl";
            icount++;
            if (p->rn8 == 1 && type_size(c->g, ret) < 8) {
                switch (ret->kind) {
                case TK_BOOL: case TK_BYTE: case TK_UNIT:
                    outf(c, "movzbq %s, %s", reg8, reg);
                    break;
                case TK_IOERR: case TK_PARSEERR:
                    outf(c, "movslq %s, %s", reg32, reg);
                    break;
                default: break;
                }
            }
            if (!c->suppress_store) outf(c, "movq %s, %ld(%%rbp)", reg, dd);
        }
    }
}

/* Appel complet : planification, mise en place, récupération.
 * En forme sret, le pointeur de destination est émis dans %rdi
 * avant la mise en place (plan_call a déjà réservé ce registre :
 * les arguments réels sont planifiés à partir de %rsi). */
static void do_call(Ctx *c, TType *ret, TType **argtys, Src *srcs, int nargs,
                    const char *target, const char *dst, const char *text) {
    CPlan p;
    plan_call(c->g, ret, argtys, nargs, &p);
    if (p.sret) {
        Val *d = ctx_val(c, dst, text);
        if (!d) { free(p.args); return; }
        outf(c, "leaq %ld(%%rbp), %s", d->disp, ABI_SRET_REG);
    }
    stage_call(c, &p, srcs, target);
    fetch_result(c, &p, ret, dst, text);
    free(p.args);
}

/* ------------------------------------------------------------------ */
/* Prologue, réception des paramètres, retour                          */

static void ctx_label(Ctx *c, char *buf, size_t cap); /* définie plus bas */

/* Émet le prologue standard une fois la taille du cadre connue.
 *
 * Sondage de pile : au-delà de 4088 octets de cadre (une page de 4096
 * moins les 8 octets de l'adresse de retour que tout « call » empile à
 * [rsp-8], SOUS le bas du cadre), le prologue sonde chaque page en
 * descendant. Sans cela, le « subq $cadre, %rsp » puis le premier
 * « call » peuvent sauter par-dessus la page de garde de la pile
 * (Windows n'engage au départ qu'une page, cf. SizeOfStackCommit de
 * l'en-tête PE) → violation d'accès 0xC0000005 à l'exécution, dont
 * l'occurrence dépend de l'alignement de pile (ASLR) : crash
 * INTERMITTENT, d'autant plus probable que le cadre est grand.
 * Constaté sur des fonctions mono-bloc de ~4000+ instructions
 * (reproductible : %TEMP%/repro_nodiv.tom).
 *
 * Le sondage touche les pages une par une en descendant (jamais plus
 * d'une page à la fois : la page de garde ne peut pas être sautée) sur
 * une distance de cadre+8 octets, puis replace %rsp à RBP-cadre :
 * équivalent en ligne de __chkstk, sans dépendance externe. %rax est
 * libre au prologue (aucune valeur vivante ; la réception des
 * paramètres n'utilise pas %rax et le corps recharge tout
 * explicitement). Sans effet pour les cadres ≤ 4088 octets.
 *
 * Garde TOM_NATWIN (proposition Muse adoptée) : le sondage n'est émis
 * que dans les builds Windows de tomc (_WIN32 && __x86_64__) ; le chemin
 * ELF reste strictement inchangé (sous Linux la pile s'étend sur faute,
 * il n'y a pas de page de garde PE à respecter). Seuil conservé à 4088
 * octets, strictement plus sûr que 4096 : le push d'adresse de retour à
 * [rsp-8] tombe SOUS le bas du cadre. */
static void ctx_prologue(Ctx *c) {
    outl(c, "\tpushq %%rbp");
    outl(c, "\tmovq %%rsp, %%rbp");
    if (c->framesize <= 0) return;
#ifdef TOM_NATWIN
    if (c->framesize <= 4088) {
        outf(c, "subq $%ld, %%rsp", c->framesize);
        return;
    }
    char lprobe[32];
    ctx_label(c, lprobe, sizeof lprobe);
    outf(c, "movq $%ld, %%rax", c->framesize + 8);
    outl(c, "%s:", lprobe);
    outf(c, "subq $4096, %%rsp");
    outf(c, "testq %%rsp, (%%rsp)");
    outf(c, "subq $4096, %%rax");
    outf(c, "jge %s", lprobe);
    outf(c, "subq %%rax, %%rsp");
    outf(c, "addq $8, %%rsp");
#else
    /* Chemin ELF inchangé (proposition Muse adoptée) : pas de sondage
     * de page de garde hors Windows. */
    outf(c, "subq $%ld, %%rsp", c->framesize);
#endif
}

/* Finalise la taille du cadre après l'enregistrement des valeurs :
 * [valeurs][zone tampon][arguments sortants], total multiple de 16. */
static void ctx_seal_frame(Ctx *c, long outbytes) {
    c->outbytes = outbytes;
    long scratch = c->no_scratch ? 0
                 : (c->scratch_size > 0 ? c->scratch_size : SCRATCH_MIN);
    /* ABI_SHADOW (32 octets sous Win64, 0 sinon) : l'ombre d'appel est
     * toujours les 32 octets les plus bas du cadre, sous la zone
     * sortante — garantie structurelle, indépendante des bornes de
     * la pré-passe. */
    long total = 8L * c->slot_total + scratch + outbytes + ABI_SHADOW;
    c->framesize = align_up(total, 16);
}

/* Borne effective de la zone tampon du contexte. */
static long scratch_limit(Ctx *c) {
    if (c->no_scratch) return 0;
    return c->scratch_size > 0 ? c->scratch_size : SCRATCH_MIN;
}

/* Reçoit les paramètres de la fonction courante selon le plan de sa
 * signature (avec pointeur sret éventuel, rangé dans « $sret »). */
static void spill_params(Ctx *c, TType *ret, TType **ptys, char **pnames, int nparams) {
    CPlan p;
    plan_call(c->g, ret, ptys, nparams, &p);
#ifdef TOM_NATWIN
    if (p.sret) {
        /* « $sret » est enregistré dès la pré-passe (avant le calcul
         * du cadre) par le pilote de la fonction. */
        Val *sv = ctx_val(c, "$sret", "param");
        if (!sv) { free(p.args); return; }
        c->sret_idx = (int)(sv - c->vals);
        outf(c, "movq %%rcx, %ld(%%rbp)", sv->disp);
    }
    int base_pos = p.sret ? 1 : 0;
    for (int i = 0; i < nparams; i++) {
        APlan *a = &p.args[i];
        Val *v = ctx_val(c, pnames[i], "param");
        if (!v) { free(p.args); return; }
        int pos = base_pos + i;
        long sz = type_size(c->g, ptys[i]);
        /* slot pile de position p : rbp+48+8*(p-4) = rbp+16+8*p
         * (adresse de retour en rbp+8, ombre en rbp+16..47) */
        long coff = 48 + a->stack_off;
        switch (a->wkind) {
        case WK_STACK:
            copy_mem(c, "%rbp", v->disp, "%rbp", coff, sz);
            break;
        case WK_XMM:
            outf(c, "movsd %%xmm%d, %ld(%%rbp)", pos, v->disp);
            break;
        case WK_GPR:
            /* le slot fait toujours au moins 8 octets (nslots_of) */
            outf(c, "movq %s, %ld(%%rbp)", GPR[pos], v->disp);
            break;
        case WK_BYREF:
            /* pointeur vers la copie de l'appelant ; %rax sert de base
             * (copy_mem n'utilise que %r10/%r11 comme temporaires) */
            if (pos < ABI_NARG_REG) outf(c, "movq %s, %%rax", GPR[pos]);
            else outf(c, "movq %ld(%%rbp), %%rax", coff);
            copy_mem(c, "%rbp", v->disp, "%rax", 0, sz);
            break;
        }
    }
    free(p.args);
    return;
#endif
    if (p.sret) {
        /* « $sret » est enregistré dès la pré-passe (avant le calcul
         * du cadre) par le pilote de la fonction. */
        Val *sv = ctx_val(c, "$sret", "param");
        if (!sv) { free(p.args); return; }
        c->sret_idx = (int)(sv - c->vals);
        outf(c, "movq %%rdi, %ld(%%rbp)", sv->disp);
    }
    for (int i = 0; i < nparams; i++) {
        APlan *a = &p.args[i];
        Val *v = ctx_val(c, pnames[i], "param");
        if (!v) { free(p.args); return; }
        if (a->n8 == 0) {
            copy_mem(c, "%rbp", v->disp, "%rbp", 16 + a->stack_off, type_size(c->g, ptys[i]));
            continue;
        }
        for (int k = 0; k < a->n8; k++) {
            if (a->greg[k] >= 0)
                outf(c, "movq %s, %ld(%%rbp)", GPR[a->greg[k]], v->disp + 8L * k);
            else if (a->xreg[k] >= 0)
                outf(c, "movsd %%xmm%d, %ld(%%rbp)", a->xreg[k], v->disp + 8L * k);
        }
    }
    free(p.args);
}

/* Émet le retour de la fonction courante avec la valeur nommée. */
static void emit_return(Ctx *c, const char *name, const char *text) {
    Val *v = ctx_val(c, name, text);
    if (!v) return;
    TType *ret = c->ret_ty;
#ifdef TOM_NATWIN
    if (c->ret_sret) {
        /* identique au chemin System V : %rcx est caller-saved dans
         * les deux ABI et le pointeur caché a déjà été rangé dans
         * « $sret » par spill_params */
        Val *sv = &c->vals[c->sret_idx];
        outf(c, "movq %ld(%%rbp), %%rcx", sv->disp);
        copy_mem(c, "%rcx", 0, "%rbp", v->disp, type_size(c->g, ret));
        outf(c, "movq %ld(%%rbp), %%rax", sv->disp);
        outl(c, "\tleave");
        outl(c, "\tret");
        return;
    }
    if (ret->kind == TK_UNIT) {
        outl(c, "\txorl %%eax, %%eax");
        outl(c, "\tleave");
        outl(c, "\tret");
        return;
    }
    if (ret->kind == TK_FLOAT) {
        outf(c, "movsd %ld(%%rbp), %%xmm0", v->disp);
        outl(c, "\tleave");
        outl(c, "\tret");
        return;
    }
    /* scalaire ou petit agrégat (1, 2, 4 ou 8 octets) : rendu en
     * entier dans rax */
    if (type_size(c->g, ret) < 8) {
        switch (ret->kind) {
        case TK_BOOL: case TK_BYTE: case TK_UNIT:
            outf(c, "movzbq %ld(%%rbp), %%rax", v->disp);
            break;
        case TK_IOERR: case TK_PARSEERR:
            outf(c, "movl %ld(%%rbp), %%eax", v->disp);
            outf(c, "movslq %%eax, %%rax");
            break;
        default:
            outf(c, "movq %ld(%%rbp), %%rax", v->disp);
            break;
        }
    } else if (!(c->ret_skip && c->ret_skip[c->pat_idx])) {
        /* Ret fusionné : le définisseur immédiat a déjà laissé le
         * résultat dans %rax (chemin chaud comme chemin froid) — ne
         * pas recharger depuis le slot. */
        outf(c, "movq %ld(%%rbp), %%rax", v->disp);
    }
    outl(c, "\tleave");
    outl(c, "\tret");
    return;
#endif
    if (c->ret_sret) {
        Val *sv = &c->vals[c->sret_idx];
        outf(c, "movq %ld(%%rbp), %%rcx", sv->disp);
        copy_mem(c, "%rcx", 0, "%rbp", v->disp, type_size(c->g, ret));
        outf(c, "movq %ld(%%rbp), %%rax", sv->disp);
        outl(c, "\tleave");
        outl(c, "\tret");
        return;
    }
    if (ret->kind == TK_UNIT) {
        outl(c, "\txorl %%eax, %%eax");
        outl(c, "\tleave");
        outl(c, "\tret");
        return;
    }
    int cls[2];
    int rn8 = classify(c->g, ret, cls);
    int icount = 0, xcount = 0;
    for (int k = 0; k < rn8; k++) {
        long d = v->disp + 8L * k;
        if (cls[k] == CLS_SSE) {
            outf(c, "movsd %ld(%%rbp), %%xmm%d", d, xcount++);
        } else {
            const char *reg = icount == 0 ? "%rax" : "%rdx";
            icount++;
            if (rn8 == 1 && type_size(c->g, ret) < 8) {
                switch (ret->kind) {
                case TK_BOOL: case TK_BYTE: case TK_UNIT:
                    outf(c, "movzbq %ld(%%rbp), %s", d, reg);
                    continue;
                case TK_IOERR: case TK_PARSEERR:
                    outf(c, "movl %ld(%%rbp), %%eax", d);
                    outf(c, "movslq %%eax, %%rax");
                    continue;
                default: break;
                }
            }
            /* Ret fusionné (chemin System V) : même saut de
             * rechargement que sous Win64, pour le seul cas certifié
             * (un huit-octet entier rendu dans %rax). */
            if (!(rn8 == 1 && icount == 1 && type_size(c->g, ret) >= 8 &&
                  c->ret_skip && c->ret_skip[c->pat_idx]))
                outf(c, "movq %ld(%%rbp), %s", d, reg);
        }
    }
    outl(c, "\tleave");
    outl(c, "\tret");
}

/* Étiquette interne unique au contexte : « .L<lpref>_<n> ». */
static void ctx_label(Ctx *c, char *buf, size_t cap) {
    snprintf(buf, cap, ".L%s_%d", c->lpref, c->lbl++);
}

/* ------------------------------------------------------------------ */
/* Aides générées : égalité profonde et retain/release par type        */
/* Émises en texte dans des tampons locaux (les sous-aides sont        */
/* générées avant le corps qui les appelle), puis jointes à            */
/* g->helpers. Registres de travail : %rbx/%r12 (adresses des deux     */
/* valeurs ou des boîtes), %r10/%r11 temporaires de copie.             */

static void houtf(Str *out, const char *fmt, ...) {
    char tmp[8192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    str_add(out, "\t");
    str_add(out, tmp);
    str_add(out, "\n");
}

static void houtl(Str *out, const char *fmt, ...) {
    char tmp[8192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    str_add(out, tmp);
    str_add(out, "\n");
}

/* Adresse abstraite d'une valeur dans une aide : adresse effective =
 * reg+disp, ou *(reg+disp) si indirect (pointeur d'élément rangé
 * dans un emplacement). */
typedef struct {
    const char *reg;
    long disp;
    bool indirect;
} Addr;

static Addr addr_at(const char *reg, long disp) {
    Addr a = {reg, disp, false};
    return a;
}
static Addr addr_shift(Addr a, long off) {
    a.disp += off;
    return a;
}

/* Charge le mot de 8 octets à l'adresse (a + off) dans reg. */
static void h_load_q(Str *out, Addr a, long off, const char *reg) {
    if (a.indirect) {
        houtf(out, "movq %ld(%s), %%r10", a.disp, a.reg);
        houtf(out, "movq %ld(%%r10), %s", off, reg);
    } else {
        houtf(out, "movq %ld(%s), %s", a.disp + off, a.reg, reg);
    }
}

/* Calcule l'adresse effective (a + off) dans reg. */
static void h_lea(Str *out, Addr a, long off, const char *reg) {
    if (a.indirect) {
        houtf(out, "movq %ld(%s), %s", a.disp, a.reg, reg);
        if (off != 0) houtf(out, "leaq %ld(%s), %s", off, reg, reg);
    } else {
        houtf(out, "leaq %ld(%s), %s", a.disp + off, a.reg, reg);
    }
}

static void gen_eq_helper(Gen *g, TType *t);
static TomRegFunc *ro_add(Gen *g, const char *name, size_t beg, size_t end, bool helper);
static void gen_ref_helper(Gen *g, TType *t, bool release);
static char *gen_arr_cb(Gen *g, TType *elem, bool release);

static void eq_helper_name(TType *t, char *buf, size_t cap) {
    char key[4400];
    type_key(t, key, sizeof key);
    size_t kl = strlen(key);
    size_t room = cap > 8 ? cap - 8 : 0;
    if (kl > room) kl = room;
    snprintf(buf, cap, "tom_eq_%.*s", (int)kl, key);
}
static void ref_helper_name(TType *t, bool release, char *buf, size_t cap) {
    char key[4400];
    type_key(t, key, sizeof key);
    size_t kl = strlen(key);
    size_t room = cap > 14 ? cap - 14 : 0;
    if (kl > room) kl = room;
    snprintf(buf, cap, "tom_%s_%.*s", release ? "release" : "retain", (int)kl, key);
}

/* Émet la comparaison de deux sous-valeurs aux adresses A et B ;
 * saute à false_lbl si elles diffèrent, tombe en séquence sinon.
 * in_mirror : les champs « extern struct » sont en ligne (contexte
 * d'une boîte miroir), sinon ils sont des pointeurs de boîte. */
static void emit_eq_at(Str *out, Gen *g, Addr A, Addr B, TType *t, const char *false_lbl,
                       bool in_mirror) {
    switch (t->kind) {
    case TK_INT: case TK_UINT:
        h_load_q(out, A, 0, "%rax");
        h_load_q(out, B, 0, "%rcx");
        houtf(out, "cmpq %%rcx, %%rax");
        houtf(out, "jne %s", false_lbl);
        return;
    case TK_BOOL: case TK_BYTE: case TK_UNIT:
        if (t->kind == TK_UNIT) return;
        if (A.indirect) {
            houtf(out, "movq %ld(%s), %%r10", A.disp, A.reg);
            houtf(out, "movzbq (%%r10), %%rax");
        } else {
            houtf(out, "movzbq %ld(%s), %%rax", A.disp, A.reg);
        }
        if (B.indirect) {
            houtf(out, "movq %ld(%s), %%r10", B.disp, B.reg);
            houtf(out, "movzbq (%%r10), %%rcx");
        } else {
            houtf(out, "movzbq %ld(%s), %%rcx", B.disp, B.reg);
        }
        houtf(out, "cmpq %%rcx, %%rax");
        houtf(out, "jne %s", false_lbl);
        return;
    case TK_IOERR: case TK_PARSEERR:
        if (A.indirect) {
            houtf(out, "movq %ld(%s), %%r10", A.disp, A.reg);
            houtf(out, "movl (%%r10), %%eax");
        } else {
            houtf(out, "movl %ld(%s), %%eax", A.disp, A.reg);
        }
        if (B.indirect) {
            houtf(out, "movq %ld(%s), %%r10", B.disp, B.reg);
            houtf(out, "movl (%%r10), %%ecx");
        } else {
            houtf(out, "movl %ld(%s), %%ecx", B.disp, B.reg);
        }
        houtf(out, "cmpl %%ecx, %%eax");
        houtf(out, "jne %s", false_lbl);
        return;
    case TK_FLOAT:
        if (A.indirect) {
            houtf(out, "movq %ld(%s), %%r10", A.disp, A.reg);
            houtf(out, "movsd (%%r10), %%xmm0");
        } else {
            houtf(out, "movsd %ld(%s), %%xmm0", A.disp, A.reg);
        }
        if (B.indirect) {
            houtf(out, "movq %ld(%s), %%r10", B.disp, B.reg);
            houtf(out, "movsd (%%r10), %%xmm1");
        } else {
            houtf(out, "movsd %ld(%s), %%xmm1", B.disp, B.reg);
        }
        houtf(out, "ucomisd %%xmm1, %%xmm0");
        houtf(out, "jp %s", false_lbl);
        houtf(out, "jne %s", false_lbl);
        return;
    case TK_STRING:
        h_load_q(out, A, 0, H_ARG0);
        h_load_q(out, B, 0, H_ARG1);
        houtf(out, "call tom_str_eq");
        houtf(out, "testb %%al, %%al");
        houtf(out, "je %s", false_lbl);
        return;
    case TK_CSTRING:
        return; /* miroir du backend LLVM : toujours égal */
    case TK_USER: {
        UDecl *d = decl_of_type(g, t);
        if (d && d->is_opaque) {
            h_load_q(out, A, 0, "%rax");
            h_load_q(out, B, 0, "%rcx");
            houtf(out, "cmpq %%rcx, %%rax");
            houtf(out, "jne %s", false_lbl);
            return;
        }
        if (d && d->is_extern_struct && !in_mirror) {
            /* La valeur est un pointeur de boîte : l'aide reçoit le
             * pointeur de disposition (la boîte elle-même). */
            h_load_q(out, A, 0, H_ARG0);
            h_load_q(out, B, 0, H_ARG1);
            char hn[4400];
            eq_helper_name(t, hn, sizeof hn);
            gen_eq_helper(g, t);
            houtf(out, "call %s", hn);
            houtf(out, "testb %%al, %%al");
            houtf(out, "je %s", false_lbl);
            return;
        }
        /* Autres composites et extern en ligne : l'aide reçoit
         * l'adresse de la disposition. */
        h_lea(out, A, 0, H_ARG0);
        h_lea(out, B, 0, H_ARG1);
        char hn[1200];
        eq_helper_name(t, hn, sizeof hn);
        gen_eq_helper(g, t);
        houtf(out, "call %s", hn);
        houtf(out, "testb %%al, %%al");
        houtf(out, "je %s", false_lbl);
        return;
    }
    default: {
        h_lea(out, A, 0, H_ARG0);
        h_lea(out, B, 0, H_ARG1);
        char hn[1200];
        eq_helper_name(t, hn, sizeof hn);
        gen_eq_helper(g, t);
        houtf(out, "call %s", hn);
        houtf(out, "testb %%al, %%al");
        houtf(out, "je %s", false_lbl);
        return;
    }
    }
}

/* Comptage d'un pointeur déjà chargé dans le premier registre
 * d'argument, laissé à regopt.c (0 : chaîne, 1 : tableau, 2 : boîte). */
static void h_ref_inline(Str *out, int kind, bool release) {
    houtf(out, "tom_%s %s # f=%d", release ? "release" : "retain", H_ARG0, kind);
}

/* Émet le retain/release d'une sous-valeur à l'adresse A. */
static void emit_ref_at(Str *out, Gen *g, Addr A, TType *t, bool release) {
    if (!refcounted(g, t)) return;
    switch (t->kind) {
    case TK_STRING:
        h_load_q(out, A, 0, H_ARG0);
        if (g->regopt) { h_ref_inline(out, 0, release); return; }
        houtf(out, "call %s", release ? "tom_str_release" : "tom_str_retain");
        return;
    case TK_ARRAY:
        h_load_q(out, A, 0, H_ARG0);
        if (g->regopt) { h_ref_inline(out, 1, release); return; }
        houtf(out, "call %s", release ? "tom_arr_release" : "tom_arr_retain");
        return;
    case TK_USER: {
        UDecl *d = decl_of_type(g, t);
        if (d && d->is_extern_struct) {
            h_load_q(out, A, 0, H_ARG0);
            if (g->regopt) { h_ref_inline(out, 2, release); return; }
            houtf(out, "call %s", release ? "tom_ffi_free" : "tom_ffi_retain");
            return;
        }
        if (d && d->is_opaque) return;
        h_lea(out, A, 0, H_ARG0);
        char hn[1200];
        ref_helper_name(t, release, hn, sizeof hn);
        gen_ref_helper(g, t, release);
        houtf(out, "call %s # a=%x s=0 f=%d", hn, RO_M1, 16);
        return;
    }
    default:
        h_lea(out, A, 0, H_ARG0);
        char hn[1200];
        ref_helper_name(t, release, hn, sizeof hn);
        gen_ref_helper(g, t, release);
        houtf(out, "call %s # a=%x s=0 f=16", hn, RO_M1);
        return;
    }
}

/* Génère (une fois) l'aide d'égalité profonde d'un type composite.
 * Convention : bool tom_eq_<clé>(ptr valeur_a, ptr valeur_b) — sauf
 * « extern struct », où les arguments sont les pointeurs de boîte
 * (pointeurs de disposition). */
static void gen_eq_helper(Gen *g, TType *t) {
    char key[4400];
    snprintf(key, sizeof key, "eq:%s", t->text);
    if (gen_key_seen(g, key)) return;
    gen_key_add(g, key);
    char hn[1200];
    eq_helper_name(t, hn, sizeof hn);
    Str local;
    str_init(&local);
    Str *out = &local;
    int lbl = ++g->nhelper;
    char lfalse[64], lend[64];
    snprintf(lfalse, sizeof lfalse, ".Lh%d_false", lbl);
    snprintf(lend, sizeof lend, ".Lh%d_end", lbl);
    /* Cas triviaux : égalité constante (miroir du backend LLVM). */
    if (t->kind == TK_FUNC || t->kind == TK_UNIT || t->kind == TK_CSTRING) {
        houtl(out, "%s:", hn);
        houtf(out, "movl $1, %%eax");
        houtf(out, "ret");
        str_add(&g->helpers, local.buf);
        str_free(&local);
        return;
    }
    bool is_array = t->kind == TK_ARRAY;
    houtl(out, "%s:", hn);
    houtf(out, "pushq %%rbp");
    houtf(out, "movq %%rsp, %%rbp");
    houtf(out, "pushq %%rbx");
    houtf(out, "pushq %%r12");
    houtf(out, "pushq %%r13");
    /* Sous Win64, 32 octets d'ombre s'ajoutent sous les locaux pour
     * les appels imbriqués (alignement 16 préservé : 72 et 40 sont
     * ≡ 8 mod 16, et rsp ≡ 8 après les quatre push). */
    if (is_array) houtf(out, "subq $%d, %%rsp", 40 + ABI_SHADOW);
    else houtf(out, "subq $%d, %%rsp", 8 + ABI_SHADOW);
    UDecl *d = t->kind == TK_USER ? decl_of_type(g, t) : NULL;
    bool ext = d && d->is_extern_struct;
    if (ext) {
        /* Arguments = pointeurs de disposition directement. */
        houtf(out, "movq %s, %%rbx", H_ARG0);
        houtf(out, "movq %s, %%r12", H_ARG1);
    } else {
        houtf(out, "movq %s, %%rbx", H_ARG0);
        houtf(out, "movq %s, %%r12", H_ARG1);
    }
    Addr A = addr_at("%rbx", 0);
    Addr B = addr_at("%r12", 0);
    if (is_array) {
        /* Longueurs, puis éléments un à un (tom_arr_at borne déjà,
         * position 0,0 comme le backend LLVM). Emplacements locaux :
         * indice -32, élément a -40, élément b -48 (sous %rbp, les
         * registres sauvés occupent -8, -16, -24). */
        char lloop[64], lbody[64];
        snprintf(lloop, sizeof lloop, ".Lh%d_loop", lbl);
        snprintf(lbody, sizeof lbody, ".Lh%d_body", lbl);
        houtf(out, "movq (%%rbx), %s", H_ARG0);
        houtf(out, "call tom_arr_len");
        houtf(out, "movq %%rax, %%r13");
        houtf(out, "movq (%%r12), %s", H_ARG0);
        houtf(out, "call tom_arr_len");
        houtf(out, "cmpq %%rax, %%r13");
        houtf(out, "jne %s", lfalse);
        houtf(out, "movq $0, -32(%%rbp)");
        houtl(out, "%s:", lloop);
        houtf(out, "movq -32(%%rbp), %%rax");
        houtf(out, "cmpq %%r13, %%rax");
        houtf(out, "jge .Lh%d_true", lbl);
        houtl(out, "%s:", lbody);
        houtf(out, "movq (%%rbx), %s", H_ARG0);
        houtf(out, "movq -32(%%rbp), %s", H_ARG1);
        houtf(out, "xorl %s, %s", H_ARG2_32, H_ARG2_32);
        houtf(out, "xorl %s, %s", H_ARG3_32, H_ARG3_32);
        houtf(out, "call tom_arr_at");
        houtf(out, "movq %%rax, -40(%%rbp)");
        houtf(out, "movq (%%r12), %s", H_ARG0);
        houtf(out, "movq -32(%%rbp), %s", H_ARG1);
        houtf(out, "xorl %s, %s", H_ARG2_32, H_ARG2_32);
        houtf(out, "xorl %s, %s", H_ARG3_32, H_ARG3_32);
        houtf(out, "call tom_arr_at");
        houtf(out, "movq %%rax, -48(%%rbp)");
        Addr EA = {"%rbp", -40, true};
        Addr EB = {"%rbp", -48, true};
        emit_eq_at(out, g, EA, EB, t->a, lfalse, false);
        houtf(out, "incq -32(%%rbp)");
        houtf(out, "jmp %s", lloop);
        houtl(out, ".Lh%d_true:", lbl);
        houtf(out, "movl $1, %%eax");
        houtf(out, "jmp %s", lend);
    } else if (t->kind == TK_OPTION) {
        houtf(out, "movzbq (%%rbx), %%rax");
        houtf(out, "movzbq (%%r12), %%rcx");
        houtf(out, "cmpq %%rcx, %%rax");
        houtf(out, "jne %s", lfalse);
        houtf(out, "testq %%rax, %%rax");
        houtf(out, "je .Lh%d_true", lbl);
        emit_eq_at(out, g, addr_shift(A, option_payload_offset(g, t)),
                   addr_shift(B, option_payload_offset(g, t)), t->a, lfalse, false);
        houtl(out, ".Lh%d_true:", lbl);
        houtf(out, "movl $1, %%eax");
        houtf(out, "jmp %s", lend);
    } else if (t->kind == TK_RESULT) {
        char lerr[64];
        snprintf(lerr, sizeof lerr, ".Lh%d_err", lbl);
        houtf(out, "movzbq (%%rbx), %%rax");
        houtf(out, "movzbq (%%r12), %%rcx");
        houtf(out, "cmpq %%rcx, %%rax");
        houtf(out, "jne %s", lfalse);
        houtf(out, "testq %%rax, %%rax");
        houtf(out, "je %s", lerr);
        emit_eq_at(out, g, addr_shift(A, result_field_offset(g, t, 0)),
                   addr_shift(B, result_field_offset(g, t, 0)), t->a, lfalse, false);
        houtf(out, "jmp .Lh%d_true", lbl);
        houtl(out, "%s:", lerr);
        emit_eq_at(out, g, addr_shift(A, result_field_offset(g, t, 1)),
                   addr_shift(B, result_field_offset(g, t, 1)), t->b, lfalse, false);
        houtl(out, ".Lh%d_true:", lbl);
        houtf(out, "movl $1, %%eax");
        houtf(out, "jmp %s", lend);
    } else if (d && !d->is_enum && !ext) {
        for (size_t i = 0; i < d->nfields; i++)
            emit_eq_at(out, g, addr_shift(A, field_offset(g, d->fields, i)),
                       addr_shift(B, field_offset(g, d->fields, i)), d->fields[i], lfalse,
                       false);
        houtf(out, "movl $1, %%eax");
        houtf(out, "jmp %s", lend);
    } else if (d && ext) {
        for (size_t i = 0; i < d->nfields; i++)
            emit_eq_at(out, g, addr_shift(A, field_offset(g, d->fields, i)),
                       addr_shift(B, field_offset(g, d->fields, i)), d->fields[i], lfalse,
                       true);
        houtf(out, "movl $1, %%eax");
        houtf(out, "jmp %s", lend);
    } else if (d && d->is_enum) {
        houtf(out, "movzbq (%%rbx), %%rax");
        houtf(out, "movzbq (%%r12), %%rcx");
        houtf(out, "cmpq %%rcx, %%rax");
        houtf(out, "jne %s", lfalse);
        for (size_t v = 0; v < d->nvars; v++) {
            if (d->ncharges[v] == 0) continue;
            char lnext[64];
            snprintf(lnext, sizeof lnext, ".Lh%d_v%zu_next", lbl, v);
            houtf(out, "movzbq (%%rbx), %%rax");
            houtf(out, "cmpq $%zu, %%rax", v);
            houtf(out, "jne %s", lnext);
            for (size_t j = 0; j < d->ncharges[v]; j++)
                emit_eq_at(out, g, addr_shift(A, charge_offset(g, d, v, j)),
                           addr_shift(B, charge_offset(g, d, v, j)), d->charges[v][j],
                           lfalse, false);
            houtf(out, "jmp .Lh%d_true", lbl);
            houtl(out, "%s:", lnext);
        }
        houtl(out, ".Lh%d_true:", lbl);
        houtf(out, "movl $1, %%eax");
        houtf(out, "jmp %s", lend);
    } else {
        houtf(out, "movl $1, %%eax");
        houtf(out, "jmp %s", lend);
    }
    houtl(out, "%s:", lfalse);
    houtf(out, "xorl %%eax, %%eax");
    houtl(out, "%s:", lend);
    if (is_array) houtf(out, "addq $%d, %%rsp", 40 + ABI_SHADOW);
    else houtf(out, "addq $%d, %%rsp", 8 + ABI_SHADOW);
    houtf(out, "popq %%r13");
    houtf(out, "popq %%r12");
    houtf(out, "popq %%rbx");
    houtf(out, "popq %%rbp");
    houtf(out, "ret");
    size_t ro_beg = g->helpers.len;
    str_add(&g->helpers, local.buf);
    if (g->regopt && !is_array) ro_add(g, hn, ro_beg, g->helpers.len, true)->retregs = 1;
    str_free(&local);
}

/* Génère (une fois) l'aide retain/release d'un type composite.
 * Convention : void tom_<retain|release>_<clé>(ptr valeur). */
static void gen_ref_helper(Gen *g, TType *t, bool release) {
    char key[4400];
    snprintf(key, sizeof key, "ref:%s:%d", t->text, release ? 1 : 0);
    if (gen_key_seen(g, key)) return;
    gen_key_add(g, key);
    char hn[1200];
    ref_helper_name(t, release, hn, sizeof hn);
    Str local;
    str_init(&local);
    Str *out = &local;
    int lbl = ++g->nhelper;
    char ldone[64];
    snprintf(ldone, sizeof ldone, ".Lh%d_done", lbl);
    houtl(out, "%s:", hn);
    houtf(out, "pushq %%rbp");
    houtf(out, "movq %%rsp, %%rbp");
    houtf(out, "pushq %%rbx");
    houtf(out, "subq $%d, %%rsp", 8 + ABI_SHADOW);
    houtf(out, "movq %s, %%rbx", H_ARG0);
    Addr A = addr_at("%rbx", 0);
    UDecl *d = t->kind == TK_USER ? decl_of_type(g, t) : NULL;
    if (t->kind == TK_OPTION) {
        houtf(out, "cmpb $0, (%%rbx)");
        houtf(out, "je %s", ldone);
        emit_ref_at(out, g, addr_shift(A, option_payload_offset(g, t)), t->a, release);
    } else if (t->kind == TK_RESULT) {
        char lelse[64];
        snprintf(lelse, sizeof lelse, ".Lh%d_else", lbl);
        houtf(out, "cmpb $0, (%%rbx)");
        houtf(out, "je %s", lelse);
        emit_ref_at(out, g, addr_shift(A, result_field_offset(g, t, 0)), t->a, release);
        houtf(out, "jmp %s", ldone);
        houtl(out, "%s:", lelse);
        emit_ref_at(out, g, addr_shift(A, result_field_offset(g, t, 1)), t->b, release);
    } else if (d && !d->is_enum) {
        for (size_t i = 0; i < d->nfields; i++)
            emit_ref_at(out, g, addr_shift(A, field_offset(g, d->fields, i)), d->fields[i],
                        release);
    } else if (d && d->is_enum) {
        for (size_t v = 0; v < d->nvars; v++) {
            bool any = false;
            for (size_t j = 0; j < d->ncharges[v]; j++)
                if (refcounted(g, d->charges[v][j])) any = true;
            if (!any) continue;
            char lnext[64];
            snprintf(lnext, sizeof lnext, ".Lh%d_v%zu_next", lbl, v);
            houtf(out, "movzbq (%%rbx), %%rax");
            houtf(out, "cmpq $%zu, %%rax", v);
            houtf(out, "jne %s", lnext);
            for (size_t j = 0; j < d->ncharges[v]; j++)
                emit_ref_at(out, g, addr_shift(A, charge_offset(g, d, v, j)),
                            d->charges[v][j], release);
            houtf(out, "jmp %s", ldone);
            houtl(out, "%s:", lnext);
        }
    }
    houtl(out, "%s:", ldone);
    houtf(out, "addq $%d, %%rsp", 8 + ABI_SHADOW);
    houtf(out, "popq %%rbx");
    houtf(out, "popq %%rbp");
    houtf(out, "ret");
    size_t ro_beg = g->helpers.len;
    str_add(&g->helpers, local.buf);
    if (g->regopt) ro_add(g, hn, ro_beg, g->helpers.len, true);
    str_free(&local);
}

/* Rappels d'éléments de tableau pour un type d'élément à compteur :
 * void tom_arrcb_<clé>_<retain|release>(ptr élément). Rend le nom du
 * symbole (chaîne allouée, jamais libérée), ou NULL si l'élément
 * n'est pas à compteur. */
static char *gen_arr_cb(Gen *g, TType *elem, bool release) {
    if (!refcounted(g, elem)) return NULL;
    char key[4400];
    snprintf(key, sizeof key, "cb:%s:%d", elem->text, release ? 1 : 0);
    char hn[4400];
    {
        char k2[4096];
        type_key(elem, k2, sizeof k2);
        snprintf(hn, sizeof hn, "tom_arrcb_%s_%s", k2, release ? "release" : "retain");
    }
    char *name = xstrdup(hn);
    if (gen_key_seen(g, key)) return name;
    gen_key_add(g, key);
    Str local;
    str_init(&local);
    Str *out = &local;
    houtl(out, "%s:", hn);
    switch (elem->kind) {
    case TK_STRING:
        /* Tail-jmp : l'ombre fournie par l'appelant (le runtime) est
         * réutilisée telle quelle, aucun cadre n'est construit. */
        houtf(out, "movq (%s), %s", H_ARG0, H_ARG0);
        houtf(out, "jmp %s", release ? "tom_str_release" : "tom_str_retain");
        break;
    case TK_ARRAY:
        houtf(out, "movq (%s), %s", H_ARG0, H_ARG0);
        houtf(out, "jmp %s", release ? "tom_arr_release" : "tom_arr_retain");
        break;
    case TK_USER: {
        UDecl *d = decl_of_type(g, elem);
        if (d && d->is_extern_struct) {
            houtf(out, "movq (%s), %s", H_ARG0, H_ARG0);
            houtf(out, "jmp %s", release ? "tom_ffi_free" : "tom_ffi_retain");
        } else {
            char rn[1200];
            ref_helper_name(elem, release, rn, sizeof rn);
            gen_ref_helper(g, elem, release);
            houtf(out, "jmp %s", rn);
        }
        break;
    }
    default: {
        char rn[1200];
        ref_helper_name(elem, release, rn, sizeof rn);
        gen_ref_helper(g, elem, release);
        houtf(out, "jmp %s", rn);
        break;
    }
    }
    str_add(&g->helpers, local.buf);
    str_free(&local);
    return name;
}

/* Source « adresse du rappel d'éléments » (ou 0 si aucun). */
static Src src_arr_cb(Gen *g, TType *elem, bool release) {
    char *cb = gen_arr_cb(g, elem, release);
    if (!cb) return src_imm(0);
    return src_sym(cb);
}

/* ------------------------------------------------------------------ */
/* Fermetures : appels, adaptateurs, trampolines                       */

/* Borne haute de la zone sortante pour une liste de types
 * (tous les arguments par la pile, au pire). */
static long stack_bound(Gen *g, TType **tys, int n) {
    long s = 0;
    for (int i = 0; i < n; i++) s += align_up(type_size(g, tys[i]), 8);
    return s + 64;
}

/* Enregistre la valeur « $sret » si le type de retour passe par un
 * pointeur caché (à faire avant le calcul du cadre). */
static void reg_sret_if_needed(Ctx *c, TType *ret) {
    if (ret_is_sret(c->g, ret)) ctx_reg(c, "$sret", ty_ptr());
}

/* Appel d'une fermeture : clos est le nom de la valeur {adaptateur,
 * environnement} ; l'adaptateur est chargé dans %rax avant la mise
 * en place des arguments (environnement en premier). */
static void emit_call_closure(Ctx *c, const char *clos, TType *fnty, Src *arg_srcs,
                              const char *dst, const char *text) {
    Val *cv = ctx_val(c, clos, text);
    if (!cv) return;
    int n = (int)fnty->nparams;
    TType **tys = calloc((size_t)n + 1, sizeof *tys);
    Src *srcs = calloc((size_t)n + 1, sizeof *srcs);
    if (!tys || !srcs) exit(70);
    tys[0] = ty_ptr();
    srcs[0] = src_val_off(clos, 8, ty_ptr());
    for (int i = 0; i < n; i++) {
        tys[i + 1] = fnty->params[i];
        srcs[i + 1] = arg_srcs[i];
    }
    outf(c, "movq %ld(%%rbp), %%rax", cv->disp);
    do_call(c, fnty->ret, tys, srcs, n + 1, NULL, dst, text);
    free(tys);
    free(srcs);
}

/* Contexte d'une fonction synthétisée (adaptateur, aide…). */
typedef struct {
    Ctx c;
    Str out;
    char lpref[40];
} SynFn;

static void syn_begin(SynFn *s, Gen *g) {
    memset(s, 0, sizeof *s);
    str_init(&s->out);
    snprintf(s->lpref, sizeof s->lpref, "h%d", ++g->nhelper);
    s->c.g = g;
    s->c.out = &s->out;
    s->c.lpref = s->lpref;
    s->c.sret_idx = -1;
}

static void syn_end(SynFn *s, Gen *g) {
    str_add(&g->helpers, s->out.buf);
    str_free(&s->out);
    free(s->c.vals);
    free(s->c.hidx);
    free(s->c.clo_names);
    free(s->c.clo_targets);
}

/* Génère (une fois par cible) l'adaptateur de fermeture
 * « tom_clo_<cible> » : signature (environnement, arguments…) de la
 * fermeture, appelle la fonction IR avec (captures…, arguments…). */
static void gen_adapter(Gen *g, const char *target) {
    if (name_list_has(g->clo_targets, g->nclo, target)) return;
    name_list_add(&g->clo_targets, &g->nclo, &g->capclo, target);
    FuncInfo *fi = find_func(g, target);
    if (!fi) { g->failed = true; return; }
    /* Captures = paramètres « %c… » en tête ; arguments = le reste. */
    int ncaps = 0;
    while (ncaps < (int)fi->nparams && fi->pnames[ncaps][0] == '%' &&
           fi->pnames[ncaps][1] == 'c')
        ncaps++;
    int nargs = (int)fi->nparams - ncaps;
    char sym[1200];
    snprintf(sym, sizeof sym, "tom_clo_%s", target);
    SynFn s;
    syn_begin(&s, g);
    Ctx *c = &s.c;
    /* Valeurs : environnement, arguments, captures, résultat. */
    ctx_reg(c, "%env", ty_ptr());
    for (int i = 0; i < nargs; i++) ctx_reg(c, fi->pnames[ncaps + i], fi->ptypes[ncaps + i]);
    for (int j = 0; j < ncaps; j++) ctx_reg(c, fi->pnames[j], fi->ptypes[j]);
    ctx_reg(c, "%res", fi->ret);
    reg_sret_if_needed(c, fi->ret);
    c->ret_ty = fi->ret;
    c->ret_sret = ret_is_sret(g, fi->ret);
    ctx_seal_frame(c, stack_bound(g, fi->ptypes, (int)fi->nparams));
    houtl(&s.out, "%s:", sym);
    ctx_prologue(c);
    /* Réception : (sret?), environnement, arguments. */
    {
        int n = nargs + 1;
        TType **tys = calloc((size_t)n, sizeof *tys);
        char **names = calloc((size_t)n, sizeof *names);
        if (!tys || !names) exit(70);
        tys[0] = ty_ptr();
        names[0] = "%env";
        for (int i = 0; i < nargs; i++) {
            tys[i + 1] = fi->ptypes[ncaps + i];
            names[i + 1] = fi->pnames[ncaps + i];
        }
        spill_params(c, fi->ret, tys, names, n);
        free(tys);
        free(names);
    }
    /* Captures : recopiées depuis l'environnement (disposition C
     * des types capturés, dans l'ordre). */
    if (ncaps > 0) {
        Val *env = ctx_val(c, "%env", "adapter");
        long off = 0;
        for (int j = 0; j < ncaps; j++) {
            TType *ct = fi->ptypes[j];
            off = align_up(off, type_align(g, ct));
            Val *cap = ctx_val(c, fi->pnames[j], "adapter");
            if (!env || !cap) { syn_end(&s, g); return; }
            outf(c, "movq %ld(%%rbp), %%rax", env->disp);
            copy_mem(c, "%rbp", cap->disp, "%rax", off, type_size(g, ct));
            off += type_size(g, ct);
        }
    }
    /* Appel de la cible : (captures…, arguments…). */
    {
        Src *srcs = calloc(fi->nparams ? fi->nparams : 1, sizeof *srcs);
        if (!srcs) exit(70);
        for (size_t i = 0; i < fi->nparams; i++)
            srcs[i] = src_val(fi->pnames[i], fi->ptypes[i]);
        do_call(c, fi->ret, fi->ptypes, srcs, (int)fi->nparams, target, "%res", "adapter");
        free(srcs);
    }
    emit_return(c, "%res", "adapter");
    syn_end(&s, g);
}

/* Génère (une fois par cible) le trampoline C « tom_cb_<cible> » :
 * signature C de la fermeture (sans environnement), appelle
 * l'adaptateur avec un environnement NULL. */
static void gen_trampoline(Gen *g, const char *target, TType *fnty) {
    if (name_list_has(g->cb_targets, g->ncb, target)) return;
    name_list_add(&g->cb_targets, &g->ncb, &g->capcb, target);
    gen_adapter(g, target);
    char sym[1200], asym[1200];
    snprintf(sym, sizeof sym, "tom_cb_%s", target);
    snprintf(asym, sizeof asym, "tom_clo_%s", target);
    SynFn s;
    syn_begin(&s, g);
    Ctx *c = &s.c;
    int n = (int)fnty->nparams;
    char (*pnames)[32] = calloc((size_t)(n > 0 ? n : 1), sizeof *pnames);
    if (!pnames) exit(70);
    for (int i = 0; i < n; i++) {
        snprintf(pnames[i], sizeof pnames[i], "%%a%d", i);
        ctx_reg(c, pnames[i], fnty->params[i]);
    }
    ctx_reg(c, "%res", fnty->ret);
    reg_sret_if_needed(c, fnty->ret);
    c->ret_ty = fnty->ret;
    c->ret_sret = ret_is_sret(g, fnty->ret);
    {
        TType **tys = calloc((size_t)n + 1, sizeof *tys);
        if (!tys) exit(70);
        tys[0] = ty_ptr();
        for (int i = 0; i < n; i++) tys[i + 1] = fnty->params[i];
        ctx_seal_frame(c, stack_bound(g, tys, n + 1));
        free(tys);
    }
    houtl(&s.out, "%s:", sym);
    ctx_prologue(c);
    {
        char **names = calloc((size_t)(n > 0 ? n : 1), sizeof *names);
        if (!names) exit(70);
        for (int i = 0; i < n; i++) names[i] = pnames[i];
        spill_params(c, fnty->ret, fnty->params, names, n);
        free(names);
    }
    {
        int m = n + 1;
        TType **tys = calloc((size_t)m, sizeof *tys);
        Src *srcs = calloc((size_t)m, sizeof *srcs);
        if (!tys || !srcs) exit(70);
        tys[0] = ty_ptr();
        srcs[0] = src_imm(0);
        for (int i = 0; i < n; i++) {
            tys[i + 1] = fnty->params[i];
            srcs[i + 1] = src_val(pnames[i], fnty->params[i]);
        }
        do_call(c, fnty->ret, tys, srcs, m, asym, "%res", "trampoline");
        free(tys);
        free(srcs);
    }
    emit_return(c, "%res", "trampoline");
    free(pnames);
    syn_end(&s, g);
}

/* ------------------------------------------------------------------ */
/* Opérations fonctionnelles (OD-076) : aides par spécialisation       */
/* Convention propre au backend : void tom_op_…(ptr entrée, ptr        */
/* fermeture_ou_défaut, ptr sortie). La sémantique suit gen_op_helper  */
/* du backend LLVM : aucun retain/release ajouté à l'intérieur (la     */
/* discipline de l'IR autour de l'appel s'en charge), accumulateur     */
/* propre grandi par tom_arr_push_owned.                              */

static void rt_call(Ctx *c, const char *sym, Src *srcs, int nsrc, const char *dst) {
    TType **tys = calloc((size_t)(nsrc > 0 ? nsrc : 1), sizeof *tys);
    if (!tys) exit(70);
    for (int i = 0; i < nsrc; i++) tys[i] = ty_int();
    do_call(c, ty_int(), tys, srcs, nsrc, sym, dst, "rt_call");
    free(tys);
}

static char *gen_op_helper(Gen *g, const char *op, TType *a0, TType *fnty) {
    char key[4400];
    snprintf(key, sizeof key, "op:%s:%s:%s", op, a0->text, fnty ? fnty->text : "-");
    /* Nom lisible : op + mangle du type d'entrée + empreinte. */
    char name[1200];
    {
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
        Str mg;
        str_init(&mg);
        type_mangle(a0, &mg);
        snprintf(name, sizeof name, "tom_op_%s__%s_%lx", op, mg.buf, h & 0xfffffful);
        str_free(&mg);
        str_free(&s);
    }
    char *result_name = xstrdup(name);
    if (gen_key_seen(g, key)) return result_name;
    gen_key_add(g, key);
    bool is_map = !strcmp(op, "map_option") || !strcmp(op, "map_result") ||
                  !strcmp(op, "map_array");
    bool is_flat = !strcmp(op, "flat_map_option") || !strcmp(op, "flat_map_result") ||
                   !strcmp(op, "flat_map_array");
    bool is_unwrap = !strcmp(op, "unwrap_or_option") || !strcmp(op, "unwrap_or_result");
    /* Type de résultat (construction textuelle, comme le backend LLVM). */
    TType *ret = NULL;
    {
        char buf[2048];
        bool ok = true;
        if (!strcmp(op, "map_option") || !strcmp(op, "flat_map_option") ||
            !strcmp(op, "filter_option")) {
            TType *u = is_flat ? fnty->ret->a : (is_map ? fnty->ret : a0->a);
            snprintf(buf, sizeof buf, "Option[%s]", u->text);
            ret = parse_type_str(buf, &ok);
        } else if (!strcmp(op, "map_result") || !strcmp(op, "flat_map_result")) {
            TType *u = is_flat ? fnty->ret->a : fnty->ret;
            snprintf(buf, sizeof buf, "Result[%s, %s]", u->text, a0->b->text);
            ret = parse_type_str(buf, &ok);
        } else if (!strcmp(op, "map_error_result")) {
            snprintf(buf, sizeof buf, "Result[%s, %s]", a0->a->text, fnty->ret->text);
            ret = parse_type_str(buf, &ok);
        } else if (is_unwrap) {
            ret = a0->a;
            ok = true;
        } else { /* map_array, flat_map_array, filter_array */
            TType *u = is_flat ? fnty->ret->a : (is_map ? fnty->ret : a0->a);
            snprintf(buf, sizeof buf, "Array[%s]", u->text);
            ret = parse_type_str(buf, &ok);
        }
        if (!ok || !ret) { g->failed = true; return result_name; }
    }
    SynFn s;
    syn_begin(&s, g);
    Ctx *c = &s.c;
    /* Paramètres : entrée, fermeture (ou défaut), sortie. */
    ctx_reg(c, "%vin", ty_ptr());
    ctx_reg(c, "%fp", ty_ptr());
    ctx_reg(c, "%outp", ty_ptr());
    ctx_reg(c, "%v0", a0);
    if (fnty) ctx_reg(c, "%fv", fnty);
    ctx_reg(c, "%res", ret);
    ctx_reg(c, "%unit", type_named("Unit"));
    TType *payload = a0->a;
    ctx_reg(c, "%elem", payload);
    if (a0->kind == TK_RESULT) ctx_reg(c, "%elem2", a0->b);
    if (fnty && !is_unwrap) ctx_reg(c, "%call", fnty->ret);
    ctx_reg(c, "%b", type_named("Bool"));
    ctx_reg(c, "%idx", ty_int());
    ctx_reg(c, "%len", ty_int());
    ctx_reg(c, "%ep", ty_ptr());
    if (a0->kind == TK_ARRAY) {
        TType *uelem = is_flat ? fnty->ret->a : (is_map ? fnty->ret : a0->a);
        char abuf[2048];
        snprintf(abuf, sizeof abuf, "Array[%s]", uelem->text);
        bool ok = true;
        TType *arrty = parse_type_str(abuf, &ok);
        if (!ok) { g->failed = true; syn_end(&s, g); return result_name; }
        ctx_reg(c, "%acc", arrty);
        ctx_reg(c, "%e2", uelem);
        if (is_flat) ctx_reg(c, "%sub", fnty->ret);
        ctx_reg(c, "%j", ty_int());
        ctx_reg(c, "%slen", ty_int());
    }
    ctx_seal_frame(c, 1024);
    c->ret_ty = type_named("Unit");
    houtl(&s.out, "%s:", name);
    ctx_prologue(c);
    {
        TType *ptys[3] = {ty_ptr(), ty_ptr(), ty_ptr()};
        char *pnames[3] = {"%vin", "%fp", "%outp"};
        spill_params(c, c->ret_ty, ptys, pnames, 3);
    }
    /* Entrée et fermeture recopiées dans des valeurs locales. */
    {
        Val *vin = ctx_val(c, "%vin", "op");
        Val *v0 = ctx_val(c, "%v0", "op");
        if (!vin || !v0) { syn_end(&s, g); return result_name; }
        outf(c, "movq %ld(%%rbp), %%rax", vin->disp);
        copy_mem(c, "%rbp", v0->disp, "%rax", 0, type_size(g, a0));
        if (fnty) {
            Val *fp = ctx_val(c, "%fp", "op");
            Val *fv = ctx_val(c, "%fv", "op");
            if (!fp || !fv) { syn_end(&s, g); return result_name; }
            outf(c, "movq %ld(%%rbp), %%rax", fp->disp);
            copy_mem(c, "%rbp", fv->disp, "%rax", 0, 16);
        }
    }
    Val *v0 = ctx_val(c, "%v0", "op");
    Val *res = ctx_val(c, "%res", "op");
    Val *outp = ctx_val(c, "%outp", "op");
    if (!v0 || !res || !outp) { syn_end(&s, g); return result_name; }
    char lstore[64], lnone[64], lerr[64];
    ctx_label(c, lstore, sizeof lstore);
    ctx_label(c, lnone, sizeof lnone);
    ctx_label(c, lerr, sizeof lerr);
    if (is_unwrap) {
        /* tag != 0 → la charge ; sinon le défaut (second paramètre). */
        outf(c, "cmpb $0, %ld(%%rbp)", v0->disp);
        if (!strcmp(op, "unwrap_or_option")) {
            outf(c, "je %s", lnone);
            outf(c, "movq %ld(%%rbp), %%rcx", outp->disp);
            copy_mem(c, "%rcx", 0, "%rbp", v0->disp + option_payload_offset(g, a0),
                     type_size(g, a0->a));
            outf(c, "jmp %s", lstore);
        } else {
            outf(c, "je %s", lnone);
            outf(c, "movq %ld(%%rbp), %%rcx", outp->disp);
            copy_mem(c, "%rcx", 0, "%rbp", v0->disp + result_field_offset(g, a0, 0),
                     type_size(g, a0->a));
            outf(c, "jmp %s", lstore);
        }
        outl(c, "%s:", lnone);
        {
            Val *defp = ctx_val(c, "%fp", "op");
            if (!defp) { syn_end(&s, g); return result_name; }
            outf(c, "movq %ld(%%rbp), %%rax", defp->disp);
            outf(c, "movq %ld(%%rbp), %%rcx", outp->disp);
            copy_mem(c, "%rcx", 0, "%rax", 0, type_size(g, a0->a));
        }
        outl(c, "%s:", lstore);
        emit_return(c, "%unit", "op");
        syn_end(&s, g);
        return result_name;
    }
    if (a0->kind == TK_OPTION) {
        long poff = option_payload_offset(g, a0);
        outf(c, "cmpb $0, %ld(%%rbp)", v0->disp);
        outf(c, "je %s", lnone);
        copy_mem(c, "%rbp", ctx_val(c, "%elem", "op")->disp, "%rbp", v0->disp + poff,
                 type_size(g, a0->a));
        if (!strcmp(op, "filter_option")) {
            Src srcs[1] = {src_val("%elem", a0->a)};
            emit_call_closure(c, "%fv", fnty, srcs, "%b", "op");
            Val *b = ctx_val(c, "%b", "op");
            outf(c, "cmpb $0, %ld(%%rbp)", b->disp);
            outf(c, "je %s", lnone);
            copy_val(c, "%res", "%v0", "op");
            outf(c, "jmp %s", lstore);
        } else if (is_map) {
            Src srcs[1] = {src_val("%elem", a0->a)};
            emit_call_closure(c, "%fv", fnty, srcs, "%call", "op");
            zero_area(c, res->disp, type_size(g, ret));
            outf(c, "movb $1, %ld(%%rbp)", res->disp);
            Val *call = ctx_val(c, "%call", "op");
            copy_mem(c, "%rbp", res->disp + option_payload_offset(g, ret), "%rbp",
                     call->disp, type_size(g, fnty->ret));
            outf(c, "jmp %s", lstore);
        } else { /* flat_map_option */
            Src srcs[1] = {src_val("%elem", a0->a)};
            emit_call_closure(c, "%fv", fnty, srcs, "%res", "op");
            outf(c, "jmp %s", lstore);
        }
        outl(c, "%s:", lnone);
        zero_area(c, res->disp, type_size(g, ret));
        outl(c, "%s:", lstore);
        outf(c, "movq %ld(%%rbp), %%rcx", outp->disp);
        copy_mem(c, "%rcx", 0, "%rbp", res->disp, type_size(g, ret));
        emit_return(c, "%unit", "op");
        syn_end(&s, g);
        return result_name;
    }
    if (a0->kind == TK_RESULT) {
        long voff_in = result_field_offset(g, a0, 0);
        long eoff_in = result_field_offset(g, a0, 1);
        long voff_out = result_field_offset(g, ret, 0);
        long eoff_out = result_field_offset(g, ret, 1);
        bool is_maperr = !strcmp(op, "map_error_result");
        outf(c, "cmpb $0, %ld(%%rbp)", v0->disp);
        if (!is_maperr) {
            outf(c, "je %s", lerr);
            copy_mem(c, "%rbp", ctx_val(c, "%elem", "op")->disp, "%rbp", v0->disp + voff_in,
                     type_size(g, a0->a));
            if (is_map) {
                Src srcs[1] = {src_val("%elem", a0->a)};
                emit_call_closure(c, "%fv", fnty, srcs, "%call", "op");
                zero_area(c, res->disp, type_size(g, ret));
                outf(c, "movb $1, %ld(%%rbp)", res->disp);
                Val *call = ctx_val(c, "%call", "op");
                copy_mem(c, "%rbp", res->disp + voff_out, "%rbp", call->disp,
                         type_size(g, fnty->ret));
                outf(c, "jmp %s", lstore);
            } else { /* flat_map_result */
                Src srcs[1] = {src_val("%elem", a0->a)};
                emit_call_closure(c, "%fv", fnty, srcs, "%res", "op");
                outf(c, "jmp %s", lstore);
            }
            outl(c, "%s:", lerr);
            zero_area(c, res->disp, type_size(g, ret));
            copy_mem(c, "%rbp", res->disp + eoff_out, "%rbp", v0->disp + eoff_in,
                     type_size(g, a0->b));
            outf(c, "jmp %s", lstore);
        } else {
            outf(c, "je %s", lerr);
            zero_area(c, res->disp, type_size(g, ret));
            outf(c, "movb $1, %ld(%%rbp)", res->disp);
            copy_mem(c, "%rbp", res->disp + voff_out, "%rbp", v0->disp + voff_in,
                     type_size(g, a0->a));
            outf(c, "jmp %s", lstore);
            outl(c, "%s:", lerr);
            copy_mem(c, "%rbp", ctx_val(c, "%elem2", "op")->disp, "%rbp", v0->disp + eoff_in,
                     type_size(g, a0->b));
            Src srcs[1] = {src_val("%elem2", a0->b)};
            emit_call_closure(c, "%fv", fnty, srcs, "%call", "op");
            zero_area(c, res->disp, type_size(g, ret));
            Val *call = ctx_val(c, "%call", "op");
            copy_mem(c, "%rbp", res->disp + eoff_out, "%rbp", call->disp,
                     type_size(g, fnty->ret));
            outf(c, "jmp %s", lstore);
        }
        outl(c, "%s:", lstore);
        outf(c, "movq %ld(%%rbp), %%rcx", outp->disp);
        copy_mem(c, "%rcx", 0, "%rbp", res->disp, type_size(g, ret));
        emit_return(c, "%unit", "op");
        syn_end(&s, g);
        return result_name;
    }
    /* Tableaux : map / flat_map / filter. */
    {
        TType *uelem = is_flat ? fnty->ret->a : (is_map ? fnty->ret : a0->a);
        Val *idx = ctx_val(c, "%idx", "op");
        Val *len = ctx_val(c, "%len", "op");
        Val *acc = ctx_val(c, "%acc", "op");
        Val *elem = ctx_val(c, "%elem", "op");
        Val *ep = ctx_val(c, "%ep", "op");
        if (!idx || !len || !acc || !elem || !ep) { syn_end(&s, g); return result_name; }
        /* len = tom_arr_len(entrée) */
        {
            Src srcs[1] = {src_val("%v0", a0)};
            rt_call(c, "tom_arr_len", srcs, 1, "%len");
        }
        /* acc = tom_arr_new(map ? len : 0, taille(U), cbs de U) */
        {
            Src srcs[4];
            srcs[0] = is_map ? src_val("%len", ty_int()) : src_imm(0);
            srcs[1] = src_imm(type_size(g, uelem));
            srcs[2] = src_arr_cb(g, uelem, false);
            srcs[3] = src_arr_cb(g, uelem, true);
            rt_call(c, "tom_arr_new", srcs, 4, "%acc");
        }
        char lloop[64], lbody[64], lend2[64], lnext[64];
        ctx_label(c, lloop, sizeof lloop);
        ctx_label(c, lbody, sizeof lbody);
        ctx_label(c, lend2, sizeof lend2);
        ctx_label(c, lnext, sizeof lnext);
        outf(c, "movq $0, %ld(%%rbp)", idx->disp);
        outl(c, "%s:", lloop);
        outf(c, "movq %ld(%%rbp), %%rax", idx->disp);
        outf(c, "cmpq %ld(%%rbp), %%rax", len->disp);
        outf(c, "jge %s", lend2);
        outl(c, "%s:", lbody);
        {
            Src srcs[4] = {src_val("%v0", a0), src_val("%idx", ty_int()), src_imm(0),
                           src_imm(0)};
            rt_call(c, "tom_arr_at", srcs, 4, "%ep");
        }
        outf(c, "movq %ld(%%rbp), %%rax", ep->disp);
        copy_mem(c, "%rbp", elem->disp, "%rax", 0, type_size(g, a0->a));
        if (is_map) {
            Src srcs[1] = {src_val("%elem", a0->a)};
            emit_call_closure(c, "%fv", fnty, srcs, "%call", "op");
            Val *call = ctx_val(c, "%call", "op");
            Src asrcs[4] = {src_val("%acc", ret), src_val("%idx", ty_int()), src_imm(0),
                            src_imm(0)};
            rt_call(c, "tom_arr_at", asrcs, 4, "%ep");
            outf(c, "movq %ld(%%rbp), %%rcx", ep->disp);
            copy_mem(c, "%rcx", 0, "%rbp", call->disp, type_size(g, uelem));
            outf(c, "jmp %s", lnext);
        } else if (is_flat) {
            Src srcs[1] = {src_val("%elem", a0->a)};
            emit_call_closure(c, "%fv", fnty, srcs, "%sub", "op");
            Val *sub = ctx_val(c, "%sub", "op");
            Val *j = ctx_val(c, "%j", "op");
            Val *slen = ctx_val(c, "%slen", "op");
            Val *e2 = ctx_val(c, "%e2", "op");
            {
                Src lsrcs[1] = {src_val("%sub", fnty->ret)};
                rt_call(c, "tom_arr_len", lsrcs, 1, "%slen");
            }
            char liloop[64], libody[64];
            ctx_label(c, liloop, sizeof liloop);
            ctx_label(c, libody, sizeof libody);
            outf(c, "movq $0, %ld(%%rbp)", j->disp);
            outl(c, "%s:", liloop);
            outf(c, "movq %ld(%%rbp), %%rax", j->disp);
            outf(c, "cmpq %ld(%%rbp), %%rax", slen->disp);
            outf(c, "jge %s", lnext);
            outl(c, "%s:", libody);
            {
                Src asrcs[4] = {src_val("%sub", fnty->ret), src_val("%j", ty_int()),
                                src_imm(0), src_imm(0)};
                rt_call(c, "tom_arr_at", asrcs, 4, "%ep");
            }
            outf(c, "movq %ld(%%rbp), %%rax", ep->disp);
            copy_mem(c, "%rbp", e2->disp, "%rax", 0, type_size(g, uelem));
            {
                Src psrcs[2] = {src_val("%acc", ret), src_addr("%e2", uelem)};
                rt_call(c, "tom_arr_push_owned", psrcs, 2, "%acc");
            }
            outf(c, "incq %ld(%%rbp)", j->disp);
            outf(c, "jmp %s", liloop);
            (void)sub;
        } else { /* filter_array */
            Src srcs[1] = {src_val("%elem", a0->a)};
            emit_call_closure(c, "%fv", fnty, srcs, "%b", "op");
            Val *b = ctx_val(c, "%b", "op");
            outf(c, "cmpb $0, %ld(%%rbp)", b->disp);
            outf(c, "je %s", lnext);
            {
                Src psrcs[2] = {src_val("%acc", ret), src_addr("%elem", a0->a)};
                rt_call(c, "tom_arr_push_owned", psrcs, 2, "%acc");
            }
            outf(c, "jmp %s", lnext);
        }
        outl(c, "%s:", lnext);
        outf(c, "incq %ld(%%rbp)", idx->disp);
        outf(c, "jmp %s", lloop);
        outl(c, "%s:", lend2);
        copy_val(c, "%res", "%acc", "op");
        outf(c, "movq %ld(%%rbp), %%rcx", outp->disp);
        copy_mem(c, "%rcx", 0, "%rbp", res->disp, type_size(g, ret));
        emit_return(c, "%unit", "op");
        syn_end(&s, g);
        return result_name;
    }
}

/* ------------------------------------------------------------------ */
/* Traduction des instructions                                         */

/* Sépare « %x = <rhs> » : rend le nom de gauche (ou NULL) et place le
 * début de la partie droite dans *rhs. */
static char *split_lhs(char *text, char **rhs) {
    char *eq = strstr(text, " = ");
    if (!eq) {
        *rhs = text;
        return NULL;
    }
    *eq = '\0';
    *rhs = eq + 3;
    return trim(text);
}

/* Retire le suffixe de position « @L:C » final ; rend la position. */
static void strip_position(char *text, long *line, long *col) {
    *line = 0;
    *col = 0;
    size_t n = strlen(text);
    for (size_t i = 1; i + 1 < n; i++) {
        if (text[i] == ' ' && text[i + 1] == '@') {
            const char *p = text + i + 2;
            if (!isdigit((unsigned char)*p)) continue;
            char *end = NULL;
            long l = strtol(p, &end, 10);
            if (*end != ':') continue;
            p = end + 1;
            if (!isdigit((unsigned char)*p)) continue;
            long cc = strtol(p, &end, 10);
            if (*end != '\0') continue;
            *line = l;
            *col = cc;
            text[i] = '\0';
            return;
        }
    }
}

/* Extrait les noms « %… » d'un segment (arguments, éléments…). */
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
                         * au-delà du '\0' (lecture hors bornes qui
                         * pouvait inventer un nom parasite selon
                         * l'état du tas — refus TOM-BUILD-006
                         * intermittents, p. ex. « store » en fin de
                         * ligne). */
        p--;
    }
    *out = arr;
    return n;
}

/* Type de résultat d'une instruction d'après son annotation. */
static bool is_arith_rhs(const char *rhs) {
    static const char *const OPS[] = {
        "iadd", "isub", "imul", "idiv", "imod", "uadd", "usub", "umul", "udiv", "umod",
        "iaddn", "isubn", "imuln", "idivn", "imodn", "uaddn", "usubn", "umuln", "udivn",
        "umodn", "fadd", "fsub", "fmul", "fdiv", "fneg", "ineg", "inegn", "not", NULL};
    for (int i = 0; OPS[i]; i++) {
        size_t n = strlen(OPS[i]);
        if (!strncmp(rhs, OPS[i], n) && rhs[n] == ' ') return true;
    }
    return false;
}

static TType *result_type_of(Gen *g, const char *rhs) {
    bool ok = true;
    if (!strncmp(rhs, "eq ", 3)) return type_named("Bool");
    if (!strncmp(rhs, "cmp ", 4) || !strncmp(rhs, "get.tag ", 8)) return type_named("Int");
    if (is_arith_rhs(rhs)) {
        /* L'annotation après le dernier « : » est le type résultat
         * (« uadd %a, %b : UInt ») — même chemin que le cas général
         * ci-dessous. */
    }
    if (!strncmp(rhs, "const ", 6) && rhs[6] == '"') {
        unsigned char buf[8192];
        size_t n = 0;
        const char *after = decode_ir_string(rhs + 7, buf, &n);
        (void)buf;
        if (!strncmp(after, " : ", 3)) return parse_type_str(after + 3, &ok);
        return NULL;
    }
    const char *sep = NULL;
    for (const char *q = rhs; (q = strstr(q, " : ")) != NULL; q++) sep = q;
    if (!sep) return NULL;
    TType *t = parse_type_str(sep + 3, &ok);
    (void)g;
    return ok ? t : NULL;
}

/* Type de l'opérande d'une instruction « eq » / arithmétique
 * (le « A » de « A -> B »). */
static TType *operand_type_of(Gen *g, const char *rhs) {
    const char *colon = strstr(rhs, " : ");
    if (!colon) return NULL;
    const char *arrow = strstr(rhs, " -> ");
    if (!arrow || arrow < colon) return NULL;
    char *seg = xstrndup(colon + 3, (size_t)(arrow - (colon + 3)));
    bool ok = true;
    TType *t = parse_type_str(seg, &ok);
    free(seg);
    return ok ? t : NULL;
    (void)g;
}

/* Enregistre la cible d'une fermeture construite dans le contexte
 * (pour les callbacks FFI : le trampoline dépend de la cible). */
static void ctx_clo_record(Ctx *c, const char *name, const char *target) {
    for (int i = 0; i < c->nclo; i++)
        if (!strcmp(c->clo_names[i], name)) { c->clo_targets[i] = xstrdup(target); return; }
    if (c->nclo == c->capclo) {
        c->capclo = c->capclo ? c->capclo * 2 : 8;
        c->clo_names = realloc(c->clo_names, (size_t)c->capclo * sizeof *c->clo_names);
        c->clo_targets = realloc(c->clo_targets, (size_t)c->capclo * sizeof *c->clo_targets);
        if (!c->clo_names || !c->clo_targets) exit(70);
    }
    c->clo_names[c->nclo] = xstrdup(name);
    c->clo_targets[c->nclo] = xstrdup(target);
    c->nclo++;
}

static const char *ctx_clo_target(Ctx *c, const char *name) {
    for (int i = 0; i < c->nclo; i++)
        if (!strcmp(c->clo_names[i], name)) return c->clo_targets[i];
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Arithmétique, comparaisons, égalité scalaire                        */

/* Appel à une aide arithmétique vérifiée du runtime :
 * (a, b, ligne, colonne) ou (a, ligne, colonne) pour ineg.
 *
 * Chemin chaud inliné : l'opération est émise en ligne et le débordement
 * est détecté par les drapeaux matériels (jo/jc) ; la branche froide
 * renvoie vers le helper runtime, atteint uniquement quand l'opération
 * déborde réellement — il échoue donc toujours avec le diagnostic exact
 * d'avant (TOM-RUN-001/002, message et position inchangés). Sémantique
 * strictement identique, sans le coût d'appel sur le chemin chaud :
 * c'est le même inlining que le backend C11 obtient via « static
 * inline » + -O2. */
static void emit_checked(Ctx *c, const char *sym, char **ops, int nops, long line, long col,
                         const char *lhs, TType *rt) {
    Val *a = ctx_val(c, ops[0], "arith");
    Val *d = ctx_val(c, lhs, "arith");
    if (!a || !d) return;
    Val *b = NULL;
    if (nops == 2) {
        b = ctx_val(c, ops[1], "arith");
        if (!b) return;
    }
    char lslow[32], ldone[32], lok[32], lzero[32], lstore[32];
    ctx_label(c, lslow, sizeof lslow);
    ctx_label(c, ldone, sizeof ldone);
    bool inlined = true;

    if (!strcmp(sym, "tom_neg_i64")) {
        /* negq positionne OF si l'opérande vaut INT64_MIN. */
        load_val_rax(c, a, "arith");
        outf(c, "negq %%rax");
        outf(c, "jo %s", lslow);
        if (!c->suppress_store) outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
    } else if (!strcmp(sym, "tom_mul_u64")) {
        /* mulq : CF = 1 si et seulement si la moitié haute du produit
         * non signé est non nulle (imulq ne voit que le débordement
         * signé : 2^64-1 fois 2 lui échappait). */
        load_val_rax(c, a, "arith");
        load_val_reg(c, b, "%rcx");
        outf(c, "mulq %%rcx");
        outf(c, "jc %s", lslow);
        if (!c->suppress_store) outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
    } else if (!strcmp(sym, "tom_add_i64") || !strcmp(sym, "tom_add_u64") ||
               !strcmp(sym, "tom_sub_i64") || !strcmp(sym, "tom_sub_u64") ||
               !strcmp(sym, "tom_mul_i64")) {
        /* add/sub : débordement signé = OF, non signé = CF. imul à deux
         * opérandes : OF/CF valent 1 si la moitié haute du produit
         * n'est pas la sign-extension (signé) / est non nulle (non
         * signé) — exactement le débordement dans chaque cas. */
        bool is_u = strstr(sym, "_u64") != NULL;
        const char *insn = strstr(sym, "_add_") ? "addq"
                         : strstr(sym, "_sub_") ? "subq" : "imulq";
        char sb[64];
        out_src_operand(b, sb, sizeof sb);
        load_val_rax(c, a, "arith");
        outf(c, "%s %s, %%rax", insn, sb);
        outf(c, "%s %s", is_u ? "jc" : "jo", lslow);
        if (!c->suppress_store) outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
    } else if (!strcmp(sym, "tom_div_i64")) {
        load_val_rax(c, a, "arith");
        load_val_reg(c, b, "%rcx");
        outf(c, "testq %%rcx, %%rcx");
        outf(c, "jz %s", lslow);      /* b == 0 → TOM-RUN-002 */
        ctx_label(c, lok, sizeof lok);
        outf(c, "cmpq $-1, %%rcx");
        outf(c, "jne %s", lok);
        outf(c, "movabsq $-9223372036854775808, %%rdx");
        outf(c, "cmpq %%rdx, %%rax");
        outf(c, "je %s", lslow);      /* INT64_MIN / -1 → TOM-RUN-001 */
        outl(c, "%s:", lok);
        outf(c, "cqo");
        outf(c, "idivq %%rcx");
        if (!c->suppress_store) outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
    } else if (!strcmp(sym, "tom_mod_i64")) {
        load_val_rax(c, a, "arith");
        load_val_reg(c, b, "%rcx");
        outf(c, "testq %%rcx, %%rcx");
        outf(c, "jz %s", lslow);      /* b == 0 → TOM-RUN-002 */
        ctx_label(c, lzero, sizeof lzero);
        ctx_label(c, lstore, sizeof lstore);
        outf(c, "cmpq $-1, %%rcx");
        outf(c, "je %s", lzero);      /* b == -1 → reste 0 (miroir runtime) */
        outf(c, "cqo");
        outf(c, "idivq %%rcx");
        outf(c, "movq %%rdx, %%rax");
        outf(c, "jmp %s", lstore);
        outl(c, "%s:", lzero);
        outf(c, "xorl %%eax, %%eax");
        outl(c, "%s:", lstore);
        if (!c->suppress_store) outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
    } else if (!strcmp(sym, "tom_div_u64") || !strcmp(sym, "tom_mod_u64")) {
        bool is_mod = !strcmp(sym, "tom_mod_u64");
        load_val_rax(c, a, "arith");
        load_val_reg(c, b, "%rcx");
        outf(c, "testq %%rcx, %%rcx");
        outf(c, "jz %s", lslow);      /* b == 0 → TOM-RUN-002 */
        outf(c, "xorl %%edx, %%edx");
        outf(c, "divq %%rcx");
        if (!c->suppress_store)
            outf(c, "movq %s, %ld(%%rbp)", is_mod ? "%rdx" : "%rax", d->disp);
    } else {
        inlined = false;
    }

    if (inlined) {
        outf(c, "jmp %s", ldone);
        outl(c, "%s:", lslow);
    }
    if (inlined && c->g->regopt && nops == 2 &&
        (strstr(sym, "_add_") || strstr(sym, "_sub_"))) {
        /* L'opérande gauche se retrouve depuis le résultat replié
         * (a = r - b ou r + b, modulo 2^64) : inutile de le garder
         * vivant sur le chemin courant pour le seul message d'erreur. */
        char sb[64];
        out_src_operand(b, sb, sizeof sb);
        outf(c, "movq %%rax, %s", H_ARG0);
        outf(c, "%s %s, %s", strstr(sym, "_add_") ? "subq" : "addq", sb, H_ARG0);
        load_val_reg(c, b, H_ARG1);
        outf(c, "movl $%ld, %s", line, H_ARG2_32);
        outf(c, "movl $%ld, %s", col, H_ARG3_32);
        outf(c, "call %s # a=%x s=0 f=2", sym, RO_M4);
        outl(c, "%s:", ldone);
        return;
    }
    /* Branche froide (ou repli) : appel au helper runtime, qui porte le
     * diagnostic exact. Un opérande propagé n'a jamais de slot écrit :
     * on lui passe sa valeur en immediate, pas un rechargement. */
    Src srcs[4];
    TType *tys[4];
    int n = 0;
    for (int i = 0; i < nops; i++) {
        Val *v = ctx_val(c, ops[i], "arith");
        if (!v) return;
        if (v->is_const) srcs[n] = src_imm((long)v->cval);
        else srcs[n] = src_val(ops[i], v->ty);
        tys[n] = v->ty;
        n++;
    }
    srcs[n] = src_imm(line);
    tys[n] = ty_int();
    n++;
    srcs[n] = src_imm(col);
    tys[n] = ty_int();
    n++;
    c->noret = inlined;
    do_call(c, rt, tys, srcs, n, sym, lhs, "arith");
    c->noret = false;
    if (inlined) outl(c, "%s:", ldone);
}

/* Arithmétique native (formes « n », prouvées par la PGO, OD-096). */
static void emit_native_arith(Ctx *c, const char *op, char **ops, const char *lhs,
                              const char *text) {
    Val *d = ctx_val(c, lhs, text);
    if (!d) return;
    Val *a = ctx_val(c, ops[0], text);
    if (!a) return;
    if (!strcmp(op, "inegn")) {
        load_val_rax(c, a, text);
        outf(c, "negq %%rax");
        if (!c->suppress_store) outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        return;
    }
    bool is_mod = strstr(op, "mod") != NULL;
    bool is_div = strstr(op, "div") != NULL;
    Val *b = ctx_val(c, ops[1], text);
    if (!b) return;
    if (is_div || is_mod) {
        load_val_rax(c, a, text);
        if (op[0] == 'i') outf(c, "cqo");
        else outf(c, "xorl %%edx, %%edx");
        load_val_reg(c, b, "%rcx");
        outf(c, "%s %%rcx", op[0] == 'i' ? "idivq" : "divq");
        if (!c->suppress_store)
            outf(c, "movq %s, %ld(%%rbp)", is_mod ? "%rdx" : "%rax", d->disp);
        return;
    }
    char sb[64];
    out_src_operand(b, sb, sizeof sb);
    load_val_rax(c, a, text);
    if (!strcmp(op, "iaddn") || !strcmp(op, "uaddn"))
        outf(c, "addq %s, %%rax", sb);
    else if (!strcmp(op, "isubn") || !strcmp(op, "usubn"))
        outf(c, "subq %s, %%rax", sb);
    else if (!strcmp(op, "imuln") || !strcmp(op, "umuln"))
        outf(c, "imulq %s, %%rax", sb);
    else {
        ctx_fail(c, text);
        return;
    }
    if (!c->suppress_store) outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
}

/* Comparaison ordonnée (« cmp <cop> ») : Bool dans lhs. */
static void emit_cmp(Ctx *c, const char *cop, char **ops, TType *ot, const char *lhs,
                     const char *text) {
    Val *d = ctx_val(c, lhs, text);
    Val *a = ctx_val(c, ops[0], text);
    Val *b = ctx_val(c, ops[1], text);
    if (!d || !a || !b) return;
    if (ot->kind == TK_FLOAT) {
        /* Prédicats ordonnés : faux si un opérande est NaN. */
        bool swap = !strcmp(cop, "gt") || !strcmp(cop, "ge");
        Val *x = swap ? b : a;
        Val *y = swap ? a : b;
        const char *cc = (!strcmp(cop, "lt") || !strcmp(cop, "gt")) ? "setb" : "setbe";
        outf(c, "movsd %ld(%%rbp), %%xmm0", x->disp);
        outf(c, "ucomisd %ld(%%rbp), %%xmm0", y->disp);
        outf(c, "%s %%al", cc);
        outf(c, "setnp %%cl");
        outf(c, "andb %%cl, %%al");
        outf(c, "movzbq %%al, %%rax");
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        return;
    }
    const char *scc, *ucc;
    if (!strcmp(cop, "lt")) { scc = "setl"; ucc = "setb"; }
    else if (!strcmp(cop, "le")) { scc = "setle"; ucc = "setbe"; }
    else if (!strcmp(cop, "gt")) { scc = "setg"; ucc = "seta"; }
    else if (!strcmp(cop, "ge")) { scc = "setge"; ucc = "setae"; }
    else { ctx_fail(c, text); return; }
    if (ot->kind == TK_BYTE || ot->kind == TK_BOOL) {
        /* Comparaison sur l'octet bas seulement (miroir i8 LLVM) :
         * non signé pour Byte ; Bool ne vaut que 0/1. */
        outf(c, "movzbq %ld(%%rbp), %%rax", a->disp);
        outf(c, "movzbq %ld(%%rbp), %%rcx", b->disp);
        outf(c, "cmpq %%rcx, %%rax");
        outf(c, "%s %%al", ot->kind == TK_BYTE ? ucc : scc);
    } else if (ot->kind == TK_IOERR || ot->kind == TK_PARSEERR) {
        outf(c, "movl %ld(%%rbp), %%eax", a->disp);
        outf(c, "cmpl %ld(%%rbp), %%eax", b->disp);
        outf(c, "%s %%al", scc);
    } else {
        /* Int/UInt : immediate possible si la pré-passe a propagé une
         * constante (les autres branches ci-dessus ne concernent que
         * des types jamais propagés — garde « : Int/: UInt » de la
         * pré-passe). */
        char sb[64];
        out_src_operand(b, sb, sizeof sb);
        load_val_rax(c, a, text);
        outf(c, "cmpq %s, %%rax", sb);
        /* cbr fusionné : les drapeaux du cmpq sont consommés
         * directement par le saut du cbr — pas de matérialisation. */
        if (!c->defer_cmp) outf(c, "%s %%al", ot->kind == TK_UINT ? ucc : scc);
    }
    if (!c->defer_cmp) {
        outf(c, "movzbq %%al, %%rax");
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
    }
}

/* Égalité : scalaires en ligne, String par le runtime, composites
 * par les aides générées. Bool dans lhs. */
static void emit_eq(Ctx *c, char **ops, TType *ot, const char *lhs, const char *text) {
    Gen *g = c->g;
    Val *d = ctx_val(c, lhs, text);
    Val *a = ctx_val(c, ops[0], text);
    Val *b = ctx_val(c, ops[1], text);
    if (!d || !a || !b) return;
    switch (ot->kind) {
    case TK_STRING: {
        Src srcs[2] = {src_val(ops[0], ot), src_val(ops[1], ot)};
        TType *tys[2] = {ot, ot};
        do_call(c, type_named("Bool"), tys, srcs, 2, "tom_str_eq", lhs, text);
        return;
    }
    case TK_FLOAT:
        outf(c, "movsd %ld(%%rbp), %%xmm0", a->disp);
        outf(c, "ucomisd %ld(%%rbp), %%xmm0", b->disp);
        outf(c, "sete %%al");
        outf(c, "setnp %%cl");
        outf(c, "andb %%cl, %%al");
        outf(c, "movzbq %%al, %%rax");
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        return;
    case TK_BOOL: case TK_BYTE: case TK_UNIT:
        outf(c, "movzbq %ld(%%rbp), %%rax", a->disp);
        outf(c, "movzbq %ld(%%rbp), %%rcx", b->disp);
        outf(c, "cmpq %%rcx, %%rax");
        outf(c, "sete %%al");
        outf(c, "movzbq %%al, %%rax");
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        return;
    case TK_IOERR: case TK_PARSEERR:
        outf(c, "movl %ld(%%rbp), %%eax", a->disp);
        outf(c, "cmpl %ld(%%rbp), %%eax", b->disp);
        outf(c, "sete %%al");
        outf(c, "movzbq %%al, %%rax");
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        return;
    case TK_INT: case TK_UINT: case TK_CSTRING:
        outf(c, "movq %ld(%%rbp), %%rax", a->disp);
        outf(c, "cmpq %ld(%%rbp), %%rax", b->disp);
        if (!c->defer_cmp) {
            outf(c, "sete %%al");
            outf(c, "movzbq %%al, %%rax");
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        }
        return;
    case TK_USER: {
        UDecl *du = decl_of_type(g, ot);
        if (du && du->is_opaque) {
            outf(c, "movq %ld(%%rbp), %%rax", a->disp);
            outf(c, "cmpq %ld(%%rbp), %%rax", b->disp);
            outf(c, "sete %%al");
            outf(c, "movzbq %%al, %%rax");
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            return;
        }
        if (du && du->is_extern_struct) {
            /* L'aide reçoit les pointeurs de boîte. */
            char hn[1200];
            eq_helper_name(ot, hn, sizeof hn);
            gen_eq_helper(g, ot);
            outf(c, "movq %ld(%%rbp), %s", a->disp, H_ARG0);
            outf(c, "movq %ld(%%rbp), %s", b->disp, H_ARG1);
            outf(c, "call %s", hn);
            outf(c, "movzbq %%al, %%rax");
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            return;
        }
        /* fallthrough : aide par adresse */
    }
    /* fallthrough */
    default: {
        char hn[1200];
        eq_helper_name(ot, hn, sizeof hn);
        gen_eq_helper(g, ot);
        outf(c, "leaq %ld(%%rbp), %s", a->disp, H_ARG0);
        outf(c, "leaq %ld(%%rbp), %s", b->disp, H_ARG1);
        outf(c, "call %s # a=%x s=0", hn, RO_M2);
        outf(c, "movzbq %%al, %%rax");
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        return;
    }
    }
}

/* retain inline (String/Array) : même sémantique que tom_str_retain /
 * tom_arr_retain — pointeur nul ou compteur immortel (TOM_REF_IMMORTAL,
 * (size_t)-1) → rien, sinon ref++ — mais sans l'appel. Le champ ref est
 * à l'offset 0 des deux en-têtes (struct tom_str_hdr / tom_arr_hdr).
 * H_ARG0 sert de registre de travail (valeur rechargée depuis son slot,
 * comme avant l'appel). */
static void emit_inline_retain(Ctx *c, long disp) {
    if (c->g->regopt) { /* opération de regopt.c, développée après annulation des paires */
        outf(c, "movq %ld(%%rbp), %s", disp, H_ARG0);
        outf(c, "tom_retain %s # f=1", H_ARG0);
        return;
    }
    char lok[32];
    ctx_label(c, lok, sizeof lok);
    outf(c, "movq %ld(%%rbp), %s", disp, H_ARG0);
    outf(c, "testq %s, %s", H_ARG0, H_ARG0);
    outf(c, "jz %s", lok);
    outf(c, "cmpq $-1, 0(%s) # f=4", H_ARG0);
    outf(c, "je %s", lok);
    outf(c, "addq $1, 0(%s) # f=4", H_ARG0);
    outl(c, "%s:", lok);
}

/* release inline (String/Array) : pointeur nul ou immortel → rien ;
 * ref > 1 → ref-- en ligne ; ref == 1 → appel au vrai helper, qui
 * décrémente à 0 et libère (free pour String, boucle release_elem +
 * free pour Array). Cas par cas identique au helper, dans le même
 * ordre — seul le coût d'appel disparaît sur le chemin chaud. */
static void emit_inline_release(Ctx *c, long disp, bool is_str) {
    if (c->g->regopt) {
        outf(c, "movq %ld(%%rbp), %s", disp, H_ARG0);
        outf(c, "tom_release %s # f=%d", H_ARG0, is_str ? 0 : 1);
        return;
    }
    char ldone[32], lslow[32];
    ctx_label(c, ldone, sizeof ldone);
    ctx_label(c, lslow, sizeof lslow);
    outf(c, "movq %ld(%%rbp), %s", disp, H_ARG0);
    outf(c, "testq %s, %s", H_ARG0, H_ARG0);
    outf(c, "jz %s", ldone);
    outf(c, "cmpq $-1, 0(%s) # f=4", H_ARG0);
    outf(c, "je %s", ldone);
    outf(c, "cmpq $1, 0(%s) # f=4", H_ARG0);
    outf(c, "je %s", lslow);
    outf(c, "subq $1, 0(%s) # f=4", H_ARG0);
    outf(c, "jmp %s", ldone);
    outl(c, "%s: # f=1", lslow);
    outf(c, "call %s # a=%x s=0 f=17", is_str ? "tom_str_release" : "tom_arr_release", RO_M1);
    outl(c, "%s:", ldone);
}

/* tom_arr_at inline : gardes identiques au helper (a nul → longueur 0,
 * i < 0 ou i >= len → TOM-RUN-008) ; la branche froide appelle le vrai
 * helper, qui porte le diagnostic exact et ne retourne jamais sur ce
 * chemin. Chemin chaud : adresse = data + i * elem_size, laissée dans
 * %rax (contrat de retour du helper, exploité par copy_mem ensuite).
 * Disposition de struct tom_arr_hdr : ref@0, len@8, cap@16,
 * elem_size@24, retain_elem@32, release_elem@40, data@48.
 * esz > 0 : taille d'élément CONSTANTE DE COMPILATION (le type du
 * tableau est connu — même disposition que le C11, qui passe
 * type_size à tom_arr_new). Puissance de deux <= 8 : adressage à
 * échelle du leaq, plus aucun rechargement ni imul ; sinon imul
 * immédiat. esz <= 0 : taille dynamique, rechargée depuis l'en-tête
 * (chemin générique historique). */
static void emit_inline_arr_at(Ctx *c, long adisp, long idisp, long l, long col, long esz) {
    char lslow[32], ldone[32];
    ctx_label(c, lslow, sizeof lslow);
    ctx_label(c, ldone, sizeof ldone);
    outf(c, "movq %ld(%%rbp), %s", adisp, H_ARG0);
    outf(c, "movq %ld(%%rbp), %s", idisp, H_ARG1);
    outf(c, "testq %s, %s", H_ARG0, H_ARG0);
    outf(c, "jz %s", lslow);
    outf(c, "movq 8(%s), %%rax # f=8", H_ARG0);
    if (c->g->regopt) {
        /* Longueur >= 0 : une comparaison non signée suffit (i < 0 devient
         * un très grand entier). */
        outf(c, "cmpq %%rax, %s", H_ARG1);
        outf(c, "jae %s", lslow);
    } else {
        outf(c, "testq %s, %s", H_ARG1, H_ARG1);
        outf(c, "js %s", lslow);
        outf(c, "cmpq %%rax, %s", H_ARG1);
        outf(c, "jge %s", lslow);
    }
    if (esz > 0 && esz <= 8 && (esz & (esz - 1)) == 0)
        outf(c, "leaq 48(%s,%s,%ld), %%rax", H_ARG0, H_ARG1, esz);
    else if (esz > 0) {
        outf(c, "imulq $%ld, %s, %%rax", esz, H_ARG1);
        outf(c, "leaq 48(%s,%%rax,1), %%rax", H_ARG0);
    } else {
        outf(c, "movq 24(%s), %%rax", H_ARG0);
        outf(c, "imulq %s, %%rax", H_ARG1);
        outf(c, "leaq 48(%s,%rax,1), %%rax", H_ARG0);
    }
    outf(c, "jmp %s", ldone);
    outl(c, "%s:", lslow);
    outf(c, "movl $%ld, %s", l, H_ARG2_32);
    outf(c, "movl $%ld, %s", col, H_ARG3_32);
    outf(c, "call tom_arr_at # a=%x s=0 f=2", RO_M4);
    outl(c, "%s:", ldone);
}

/* tom_arr_detach inline : garde identique au helper — si le tableau est
 * nul ou son compteur <= 1 (comparaison non signée : TOM_REF_IMMORTAL
 * vaut (size_t)-1, qui doit passer par la copie, comme en C), le slot
 * est déjà privé, on ne fait rien. Sinon, branche froide : appel du
 * vrai helper, qui remplace le contenu du slot par la copie privée.
 * Chemin chaud : zéro appel, deux comparaisons. Le scratch %r10 est
 * libre ici (même convention que emit_inline_arr_at avec %rax). */
static void emit_inline_arr_detach(Ctx *c, long disp) {
    char lslow[32];
    ctx_label(c, lslow, sizeof lslow);
    outf(c, "movq %ld(%%rbp), %%r10", disp);
    outf(c, "testq %%r10, %%r10");
    outf(c, "jz %s", lslow);
    outf(c, "cmpq $1, 0(%%r10) # f=4");
    outf(c, "jbe %s", lslow);
    if (c->g->regopt) {
        /* Passe par une case dédiée : la place du tableau garde une
         * adresse inconnue du runtime et peut donc vivre en registre. */
        Val *tmp = ctx_find(c, "$detach");
        char lcold[32];
        ctx_label(c, lcold, sizeof lcold);
        if (!tmp) { ctx_fail(c, "detach"); return; }
        outl(c, "%s: # f=1", lcold);
        outf(c, "movq %%r10, %ld(%%rbp)", tmp->disp);
        outf(c, "leaq %ld(%%rbp), %s", tmp->disp, H_ARG0);
        outf(c, "call tom_arr_detach # a=%x s=0 f=1", RO_M1);
        outf(c, "movq %ld(%%rbp), %%r10", tmp->disp);
        outf(c, "movq %%r10, %ld(%%rbp)", disp);
    } else {
        outf(c, "leaq %ld(%%rbp), %s", disp, H_ARG0);
        outf(c, "call tom_arr_detach");
    }
    outl(c, "%s:", lslow);
}

/* retain / release d'une valeur (instruction de l'IR). */
static void emit_ref_instr(Ctx *c, const char *name, TType *t, bool release, const char *text) {
    Gen *g = c->g;
    if (!refcounted(g, t)) return;
    Val *v = ctx_val(c, name, text);
    if (!v) return;
    switch (t->kind) {
    case TK_STRING:
        if (release) emit_inline_release(c, v->disp, true);
        else emit_inline_retain(c, v->disp);
        return;
    case TK_ARRAY:
        if (release) emit_inline_release(c, v->disp, false);
        else emit_inline_retain(c, v->disp);
        return;
    case TK_USER: {
        UDecl *du = decl_of_type(g, t);
        if (du && du->is_extern_struct) {
            outf(c, "movq %ld(%%rbp), %s", v->disp, H_ARG0);
            if (g->regopt) {
                outf(c, "tom_%s %s # f=2", release ? "release" : "retain", H_ARG0);
                return;
            }
            outf(c, "call %s", release ? "tom_ffi_free" : "tom_ffi_retain");
            return;
        }
        if (du && du->is_opaque) return;
        char hn[1200];
        ref_helper_name(t, release, hn, sizeof hn);
        gen_ref_helper(g, t, release);
        outf(c, "leaq %ld(%%rbp), %s", v->disp, H_ARG0);
        outf(c, "call %s # a=%x s=0 f=%d", hn, RO_M1, 16);
        return;
    }
    default: {
        char hn[1200];
        ref_helper_name(t, release, hn, sizeof hn);
        gen_ref_helper(g, t, release);
        outf(c, "leaq %ld(%%rbp), %s", v->disp, H_ARG0);
        outf(c, "call %s # a=%x s=0 f=%d", hn, RO_M1, 16);
        return;
    }
    }
}

/* check.contract : même message, octet pour octet, que les autres
 * backends — « contrat « <kind> » violé dans « <fn> » : <clause> »
 * passé à tom_rt_fail avec le code TOM-RUN-011 et le format « %s »,
 * seulement si la condition est fausse. */
static void emit_check_contract(Ctx *c, char *rhs, long line, long col) {
    Gen *g = c->g;
    char *p = rhs + strlen("check.contract ");
    char *comma = strchr(p, ',');
    if (!comma) { ctx_fail(c, rhs); return; }
    char *kind = xstrndup(p, (size_t)(comma - p));
    p = comma + 1;
    while (*p == ' ') p++;
    if (*p != '@') { free(kind); ctx_fail(c, rhs); return; }
    comma = strchr(p, ',');
    if (!comma) { free(kind); ctx_fail(c, rhs); return; }
    char *fnname = xstrndup(p + 1, (size_t)(comma - (p + 1)));
    p = comma + 1;
    while (*p == ' ') p++;
    if (*p != '"') { free(kind); free(fnname); ctx_fail(c, rhs); return; }
    unsigned char clause[8192];
    size_t clen = 0;
    const char *after = decode_ir_string(p + 1, clause, &clen);
    while (*after == ' ') after++;
    if (*after == ',') after++;
    while (*after == ' ') after++;
    char *cond = xstrdup(after);
    const char *srcname = fnname;
    const char *tf = strstr(srcname, "_tom_f_");
    if (tf) srcname = tf + 7;
    else if (!strncmp(srcname, "tom_f_", 6)) srcname = srcname + 6;
    char *srcdup = xstrdup(srcname);
    char *dd = strstr(srcdup, "__");
    if (dd) *dd = '\0';
    Str msg;
    str_init(&msg);
    str_add(&msg, "contrat \xc2\xab ");
    str_add(&msg, kind);
    str_add(&msg, " \xc2\xbb viol\xc3\xa9 dans \xc2\xab ");
    str_add(&msg, srcdup);
    str_add(&msg, " \xc2\xbb : ");
    str_addn(&msg, (const char *)clause, clen);
    char mlabel[64];
    rodata_bytes(g, (const unsigned char *)msg.buf, msg.len, true, mlabel, sizeof mlabel);
    str_free(&msg);
    Val *cv = ctx_val(c, trim(cond), rhs);
    if (!cv) {
        free(kind);
        free(fnname);
        free(srcdup);
        free(cond);
        return;
    }
    char lok[64];
    ctx_label(c, lok, sizeof lok);
    outf(c, "cmpb $0, %ld(%%rbp)", cv->disp);
    outf(c, "jne %s", lok);
#ifdef TOM_NATWIN
    /* tom_rt_fail(code, line, col, fmt, msg) : 5 arguments — les
     * quatre premiers dans rcx/edx/r8d/r9, msg (position 4) dans le
     * slot pile au-dessus de l'ombre, soit out_disp(0). */
    outf(c, "leaq .Lcode011(%%rip), %s", H_ARG0);
    outf(c, "movl $%ld, %s", line, H_ARG1_32);
    outf(c, "movl $%ld, %s", col, H_ARG2_32);
    outf(c, "leaq .Lpcts(%%rip), %s", H_ARG3);
    outf(c, "leaq %s(%%rip), %%r10", mlabel);
    outf(c, "movq %%r10, %ld(%%rbp)", out_disp(c, 0));
    outf(c, "call tom_rt_fail # a=%x s=8 f=2", RO_M4);
#else
    outf(c, "leaq %s(%%rip), %%r8", mlabel);
    outf(c, "leaq .Lpcts(%%rip), %%rcx");
    outf(c, "movl $%ld, %%edx", col);
    outf(c, "movl $%ld, %%esi", line);
    outf(c, "leaq .Lcode011(%%rip), %%rdi");
    outf(c, "xorl %%eax, %%eax");
    outf(c, "call tom_rt_fail # a=1c7 s=0 f=2");
#endif
    outf(c, "ud2");
    outl(c, "%s:", lok);
    free(kind);
    free(fnname);
    free(srcdup);
    free(cond);
}

/* ------------------------------------------------------------------ */
/* Builtins du prélude                                                 */

typedef enum { BK_NORMAL, BK_TOSTRING, BK_ARRAY_NEW, BK_ARRAY_PUSH, BK_OP } BKind;

typedef struct {
    const char *name;
    const char *sym;
    BKind kind;
    bool pos; /* ajoute (ligne, colonne) aux arguments */
} Builtin;

static const Builtin BUILTINS[] = {
    {"stdout_write", "tom_b_stdout_write", BK_NORMAL, false},
    {"assert", "tom_b_assert", BK_NORMAL, true},
    {"to_string", NULL, BK_TOSTRING, false},
    {"bool_to_string", "tom_b_bool_to_string", BK_NORMAL, false},
    {"uint_to_string", "tom_b_uint_to_string", BK_NORMAL, false},
    {"float_to_string", "tom_b_float_to_string", BK_NORMAL, false},
    {"concat", "tom_b_concat", BK_NORMAL, false},
    {"byte_len", "tom_b_byte_len", BK_NORMAL, false},
    {"byte_at", "tom_b_byte_at", BK_NORMAL, true},
    {"int_to_byte", "tom_b_int_to_byte", BK_NORMAL, true},
    {"byte_to_int", "tom_b_byte_to_int", BK_NORMAL, false},
    {"int_to_uint", "tom_b_int_to_uint", BK_NORMAL, true},
    {"uint_to_int", "tom_b_uint_to_int", BK_NORMAL, true},
    {"int_to_float", "tom_b_int_to_float", BK_NORMAL, false},
    {"float_to_int", "tom_b_float_to_int", BK_NORMAL, true},
    {"abs", "tom_b_abs", BK_NORMAL, true},
    {"min", "tom_b_min", BK_NORMAL, false},
    {"max", "tom_b_max", BK_NORMAL, false},
    {"random_int", "tom_b_random_int", BK_NORMAL, true},
    {"arg_count", "tom_b_arg_count", BK_NORMAL, false},
    {"arg", "tom_b_arg", BK_NORMAL, false},
    {"monotonic_ns", "tom_b_monotonic_ns", BK_NORMAL, false},
    {"realtime_ns", "tom_b_realtime_ns", BK_NORMAL, false},
    {"parse_int", "tom_b_parse_int", BK_NORMAL, false},
    {"parse_float", "tom_b_parse_float", BK_NORMAL, false},
    {"read_file", "tom_b_read_file", BK_NORMAL, false},
    {"read_file_text", "tom_b_read_file_text", BK_NORMAL, false},
    {"write_file", "tom_b_write_file", BK_NORMAL, false},
    {"write_file_text", "tom_b_write_file_text", BK_NORMAL, false},
    {"create_dir", "tom_b_create_dir", BK_NORMAL, false},
    {"remove_file", "tom_b_remove_file", BK_NORMAL, false},
    {"remove_dir", "tom_b_remove_dir", BK_NORMAL, false},
    {"path_exists", "tom_b_path_exists", BK_NORMAL, false},
    {"path_is_dir", "tom_b_path_is_dir", BK_NORMAL, false},
    {"list_dir", "tom_b_list_dir", BK_NORMAL, false},
    {"stdin_read_line", "tom_b_stdin_read_line", BK_NORMAL, false},
    {"string_bytes", "tom_b_string_bytes", BK_NORMAL, false},
    {"string_from_bytes", "tom_b_string_from_bytes", BK_NORMAL, false},
    {"cstr_to_string", "tom_b_cstr_to_string", BK_NORMAL, false},
    {"str_as_cstr", "tom_b_str_as_cstr", BK_NORMAL, false},
    {"bit_and", "tom_b_bit_and", BK_NORMAL, false},
    {"bit_or", "tom_b_bit_or", BK_NORMAL, false},
    {"bit_xor", "tom_b_bit_xor", BK_NORMAL, false},
    {"bit_not", "tom_b_bit_not", BK_NORMAL, false},
    {"shl", "tom_b_shl", BK_NORMAL, true},
    {"shr", "tom_b_shr", BK_NORMAL, true},
    {"sqrt", "sqrt", BK_NORMAL, false},
    {"sin", "sin", BK_NORMAL, false},
    {"cos", "cos", BK_NORMAL, false},
    {"tan", "tan", BK_NORMAL, false},
    {"asin", "asin", BK_NORMAL, false},
    {"acos", "acos", BK_NORMAL, false},
    {"atan", "atan", BK_NORMAL, false},
    {"log", "log", BK_NORMAL, false},
    {"exp", "exp", BK_NORMAL, false},
    {"floor", "floor", BK_NORMAL, false},
    {"ceil", "ceil", BK_NORMAL, false},
    {"trunc", "trunc", BK_NORMAL, false},
    {"round", "round", BK_NORMAL, false},
    {"pow", "pow", BK_NORMAL, false},
    {"atan2", "atan2", BK_NORMAL, false},
    {"hypot", "hypot", BK_NORMAL, false},
    {"array_len", "tom_arr_len", BK_NORMAL, false},
    {"array_new", NULL, BK_ARRAY_NEW, false},
    {"array_push", "tom_arr_push", BK_ARRAY_PUSH, false},
    {"map_option", NULL, BK_OP, false},
    {"flat_map_option", NULL, BK_OP, false},
    {"filter_option", NULL, BK_OP, false},
    {"map_result", NULL, BK_OP, false},
    {"flat_map_result", NULL, BK_OP, false},
    {"map_error_result", NULL, BK_OP, false},
    {"map_array", NULL, BK_OP, false},
    {"flat_map_array", NULL, BK_OP, false},
    {"filter_array", NULL, BK_OP, false},
    {"unwrap_or_option", NULL, BK_OP, false},
    {"unwrap_or_result", NULL, BK_OP, false},
    {NULL, NULL, BK_NORMAL, false},
};

static const Builtin *find_builtin(const char *name) {
    for (int i = 0; BUILTINS[i].name; i++)
        if (!strcmp(BUILTINS[i].name, name)) return &BUILTINS[i];
    return NULL;
}

/* Fonctions du prélude réduites à quelques instructions : émises en
 * ligne, la branche d'erreur appelant l'aide du runtime (même message,
 * même position). Rend false si la fonction n'est pas concernée. */
static bool emit_builtin_inline(Ctx *c, const char *name, char **args, int nargs, long line,
                                long col, const char *lhs, const char *text) {
    Val *d = ctx_val(c, lhs, text);
    Val *a = nargs > 0 ? ctx_val(c, args[0], text) : NULL;
    Val *b = nargs > 1 ? ctx_val(c, args[1], text) : NULL;
    if (!d || !a) return false;
    char l1[32], l2[32];
    const char *cold = NULL; /* aide de la branche d'erreur */
    static const char *const BIT[][2] = {
        {"bit_and", "andq"}, {"bit_or", "orq"}, {"bit_xor", "xorq"}, {NULL, NULL}};
    for (int k = 0; BIT[k][0]; k++)
        if (!strcmp(name, BIT[k][0]) && b) {
            outf(c, "movq %ld(%%rbp), %%rax", a->disp);
            outf(c, "%s %ld(%%rbp), %%rax", BIT[k][1], b->disp);
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            return true;
        }
    if (!strcmp(name, "bit_not")) {
        outf(c, "movq %ld(%%rbp), %%rax", a->disp);
        outf(c, "notq %%rax");
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        return true;
    }
    if (!strcmp(name, "byte_to_int")) {
        outf(c, "movzbq %ld(%%rbp), %%rax", a->disp);
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        return true;
    }
    if (!strcmp(name, "array_len") || !strcmp(name, "byte_len")) {
        /* Pointeur nul : longueur 0. Longueur à l'octet 8 des deux en-têtes.
         * Registre de travail : %r10, librement écrasable par l'appelé
         * dans les deux ABI. %rdi, utilisé ici à l'origine, est préservé
         * par l'appelé sous Win64 : une fonction non transformée par
         * regopt détruisait alors la valeur qu'un appelant transformé
         * y gardait pendant l'appel (défaut « ChargeLivres » : le champ
         * libéré au retour était le tableau chargé par read_file, qui
         * mourait avant l'usage). */
        ctx_label(c, l1, sizeof l1);
        ctx_label(c, l2, sizeof l2);
        outf(c, "movq %ld(%%rbp), %%r10", a->disp);
        outf(c, "testq %%r10, %%r10");
        outf(c, "jz %s", l1);
        outf(c, "movq 8(%%r10), %%rax # f=8");
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        outf(c, "jmp %s", l2);
        outl(c, "%s:", l1);
        outf(c, "movq $0, %ld(%%rbp)", d->disp);
        outl(c, "%s:", l2);
        return true;
    }
    if ((!strcmp(name, "min") || !strcmp(name, "max")) && b) {
        ctx_label(c, l1, sizeof l1);
        ctx_label(c, l2, sizeof l2);
        outf(c, "movq %ld(%%rbp), %%rax", a->disp);
        outf(c, "cmpq %ld(%%rbp), %%rax", b->disp);
        outf(c, "%s %s", name[1] == 'i' ? "jl" : "jg", l1);
        outf(c, "movq %ld(%%rbp), %%rax", b->disp);
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        outf(c, "jmp %s", l2);
        outl(c, "%s:", l1);
        outf(c, "movq %ld(%%rbp), %%rax", a->disp);
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        outl(c, "%s:", l2);
        return true;
    }
    ctx_label(c, l1, sizeof l1);
    ctx_label(c, l2, sizeof l2);
    outf(c, "movq %ld(%%rbp), %%rax", a->disp);
    if ((!strcmp(name, "shl") || !strcmp(name, "shr")) && b) {
        cold = name[2] == 'l' ? "tom_b_shl" : "tom_b_shr";
        outf(c, "movq %ld(%%rbp), %%rcx", b->disp);
        outf(c, "cmpq $64, %%rcx");
        outf(c, "jae %s", l1);
        outf(c, "%s %%cl, %%rax", name[2] == 'l' ? "shlq" : "shrq");
    } else if (!strcmp(name, "int_to_uint") || !strcmp(name, "uint_to_int")) {
        /* Même garde des deux côtés : bit 63 nul. */
        cold = name[0] == 'i' ? "tom_b_int_to_uint" : "tom_b_uint_to_int";
        outf(c, "testq %%rax, %%rax");
        outf(c, "js %s", l1);
    } else if (!strcmp(name, "abs")) {
        cold = "tom_b_abs";
        char l3[32];
        ctx_label(c, l3, sizeof l3);
        outf(c, "testq %%rax, %%rax");
        outf(c, "jns %s", l3);
        outf(c, "negq %%rax");
        outf(c, "jo %s", l1);
        outl(c, "%s:", l3);
    } else {
        ctx_fail(c, text);
        return true;
    }
    outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
    outf(c, "jmp %s", l2);
    outl(c, "%s:", l1);
    TType *tys[4];
    Src ss[4];
    int n = 0;
    for (; n < nargs; n++) {
        Val *v = ctx_val(c, args[n], text);
        if (!v) return true;
        tys[n] = v->ty;
        ss[n] = src_val(args[n], v->ty);
    }
    tys[n] = ty_int();
    ss[n++] = src_imm(line);
    tys[n] = ty_int();
    ss[n++] = src_imm(col);
    c->noret = true;
    do_call(c, d->ty, tys, ss, n, cold, lhs, text);
    c->noret = false;
    outl(c, "%s:", l2);
    return true;
}

static bool builtin_is_inline(const char *name) {
    static const char *const T[] = {"bit_and", "bit_or", "bit_xor", "bit_not", "byte_to_int",
                                    "array_len", "byte_len", "min", "max", "shl", "shr",
                                    "int_to_uint", "uint_to_int", "abs", NULL};
    for (int i = 0; T[i]; i++) if (!strcmp(T[i], name)) return true;
    return false;
}

static void emit_builtin_call(Ctx *c, const char *name, char **args, int nargs, long line,
                              long col, const char *lhs, const char *text) {
    Gen *g = c->g;
    const Builtin *b = find_builtin(name);
    Val *d = ctx_val(c, lhs, text);
    if (!b || !d) { ctx_fail(c, text); return; }
    if (g->regopt && c->pat_skip && builtin_is_inline(name)) {
        emit_builtin_inline(c, name, args, nargs, line, col, lhs, text);
        return;
    }
    TType **argtys = calloc((size_t)(nargs + 2), sizeof *argtys);
    Src *srcs = calloc((size_t)(nargs + 2), sizeof *srcs);
    if (!argtys || !srcs) exit(70);
    for (int i = 0; i < nargs; i++) {
        Val *av = ctx_val(c, args[i], text);
        if (!av) { free(argtys); free(srcs); return; }
        argtys[i] = av->ty;
        srcs[i] = src_val(args[i], av->ty);
    }
    switch (b->kind) {
    case BK_NORMAL: {
        int n = nargs;
        if (b->pos) {
            argtys[n] = ty_int();
            srcs[n] = src_imm(line);
            n++;
            argtys[n] = ty_int();
            srcs[n] = src_imm(col);
            n++;
        }
        do_call(c, d->ty, argtys, srcs, n, b->sym, lhs, text);
        break;
    }
    case BK_TOSTRING: {
        const char *sym = NULL;
        if (nargs == 1) {
            switch (argtys[0]->kind) {
            case TK_INT: sym = "tom_b_to_string"; break;
            case TK_UINT: sym = "tom_b_uint_to_string"; break;
            case TK_FLOAT: sym = "tom_b_float_to_string"; break;
            case TK_BOOL: sym = "tom_b_bool_to_string"; break;
            default: break;
            }
        }
        if (!sym) { ctx_fail(c, text); break; }
        do_call(c, d->ty, argtys, srcs, nargs, sym, lhs, text);
        break;
    }
    case BK_ARRAY_NEW: {
        if (d->ty->kind != TK_ARRAY) { ctx_fail(c, text); break; }
        TType *elem = d->ty->a;
        TType *tys[4] = {ty_int(), ty_int(), ty_ptr(), ty_ptr()};
        Src ss[4];
        ss[0] = src_imm(0);
        ss[1] = src_imm(type_size(g, elem));
        ss[2] = src_arr_cb(g, elem, false);
        ss[3] = src_arr_cb(g, elem, true);
        do_call(c, d->ty, tys, ss, 4, "tom_arr_new", lhs, text);
        break;
    }
    case BK_ARRAY_PUSH: {
        if (nargs != 2) { ctx_fail(c, text); break; }
        TType *tys[2] = {argtys[0], ty_ptr()};
        Src ss[2] = {srcs[0], src_addr(args[1], argtys[1])};
        /* Patron accumulateur reconnu par la pré-passe : variante
         * avec transfert de propriété, comme C11 et LLVM. */
        const char *sym = (c->pat_owned && c->pat_owned[c->pat_idx])
                              ? "tom_arr_push_owned"
                              : "tom_arr_push";
        do_call(c, d->ty, tys, ss, 2, sym, lhs, text);
        break;
    }
    case BK_OP: {
        bool unwrap = !strncmp(name, "unwrap_or", 9);
        if (nargs != 2) { ctx_fail(c, text); break; }
        char *helper = gen_op_helper(g, name, argtys[0], unwrap ? NULL : argtys[1]);
        TType *tys[3] = {ty_ptr(), ty_ptr(), ty_ptr()};
        Src ss[3] = {src_addr(args[0], argtys[0]), src_addr(args[1], argtys[1]),
                     src_addr(lhs, d->ty)};
        do_call(c, type_named("Unit"), tys, ss, 3, helper, "%unit", text);
        free(helper);
        break;
    }
    }
    free(argtys);
    free(srcs);
}

/* ------------------------------------------------------------------ */
/* Appels externes FFI (OD-097) : marshalling au site d'appel,         */
/* miroir de emit_extern_call du backend LLVM.                         */

static bool type_is_opaque(Gen *g, TType *t) {
    UDecl *d = decl_of_type(g, t);
    return d && d->is_opaque;
}

static void emit_extern_call(Ctx *c, ExtInfo *e, char **args, int nargs, const char *lhs,
                             const char *text) {
    Gen *g = c->g;
    Val *d = ctx_val(c, lhs, text);
    if (!d || nargs != (int)e->nparams) { ctx_fail(c, text); return; }
    /* Le prototype C dérivé peut doubler les paramètres (Array et
     * String en emprunt → pointeur + longueur). */
    int cap = 2 * nargs + 2;
    TType **ctys = calloc((size_t)cap, sizeof *ctys);
    Src *csrcs = calloc((size_t)cap, sizeof *csrcs);
    if (!ctys || !csrcs) exit(70);
    int nc = 0;
    long cursor = 256; /* zone tampon : après les cellules « out » */
    /* Paramètres « out Option[opaque] » à répercuter après l'appel. */
    int out_opt[64];
    long out_opt_off[64];
    int n_out_opt = 0;
    for (int q = 0; q < nargs; q++) {
        TType *pt = e->ptypes[q];
        int mode = e->modes[q];
        Val *av = ctx_val(c, args[q], text);
        if (!av) { free(ctys); free(csrcs); return; }
        if (mode == FFI_OUT) {
            if (pt->kind == TK_OPTION && type_is_opaque(g, pt->a)) {
                /* Cellule temporaire initialisée au pointeur courant
                 * (ou NULL), dont l'adresse est passée au C. */
                long hoff = 8L * q;
                long poff = option_payload_offset(g, pt);
                char lskip[64];
                ctx_label(c, lskip, sizeof lskip);
                outf(c, "movq $0, %ld(%%rbp)", scratch_disp(c, hoff));
                outf(c, "cmpb $0, %ld(%%rbp)", av->disp);
                outf(c, "je %s", lskip);
                outf(c, "movq %ld(%%rbp), %%rax", av->disp + poff);
                outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, hoff));
                outl(c, "%s:", lskip);
                ctys[nc] = ty_ptr();
                csrcs[nc] = src_scratch_addr(hoff);
                nc++;
                if (n_out_opt < 64) {
                    out_opt[n_out_opt] = q;
                    out_opt_off[n_out_opt] = hoff;
                    n_out_opt++;
                }
            } else {
                ctys[nc] = ty_ptr();
                csrcs[nc] = src_addr(args[q], pt);
                nc++;
            }
            continue;
        }
        if (pt->kind == TK_FUNC) {
            const char *target = ctx_clo_target(c, args[q]);
            if (!target) { ctx_fail(c, text); free(ctys); free(csrcs); return; }
            gen_trampoline(g, target, pt);
            char tsym[1200];
            snprintf(tsym, sizeof tsym, "tom_cb_%s", target);
            ctys[nc] = ty_ptr();
            csrcs[nc] = src_sym(xstrdup(tsym));
            nc++;
            continue;
        }
        if (pt->kind == TK_ARRAY) {
            long off = cursor;
            cursor += 16;
            outf(c, "movq %ld(%%rbp), %s", av->disp, H_ARG0);
            outf(c, "call tom_ffi_arr_data");
            outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off));
            outf(c, "movq %ld(%%rbp), %s", av->disp, H_ARG0);
            outf(c, "call tom_arr_len");
            outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off + 8));
            ctys[nc] = ty_ptr();
            csrcs[nc] = src_scratch(off);
            nc++;
            ctys[nc] = ty_int();
            csrcs[nc] = src_scratch(off + 8);
            nc++;
            continue;
        }
        if (pt->kind == TK_STRING) {
            long off = cursor;
            cursor += 16;
            outf(c, "movq %ld(%%rbp), %s", av->disp, H_ARG0);
            outf(c, "call tom_ffi_str_data");
            outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off));
            outf(c, "movq %ld(%%rbp), %s", av->disp, H_ARG0);
            outf(c, "call tom_b_byte_len");
            outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off + 8));
            ctys[nc] = ty_ptr();
            csrcs[nc] = src_scratch(off);
            nc++;
            ctys[nc] = ty_int();
            csrcs[nc] = src_scratch(off + 8);
            nc++;
            continue;
        }
        if (pt->kind == TK_OPTION && type_is_opaque(g, pt->a)) {
            long off = cursor;
            cursor += 8;
            long poff = option_payload_offset(g, pt);
            char lskip[64];
            ctx_label(c, lskip, sizeof lskip);
            outf(c, "movq $0, %ld(%%rbp)", scratch_disp(c, off));
            outf(c, "cmpb $0, %ld(%%rbp)", av->disp);
            outf(c, "je %s", lskip);
            outf(c, "movq %ld(%%rbp), %%rax", av->disp + poff);
            outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off));
            outl(c, "%s:", lskip);
            ctys[nc] = ty_ptr();
            csrcs[nc] = src_scratch(off);
            nc++;
            continue;
        }
        ctys[nc] = pt;
        csrcs[nc] = src_val(args[q], pt);
        nc++;
    }
    if (cursor > scratch_limit(c)) { ctx_fail(c, text); free(ctys); free(csrcs); return; }
    /* Appel selon le retour. */
    if (e->unitret) {
        do_call(c, type_named("Unit"), ctys, csrcs, nc, e->name, lhs, text);
    } else if (e->ret->kind == TK_OPTION && type_is_opaque(g, e->ret->a)) {
        do_call(c, ty_ptr(), ctys, csrcs, nc, e->name, "%scratchval", text);
        Val *sv = ctx_val(c, "%scratchval", text);
        if (!sv) { free(ctys); free(csrcs); return; }
        zero_area(c, d->disp, type_size(g, e->ret));
        outf(c, "movq %ld(%%rbp), %%rax", sv->disp);
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp + option_payload_offset(g, e->ret));
        outf(c, "cmpq $0, %%rax");
        outf(c, "setne %%al");
        outf(c, "movb %%al, %ld(%%rbp)", d->disp);
    } else {
        do_call(c, e->ret, ctys, csrcs, nc, e->name, lhs, text);
    }
    /* Répercussion des « out Option[opaque] » : reconstruit l'Option
     * dans l'emplacement depuis la cellule temporaire. */
    for (int i = 0; i < n_out_opt; i++) {
        int q = out_opt[i];
        Val *av = ctx_val(c, args[q], text);
        if (!av) { free(ctys); free(csrcs); return; }
        TType *pt = e->ptypes[q];
        zero_area(c, av->disp, type_size(g, pt));
        outf(c, "movq %ld(%%rbp), %%rax", scratch_disp(c, out_opt_off[i]));
        outf(c, "movq %%rax, %ld(%%rbp)", av->disp + option_payload_offset(g, pt));
        outf(c, "cmpq $0, %%rax");
        outf(c, "setne %%al");
        outf(c, "movb %%al, %ld(%%rbp)", av->disp);
    }
    free(ctys);
    free(csrcs);
}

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
/*                                                                     */
/* Portage au backend natif (TOM 2.0, étape 3, marche A) : la          */
/* machinerie ci-dessous est celle du backend LLVM, reprise telle      */
/* quelle, avec une extension propre au natif. Le backend LLVM         */
/* rejette le cas « champ de struct » : la chaîne d'argument y         */
/* contient le release du temporaire intermédiaire (la copie de la     */
/* structure meurt dès que le champ est extrait et retenu), et ce      */
/* release est un usage du maillon hors de l'ensemble admis. Or ce     */
/* patron est celui de l'accumulation de sortie du compilateur         */
/* auto-hébergé (selfhost/codegen.tom : « q.parts =                    */
/* array_push(q.parts, …) ») — le laisser copiant rendrait le point    */
/* fixe natif quadratique. L'extension tolère ce release comme usage   */
/* légitime du maillon intermédiaire, sans jamais le supprimer : la    */
/* paire retain/release du maillon est émise telle quelle, son         */
/* équilibre est préservé instruction pour instruction. Les seules     */
/* suppressions restent celles du backend LLVM — retain du maillon     */
/* feuille (la référence consommée par tom_arr_push_owned est celle    */
/* de la place), releases post-appel des arguments, release de         */
/* l'ancienne valeur — c'est-à-dire exactement la comptabilité du      */
/* patron C11 (gen_assign : « place = tom_arr_push_owned(place, &e) »,  */
/* aucun release périphérique). Tout écart de forme retombe sur        */
/* l'émission copiante : choix de performance, jamais de sémantique.   */

typedef struct {
    char *reg;     /* registre du maillon */
    char *type;    /* texte du type produit par le maillon */
    char *idx;     /* étape get.field : indice ; NULL pour la racine */
    char *slot;    /* racine seulement : emplacement chargé (%sN) */
    size_t def;    /* indice de l'instruction de définition */
    size_t retain; /* chaîne d'argument : instruction retain, ou -1 */
    size_t rel;    /* chaîne d'argument : release du temporaire
                    * intermédiaire toléré (extension, voir
                    * detect_push_pattern), ou -1 ; jamais supprimé */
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
        lk->rel = (size_t)-1;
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
    /* Extension natif : release du temporaire de chaque maillon
     * intermédiaire de la chaîne d'argument — au plus un, exactement
     * de la forme « release %reg : type », entre la définition du
     * maillon et l'appel. Il est seulement toléré comme usage (voir
     * reg_only_in plus bas), jamais marqué dans skip : la paire
     * retain/release du maillon reste émise telle quelle. */
    for (size_t i = 0; i + 1 < na; i++) {
        char expect[1200];
        snprintf(expect, sizeof expect, "release %s : %s", alinks[i].reg, alinks[i].type);
        size_t found = (size_t)-1;
        for (size_t k = alinks[i].def + 1; k < j; k++)
            if (!strcmp(lines[k], expect)) {
                if (found != (size_t)-1) goto done;
                found = k;
            }
        alinks[i].rel = found;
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
        size_t allowed[5] = {alinks[i].def, alinks[i].retain,
                             i + 1 < na ? alinks[i + 1].def : j, (size_t)-1, (size_t)-1};
        size_t nallowed = 3;
        /* Le release post-appel de l'argument (audit 1.2) est un
         * usage légitime du maillon feuille (a0). */
        if (i + 1 == na && postrel_a0 != (size_t)-1) allowed[nallowed++] = postrel_a0;
        /* Le release du temporaire intermédiaire (extension natif)
         * est un usage légitime des maillons non-feuilles. */
        if (i + 1 < na && alinks[i].rel != (size_t)-1) allowed[nallowed++] = alinks[i].rel;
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
    /* Seul le retain du maillon feuille est supprimé : c'est la
     * référence de la place, consommée par tom_arr_push_owned. Les
     * retains des maillons intermédiaires restent émis, appariés à
     * leurs releases conservés (extension natif) — le backend LLVM
     * marque tous les retains, mais ses autres contrôles rendent les
     * chaînes profondes inatteignables chez lui ; ici, supprimer un
     * retain intermédiaire en gardant son release libérerait la
     * valeur de la place encore en usage (défaut mesuré sur le cas
     * champ de struct, Array[String] : corruption puis OOM). */
    skip[boff + alinks[na - 1].retain] = true;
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
 * dans chaque bloc et remplit owned/skip (indices globaux, décalage cumulé par bloc). */
/* Pré-passe « constructeurs » : comptabilité des références des
 * make.struct / make.variant / make.array.
 *
 * Le frontal émet, pour un littéral de struct/variante :
 *     %t = make.struct @T(%a, %b) : T
 *     retain %t : T
 * et pour un littéral de tableau :
 *     %t = make.array [%a, %b] : Array[E]
 *     retain %a : E
 *     retain %b : E
 * Les références des opérandes sont CONSOMMÉES par la construction
 * (elles deviennent celles des champs / éléments) ; le retain qui
 * suit crée la référence du résultat (struct/variante) ou celle de
 * chaque élément (tableau). Le backend C11, qui produit le même
 * effet depuis l'AST, émet dans l'ordre : copies, retain du
 * résultat, release de chaque opérande. Sans ces releases, chaque
 * construction laisse une référence orpheline sur chaque opérande
 * à compteur — fuite proportionnelle au nombre de constructions,
 * invisible sur les programmes courts mais explosive sur un
 * programme long qui construit des structs en boucle (le
 * compilateur lui-même : Gen/ER de codegen.tom — mesuré à
 * l'étape 3 : stageN1 tué par OOM à ~5,6 Gio).
 *
 * Cette pré-passe reconnaît le groupe et le marque : ctor[i] pour
 * l'instruction de construction (sa traduction émettra copies,
 * retain du résultat, releases des opérandes — ou, pour un
 * tableau, retain+release de chaque élément) et skip[] pour les
 * retains absorbés. Si le groupe n'a pas exactement la forme
 * attendue (retain du résultat absent, éléments non couverts),
 * rien n'est marqué : la traduction littérale historique
 * s'applique. Les structs « extern » (boîtes FFI) et opaques sont
 * exclus : leur convention de propriété est celle du FFI. */
static bool line_is_retain_of(const char *line, const char *lhs) {
    if (strncmp(line, "retain ", 7)) return false;
    size_t n = strlen(lhs);
    return !strncmp(line + 7, lhs, n) && !strncmp(line + 7 + n, " : ", 3);
}

static void scan_ctor_patterns(Gen *g, const TomIrFunc *src, bool *ctor,
                               bool *skip) {
    size_t boff = 0;
    for (size_t b = 0; b < src->nblocks; b++) {
        const TomIrBlock *blk = &src->blocks[b];
        size_t n = blk->count;
        if (n == 0) continue;
        char **lines = calloc(n, sizeof *lines);
        if (!lines) exit(70);
        for (size_t j = 0; j < n; j++) {
            lines[j] = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(lines[j], &pl, &pc);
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
                if (ok) {
                    ctor[boff + j] = true;
                    for (int e = 0; e < nels; e++) skip[boff + j + 1 + (size_t)e] = true;
                }
                free(lst);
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
                    UDecl *du = decl_of_type(g, ty);
                    if (!du || du->is_extern_struct || du->is_opaque) exclu = true;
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
                    line_is_retain_of(lines[j + 1], lhs)) {
                    ctor[boff + j] = true;
                    skip[boff + j + 1] = true;
                }
                free(argstr);
                free(args);
            }
            free(lhs);
        }
        for (size_t j = 0; j < n; j++) free(lines[j]);
        free(lines);
        boff += n;
    }
}

static void scan_push_patterns(const TomIrFunc *src, bool *owned, bool *skip) {
    size_t boff = 0;
    for (size_t b = 0; b < src->nblocks; b++) {
        const TomIrBlock *blk = &src->blocks[b];
        size_t n = blk->count;
        if (n == 0) continue;
        char **lines = calloc(n, sizeof *lines);
        if (!lines) exit(70);
        for (size_t j = 0; j < n; j++) {
            lines[j] = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(lines[j], &pl, &pc);
        }
        for (size_t j = 0; j < n; j++)
            if (strstr(lines[j], "call @builtin.array_push("))
                detect_push_pattern(lines, n, j, boff, owned, skip);
        for (size_t j = 0; j < n; j++) free(lines[j]);
        free(lines);
        boff += n;
    }
}

/* ------------------------------------------------------------------ */
/* Pré-passe « copies » : suppression des copies load/store redondantes */
/* par redirection de slot (même indexation globale que les patrons    */
/* accumulateur/constructeur : tableaux indexés par l'indice global    */
/* d'instruction dans la fonction).                                    */
/*                                                                     */
/* Règle A (aliasing de load) : « %t = load %s » est supprimé et %t   */
/* partage le slot de %s quand tous les usages de %t sont dans le     */
/* même bloc, après le load, qu'aucun « store %s » n'intervient entre */
/* le load et le dernier usage, et que %t n'est jamais cible d'un     */
/* store. Entre le point de load et un usage, l'exécution est         */
/* linéaire dans le bloc (les terminateurs sont en fin de bloc) : le  */
/* slot de %s n'y est pas modifié, et lire le slot revient à lire la  */
/* valeur que la copie aurait figée.                                  */
/*                                                                     */
/* Règle B (fusion def + store) : « %t = <définisseur> » immédiatement */
/* suivi de « store %s1, %t », %t n'ayant aucun autre usage : %t      */
/* partage le slot de %s1 et le store est supprimé — le définisseur   */
/* écrit son résultat directement dans le slot cible. Tout définisseur */
/* est accepté sauf « alloc » (rien à émettre) et « make.* » (copies  */
/* champ à champ entrelacées lecture/écriture sur la pile) ; pour un  */
/* définisseur « load », la copie va directement de la source vers    */
/* la cible.                                                          */
/*                                                                     */
/* Toute instruction déjà marquée par les patrons accumulateur ou     */
/* constructeur dans la fenêtre de sûreté fait échouer la candidate : */
/* les mécanismes ne se chevauchent pas.                              */

typedef struct {
    char *name;          /* jeton « %nom » */
    long def_gidx;       /* indice global de la définition, -1 sinon */
    size_t def_block;
    bool multi_def;      /* défini plus d'une fois : exclu des règles */
    size_t *occ_gidx;    /* occurrences (définition comprise) */
    size_t *occ_block;
    size_t nocc, capocc;
    bool store_target;
    bool redirected;
} CopyName;

typedef struct {
    size_t gidx;
    char *target;        /* jeton « %nom » cible du store */
} StoreSite;

static CopyName *copy_name_find(CopyName **tab, size_t *n, size_t *cap, const char *name) {
    for (size_t i = 0; i < *n; i++)
        if (!strcmp((*tab)[i].name, name)) return &(*tab)[i];
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 64;
        *tab = realloc(*tab, *cap * sizeof **tab);
        if (!*tab) exit(70);
    }
    CopyName *cn = &(*tab)[(*n)++];
    memset(cn, 0, sizeof *cn);
    cn->name = xstrdup(name);
    cn->def_gidx = -1;
    return cn;
}

/* Recherche seule (pas d'ajout) : les passes 2 et 3 ne doivent pas
 * réallouer le tableau sous les pointeurs déjà tenus. */
static CopyName *copy_name_lookup(CopyName *tab, size_t n, const char *name) {
    for (size_t i = 0; i < n; i++)
        if (!strcmp(tab[i].name, name)) return &tab[i];
    return NULL;
}

static void copy_name_occ(CopyName *cn, size_t gidx, size_t block) {
    if (cn->nocc == cn->capocc) {
        cn->capocc = cn->capocc ? cn->capocc * 2 : 8;
        cn->occ_gidx = realloc(cn->occ_gidx, cn->capocc * sizeof *cn->occ_gidx);
        cn->occ_block = realloc(cn->occ_block, cn->capocc * sizeof *cn->occ_block);
        if (!cn->occ_gidx || !cn->occ_block) exit(70);
    }
    cn->occ_gidx[cn->nocc] = gidx;
    cn->occ_block[cn->nocc] = block;
    cn->nocc++;
}

/* Jetons « %nom » d'un texte IR, en ignorant les littéraux entre
 * guillemets (échappement « \x » pris en compte). */
static size_t ir_name_tokens(const char *s, char ***out) {
    size_t n = 0, cap = 0;
    char **toks = NULL;
    bool inq = false;
    for (const char *p = s; *p; p++) {
        if (inq) {
            if (*p == '\\' && p[1]) p++;
            else if (*p == '"') inq = false;
            continue;
        }
        if (*p == '"') { inq = true; continue; }
        if (*p != '%') continue;
        const char *q = p + 1;
        while (isalnum((unsigned char)*q) || *q == '_') q++;
        if (q == p + 1) continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 8;
            toks = realloc(toks, cap * sizeof *toks);
            if (!toks) exit(70);
        }
        toks[n++] = xstrndup(p, (size_t)(q - p));
        p = q - 1;
    }
    *out = toks;
    return n;
}

/* La fenêtre [g0, g1] ne touche aucune instruction déjà marquée par
 * les patrons accumulateur/constructeur. */
static bool window_clean(const bool *skip, const bool *owned, const bool *ctor,
                         size_t ninstr, size_t g0, size_t g1) {
    for (size_t i = g0; i <= g1 && i < ninstr; i++)
        if (skip[i] || owned[i] || ctor[i]) return false;
    return true;
}

/* Texte de l'instruction d'indice global « gi » (les blocs sont
 * concaténés dans l'ordre). */
static const char *instr_text_at(const TomIrFunc *tf, size_t gi) {
    for (size_t b = 0; b < tf->nblocks; b++) {
        if (gi < tf->blocks[b].count)
            return tf->blocks[b].instrs[gi].text;
        gi -= tf->blocks[b].count;
    }
    return "";
}

static void scan_copy_patterns(Ctx *c, const TomIrFunc *tf, bool *skip,
                               bool *copy_marks,
                               const bool *owned, const bool *ctor) {
    size_t ninstr = 0;
    for (size_t b = 0; b < tf->nblocks; b++) ninstr += tf->blocks[b].count;
    if (!ninstr) return;

    /* 1. Recensement : occurrences, définitions, cibles de store. */
    CopyName *names = NULL;
    size_t nnames = 0, capnames = 0;
    StoreSite *stores = NULL;
    size_t nstores = 0, capstores = 0;
    /* Sites d'écriture élargis (store, set.field, set.index) : seule la
     * règle D les consulte — les règles A/B/C gardent leur vue « store »
     * stricte pour ne pas changer leur comportement. */
    StoreSite *writes = NULL;
    size_t nwrites = 0, capwrites = 0;
    size_t gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char lhs[128];
            const char *rhs = NULL;
            bool is_def = line_def(line, lhs, sizeof lhs, &rhs);
            char **toks = NULL;
            size_t nt = ir_name_tokens(line, &toks);
            bool is_store = !strncmp(line, "store ", 6);
            for (size_t q = 0; q < nt; q++) {
                CopyName *cn = copy_name_find(&names, &nnames, &capnames, toks[q]);
                copy_name_occ(cn, gi, b);
                if (is_store && q == 0) cn->store_target = true;
                if (is_def && q == 0 && !strcmp(toks[q], lhs)) {
                    if (cn->def_gidx >= 0) cn->multi_def = true;
                    else { cn->def_gidx = (long)gi; cn->def_block = b; }
                }
            }
            if (is_store && nt >= 1) {
                if (nstores == capstores) {
                    capstores = capstores ? capstores * 2 : 16;
                    stores = realloc(stores, capstores * sizeof *stores);
                    if (!stores) exit(70);
                }
                stores[nstores].gidx = gi;
                stores[nstores].target = xstrdup(toks[0]);
                nstores++;
            }
            /* set.field / set.index mutent aussi le slot cible (premier
             * jeton) : les recorder pour la garde de la règle D. */
            if (nt >= 1 && (is_store || !strncmp(line, "set.field ", 10) ||
                            !strncmp(line, "set.index ", 10))) {
                if (nwrites == capwrites) {
                    capwrites = capwrites ? capwrites * 2 : 16;
                    writes = realloc(writes, capwrites * sizeof *writes);
                    if (!writes) exit(70);
                }
                writes[nwrites].gidx = gi;
                writes[nwrites].target = xstrdup(toks[0]);
                nwrites++;
            }
            for (size_t q = 0; q < nt; q++) free(toks[q]);
            free(toks);
            free(line);
        }
    }

    /* 2. Règle B : fusion déf + store immédiat. */
    gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char lhs[128];
            const char *rhs = NULL;
            bool cand = line_def(line, lhs, sizeof lhs, &rhs) && j + 1 < blk->count;
            CopyName *cn = cand ? copy_name_lookup(names, nnames, lhs) : NULL;
            if (cand && (!cn || cn->def_gidx != (long)gi || cn->multi_def ||
                         cn->store_target || cn->redirected || cn->nocc != 2))
                cand = false;
            char *nl = NULL;
            char **ntoks = NULL;
            size_t nnt = 0;
            if (cand) {
                nl = xstrdup(blk->instrs[j + 1].text);
                strip_position(nl, &pl, &pc);
                nnt = ir_name_tokens(nl, &ntoks);
                if (strncmp(nl, "store ", 6) || nnt != 2 || strcmp(ntoks[1], lhs) ||
                    !window_clean(skip, owned, ctor, ninstr, gi, gi + 1) ||
                    !strncmp(rhs, "alloc", 5) || !strncmp(rhs, "make.", 5))
                    cand = false;
            }
            if (cand) {
                Val *vt = ctx_find(c, lhs);
                Val *vs = ctx_find(c, ntoks[0]);
                if (!vt || !vs) cand = false;
                else {
                    vt->disp = vs->disp;
                    cn->redirected = true;
                    skip[gi + 1] = true;
                    copy_marks[gi + 1] = true;
                }
            }
            if (nl) {
                for (size_t q = 0; q < nnt; q++) free(ntoks[q]);
                free(ntoks);
                free(nl);
            }
            free(line);
        }
    }

    /* 3. Règle A : aliasing des load. */
    gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char lhs[128];
            const char *rhs = NULL;
            bool cand = line_def(line, lhs, sizeof lhs, &rhs) &&
                        !strncmp(rhs, "load ", 5);
            CopyName *cn = cand ? copy_name_lookup(names, nnames, lhs) : NULL;
            if (cand && (!cn || cn->def_gidx != (long)gi || cn->multi_def ||
                         cn->store_target || cn->redirected))
                cand = false;
            char *src = NULL;
            if (cand) {
                /* Source du load : jeton « %nom » après « load ». */
                const char *p = rhs + 5;
                while (*p == ' ') p++;
                if (*p != '%') { cand = false; }
                else {
                    const char *q = p + 1;
                    while (isalnum((unsigned char)*q) || *q == '_') q++;
                    src = xstrndup(p, (size_t)(q - p));
                }
            }
            CopyName *cs = cand ? copy_name_lookup(names, nnames, src) : NULL;
            Val *vt = cand ? ctx_find(c, lhs) : NULL;
            Val *vs = cand ? ctx_find(c, src) : NULL;
            if (cand && (!cs || cs->redirected || cs->multi_def || !vt || !vs))
                cand = false;
            size_t last_use = gi;
            if (cand) {
                for (size_t k = 0; k < cn->nocc; k++) {
                    if (cn->occ_gidx[k] == gi) continue;   /* la définition */
                    if (cn->occ_block[k] != b || cn->occ_gidx[k] <= gi) {
                        cand = false;
                        break;
                    }
                    if (cn->occ_gidx[k] > last_use) last_use = cn->occ_gidx[k];
                }
            }
            if (cand) {
                for (size_t k = 0; k < nstores; k++)
                    if (!strcmp(stores[k].target, src) && stores[k].gidx > gi &&
                        stores[k].gidx <= last_use) { cand = false; break; }
            }
            if (cand && !window_clean(skip, owned, ctor, ninstr, gi, last_use))
                cand = false;
            if (cand) {
                vt->disp = vs->disp;
                cn->redirected = true;
                skip[gi] = true;
                copy_marks[gi] = true;
            }
            free(src);
            free(line);
        }
    }

    /* 4. Règle C : fusion alloc + store de paramètre. Le frontal copie
     * chaque paramètre dans une variable locale (« %d = alloc » puis
     * « store %d, %s ») ; la copie coûte 2 instructions par appel.
     * On aliasé le slot de la SOURCE %s vers celui de %d et on supprime
     * le store : le spill du paramètre (émission, après les pré-passes)
     * écrit directement dans le slot de %d. Choisir ce sens de
     * redirection préserve les alias de la règle A (qui pointent vers
     * le slot de %d). Gardes : %s n'apparaît nulle part ailleurs dans
     * la fonction (sinon une mutation de %d serait visible au travers
     * de %s, ou deux variables partageraient le slot) ; %d n'est pas
     * déjà redirigé ; type scalaire (les paramètres agrégats passent
     * par référence) ; aucune marque de patron sur les deux
     * instructions. */
    gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char lhs[128];
            const char *rhs = NULL;
            bool cand = line_def(line, lhs, sizeof lhs, &rhs) &&
                        !strncmp(rhs, "alloc", 5) && j + 1 < blk->count;
            CopyName *cd = cand ? copy_name_lookup(names, nnames, lhs) : NULL;
            if (cand && (!cd || cd->def_gidx != (long)gi || cd->multi_def ||
                         cd->redirected))
                cand = false;
            char *nl = NULL;
            char **ntoks = NULL;
            size_t nnt = 0;
            CopyName *cs = NULL;
            if (cand) {
                nl = xstrdup(blk->instrs[j + 1].text);
                strip_position(nl, &pl, &pc);
                nnt = ir_name_tokens(nl, &ntoks);
                if (strncmp(nl, "store ", 6) || nnt != 2 || strcmp(ntoks[0], lhs))
                    cand = false;
            }
            if (cand) {
                cs = copy_name_lookup(names, nnames, ntoks[1]);
                /* %s ne doit apparaître nulle part ailleurs */
                if (!cs || cs->nocc != 1 || cs->redirected) cand = false;
            }
            if (cand) {
                /* occurrences de %d toutes à partir de l'alloc */
                for (size_t k = 0; k < cd->nocc; k++)
                    if (cd->occ_gidx[k] < gi) { cand = false; break; }
            }
            Val *vd = cand ? ctx_find(c, lhs) : NULL;
            Val *vs = (cand && cs) ? ctx_find(c, ntoks[1]) : NULL;
            if (cand && (!vd || !vs || type_size(c->g, vd->ty) > 8)) cand = false;
            if (cand && (!window_clean(skip, owned, ctor, ninstr, gi, gi + 1)))
                cand = false;
            if (cand) {
                vs->disp = vd->disp;
                cs->redirected = true;
                skip[gi + 1] = true;
                copy_marks[gi + 1] = true;
            }
            if (nl) {
                for (size_t t = 0; t < nnt; t++) free(ntoks[t]);
                free(ntoks);
                free(nl);
            }
            free(line);
        }
    }

    /* 5. Règle D : élision de copie pour source immuable. Pour un
     * couple fusionné par la règle B (« %t = load %src » ;
     * « store %dst, %t »), si ni %src ni %dst ne sont écrits après le
     * couple, la copie est redondante : on redirige tout le groupe
     * d'alias de %src vers le slot de %dst (les écritures antérieures
     * de %src — son initialisation — écrivent alors dans le slot de
     * %dst) et on supprime load et store. Rediriger le groupe entier
     * (tous les Val partageant l'ancien déplacement) préserve les alias
     * capturés par valeur par les règles A/B/C, ex. un temporaire
     * fusionné par la règle B dont la cible de store était %src. Les
     * alias vers le slot de %dst restent valides. Gardes : aucune
     * écriture (store, set.field, set.index) vers %src ou %dst après le
     * couple, aucun autre « load %src », %t sans autre usage (nocc==2,
     * comme la règle B), %dst pas déjà redirigé, store bien fusionné
     * par la règle B (copy_marks), occurrences de %dst à partir du
     * store, agrégat uniquement (type_size > 8 — les scalaires sont
     * déjà couverts par les règles A/B/C), marques de patrons
     * absentes. */
    gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char lhs[128];
            const char *rhs = NULL;
            bool cand = line_def(line, lhs, sizeof lhs, &rhs) &&
                        !strncmp(rhs, "load ", 5) && j + 1 < blk->count &&
                        copy_marks[gi + 1];
            CopyName *ct = cand ? copy_name_lookup(names, nnames, lhs) : NULL;
            if (cand && (!ct || ct->def_gidx != (long)gi || ct->multi_def ||
                         ct->nocc != 2))
                cand = false;
            char *src = NULL;
            char *dst = NULL;
            if (cand) {
                const char *p = rhs + 5;
                while (*p == ' ') p++;
                if (*p != '%') cand = false;
                else {
                    const char *q = p + 1;
                    while (isalnum((unsigned char)*q) || *q == '_') q++;
                    src = xstrndup(p, (size_t)(q - p));
                }
            }
            char *nl = NULL;
            char **ntoks = NULL;
            size_t nnt = 0;
            if (cand) {
                nl = xstrdup(blk->instrs[j + 1].text);
                strip_position(nl, &pl, &pc);
                nnt = ir_name_tokens(nl, &ntoks);
                if (strncmp(nl, "store ", 6) || nnt != 2 || strcmp(ntoks[1], lhs))
                    cand = false;
                else
                    dst = xstrdup(ntoks[0]);
            }
            CopyName *cs = (cand && src) ? copy_name_lookup(names, nnames, src) : NULL;
            CopyName *cd = (cand && dst) ? copy_name_lookup(names, nnames, dst) : NULL;
            if (cand && (!cs || !cd || cd->redirected)) cand = false;
            if (cand) {
                /* aucune écriture (store, set.field, set.index) vers %src
                 * ou %dst après le couple : la copie d'origine fige un
                 * instantané, un slot partagé verrait les mutations
                 * ultérieures à travers l'autre nom. */
                for (size_t k = 0; k < nwrites; k++)
                    if (writes[k].gidx > gi + 1 &&
                        (!strcmp(writes[k].target, src) ||
                         !strcmp(writes[k].target, dst))) { cand = false; break; }
            }
            if (cand) {
                /* aucun autre load de %src (alias règle A orphelins) */
                for (size_t u = 0; u < ninstr; u++) {
                    if (u == gi) continue;
                    char ulhs[128];
                    const char *urhs = NULL;
                    char *uline = xstrdup(instr_text_at(tf, u));
                    long pl2, pc2;
                    strip_position(uline, &pl2, &pc2);
                    bool isload = line_def(uline, ulhs, sizeof ulhs, &urhs) &&
                                  !strncmp(urhs, "load ", 5);
                    if (isload) {
                        const char *q = urhs + 5;
                        while (*q == ' ') q++;
                        size_t sl = strlen(src);
                        if (!strncmp(q, src, sl) && !isalnum((unsigned char)q[sl]) &&
                            q[sl] != '_') { cand = false; free(uline); break; }
                    }
                    free(uline);
                }
            }
            if (cand) {
                /* occurrences de %dst : le def alloc avant, le reste après */
                for (size_t k = 0; k < cd->nocc; k++)
                    if (cd->occ_gidx[k] < gi + 1 &&
                        cd->occ_gidx[k] != (size_t)cd->def_gidx) {
                        cand = false;
                        break;
                    }
            }
            Val *vd = cand ? ctx_find(c, dst) : NULL;
            Val *vs = cand ? ctx_find(c, src) : NULL;
            if (cand && (!vd || !vs || type_size(c->g, vd->ty) <= 8)) cand = false;
            /* gardes de marques : les marques de copies (règle B sur le
             * store, entre autres) sont tolérées, pas celles des patrons */
            if (cand && (owned[gi] || ctor[gi] || (skip[gi] && !copy_marks[gi]) ||
                         owned[gi + 1] || ctor[gi + 1] ||
                         (skip[gi + 1] && !copy_marks[gi + 1])))
                cand = false;
            if (cand) {
                /* Redirection de TOUT le groupe d'alias de %src : les
                 * règles A/B/C ont pu capturer l'ancien déplacement par
                 * valeur dans d'autres Val (ex. temporaire fusionné par
                 * la règle B dont la cible de store était %src) ; ces
                 * alias doivent suivre le déplacement, sinon leurs
                 * écritures iraient dans l'ancien slot, jamais relu. */
                long old = vs->disp;
                if (old != vd->disp)
                    for (int i = 0; i < c->nvals; i++)
                        if (c->vals[i].disp == old) c->vals[i].disp = vd->disp;
                cs->redirected = true;
                skip[gi] = true;
                skip[gi + 1] = true;
                copy_marks[gi] = true;
                copy_marks[gi + 1] = true;
            }
            if (nl) {
                for (size_t t = 0; t < nnt; t++) free(ntoks[t]);
                free(ntoks);
                free(nl);
            }
            free(src);
            free(dst);
            free(line);
        }
    }

    for (size_t i = 0; i < nnames; i++) {
        free(names[i].name);
        free(names[i].occ_gidx);
        free(names[i].occ_block);
    }
    free(names);
    for (size_t i = 0; i < nstores; i++) free(stores[i].target);
    free(stores);
    for (size_t i = 0; i < nwrites; i++) free(writes[i].target);
    free(writes);
}

/* Pré-passe « lectures pures » : élimine les couples retain/release qui
 * encadrent une lecture get.index. Entre les deux, le compteur de
 * références de l'objet ne peut pas bouger — le motif n'autorise que
 * des « load » et des « get.index » dont %t est l'opérande tableau :
 * pas d'appel, pas de store, pas d'autre opération de comptage sur
 * %t — donc retain puis release est un no-op net (même quand %t
 * partage le slot d'une variable depuis la règle A : aucun store
 * n'intervient entre les deux). Le motif est strict : retain %t, puis
 * uniquement loads et get.index sur %t, puis release %t. Toute marque
 * des patrons accumulateur/constructeur dans la fenêtre fait échouer
 * la candidate ; les marques des copies pures (copy_marks), sans effet
 * sémantique, sont tolérées. */
static void scan_read_patterns(const TomIrFunc *tf, bool *read_skip,
                                const bool *pat_skip, const bool *copy_marks,
                                const bool *owned, const bool *ctor) {
    size_t gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        size_t n = blk->count;
        char **lines = calloc(n ? n : 1, sizeof *lines);
        if (!lines) exit(70);
        for (size_t j = 0; j < n; j++) {
            lines[j] = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(lines[j], &pl, &pc);
        }
        for (size_t j = 0; j < n; j++, gi++) {
            if (strncmp(lines[j], "retain ", 7)) continue;
            const char *p = lines[j] + 7;
            while (*p == ' ') p++;
            if (*p != '%') continue;
            const char *q = p + 1;
            while (isalnum((unsigned char)*q) || *q == '_') q++;
            char *tmp = xstrndup(p, (size_t)(q - p));
            size_t tl = strlen(tmp);
            for (size_t k = j + 1; k < n; k++) {
                size_t gk = gi + (k - j);
                if (owned[gk] || ctor[gk] || (pat_skip[gk] && !copy_marks[gk]))
                    break;
                const char *ln = lines[k];
                if (!strncmp(ln, "release ", 8)) {
                    const char *r = ln + 8;
                    while (*r == ' ') r++;
                    if (!strncmp(r, tmp, tl) && !isalnum((unsigned char)r[tl]) &&
                        r[tl] != '_') {
                        read_skip[gi] = true;
                        read_skip[gk] = true;
                    }
                    break;   /* un release termine toujours la fenêtre */
                }
                /* « load » (forme « %x = load %s : T ») ou get.index */
                char lhs2[128];
                const char *rhs2 = NULL;
                if (line_def(ln, lhs2, sizeof lhs2, &rhs2) &&
                    !strncmp(rhs2, "load ", 5))
                    continue;
                /* get.index dont %t est l'unique opérande mentionné */
                if (line_def(ln, lhs2, sizeof lhs2, &rhs2) &&
                    !strncmp(rhs2, "get.index ", 10)) {
                    char **toks = NULL;
                    size_t nt = ir_name_tokens(ln, &toks);
                    size_t occ = 0;
                    int array_pos = -1;
                    for (size_t t = 0; t < nt; t++) {
                        if (!strcmp(toks[t], tmp)) {
                            occ++;
                            array_pos = (int)t;
                        }
                    }
                    /* %t doit être l'opérande tableau (1er jeton après
                     * le lhs) et n'apparaître nulle part ailleurs */
                    bool ok = occ == 1 && array_pos == 1;
                    for (size_t t = 0; t < nt; t++) free(toks[t]);
                    free(toks);
                    if (ok) continue;
                }
                break;
            }
            free(tmp);
        }
        for (size_t j = 0; j < n; j++) free(lines[j]);
        free(lines);
    }
}

/* Pré-passe « constantes propagées » : quand tous les usages d'une
 * constante scalaire (Int/UInt) sont des opérations arithmétiques ou
 * des comparaisons — les seuls émetteurs capables de prendre un
 * immediate —, la matérialisation du slot est supprimée et la valeur
 * est enregistrée dans le Val (is_const/cval) ; les émetteurs
 * concernés émettent alors « $N » au lieu de recharger le slot, ce
 * qui supprime aussi la matérialisation répétée dans les boucles.
 * Gardes :
 * - la valeur doit tenir dans un imm32 signé (limite des instructions
 *   x86) ;
 * - la constante ne doit pas être fusionnée par la règle B des copies
 *   (store immédiat après la définition : la matérialisation écrit
 *   alors le slot de la variable et doit rester) ;
 * - tout usage hors de l'ensemble capable (store, appel, retain/
 *   release, ret, cbr…) fait échouer la candidate, sinon le slot
 *   serait lu sans jamais être écrit ;
 * - toute marque des patrons accumulateur/constructeur sur la
 *   définition ou un usage fait échouer la candidate. */
static bool const_op_capable(const char *rhs) {
    /* ops arithmétiques vérifiées, formes « n », ineg et cmp */
    static const char *ops[] = {
        "iadd", "isub", "imul", "idiv", "imod",
        "uadd", "usub", "umul", "udiv", "umod",
        "ineg", "cmp", NULL
    };
    char op[16];
    size_t on = strcspn(rhs, " ");
    if (on >= sizeof op) return false;
    memcpy(op, rhs, on);
    op[on] = '\0';
    for (int i = 0; ops[i]; i++)
        if (!strcmp(op, ops[i])) return true;
    /* formes « n » : même condition de dispatch que translate_instr */
    size_t ol = strlen(op);
    return ol > 1 && op[ol - 1] == 'n' && op[0] != 'f';
}

static void scan_const_props(Ctx *c, const TomIrFunc *tf, bool *const_skip,
                             const bool *pat_skip, const bool *copy_marks,
                             const bool *owned, const bool *ctor) {
    size_t ninstr = 0;
    for (size_t b = 0; b < tf->nblocks; b++) ninstr += tf->blocks[b].count;
    if (!ninstr) return;
    /* textes nettoyés, indices globaux */
    char **lines = calloc(ninstr, sizeof *lines);
    size_t *blk_of = calloc(ninstr, sizeof *blk_of);
    if (!lines || !blk_of) exit(70);
    size_t gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            lines[gi] = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(lines[gi], &pl, &pc);
            blk_of[gi] = b;
        }
    }
    for (gi = 0; gi < ninstr; gi++) {
        char lhs[128];
        const char *rhs = NULL;
        if (!line_def(lines[gi], lhs, sizeof lhs, &rhs) ||
            strncmp(rhs, "const ", 6))
            continue;
        Val *v = ctx_find(c, lhs);
        if (!v || (v->ty->kind != TK_INT && v->ty->kind != TK_UINT)) continue;
        if (owned[gi] || ctor[gi] || (pat_skip[gi] && !copy_marks[gi])) continue;
        /* littéral : entre « const » et l'annotation « : T » */
        const char *p = rhs + 6;
        while (*p == ' ') p++;
        const char *sep = strstr(p, " : ");
        if (!sep) continue;
        char *lit = xstrndup(p, (size_t)(sep - p));
        char *end = NULL;
        long long val = strtoll(lit, &end, 10);
        bool ok = end && *end == '\0' && val >= INT32_MIN && val <= INT32_MAX;
        free(lit);
        if (!ok) continue;
        /* garde règle B : store immédiat qui consommerait le temporaire */
        if (gi + 1 < ninstr && blk_of[gi + 1] == blk_of[gi] &&
            !strncmp(lines[gi + 1], "store ", 6)) {
            char **toks = NULL;
            size_t nt = ir_name_tokens(lines[gi + 1], &toks);
            bool is_store_of = nt >= 2 && !strcmp(toks[1], lhs);
            for (size_t t = 0; t < nt; t++) free(toks[t]);
            free(toks);
            if (is_store_of) continue;
        }
        /* classification de tous les usages */
        for (size_t u = 0; u < ninstr && ok; u++) {
            if (u == gi) continue;
            char **toks = NULL;
            size_t nt = ir_name_tokens(lines[u], &toks);
            bool mentions = false;
            for (size_t t = 0; t < nt; t++)
                if (!strcmp(toks[t], lhs)) { mentions = true; break; }
            for (size_t t = 0; t < nt; t++) free(toks[t]);
            free(toks);
            if (!mentions) continue;
            if (owned[u] || ctor[u] || (pat_skip[u] && !copy_marks[u])) { ok = false; break; }
            char ulhs[128];
            const char *urhs = NULL;
            if (!line_def(lines[u], ulhs, sizeof ulhs, &urhs) ||
                !const_op_capable(urhs) ||
                (!strstr(lines[u], ": Int") && !strstr(lines[u], ": UInt"))) {
                ok = false;
                break;
            }
        }
        if (ok) {
            v->is_const = true;
            v->cval = (int64_t)val;
            const_skip[gi] = true;
        }
    }
    for (size_t i = 0; i < ninstr; i++) free(lines[i]);
    free(lines);
    free(blk_of);
}

/* ------------------------------------------------------------------ */
/* Pré-passe « emprunts » (règle E) : élision des paires retain/release */
/* redondantes autour des accès empruntés (get.field / get.index).      */
/*                                                                     */
/* L'émetteur IR enveloppe chaque accès d'un retain puis d'un release  */
/* de la valeur conteneur — pour un champ de struct, du STRUCT entier   */
/* (tous ses champs à compteur). Ce pair est neutre (retain puis        */
/* release de la même valeur) mais coûte ~100 instructions par accès    */
/* champ de struct là où le backend C11 lit le champ directement :      */
/* gap mesuré ×4 sur la passe avant NNUE (repro-nnue, evaluer).         */
/*                                                                     */
/* Le pair est élidable dès lors que :                                  */
/*   - %tX est défini par un « load %sK : T » adjacent (j-1), de même   */
/*     type T que le retain ;                                          */
/*   - l'usage (get.field / get.index de source %tX) suit dans         */
/*     [j+1, j+8] et le « release %tX : T » dans [usage+1, usage+3] ;   */
/*   - %tX n'a que ces 4 occurrences dans toute la fonction ;           */
/*   - la fenêtre ]j, release[ ne contient ni jeton %sK, ni release,    */
/*     ni call : le slot source garde la propriété pendant la fenêtre.  */
/* Entre le load et l'usage il n'y a que des calculs d'indice : le slot */
/* %sK possède la valeur pendant toute la fenêtre, et le release        */
/* supprimé ne défait que le retain supprimé — trajectoire de compteur  */
/* identique après la fenêtre (rien n'observe les compteurs dedans :    */
/* pas d'appel, pas de release). Les instructions marquées sont sautées */
/* à l'émission (translate_instr) SANS modifier les indices globaux vus */
/* par les autres pré-passes.                                          */
/*                                                                     */
/* Phase 2 : le même traitement s'applique quand %tX est défini par un  */
/* « get.field » (paire du CHAMP autour de son get.index — gap résiduel */
/* acc_apres) : on remonte alors le struct source jusqu'à son load pour */
/* identifier le slot propriétaire %sK utilisé par la garde de fenêtre, */
/* et l'usage doit être un get.index. Les instructions déjà marquées    */
/* (paire struct) sont transparentes dans la fenêtre.                   */
static bool split_instr_copy(const char *text, char *lhs, size_t lhsz,
                             char *rhs, size_t rhssz) {
    const char *eq = strstr(text, " = ");
    if (eq) {
        size_t ll = (size_t)(eq - text);
        if (ll == 0 || ll >= lhsz) return false;
        memcpy(lhs, text, ll);
        lhs[ll] = '\0';
        size_t rl = strlen(eq + 3);
        if (rl >= rhssz) return false;
        memcpy(rhs, eq + 3, rl + 1);
    } else {
        size_t rl = strlen(text);
        if (rl >= rhssz) return false;
        lhs[0] = '\0';
        memcpy(rhs, text, rl + 1);
    }
    return true;
}

/* « %jeton : Type » après un mot-clé (retain / release / load). */
static bool parse_typed_operand(const char *rhs, const char *kw, char *tok,
                                size_t tokcap, char *ty, size_t tycap) {
    size_t kl = strlen(kw);
    if (strncmp(rhs, kw, kl)) return false;
    const char *p = rhs + kl;
    if (*p != '%') return false;
    const char *q = p + 1;
    while (isalnum((unsigned char)*q) || *q == '_') q++;
    if (q == p + 1) return false;
    size_t tl = (size_t)(q - p);
    if (tl >= tokcap) return false;
    memcpy(tok, p, tl);
    tok[tl] = '\0';
    if (q[0] != ' ' || q[1] != ':' || q[2] != ' ') return false;
    size_t yl = strlen(q + 3);
    if (yl == 0 || yl >= tycap) return false;
    memcpy(ty, q + 3, yl + 1);
    return true;
}

/* Source « %jeton, » d'un get.field / get.index. */
static bool parse_index_source(const char *rhs, const char *kw, char *tok,
                               size_t tokcap) {
    size_t kl = strlen(kw);
    if (strncmp(rhs, kw, kl)) return false;
    const char *p = rhs + kl;
    if (*p != '%') return false;
    const char *q = p + 1;
    while (isalnum((unsigned char)*q) || *q == '_') q++;
    if (q == p + 1 || *q != ',') return false;
    size_t tl = (size_t)(q - p);
    if (tl >= tokcap) return false;
    memcpy(tok, p, tl);
    tok[tl] = '\0';
    return true;
}

/* « get.field %src, N : Type » → src et Type de résultat. */
static bool parse_get_field(const char *rhs, char *src, size_t srccap,
                            char *ty, size_t tycap) {
    if (strncmp(rhs, "get.field ", 10)) return false;
    const char *p = rhs + 10;
    if (*p != '%') return false;
    const char *q = p + 1;
    while (isalnum((unsigned char)*q) || *q == '_') q++;
    if (q == p + 1 || *q != ',') return false;
    size_t tl = (size_t)(q - p);
    if (tl >= srccap) return false;
    memcpy(src, p, tl);
    src[tl] = '\0';
    const char *r = strchr(q, ':');
    if (!r || r[1] != ' ') return false;
    size_t yl = strlen(r + 2);
    if (yl == 0 || yl >= tycap) return false;
    memcpy(ty, r + 2, yl + 1);
    return true;
}

/* Nombre d'occurrences du jeton dans le texte (0 si absent). */
static size_t count_token_text(const char *text, const char *tok) {
    char **tk = NULL;
    size_t nt = ir_name_tokens(text, &tk);
    size_t n = 0;
    for (size_t q = 0; q < nt; q++) {
        if (!strcmp(tk[q], tok)) n++;
        free(tk[q]);
    }
    free(tk);
    return n;
}

/* Recensement d'un nom sur toute la fonction : occurrences, indice de
 * définition, définitions multiples, cible de store. La fonction est
 * parcourue une seule fois : les noms sont rangés dans une table de
 * hachage, consultée par les pré-passes (l'ancien parcours complet par
 * nom rendait la génération quadratique). */
typedef struct {
    char *name;
    size_t nocc;
    long def_gidx;
    bool multi_def, store_target;
} CensusEntry;
static struct {
    const TomIrFunc *tf;
    CensusEntry *e;
    size_t cap, n;
} census;

static size_t name_hash(const char *s) {
    size_t h = 1469598103934665603u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211u;
    return h ^ (h >> 29);
}
static CensusEntry *census_slot(const char *name) {
    size_t i = name_hash(name) & (census.cap - 1);
    while (census.e[i].name && strcmp(census.e[i].name, name)) i = (i + 1) & (census.cap - 1);
    return &census.e[i];
}
static void census_reset(void) {
    for (size_t i = 0; i < census.cap; i++) free(census.e[i].name);
    free(census.e);
    memset(&census, 0, sizeof census);
}
static void census_build(const TomIrFunc *tf) {
    census_reset();
    census.tf = tf;
    size_t total = 16;
    for (size_t b = 0; b < tf->nblocks; b++) total += tf->blocks[b].count;
    census.cap = 64;
    while (census.cap < total * 8) census.cap *= 2;
    census.e = calloc(census.cap, sizeof *census.e);
    if (!census.e) exit(70);
    size_t g2 = 0;
    for (size_t b2 = 0; b2 < tf->nblocks; b2++) {
        const TomIrBlock *bk = &tf->blocks[b2];
        for (size_t j2 = 0; j2 < bk->count; j2++, g2++) {
            char *l2 = xstrdup(bk->instrs[j2].text);
            long q1, q2;
            strip_position(l2, &q1, &q2);
            char l2lhs[128];
            const char *l2rhs = NULL;
            bool is_def2 = line_def(l2, l2lhs, sizeof l2lhs, &l2rhs);
            bool is_store2 = !strncmp(l2, "store ", 6);
            char **tk = NULL;
            size_t nt2 = ir_name_tokens(l2, &tk);
            for (size_t q = 0; q < nt2; q++) {
                if (census.n * 2 >= census.cap) { /* appels à très nombreux arguments */
                    CensusEntry *old = census.e;
                    size_t oc = census.cap;
                    census.cap *= 2;
                    census.e = calloc(census.cap, sizeof *census.e);
                    if (!census.e) exit(70);
                    for (size_t i = 0; i < oc; i++) if (old[i].name) *census_slot(old[i].name) = old[i];
                    free(old);
                }
                CensusEntry *e = census_slot(tk[q]);
                if (!e->name) {
                    e->name = xstrdup(tk[q]);
                    e->def_gidx = -1;
                    census.n++;
                }
                e->nocc++;
                if (is_store2 && q == 0) e->store_target = true;
                if (is_def2 && q == 0 && !strcmp(tk[q], l2lhs)) {
                    if (e->def_gidx >= 0) e->multi_def = true;
                    else e->def_gidx = (long)g2;
                }
                free(tk[q]);
            }
            free(tk);
            free(l2);
        }
    }
}
static void census_name(const TomIrFunc *tf, const char *name, size_t *nocc,
                        long *def_gidx, bool *multi_def, bool *store_target) {
    if (census.tf != tf) census_build(tf);
    const CensusEntry *e = census_slot(name);
    *nocc = e->name ? e->nocc : 0;
    *def_gidx = e->name ? e->def_gidx : -1;
    *multi_def = e->name && e->multi_def;
    *store_target = e->name && e->store_target;
}

static size_t count_token_func(const TomIrFunc *src, const char *tok) {
    size_t n;
    long d;
    bool m, s;
    census_name(src, tok, &n, &d, &m, &s);
    return n;
}

static void scan_borrow_pairs(const TomIrFunc *src, bool *skip) {
    size_t boff = 0;
    for (size_t b = 0; b < src->nblocks; b++) {
        const TomIrBlock *blk = &src->blocks[b];
        size_t n = blk->count;
        if (n < 4) { boff += n; continue; }
        char **lines = calloc(n, sizeof *lines);
        if (!lines) exit(70);
        for (size_t j = 0; j < n; j++) {
            lines[j] = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(lines[j], &pl, &pc);
        }
        for (size_t j = 1; j + 2 < n; j++) {
            char lhs[128], rhs[512];
            /* j : retain %tX : T (sans lhs) */
            if (!split_instr_copy(lines[j], lhs, sizeof lhs, rhs, sizeof rhs)) continue;
            if (lhs[0]) continue;
            char tokX[128], tyX[256];
            if (!parse_typed_operand(rhs, "retain ", tokX, sizeof tokX,
                                     tyX, sizeof tyX)) continue;
            /* j-1 : définition de %tX — « load %sK : T » (emprunt
             * direct) ou « get.field %tS, N : T » (emprunt de champ :
             * on remonte %tS jusqu'à son load pour trouver le slot
             * struct %sK propriétaire du champ). */
            char lhs0[128], rhs0[512];
            if (!split_instr_copy(lines[j - 1], lhs0, sizeof lhs0,
                                  rhs0, sizeof rhs0)) continue;
            if (strcmp(lhs0, tokX)) continue;
            char tokK[128], tyK[256];
            bool field_def = false;
            if (parse_typed_operand(rhs0, "load ", tokK, sizeof tokK,
                                    tyK, sizeof tyK)) {
                if (strcmp(tyK, tyX)) continue;
            } else {
                char srcS[128], tyF[256];
                if (!parse_get_field(rhs0, srcS, sizeof srcS,
                                     tyF, sizeof tyF)) continue;
                if (strcmp(tyF, tyX)) continue;
                field_def = true;
                /* remontée : « %tS = load %sK : ... » dans les 5
                 * instructions précédentes (le retain du struct, élidé
                 * en phase 1, peut s'intercaler) */
                bool found = false;
                for (int q = (int)j - 2; q >= 0 && q >= (int)j - 6; q--) {
                    char lhsq[128], rhsq[512];
                    if (!split_instr_copy(lines[q], lhsq, sizeof lhsq,
                                          rhsq, sizeof rhsq)) continue;
                    if (strcmp(lhsq, srcS)) continue;
                    char tk3[128], ty3[256];
                    if (!parse_typed_operand(rhsq, "load ", tk3, sizeof tk3,
                                             ty3, sizeof ty3)) continue;
                    strcpy(tokK, tk3);
                    found = true;
                    break;
                }
                if (!found) continue;
            }
            /* usage dans [j+1, j+8] : get.index (ou get.field pour un
             * emprunt direct) de source %tX */
            size_t use = (size_t)-1;
            for (size_t q = j + 1; q < n && q <= j + 8; q++) {
                char lhsq[128], rhsq[512];
                if (!split_instr_copy(lines[q], lhsq, sizeof lhsq,
                                      rhsq, sizeof rhsq)) continue;
                if (!lhsq[0]) continue;
                char src2[128];
                bool okUse = field_def
                    ? parse_index_source(rhsq, "get.index ", src2, sizeof src2)
                    : (parse_index_source(rhsq, "get.field ", src2, sizeof src2) ||
                       parse_index_source(rhsq, "get.index ", src2, sizeof src2));
                if (okUse && !strcmp(src2, tokX)) { use = q; break; }
            }
            if (use == (size_t)-1) continue;
            /* release %tX : T dans [usage+1, usage+3] */
            size_t rel = (size_t)-1;
            for (size_t q = use + 1; q < n && q <= use + 3; q++) {
                char lhsq[128], rhsq[512];
                if (!split_instr_copy(lines[q], lhsq, sizeof lhsq,
                                      rhsq, sizeof rhsq)) continue;
                if (lhsq[0]) continue;
                char tk2[128], ty2[256];
                if (!parse_typed_operand(rhsq, "release ", tk2, sizeof tk2,
                                         ty2, sizeof ty2)) continue;
                if (!strcmp(tk2, tokX) && !strcmp(ty2, tyX)) { rel = q; break; }
            }
            if (rel == (size_t)-1) continue;
            /* fenêtre ]j, rel[ sûre : ni jeton %sK, ni release, ni call.
             * Les instructions déjà marquées (paire struct élidée en
             * phase 1) sont transparentes : sautées à l'émission, elles
             * n'observent aucun compteur. */
            bool safe = true;
            for (size_t q = j + 1; q < rel; q++) {
                if (skip[boff + q]) continue;
                if (count_token_text(lines[q], tokK)) { safe = false; break; }
                char lhsq[128], rhsq[512];
                if (!split_instr_copy(lines[q], lhsq, sizeof lhsq,
                                      rhsq, sizeof rhsq)) { safe = false; break; }
                if (!strncmp(rhsq, "release ", 8) || !strncmp(rhsq, "call ", 5)) {
                    safe = false;
                    break;
                }
            }
            if (!safe) continue;
            /* %tX : exactement 4 occurrences dans toute la fonction */
            if (count_token_func(src, tokX) != 4) continue;
            skip[boff + j] = true;
            skip[boff + rel] = true;
        }
        for (size_t j = 0; j < n; j++) free(lines[j]);
        free(lines);
        boff += n;
    }
}

/* Pré-passe « get.index mort » : la descente de préparation d'une
 * affectation (ir.c, ir_assign) émet un get.index par étape d'indice
 * du membre gauche pour vérifier les bornes AVANT l'évaluation de la
 * valeur (TOM-RUN-008 prime, comme en C11) ; pour un « = » simple, la
 * valeur chargée n'est ensuite jamais lue. Le contrôle de bornes reste
 * sémantiquement requis : à l'émission, emit_inline_arr_at (gardes
 * identiques au helper) est toujours émis — seul le chargement de
 * l'élément est sauté. Preuve de mortalité strictement textuelle : le
 * temporaire résultat n'a AUCUNE autre occurrence dans la fonction
 * (recensement sur le texte canonique, celui-là même que toutes les
 * passes consultent), donc aucun émetteur ne peut le lire. */
static void scan_dead_gets(const TomIrFunc *tf, bool *dead) {
    size_t gi = 0;
    /* 1. Recensement des occurrences de chaque nom de la fonction. */
    char **names = NULL;
    size_t *cnt = NULL;
    size_t nn = 0, cap = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char **toks = NULL;
            size_t nt = ir_name_tokens(line, &toks);
            for (size_t q = 0; q < nt; q++) {
                size_t f = 0;
                while (f < nn && strcmp(names[f], toks[q])) f++;
                if (f == nn) {
                    if (nn == cap) {
                        cap = cap ? cap * 2 : 64;
                        names = realloc(names, cap * sizeof *names);
                        cnt = realloc(cnt, cap * sizeof *cnt);
                        if (!names || !cnt) exit(70);
                    }
                    names[nn] = xstrdup(toks[q]);
                    cnt[nn] = 0;
                    nn++;
                }
                cnt[f]++;
            }
            for (size_t q = 0; q < nt; q++) free(toks[q]);
            free(toks);
            free(line);
        }
    }
    /* 2. Marquage des get.index à résultat mort (une seule occurrence :
     * leur propre définition). */
    gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char lhs[128];
            const char *rhs = NULL;
            bool isdef = line_def(line, lhs, sizeof lhs, &rhs);
            if (isdef && !strncmp(rhs, "get.index ", 10)) {
                for (size_t f = 0; f < nn; f++) {
                    if (!strcmp(names[f], lhs)) {
                        if (cnt[f] == 1) dead[gi] = true;
                        break;
                    }
                }
            }
            free(line);
        }
    }
    for (size_t f = 0; f < nn; f++) free(names[f]);
    free(names);
    free(cnt);
}

/* ------------------------------------------------------------------ */
/* Traduction d'une instruction (texte canonique de spec/ir.md)        */

static void translate_instr(Ctx *c, const char *text) {
    Gen *g = c->g;
    if (g->failed) return;
    /* Instruction absorbée par le patron accumulateur (retain du
     * maillon feuille, releases post-appel, release de l'ancienne
     * valeur) : la référence correspondante est consommée par
     * tom_arr_push_owned, rien à émettre. Ou pair retain/release
     * redondant autour d'un accès emprunté (règle E) : le slot source
     * garde la propriété pendant la fenêtre, rien à émettre. */
    if ((c->pat_skip && c->pat_skip[c->pat_idx]) ||
        (c->borrow_skip && c->borrow_skip[c->pat_idx])) return;
    g->dbg_line = text;
    char *line = xstrdup(text);
    long l = 0, col = 0;
    strip_position(line, &l, &col);
    char *rhs = NULL;
    char *lhs = split_lhs(line, &rhs);

    if (!strncmp(rhs, "alloc", 5) && (rhs[5] == ' ' || rhs[5] == ':')) {
        /* Case réservée par la pré-passe : rien à émettre. */
    } else if (!strncmp(rhs, "store ", 6)) {
        char **names = NULL;
        int n = parse_names_dyn(rhs + 6, &names);
        if (n != 2) ctx_fail(c, text);
        else copy_val(c, names[0], names[1], text);
        free(names);
    } else if (!strncmp(rhs, "load ", 5)) {
        char *slot = trim(rhs + 5);
        char *colon = strstr(slot, " : ");
        if (colon) *colon = '\0';
        copy_val(c, lhs, trim(slot), text);
    } else if (!strncmp(rhs, "const ", 6)) {
        Val *d = ctx_val(c, lhs, text);
        if (!d) { free(line); return; }
        TType *t = d->ty;
        const char *lit = rhs + 6;
        /* Le littéral se termine au dernier « : » d'annotation. */
        const char *sep = NULL;
        if (lit[0] == '"') {
            unsigned char buf[8192];
            size_t bn = 0;
            const char *after = decode_ir_string(lit + 1, buf, &bn);
            if (!strncmp(after, " : ", 3)) sep = after;
        } else {
            for (const char *q = lit; (q = strstr(q, " : ")) != NULL; q++) sep = q;
        }
        if (!sep) { ctx_fail(c, text); free(line); return; }
        char *litbuf = xstrndup(lit, (size_t)(sep - lit));
        switch (t->kind) {
        case TK_STRING: {
            unsigned char bytes[8192];
            size_t n = 0;
            if (litbuf[0] == '"') decode_ir_string(litbuf + 1, bytes, &n);
            char label[64];
            rodata_str_obj(g, bytes, n, label, sizeof label);
            outf(c, "leaq %s(%%rip), %%rax", label);
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            break;
        }
        case TK_CSTRING: {
            unsigned char bytes[8192];
            size_t n = 0;
            if (litbuf[0] == '"') decode_ir_string(litbuf + 1, bytes, &n);
            char label[64];
            rodata_bytes(g, bytes, n, true, label, sizeof label);
            outf(c, "leaq %s(%%rip), %%rax", label);
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            break;
        }
        case TK_FLOAT: {
            double dv = strtod(litbuf, NULL);
            uint64_t bits;
            memcpy(&bits, &dv, 8);
            outf(c, "movabsq $%" PRId64 ", %%rax", (int64_t)bits);
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            break;
        }
        case TK_INT:
            outf(c, "movabsq $%" PRId64 ", %%rax", (int64_t)strtoll(litbuf, NULL, 10));
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            break;
        case TK_UINT:
            outf(c, "movabsq $%" PRId64 ", %%rax", (int64_t)strtoull(litbuf, NULL, 10));
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            break;
        case TK_BOOL:
            outf(c, "movq $%d, %ld(%%rbp)", !strcmp(litbuf, "true") ? 1 : 0, d->disp);
            break;
        case TK_BYTE:
            outf(c, "movq $%ld, %ld(%%rbp)", strtol(litbuf, NULL, 10), d->disp);
            break;
        case TK_IOERR: case TK_PARSEERR:
            outf(c, "movq $%ld, %ld(%%rbp)", (long)(int32_t)strtol(litbuf, NULL, 10),
                 d->disp);
            break;
        case TK_UNIT:
            outf(c, "movq $0, %ld(%%rbp)", d->disp);
            break;
        default:
            ctx_fail(c, text);
            break;
        }
        free(litbuf);
    } else if (!strncmp(rhs, "retain ", 7) || !strncmp(rhs, "release ", 8)) {
        bool release = !strncmp(rhs, "release", 7);
        char *body = rhs + (release ? 8 : 7);
        char **names = NULL;
        int n = parse_names_dyn(body, &names);
        /* Le type suit le dernier « : » de l'instruction. */
        const char *sep = NULL;
        for (const char *q = body; (q = strstr(q, " : ")) != NULL; q++) sep = q;
        bool ok = true;
        TType *ty = sep ? parse_type_str(sep + 3, &ok) : NULL;
        if (n != 1 || !ty || !ok) ctx_fail(c, text);
        else emit_ref_instr(c, names[0], ty, release, text);
        free(names);
    } else if (!strncmp(rhs, "check.contract ", 15)) {
        emit_check_contract(c, rhs, l, col);
    } else if (!strncmp(rhs, "br -> ", 6)) {
        outf(c, "jmp .L%s_%s", c->lpref, trim(rhs + 6));
    } else if (!strncmp(rhs, "cbr ", 4)) {
        char *arrow = strstr(rhs, " -> ");
        if (!arrow) { ctx_fail(c, text); free(line); return; }
        char *cond = xstrndup(rhs + 4, (size_t)(arrow - (rhs + 4)));
        /* Les étiquettes de blocs se lisent directement dans la
         * liste après la flèche (« bb2, bb1 »). */
        char *lst = trim(arrow + 4);
        char *comma = strchr(lst, ',');
        if (!comma) { ctx_fail(c, text); free(cond); free(line); return; }
        *comma = '\0';
        char *b1 = trim(lst);
        char *b2 = trim(comma + 1);
        Val *cv = ctx_val(c, trim(cond), text);
        if (!cv) { free(cond); free(line); return; }
        int ccond = c->cbr_cond ? c->cbr_cond[c->pat_idx] : 0;
        if (ccond) {
            /* cbr fusionné : les drapeaux du cmpq du définisseur
             * immédiat sont encore vivants — saut conditionnel direct. */
            static const char *JCC[] = {
                "", "jl", "jle", "jg", "jge", "jb", "jbe", "ja", "jae", "je"
            };
            outf(c, "%s .L%s_%s", JCC[ccond], c->lpref, b1);
            outf(c, "jmp .L%s_%s", c->lpref, b2);
        } else {
            outf(c, "cmpb $0, %ld(%%rbp)", cv->disp);
            outf(c, "jne .L%s_%s", c->lpref, b1);
            outf(c, "jmp .L%s_%s", c->lpref, b2);
        }
        free(cond);
    } else if (!strncmp(rhs, "ret ", 4) || !strcmp(rhs, "ret")) {
        char *v = rhs[3] ? trim(rhs + 4) : NULL;
        if (!v || !strcmp(v, "unit")) {
            if (c->ret_ty->kind != TK_UNIT && v && !strcmp(v, "unit")) {
                ctx_fail(c, text);
            } else if (c->ret_sret) {
                ctx_fail(c, text);
            } else {
                outl(c, "\txorl %%eax, %%eax");
                outl(c, "\tleave");
                outl(c, "\tret");
            }
        } else {
            emit_return(c, v, text);
        }
    } else if (!strncmp(rhs, "unreachable", 11)) {
        outf(c, "movl $%ld, %s", l, H_ARG0_32);
        outf(c, "movl $%ld, %s", col, H_ARG1_32);
        outf(c, "call tom_rt_unreachable # a=%x s=0 f=2", RO_M2);
        outf(c, "ud2");
    } else if (!strncmp(rhs, "call ", 5)) {
        const char *lp = strchr(rhs, '(');
        const char *rp = lp ? match_paren(lp) : NULL;
        if (!lp || !rp || rhs[5] != '@') { ctx_fail(c, text); free(line); return; }
        char *target = xstrndup(rhs + 6, (size_t)(lp - (rhs + 6)));
        char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
        char **args = NULL;
        int nargs = argstr[0] ? parse_names_dyn(argstr, &args) : 0;
        if (!strncmp(target, "builtin.", 8)) {
            emit_builtin_call(c, target + 8, args, nargs, l, col, lhs, text);
        } else {
            FuncInfo *fi = find_func(g, target);
            ExtInfo *ei = fi ? NULL : find_extern(g, target);
            if (fi) {
                if ((int)fi->nparams != nargs) {
                    ctx_fail(c, text);
                } else {
                    Src *srcs = calloc((size_t)(nargs > 0 ? nargs : 1), sizeof *srcs);
                    if (!srcs) exit(70);
                    for (int i = 0; i < nargs; i++)
                        srcs[i] = src_val(args[i], fi->ptypes[i]);
                    do_call(c, fi->ret, fi->ptypes, srcs, nargs, target, lhs, text);
                    free(srcs);
                }
            } else if (ei) {
                emit_extern_call(c, ei, args, nargs, lhs, text);
            } else if (find_extern(g, target)) {
                ctx_fail(c, text);
            } else {
                /* Repli (miroir du backend LLVM) : prototype dérivé
                 * des types des arguments tels quels. */
                Src *srcs = calloc((size_t)(nargs > 0 ? nargs : 1), sizeof *srcs);
                TType **tys = calloc((size_t)(nargs > 0 ? nargs : 1), sizeof *tys);
                if (!srcs || !tys) exit(70);
                bool bad = false;
                for (int i = 0; i < nargs; i++) {
                    Val *av = ctx_val(c, args[i], text);
                    if (!av) { bad = true; break; }
                    tys[i] = av->ty;
                    srcs[i] = src_val(args[i], av->ty);
                }
                Val *d = ctx_val(c, lhs, text);
                if (!bad && d) do_call(c, d->ty, tys, srcs, nargs, target, lhs, text);
                else ctx_fail(c, text);
                free(srcs);
                free(tys);
            }
        }
        free(target);
        free(argstr);
        free(args);
    } else if (!strncmp(rhs, "call.closure ", 13)) {
        const char *lp = strchr(rhs, '(');
        const char *rp = lp ? match_paren(lp) : NULL;
        if (!lp || !rp) { ctx_fail(c, text); free(line); return; }
        char *clos = xstrndup(rhs + 13, (size_t)(lp - (rhs + 13)));
        char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
        char **args = NULL;
        int nargs = argstr[0] ? parse_names_dyn(argstr, &args) : 0;
        Val *cv = ctx_val(c, trim(clos), text);
        if (!cv || cv->ty->kind != TK_FUNC || (int)cv->ty->nparams != nargs) {
            ctx_fail(c, text);
        } else {
            Src *srcs = calloc((size_t)(nargs > 0 ? nargs : 1), sizeof *srcs);
            if (!srcs) exit(70);
            for (int i = 0; i < nargs; i++)
                srcs[i] = src_val(args[i], cv->ty->params[i]);
            emit_call_closure(c, trim(clos), cv->ty, srcs, lhs, text);
            free(srcs);
        }
        free(clos);
        free(argstr);
        free(args);
    } else if (!strncmp(rhs, "closure ", 8)) {
        /* closure @cible, [%c0, …] : fn(P…) -> R */
        Val *d = ctx_val(c, lhs, text);
        const char *at = strchr(rhs, '@');
        const char *comma = at ? strchr(at, ',') : NULL;
        const char *lb = comma ? strchr(comma, '[') : NULL;
        const char *rb = lb ? strchr(lb, ']') : NULL;
        if (!d || !at || !comma || !lb || !rb) { ctx_fail(c, text); free(line); return; }
        char *target = xstrndup(at + 1, (size_t)(comma - (at + 1)));
        char *capstr = xstrndup(lb + 1, (size_t)(rb - lb - 1));
        char **caps = NULL;
        int ncaps = capstr[0] ? parse_names_dyn(capstr, &caps) : 0;
        gen_adapter(g, target);
        if (ncaps == 0) {
            outf(c, "movq $0, %ld(%%rbp)", d->disp + 8);
        } else {
            /* Environnement : disposition C des captures, alloué
             * par malloc comme chez les autres backends. */
            long off = 0, maxal = 1;
            long *offs = calloc((size_t)ncaps, sizeof *offs);
            if (!offs) exit(70);
            for (int i = 0; i < ncaps; i++) {
                Val *cv2 = ctx_val(c, caps[i], text);
                if (!cv2) { free(offs); free(target); free(capstr); free(caps); free(line); return; }
                long al = type_align(g, cv2->ty);
                off = align_up(off, al);
                offs[i] = off;
                off += type_size(g, cv2->ty);
                if (al > maxal) maxal = al;
            }
            long envsz = align_up(off, maxal);
            outf(c, "movq $%ld, %s", envsz, H_ARG0);
            outf(c, "call malloc");
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp + 8);
            for (int i = 0; i < ncaps; i++) {
                Val *cv2 = ctx_val(c, caps[i], text);
                outf(c, "movq %ld(%%rbp), %%rcx", d->disp + 8);
                copy_mem(c, "%rcx", offs[i], "%rbp", cv2->disp, type_size(g, cv2->ty));
            }
            free(offs);
        }
        char asym[1200];
        snprintf(asym, sizeof asym, "tom_clo_%s", target);
        outf(c, "leaq %s(%%rip), %%rax", asym);
        outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        ctx_clo_record(c, lhs, target);
        free(target);
        free(capstr);
        free(caps);
    } else if (!strncmp(rhs, "make.struct ", 12)) {
        Val *d = ctx_val(c, lhs, text);
        const char *lp = strchr(rhs, '(');
        const char *rp = lp ? match_paren(lp) : NULL;
        if (!d || !lp || !rp) { ctx_fail(c, text); free(line); return; }
        char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
        char **args = NULL;
        int nargs = argstr[0] ? parse_names_dyn(argstr, &args) : 0;
        UDecl *du = decl_of_type(g, d->ty);
        /* « T() » sur un « extern struct » : boîte fraîche à zéro, comme
         * en C11 (seule construction admise sans tous les champs). */
        if (!du || du->is_enum ||
            ((int)du->nfields != nargs && !(du->is_extern_struct && nargs == 0))) {
            ctx_fail(c, text);
        } else if (du->is_extern_struct) {
            /* Boîte fraîche ; les champs imbriqués « extern struct »
             * y sont copiés par valeur depuis leur boîte. */
            long msz = 0, mal = 1;
            layout_of(g, du->fields, du->nfields, &msz, &mal);
            outf(c, "movq $%ld, %s", msz, H_ARG0);
            outf(c, "call tom_ffi_alloc");
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            for (int i = 0; i < nargs; i++) {
                Val *av = ctx_val(c, args[i], text);
                if (!av) break;
                long off = field_offset(g, du->fields, (size_t)i);
                if (type_is_extern_struct(g, du->fields[i])) {
                    long fsz = 0, fal = 1;
                    UDecl *fd = decl_of_type(g, du->fields[i]);
                    layout_of(g, fd->fields, fd->nfields, &fsz, &fal);
                    outf(c, "movq %ld(%%rbp), %%rcx", av->disp);
                    copy_mem(c, "%rax", off, "%rcx", 0, fsz);
                } else {
                    copy_mem(c, "%rax", off, "%rbp", av->disp,
                             type_size(g, du->fields[i]));
                }
            }
        } else {
            zero_area(c, d->disp, type_size(g, d->ty));
            for (int i = 0; i < nargs; i++) {
                Val *av = ctx_val(c, args[i], text);
                if (!av) break;
                long off = field_offset(g, du->fields, (size_t)i);
                copy_mem(c, "%rbp", d->disp + off, "%rbp", av->disp,
                         type_size(g, du->fields[i]));
            }
            /* Groupe constructeur reconnu (voir scan_ctor_patterns) :
             * retain du résultat puis release de chaque opérande,
             * dont la référence est consommée par le champ. Le
             * retain IR qui suit est absorbé (pat_skip). */
            if (!g->failed && c->pat_ctor && c->pat_ctor[c->pat_idx]) {
                emit_ref_instr(c, lhs, d->ty, false, text);
                for (int i = 0; i < nargs; i++)
                    emit_ref_instr(c, args[i], du->fields[i], true, text);
            }
        }
        free(argstr);
        free(args);
    } else if (!strncmp(rhs, "make.variant ", 13)) {
        Val *d = ctx_val(c, lhs, text);
        const char *gt = strstr(rhs, ">, ");
        const char *lp = gt ? strchr(gt, '(') : NULL;
        const char *rp = lp ? match_paren(lp) : NULL;
        if (!d || !gt || !lp || !rp) { ctx_fail(c, text); free(line); return; }
        char *vname = xstrndup(gt + 3, (size_t)(lp - (gt + 3)));
        char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
        char **args = NULL;
        int nargs = argstr[0] ? parse_names_dyn(argstr, &args) : 0;
        zero_area(c, d->disp, type_size(g, d->ty));
        if (d->ty->kind == TK_OPTION) {
            if (!strcmp(vname, "Some") && nargs == 1) {
                Val *av = ctx_val(c, args[0], text);
                outf(c, "movb $1, %ld(%%rbp)", d->disp);
                if (av)
                    copy_mem(c, "%rbp", d->disp + option_payload_offset(g, d->ty), "%rbp",
                             av->disp, type_size(g, d->ty->a));
            } else if (!strcmp(vname, "None") && nargs == 0) {
                outf(c, "movb $0, %ld(%%rbp)", d->disp);
            } else {
                ctx_fail(c, text);
            }
        } else if (d->ty->kind == TK_RESULT) {
            if (!strcmp(vname, "Ok") && nargs == 1) {
                Val *av = ctx_val(c, args[0], text);
                outf(c, "movb $1, %ld(%%rbp)", d->disp);
                if (av)
                    copy_mem(c, "%rbp", d->disp + result_field_offset(g, d->ty, 0), "%rbp",
                             av->disp, type_size(g, d->ty->a));
            } else if (!strcmp(vname, "Err") && nargs == 1) {
                Val *av = ctx_val(c, args[0], text);
                outf(c, "movb $0, %ld(%%rbp)", d->disp);
                if (av)
                    copy_mem(c, "%rbp", d->disp + result_field_offset(g, d->ty, 1), "%rbp",
                             av->disp, type_size(g, d->ty->b));
            } else {
                ctx_fail(c, text);
            }
        } else if (d->ty->kind == TK_USER) {
            UDecl *du = decl_of_type(g, d->ty);
            long vidx = -1;
            if (du && du->is_enum)
                for (size_t v = 0; v < du->nvars; v++)
                    if (!strcmp(du->vnames[v], vname)) vidx = (long)v;
            if (vidx < 0 || (int)du->ncharges[vidx] != nargs) {
                ctx_fail(c, text);
            } else {
                outf(c, "movb $%ld, %ld(%%rbp)", vidx, d->disp);
                for (int j = 0; j < nargs; j++) {
                    Val *av = ctx_val(c, args[j], text);
                    if (!av) break;
                    copy_mem(c, "%rbp",
                             d->disp + charge_offset(g, du, (size_t)vidx, (size_t)j),
                             "%rbp", av->disp,
                             type_size(g, du->charges[vidx][j]));
                }
            }
        } else {
            ctx_fail(c, text);
        }
        /* Groupe constructeur reconnu : comme make.struct —
         * retain du résultat puis release de chaque charge, dont
         * la référence est consommée par la variante. */
        if (!g->failed && c->pat_ctor && c->pat_ctor[c->pat_idx] && nargs >= 1) {
            emit_ref_instr(c, lhs, d->ty, false, text);
            if (d->ty->kind == TK_OPTION && !strcmp(vname, "Some") && nargs == 1) {
                emit_ref_instr(c, args[0], d->ty->a, true, text);
            } else if (d->ty->kind == TK_RESULT && nargs == 1 &&
                       (!strcmp(vname, "Ok") || !strcmp(vname, "Err"))) {
                emit_ref_instr(c, args[0], !strcmp(vname, "Ok") ? d->ty->a : d->ty->b,
                               true, text);
            } else if (d->ty->kind == TK_USER) {
                UDecl *du = decl_of_type(g, d->ty);
                long vidx = -1;
                if (du && du->is_enum)
                    for (size_t v = 0; v < du->nvars; v++)
                        if (!strcmp(du->vnames[v], vname)) vidx = (long)v;
                if (vidx >= 0 && (int)du->ncharges[vidx] == nargs)
                    for (int j = 0; j < nargs; j++)
                        emit_ref_instr(c, args[j], du->charges[vidx][j], true, text);
            }
        }
        free(vname);
        free(argstr);
        free(args);
    } else if (!strncmp(rhs, "make.array ", 11)) {
        Val *d = ctx_val(c, lhs, text);
        const char *lb = strchr(rhs, '[');
        const char *rb = lb ? strchr(lb, ']') : NULL;
        if (!d || !lb || !rb || d->ty->kind != TK_ARRAY) {
            ctx_fail(c, text);
            free(line);
            return;
        }
        char *elstr = xstrndup(lb + 1, (size_t)(rb - lb - 1));
        char **els = NULL;
        int nels = elstr[0] ? parse_names_dyn(elstr, &els) : 0;
        TType *elem = d->ty->a;
        {
            TType *tys[4] = {ty_int(), ty_int(), ty_ptr(), ty_ptr()};
            Src ss[4];
            ss[0] = src_imm(nels);
            ss[1] = src_imm(type_size(g, elem));
            ss[2] = src_arr_cb(g, elem, false);
            ss[3] = src_arr_cb(g, elem, true);
            do_call(c, d->ty, tys, ss, 4, "tom_arr_new", lhs, text);
        }
        for (int i = 0; i < nels; i++) {
            Val *ev = ctx_val(c, els[i], text);
            if (!ev) break;
            if (g->regopt) {
                /* Indice constant d'un tableau neuf : toujours valide. */
                outf(c, "movq %ld(%%rbp), %%rcx", d->disp);
                outf(c, "leaq %ld(%%rcx), %%rax", 48 + i * type_size(g, elem));
                copy_mem(c, "%rax", 0, "%rbp", ev->disp, type_size(g, elem));
                continue;
            }
            outf(c, "movq %ld(%%rbp), %s", d->disp, H_ARG0);
            outf(c, "movq $%d, %s", i, H_ARG1);
            outf(c, "xorl %s, %s", H_ARG2_32, H_ARG2_32);
            outf(c, "xorl %s, %s", H_ARG3_32, H_ARG3_32);
            outf(c, "call tom_arr_at");
            copy_mem(c, "%rax", 0, "%rbp", ev->disp, type_size(g, elem));
        }
        /* Groupe constructeur reconnu : pour chaque élément,
         * retain (la référence du tableau, qui remplace les
         * retains IR absorbés) puis release de l'opérande, dont
         * la référence est consommée par l'élément. */
        if (!g->failed && c->pat_ctor && c->pat_ctor[c->pat_idx]) {
            for (int i = 0; i < nels; i++) {
                emit_ref_instr(c, els[i], elem, false, text);
                emit_ref_instr(c, els[i], elem, true, text);
            }
        }
        free(elstr);
        free(els);
    } else if (!strncmp(rhs, "get.tag ", 8)) {
        char **names = NULL;
        int n = parse_names_dyn(rhs + 8, &names);
        Val *d = ctx_val(c, lhs, text);
        Val *sv = n == 1 ? ctx_val(c, names[0], text) : NULL;
        if (!d || !sv) ctx_fail(c, text);
        else {
            outf(c, "movzbq %ld(%%rbp), %%rax", sv->disp);
            outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
        }
        free(names);
    } else if (!strncmp(rhs, "get.field ", 10)) {
        /* get.field %v, <idx> : T */
        char *seg = xstrdup(rhs + 10);
        char *colon = strstr(seg, " : ");
        if (colon) *colon = '\0';
        char **names = NULL;
        int n = parse_names_dyn(seg, &names);
        char *comma = strchr(seg, ',');
        long idx = comma ? strtol(comma + 1, NULL, 10) : -1;
        Val *d = ctx_val(c, lhs, text);
        Val *sv = n == 1 ? ctx_val(c, names[0], text) : NULL;
        if (!d || !sv || idx < 0) {
            ctx_fail(c, text);
        } else if (sv->ty->kind == TK_OPTION) {
            copy_mem(c, "%rbp", d->disp, "%rbp",
                     sv->disp + option_payload_offset(g, sv->ty), type_size(g, d->ty));
        } else if (g->regopt && sv->ty->kind == TK_RESULT && strcmp(sv->ty->a->text, sv->ty->b->text) &&
                   (!strcmp(d->ty->text, sv->ty->a->text) || !strcmp(d->ty->text, sv->ty->b->text))) {
            /* Types distincts : le type demandé désigne la charge. Copier
             * aussi l'autre lirait au-delà de la valeur. */
            int which = strcmp(d->ty->text, sv->ty->a->text) ? 1 : 0;
            copy_mem(c, "%rbp", d->disp, "%rbp",
                     sv->disp + result_field_offset(g, sv->ty, which), type_size(g, d->ty));
        } else if (sv->ty->kind == TK_RESULT) {
            /* Sélection dynamique sur le discriminant (miroir du
             * correctif 1.2 du backend LLVM). */
            char lelse[64], lend[64];
            ctx_label(c, lelse, sizeof lelse);
            ctx_label(c, lend, sizeof lend);
            outf(c, "cmpb $0, %ld(%%rbp)", sv->disp);
            outf(c, "je %s", lelse);
            copy_mem(c, "%rbp", d->disp, "%rbp",
                     sv->disp + result_field_offset(g, sv->ty, 0), type_size(g, d->ty));
            outf(c, "jmp %s", lend);
            outl(c, "%s:", lelse);
            copy_mem(c, "%rbp", d->disp, "%rbp",
                     sv->disp + result_field_offset(g, sv->ty, 1), type_size(g, d->ty));
            outl(c, "%s:", lend);
        } else if (sv->ty->kind == TK_USER) {
            UDecl *du = decl_of_type(g, sv->ty);
            if (!du || du->is_opaque) {
                ctx_fail(c, text);
            } else if (du->is_extern_struct) {
                long off = field_offset(g, du->fields, (size_t)idx);
                if (type_is_extern_struct(g, d->ty)) {
                    /* Champ imbriqué : boîte copie fraîche. */
                    long fsz = 0, fal = 1;
                    UDecl *fd = decl_of_type(g, d->ty);
                    layout_of(g, fd->fields, fd->nfields, &fsz, &fal);
                    outf(c, "movq %ld(%%rbp), %%rax", sv->disp);
                    outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, 0));
                    outf(c, "movq $%ld, %s", fsz, H_ARG0);
                    outf(c, "call tom_ffi_alloc");
                    outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
                    outf(c, "movq %ld(%%rbp), %%rcx", scratch_disp(c, 0));
                    copy_mem(c, "%rax", 0, "%rcx", off, fsz);
                } else {
                    outf(c, "movq %ld(%%rbp), %%rax", sv->disp);
                    copy_mem(c, "%rbp", d->disp, "%rax", off, type_size(g, d->ty));
                }
            } else if (!du->is_enum) {
                long off = field_offset(g, du->fields, (size_t)idx);
                copy_mem(c, "%rbp", d->disp, "%rbp", sv->disp + off, type_size(g, d->ty));
            } else {
                /* Enum : répartition à l'exécution sur le variant
                 * actif (exact, sans analyse de faits). */
                char lend[64];
                ctx_label(c, lend, sizeof lend);
                bool any = false;
                long first_off = 0;
                size_t nsame = 0, last_same = 0;
                for (size_t v = 0; g->regopt && v < du->nvars; v++)
                    if ((size_t)idx < du->ncharges[v] &&
                        !strcmp(du->charges[v][idx]->text, d->ty->text)) { nsame++; last_same = v; }
                if (nsame == 1) {
                    /* Une seule variante porte ce type à ce rang : c'est
                     * elle, le discriminant ayant déjà été contrôlé. */
                    copy_mem(c, "%rbp", d->disp, "%rbp",
                             sv->disp + charge_offset(g, du, last_same, (size_t)idx),
                             type_size(g, d->ty));
                    any = true;
                }
                for (size_t v = 0; v < du->nvars && nsame != 1; v++) {
                    if ((size_t)idx >= du->ncharges[v]) continue;
                    if (nsame && strcmp(du->charges[v][idx]->text, d->ty->text)) continue;
                    long off = charge_offset(g, du, v, (size_t)idx);
                    if (!any) first_off = off;
                    any = true;
                    char lnext[64];
                    ctx_label(c, lnext, sizeof lnext);
                    outf(c, "cmpb $%zu, %ld(%%rbp)", v, sv->disp);
                    outf(c, "jne %s", lnext);
                    copy_mem(c, "%rbp", d->disp, "%rbp", sv->disp + off,
                             type_size(g, d->ty));
                    outf(c, "jmp %s", lend);
                    outl(c, "%s:", lnext);
                }
                if (nsame == 1) {
                    /* déjà copié */
                } else if (any) {
                    copy_mem(c, "%rbp", d->disp, "%rbp", sv->disp + first_off,
                             type_size(g, d->ty));
                } else {
                    zero_area(c, d->disp, type_size(g, d->ty));
                }
                outl(c, "%s:", lend);
            }
        } else {
            ctx_fail(c, text);
        }
        free(seg);
        free(names);
    } else if (!strncmp(rhs, "get.index ", 10)) {
        char *seg = xstrdup(rhs + 10);
        char *colon = strstr(seg, " : ");
        if (colon) *colon = '\0';
        char **names = NULL;
        int n = parse_names_dyn(seg, &names);
        Val *d = ctx_val(c, lhs, text);
        Val *av = n == 2 ? ctx_val(c, names[0], text) : NULL;
        Val *iv = n == 2 ? ctx_val(c, names[1], text) : NULL;
        if (!d || !av || !iv) {
            ctx_fail(c, text);
        } else {
            /* Taille d'élément constante : le type du tableau est
             * connu à la compilation (0 = chemin générique). */
            long esz = (av->ty->kind == TK_ARRAY && av->ty->a) ? type_size(g, av->ty->a) : 0;
            emit_inline_arr_at(c, av->disp, iv->disp, l, col, esz);
            /* Résultat mort (descente de préparation d'une
             * affectation, scan_dead_gets) : le contrôle de bornes
             * ci-dessus reste émis — TOM-RUN-008 prime sur
             * l'évaluation de la valeur, comme en C11 — mais
             * l'élément n'est pas chargé. */
            if (!c->dead_get || !c->dead_get[c->pat_idx])
                copy_mem(c, "%rbp", d->disp, "%rax", 0, type_size(g, d->ty));
        }
        free(seg);
        free(names);
    } else if (!strncmp(rhs, "set.field ", 10)) {
        char **names = NULL;
        int n = parse_names_dyn(rhs + 10, &names);
        char *seg = xstrdup(rhs + 10);
        /* Forme : %slot, <idx>, %valeur */
        char *p1 = strchr(seg, ',');
        char *p2 = p1 ? strchr(p1 + 1, ',') : NULL;
        long idx = p1 ? strtol(p1 + 1, NULL, 10) : -1;
        (void)p2;
        Val *sv = n == 2 ? ctx_val(c, names[0], text) : NULL;
        Val *vv = n == 2 ? ctx_val(c, names[1], text) : NULL;
        if (!sv || !vv || idx < 0) {
            ctx_fail(c, text);
        } else if (sv->ty->kind == TK_USER) {
            UDecl *du = decl_of_type(g, sv->ty);
            if (!du || du->is_enum) {
                ctx_fail(c, text);
            } else if (du->is_extern_struct) {
                long off = field_offset(g, du->fields, (size_t)idx);
                outf(c, "movq %ld(%%rbp), %%rax", sv->disp);
                if (type_is_extern_struct(g, du->fields[idx])) {
                    long fsz = 0, fal = 1;
                    UDecl *fd = decl_of_type(g, du->fields[idx]);
                    layout_of(g, fd->fields, fd->nfields, &fsz, &fal);
                    outf(c, "movq %ld(%%rbp), %%rcx", vv->disp);
                    copy_mem(c, "%rax", off, "%rcx", 0, fsz);
                } else {
                    copy_mem(c, "%rax", off, "%rbp", vv->disp,
                             type_size(g, du->fields[idx]));
                }
            } else {
                long off = field_offset(g, du->fields, (size_t)idx);
                copy_mem(c, "%rbp", sv->disp + off, "%rbp", vv->disp,
                         type_size(g, du->fields[idx]));
            }
        } else {
            ctx_fail(c, text);
        }
        free(seg);
        free(names);
    } else if (!strncmp(rhs, "set.index ", 10)) {
        char **names = NULL;
        int n = parse_names_dyn(rhs + 10, &names);
        Val *sv = n == 3 ? ctx_val(c, names[0], text) : NULL;
        Val *iv = n == 3 ? ctx_val(c, names[1], text) : NULL;
        Val *vv = n == 3 ? ctx_val(c, names[2], text) : NULL;
        if (!sv || !iv || !vv) {
            ctx_fail(c, text);
        } else {
            long esz = (sv->ty->kind == TK_ARRAY && sv->ty->a) ? type_size(g, sv->ty->a) : 0;
            emit_inline_arr_detach(c, sv->disp);
            emit_inline_arr_at(c, sv->disp, iv->disp, l, col, esz);
            copy_mem(c, "%rax", 0, "%rbp", vv->disp, type_size(g, vv->ty));
        }
        free(names);
    } else if (!strncmp(rhs, "detach ", 7)) {
        char **names = NULL;
        int n = parse_names_dyn(rhs + 7, &names);
        Val *sv = n == 1 ? ctx_val(c, names[0], text) : NULL;
        if (!sv) ctx_fail(c, text);
        else {
            emit_inline_arr_detach(c, sv->disp);
        }
        free(names);
    } else {
        /* Arithmétique et comparaisons : « <op> … : A -> B ». */
        char op[16];
        size_t on = strcspn(rhs, " ");
        if (on >= sizeof op) { ctx_fail(c, text); free(line); return; }
        memcpy(op, rhs, on);
        op[on] = '\0';
        char *rest = rhs + on + 1;
        char *colon = strstr(rest, " : ");
        char *oplist = colon ? xstrndup(rest, (size_t)(colon - rest)) : xstrdup(rest);
        char **ops = NULL;
        int nops = parse_names_dyn(oplist, &ops);
        TType *ot = operand_type_of(g, rhs);
        TType *rt = result_type_of(g, rhs);
        static const struct {
            const char *op, *sym;
        } CHK[] = {{"iadd", "tom_add_i64"}, {"isub", "tom_sub_i64"}, {"imul", "tom_mul_i64"},
                   {"idiv", "tom_div_i64"}, {"imod", "tom_mod_i64"}, {"uadd", "tom_add_u64"},
                   {"usub", "tom_sub_u64"}, {"umul", "tom_mul_u64"}, {"udiv", "tom_div_u64"},
                   {"umod", "tom_mod_u64"}, {NULL, NULL}};
        const char *sym = NULL;
        for (int q = 0; CHK[q].op; q++)
            if (!strcmp(op, CHK[q].op)) sym = CHK[q].sym;
        if (sym && nops == 2 && rt) {
            emit_checked(c, sym, ops, 2, l, col, lhs, rt);
        } else if (!strcmp(op, "ineg") && nops == 1 && rt) {
            emit_checked(c, "tom_neg_i64", ops, 1, l, col, lhs, rt);
        } else if (op[strlen(op) - 1] == 'n' && op[0] != 'f' && nops >= 1 && rt &&
                   (ot ? ot : rt)->kind != TK_FLOAT) {
            /* Formes « n » : annotation « : T » sans flèche — le type
             * d'opérande est le type résultat (opérations homogènes) ;
             * operand_type_of rend NULL faute de « -> ». */
            emit_native_arith(c, op, ops, lhs, text);
        } else if ((!strcmp(op, "fadd") || !strcmp(op, "fsub") || !strcmp(op, "fmul") ||
                    !strcmp(op, "fdiv")) &&
                   nops == 2) {
            const char *insn = !strcmp(op, "fadd") ? "addsd" : !strcmp(op, "fsub") ? "subsd"
                               : !strcmp(op, "fmul") ? "mulsd" : "divsd";
            Val *a = ctx_val(c, ops[0], text);
            Val *b = ctx_val(c, ops[1], text);
            Val *d = ctx_val(c, lhs, text);
            if (!a || !b || !d) {
                ctx_fail(c, text);
            } else {
                outf(c, "movsd %ld(%%rbp), %%xmm0", a->disp);
                outf(c, "%s %ld(%%rbp), %%xmm0", insn, b->disp);
                outf(c, "movsd %%xmm0, %ld(%%rbp)", d->disp);
            }
        } else if (!strcmp(op, "fneg") && nops == 1) {
            Val *a = ctx_val(c, ops[0], text);
            Val *d = ctx_val(c, lhs, text);
            if (!a || !d) {
                ctx_fail(c, text);
            } else {
                outf(c, "movq %ld(%%rbp), %%rax", a->disp);
                outf(c, "btcq $63, %%rax");
                outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            }
        } else if (!strcmp(op, "not") && nops == 1) {
            Val *a = ctx_val(c, ops[0], text);
            Val *d = ctx_val(c, lhs, text);
            if (!a || !d) {
                ctx_fail(c, text);
            } else {
                outf(c, "movq %ld(%%rbp), %%rax", a->disp);
                outf(c, "xorq $1, %%rax");
                outf(c, "movq %%rax, %ld(%%rbp)", d->disp);
            }
        } else if (!strcmp(op, "cmp")) {
            /* « cmp <cop> %a, %b : T -> Bool » */
            char cop[8] = "";
            size_t cn = strcspn(rest, " ");
            if (cn >= sizeof cop) { ctx_fail(c, text); free(oplist); free(ops); free(line); return; }
            memcpy(cop, rest, cn);
            cop[cn] = '\0';
            char *p2 = rest + cn + 1;
            char *c2 = strstr(p2, " : ");
            if (!c2) { ctx_fail(c, text); free(oplist); free(ops); free(line); return; }
            char *ol = xstrndup(p2, (size_t)(c2 - p2));
            char **o2 = NULL;
            int n2 = parse_names_dyn(ol, &o2);
            if (n2 != 2 || !ot) ctx_fail(c, text);
            else emit_cmp(c, cop, o2, ot, lhs, text);
            free(ol);
            free(o2);
        } else if (!strcmp(op, "eq")) {
            if (nops != 2 || !ot) ctx_fail(c, text);
            else emit_eq(c, ops, ot, lhs, text);
        } else {
            ctx_fail(c, text);
        }
        free(oplist);
        free(ops);
    }
    free(line);
}

/* ------------------------------------------------------------------ */
/* Pré-passe d'une fonction IR : enregistre les valeurs dans l'ordre   */
/* de première rencontre (déterminisme) et borne la zone sortante.     */

static long prepass(Ctx *c, const TomIrFunc *tf, FuncInfo *fi) {
    Gen *g = c->g;
    for (size_t i = 0; i < fi->nparams; i++) ctx_reg(c, fi->pnames[i], fi->ptypes[i]);
    reg_sret_if_needed(c, fi->ret);
    ctx_reg(c, "%unit", type_named("Unit"));
    ctx_reg(c, "%scratchval", ty_int());
    if (g->regopt) ctx_reg(c, "$detach", ty_int());
    long maxout = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        for (size_t j = 0; j < tf->blocks[b].count; j++) {
            const char *text = tf->blocks[b].instrs[j].text;
            char *line = xstrdup(text);
            long l = 0, col = 0;
            strip_position(line, &l, &col);
            char *rhs = NULL;
            char *lhs = split_lhs(line, &rhs);
            if (lhs) {
                TType *t = result_type_of(g, rhs);
                if (!t) {
                    ctx_fail(c, text);
                    free(line);
                    return maxout;
                }
                ctx_reg(c, lhs, t);
                /* « get.field » sur un champ « extern struct » imbriqué :
                 * seule écriture dans la zone tampon non bornée par
                 * scratch_limit (8 octets au décalage 0, chemin
                 * translate_instr). Toute instruction dont le type
                 * résultat est une struct extern réserve ces 8 octets
                 * (sur-approximation sans danger). */
                if (type_is_extern_struct(g, t) && c->scratch_size < 8)
                    c->scratch_size = 8;
            }
            /* Borne de la zone sortante pour les appels. */
#ifdef TOM_NATWIN
            /* « check.contract » émet un appel à tom_rt_fail à cinq
             * arguments (le cinquième en slot pile) sans être de la
             * forme « call » : lui réserver la zone sortante. */
            if (!strncmp(rhs, "check.contract ", 15) && maxout < 64) maxout = 64;
#endif
            if (!strncmp(rhs, "call ", 5) || !strncmp(rhs, "call.closure ", 13)) {
                const char *lp = strchr(rhs, '(');
                const char *rp = lp ? match_paren(lp) : NULL;
                if (lp && rp) {
                    char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
                    char **args = NULL;
                    int nargs = argstr[0] ? parse_names_dyn(argstr, &args) : 0;
                    long bound = 256;
                    for (int i = 0; i < nargs; i++) {
                        Val *av = ctx_find(c, args[i]);
                        if (av) bound += 2 * align_up(type_size(g, av->ty), 8);
                    }
                    if (!strncmp(rhs, "call.closure ", 13)) {
                        /* + environnement */
                        bound += 16;
                    } else if (rhs[5] == '@') {
                        char *target = xstrndup(rhs + 6, (size_t)(lp - (rhs + 6)));
                        FuncInfo *fi2 = find_func(g, target);
                        if (fi2) bound += stack_bound(g, fi2->ptypes, (int)fi2->nparams);
                        free(target);
                    }
                    if (bound > maxout) maxout = bound;
                    /* Borne de la zone tampon : seuls les appels
                     * « extern » écrivent dans la zone tampon
                     * (conversions FFI à partir du décalage 256, cellules
                     * « out » 8 octets par argument avant — 256 +
                     * 16*nargs couvre les deux). Les appels TOM directs
                     * et indirects passent par do_call, qui n'y touche
                     * pas : ne pas leur réserver de zone. */
                    bool is_extern = false;
                    if (!strncmp(rhs, "call.closure ", 13)) {
                        is_extern = true; /* cible inconnue : conservateur */
                    } else if (rhs[5] == '@') {
                        char *target = xstrndup(rhs + 6, (size_t)(lp - (rhs + 6)));
                        is_extern = !find_func(g, target) && find_extern(g, target);
                        free(target);
                    }
                    if (is_extern) {
                        long need = 256 + 16L * nargs;
                        if (need > SCRATCH_MIN) need = SCRATCH_MIN;
                        if (need > c->scratch_size) c->scratch_size = need;
                    }
                    free(argstr);
                    free(args);
                }
            }
            free(line);
        }
    }
    return maxout;
}

/* Pré-passe « ret fusionné » : quand un définisseur qui laisse son
 * résultat dans %rax est immédiatement suivi de « ret %t » (même
 * bloc, %t sans aucune autre occurrence), emit_return saute le
 * rechargement depuis le slot — une instruction de moins par retour.
 * Défınisseurs certifiés (tous laissent le résultat dans %rax, chemin
 * chaud comme chemin froid) : arithmétique vérifiée add/sub/mul/div
 * (pas mod : résultat dans %rdx) et ineg, formes « n » natives hors
 * mod, appels directs vers une fonction TOM rendant un Int/UInt de
 * 8 octets (do_call/fetch_result). Exclus : loads (règle A déjà
 * optimale), constantes (const_props), flottants (xmm0), sret,
 * builtins et externs (queues d'émission variées), cmp et get.*.
 * Gardes : type de retour Int/UInt 8 octets non sret ; %t défini une
 * seule fois, deux occurrences (déf + ret), jamais cible de store ;
 * aucune marque de patron sur les deux instructions. */
static void scan_ret_fusion(Ctx *c, const TomIrFunc *tf, bool *ret_skip,
                            bool *ret_fuse_def,
                            const bool *pat_skip, const bool *copy_marks,
                            const bool *owned, const bool *ctor) {
    Gen *g = c->g;
    size_t ninstr = 0;
    for (size_t b = 0; b < tf->nblocks; b++) ninstr += tf->blocks[b].count;
    if (!ninstr) return;
    /* Type de retour : scalaire Int/UInt de 8 octets rendu dans %rax. */
    TType *rty = c->ret_ty;
    if (c->ret_sret || !rty) return;
    if (rty->kind != TK_INT && rty->kind != TK_UINT) return;
    if (type_size(g, rty) != 8) return;
    static const char *CHK_RAX[] = {
        "iadd", "isub", "imul", "idiv", "uadd", "usub", "umul", "udiv", NULL
    };
    size_t gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char lhs[128];
            const char *rhs = NULL;
            bool cand = line_def(line, lhs, sizeof lhs, &rhs) && j + 1 < blk->count;
            /* L'instruction suivante doit être exactement « ret %lhs ». */
            if (cand) {
                char *nl = xstrdup(blk->instrs[j + 1].text);
                strip_position(nl, &pl, &pc);
                char rname[128];
                size_t rn = 0;
                const char *p = nl + 4;
                if (strncmp(nl, "ret ", 4)) { free(nl); free(line); continue; }
                while (*p == ' ') p++;
                if (*p == '%') rname[rn++] = *p++;
                while ((isalnum((unsigned char)*p) || *p == '_') && rn + 1 < sizeof rname)
                    rname[rn++] = *p++;
                rname[rn] = '\0';
                while (*p == ' ') p++;
                bool isret = rn > 1 && *p == '\0' && !strcmp(rname, lhs);
                free(nl);
                if (!isret) cand = false;
            }
            /* Kind du définisseur : laisse-t-il le résultat dans %rax ? */
            bool rax_ok = false;
            if (cand && !strncmp(rhs, "call @", 6)) {
                const char *lp = strchr(rhs, '(');
                const char *rp = lp ? match_paren(lp) : NULL;
                if (lp && rp) {
                    char *target = xstrndup(rhs + 6, (size_t)(lp - (rhs + 6)));
                    char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
                    char **args = NULL;
                    int nargs = argstr[0] ? parse_names_dyn(argstr, &args) : 0;
                    FuncInfo *fi = find_func(g, target);
                    if (fi && strncmp(target, "builtin.", 8) &&
                        (int)fi->nparams == nargs &&
                        (fi->ret->kind == TK_INT || fi->ret->kind == TK_UINT) &&
                        type_size(g, fi->ret) == 8)
                        rax_ok = true;
                    for (int q = 0; q < nargs; q++) free(args[q]);
                    free(args);
                    free(argstr);
                    free(target);
                }
            } else if (cand) {
                /* Arithmétique : miroir exact du aiguillage de
                 * translate_instr. */
                char op[16];
                size_t on = strcspn(rhs, " ");
                if (on < sizeof op) {
                    memcpy(op, rhs, on);
                    op[on] = '\0';
                    const char *rest = rhs + on + 1;
                    const char *colon = strstr(rest, " : ");
                    char *oplist = colon ? xstrndup(rest, (size_t)(colon - rest))
                                         : xstrdup(rest);
                    char **ops = NULL;
                    int nops = parse_names_dyn(oplist, &ops);
                    TType *ot = operand_type_of(g, rhs);
                    TType *rt = result_type_of(g, rhs);
                    if (rt && (rt->kind == TK_INT || rt->kind == TK_UINT) &&
                        type_size(g, rt) == 8) {
                        bool is_chk = false;
                        for (int q = 0; CHK_RAX[q]; q++)
                            if (!strcmp(op, CHK_RAX[q])) is_chk = true;
                        if (is_chk && nops == 2) rax_ok = true;
                        else if (!strcmp(op, "ineg") && nops == 1) rax_ok = true;
                        else if (on > 0 && op[on - 1] == 'n' && op[0] != 'f' &&
                                 nops >= 1 && (ot ? ot : rt)->kind != TK_FLOAT) {
                            /* emit_native_arith : div dans %rax, mod dans
                             * %rdx (exclu), formes additives/mul dans %rax. */
                            if (strstr(op, "mod")) rax_ok = false;
                            else if (strstr(op, "div")) rax_ok = true;
                            else if (!strcmp(op, "iaddn") || !strcmp(op, "isubn") ||
                                     !strcmp(op, "imuln") || !strcmp(op, "uaddn") ||
                                     !strcmp(op, "usubn") || !strcmp(op, "umuln") ||
                                     !strcmp(op, "inegn"))
                                rax_ok = true;
                        }
                    }
                    for (int q = 0; q < nops; q++) free(ops[q]);
                    free(ops);
                    free(oplist);
                }
            }
            if (cand && !rax_ok) cand = false;
            /* Recensement de %t sur toute la fonction. */
            if (cand) {
                size_t nocc;
                long def_gidx;
                bool multi_def, store_target;
                census_name(tf, lhs, &nocc, &def_gidx, &multi_def, &store_target);
                if (nocc != 2 || def_gidx != (long)gi || multi_def || store_target)
                    cand = false;
            }
            if (cand && (!window_clean(pat_skip, owned, ctor, ninstr, gi, gi + 1) ||
                         copy_marks[gi] || copy_marks[gi + 1]))
                cand = false;
            if (cand) {
                ret_skip[gi + 1] = true;
                ret_fuse_def[gi] = true;
            }
            free(line);
        }
    }
}

/* Pré-passe « cbr fusionné » : quand une comparaison (« cmp <cop> » ou
 * « eq ») dont le résultat Bool n'a pour seule occurrence le « cbr »
 * qui suit immédiatement, la matérialisation du booléen (setcc,
 * movzbq, store) puis son test (cmpb $0) sont morts : les drapeaux du
 * cmpq suffisent — le cbr émet un saut conditionnel direct. Codes
 * cbr_cond : 1=jl 2=jle 3=jg 4=jge (signé), 5=jb 6=jbe 7=ja 8=jae
 * (non signé), 9=je (eq). Définitions certifiées (miroir de
 * l'aiguillage) : « cmp » avec cop lt/le/gt/ge, deux opérandes, type
 * opérande Int/UInt (emit_cmp, branche Int/UInt) ; « eq » deux
 * opérandes Int/UInt (emit_eq, branche scalaire). Exclus : flottants
 * (ucomisd + setnp), Byte/Bool/IOERR (autres branches), String et
 * types utilisateur (appels helpers). Gardes : résultat Bool, %t
 * nocc==2 défini une fois jamais cible de store, window_clean +
 * copy_marks. Les drapeaux sont préservés entre le cmpq et le saut :
 * les deux instructions sont adjacentes dans le même bloc et le
 * définisseur n'émet plus rien après le cmpq. */
static void scan_cbr_fusion(Ctx *c, const TomIrFunc *tf, int *cbr_cond,
                            bool *cbr_fuse_def,
                            const bool *pat_skip, const bool *copy_marks,
                            const bool *owned, const bool *ctor) {
    Gen *g = c->g;
    size_t ninstr = 0;
    for (size_t b = 0; b < tf->nblocks; b++) ninstr += tf->blocks[b].count;
    if (!ninstr) return;
    size_t gi = 0;
    for (size_t b = 0; b < tf->nblocks; b++) {
        const TomIrBlock *blk = &tf->blocks[b];
        for (size_t j = 0; j < blk->count; j++, gi++) {
            char *line = xstrdup(blk->instrs[j].text);
            long pl, pc;
            strip_position(line, &pl, &pc);
            char lhs[128];
            const char *rhs = NULL;
            bool cand = line_def(line, lhs, sizeof lhs, &rhs) && j + 1 < blk->count;
            int cond = 0;
            if (cand) {
                /* Opérateur et opérandes : miroir de translate_instr. */
                char op[16];
                size_t on = strcspn(rhs, " ");
                if (on >= sizeof op) cand = false;
                else {
                    memcpy(op, rhs, on);
                    op[on] = '\0';
                    const char *rest = rhs + on + 1;
                    const char *colon = strstr(rest, " : ");
                    TType *ot = operand_type_of(g, rhs);
                    /* Type résultat : lu dans l'annotation « -> T »
                     * (result_type_of a un cas spécial « cmp » qui
                     * rend Int — ne pas l'utiliser ici). */
                    TType *rt = NULL;
                    const char *arrow = strstr(rhs, " -> ");
                    if (arrow) {
                        bool ok = true;
                        rt = parse_type_str(arrow + 4, &ok);
                        if (!ok) rt = NULL;
                    }
                    bool types_ok = ot && rt && rt->kind == TK_BOOL &&
                                    (ot->kind == TK_INT || ot->kind == TK_UINT);
                    if (!types_ok) cand = false;
                    else if (!strcmp(op, "cmp")) {
                        /* « cmp <cop> %a, %b : T -> Bool » */
                        char cop[8] = "";
                        size_t cn = strcspn(rest, " ");
                        const char *p2 = rest + cn + 1;
                        const char *c2 = strstr(p2, " : ");
                        if (cn >= sizeof cop || !c2) cand = false;
                        else {
                            memcpy(cop, rest, cn);
                            cop[cn] = '\0';
                            char *ol = xstrndup(p2, (size_t)(c2 - p2));
                            char **o2 = NULL;
                            int n2 = parse_names_dyn(ol, &o2);
                            bool unsigned_ = ot->kind == TK_UINT;
                            if (n2 != 2) cand = false;
                            else if (!strcmp(cop, "lt")) cond = unsigned_ ? 5 : 1;
                            else if (!strcmp(cop, "le")) cond = unsigned_ ? 6 : 2;
                            else if (!strcmp(cop, "gt")) cond = unsigned_ ? 7 : 3;
                            else if (!strcmp(cop, "ge")) cond = unsigned_ ? 8 : 4;
                            else cand = false;
                            for (int q = 0; q < n2; q++) free(o2[q]);
                            free(o2);
                            free(ol);
                        }
                    } else if (!strcmp(op, "eq")) {
                        char *oplist = colon ? xstrndup(rest, (size_t)(colon - rest))
                                             : xstrdup(rest);
                        char **ops = NULL;
                        int nops = parse_names_dyn(oplist, &ops);
                        if (nops != 2) cand = false;
                        else cond = 9; /* je */
                        for (int q = 0; q < nops; q++) free(ops[q]);
                        free(ops);
                        free(oplist);
                    } else cand = false;
                }
            }
            /* L'instruction suivante doit être « cbr %lhs -> b1, b2 ». */
            if (cand && cond) {
                char *nl = xstrdup(blk->instrs[j + 1].text);
                strip_position(nl, &pl, &pc);
                char rname[128];
                size_t rn = 0;
                const char *p = nl + 4;
                if (strncmp(nl, "cbr ", 4)) cand = false;
                else {
                    while (*p == ' ') p++;
                    if (*p == '%') rname[rn++] = *p++;
                    while ((isalnum((unsigned char)*p) || *p == '_') && rn + 1 < sizeof rname)
                        rname[rn++] = *p++;
                    rname[rn] = '\0';
                    while (*p == ' ') p++;
                    if (rn <= 1 || strncmp(p, "->", 2) || strcmp(rname, lhs)) cand = false;
                }
                free(nl);
            }
            if (cand && cond) {
                size_t nocc;
                long def_gidx;
                bool multi_def, store_target;
                census_name(tf, lhs, &nocc, &def_gidx, &multi_def, &store_target);
                if (nocc != 2 || def_gidx != (long)gi || multi_def || store_target)
                    cand = false;
            }
            if (cand && cond &&
                (!window_clean(pat_skip, owned, ctor, ninstr, gi, gi + 1) ||
                 copy_marks[gi] || copy_marks[gi + 1]))
                cand = false;
            if (cand && cond) {
                cbr_cond[gi + 1] = cond;
                cbr_fuse_def[gi] = true;
            }
            free(line);
        }
    }
}

/* Traduction d'une fonction du module : prologue, réception des
 * paramètres (miroir de la classification d'appel), blocs étiquetés. */
/* Décrit une fonction émise à l'allocateur de registres. */
static TomRegFunc *ro_add(Gen *g, const char *name, size_t beg, size_t end, bool helper) {
    if (g->nrof == g->caprof) {
        g->caprof = g->caprof ? g->caprof * 2 : 64;
        g->ro_fn = realloc(g->ro_fn, g->caprof * sizeof *g->ro_fn);
        g->ro_helper = realloc(g->ro_helper, g->caprof * sizeof *g->ro_helper);
        if (!g->ro_fn || !g->ro_helper) exit(70);
    }
    TomRegFunc *r = &g->ro_fn[g->nrof];
    memset(r, 0, sizeof *r);
    r->name = xstrdup(name);
    r->beg = beg;
    r->end = end;
    g->ro_helper[g->nrof++] = helper;
    return r;
}

static void translate_func(Gen *g, const TomIrFunc *tf, int fnidx) {
    FuncInfo *fi = find_func(g, tf->name);
    if (!fi) { g->failed = true; return; }
    census_reset(); /* l'adresse d'une fonction libérée peut resservir */
    Ctx c;
    memset(&c, 0, sizeof c);
    c.g = g;
    c.out = &g->text;
    char lpref[40];
    snprintf(lpref, sizeof lpref, "f%d", fnidx);
    c.lpref = lpref;
    c.sret_idx = -1;
    c.ret_ty = fi->ret;
    c.ret_sret = ret_is_sret(g, fi->ret);
    long maxout = prepass(&c, tf, fi);
    /* Sans aucun usage de la zone tampon (pas d'appel extern, pas de
     * struct extern en type résultat), ne pas réserver les 1024 octets
     * forfaitaires : le cadre rétrécit d'autant — récursion profonde
     * (X026) et localité cache. Les contextes synthétisés (adaptateurs,
     * gen_cbin…) gardent la réserve forfaitaire : no_scratch y reste
     * faux. */
    c.no_scratch = c.scratch_size == 0;
    ctx_seal_frame(&c, maxout);
    houtl(&g->text, "");
    houtl(&g->text, "\t.globl %s", tf->name);
#ifdef TOM_NATWIN
    houtl(&g->text, "\t.def %s; .scl 2; .type 32; .endef", tf->name);
#else
    houtl(&g->text, "\t.type %s, @function", tf->name);
#endif
    size_t ro_beg = g->text.len;
    houtl(&g->text, "%s:", tf->name);
    ctx_prologue(&c);
    /* Pré-passe patron accumulateur : reconnaît « place =
     * array_push(place, e) » dans chaque bloc et marque les appels
     * owned et les instructions absorbées (indices globaux). */
    size_t ninstr = 0;
    for (size_t b = 0; b < tf->nblocks; b++) ninstr += tf->blocks[b].count;
    bool *pat_owned = calloc(ninstr ? ninstr : 1, sizeof *pat_owned);
    bool *pat_skip = calloc(ninstr ? ninstr : 1, sizeof *pat_skip);
    bool *pat_ctor = calloc(ninstr ? ninstr : 1, sizeof *pat_ctor);
    bool *copy_marks = calloc(ninstr ? ninstr : 1, sizeof *copy_marks);
    bool *read_skip = calloc(ninstr ? ninstr : 1, sizeof *read_skip);
    bool *const_skip = calloc(ninstr ? ninstr : 1, sizeof *const_skip);
    bool *ret_skip = calloc(ninstr ? ninstr : 1, sizeof *ret_skip);
    bool *ret_fuse_def = calloc(ninstr ? ninstr : 1, sizeof *ret_fuse_def);
    int *cbr_cond = calloc(ninstr ? ninstr : 1, sizeof *cbr_cond);
    bool *cbr_fuse_def = calloc(ninstr ? ninstr : 1, sizeof *cbr_fuse_def);
    bool *borrow_skip = calloc(ninstr ? ninstr : 1, sizeof *borrow_skip);
    bool *dead_get = calloc(ninstr ? ninstr : 1, sizeof *dead_get);
    if (!pat_owned || !pat_skip || !pat_ctor || !copy_marks || !read_skip || !const_skip ||
        !ret_skip || !ret_fuse_def || !cbr_cond || !cbr_fuse_def || !borrow_skip || !dead_get)
        exit(70);
    scan_ctor_patterns(g, tf, pat_ctor, pat_skip);
    scan_push_patterns(tf, pat_owned, pat_skip);
    scan_copy_patterns(&c, tf, pat_skip, copy_marks, pat_owned, pat_ctor);
    scan_read_patterns(tf, read_skip, pat_skip, copy_marks, pat_owned, pat_ctor);
    scan_const_props(&c, tf, const_skip, pat_skip, copy_marks, pat_owned, pat_ctor);
    for (size_t i = 0; i < ninstr; i++)
        if (read_skip[i] || const_skip[i]) pat_skip[i] = true;
    /* Ret fusionné : après toutes les autres pré-passes, pour voir
     * leurs marques (pat_skip inclut read_skip et const_skip). */
    scan_ret_fusion(&c, tf, ret_skip, ret_fuse_def, pat_skip, copy_marks,
                    pat_owned, pat_ctor);
    scan_cbr_fusion(&c, tf, cbr_cond, cbr_fuse_def, pat_skip, copy_marks,
                    pat_owned, pat_ctor);
    /* Règle E (emprunts) : après les autres pré-passes, marquée dans un
     * tableau dédié consulté seulement à l'émission. */
    scan_borrow_pairs(tf, borrow_skip);
    /* get.index morts : preuve purement textuelle, indépendante des
     * autres passes (aucune d'elles n'écrit dans dead_get). */
    scan_dead_gets(tf, dead_get);
    /* Spill des paramètres APRÈS les pré-passes : la règle C peut
     * rediriger le slot d'un paramètre vers celui de sa variable
     * locale, et le spill doit alors écrire dans le slot redirigé.
     * Les pré-passes n'émettent rien : l'ordre de sortie est inchangé. */
    spill_params(&c, fi->ret, fi->ptypes, fi->pnames, (int)fi->nparams);
    c.pat_owned = pat_owned;
    c.pat_skip = pat_skip;
    c.pat_ctor = pat_ctor;
    c.borrow_skip = borrow_skip;
    c.dead_get = dead_get;
    c.ret_skip = ret_skip;
    c.cbr_cond = cbr_cond;
    size_t gidx = 0;
    for (size_t b = 0; b < tf->nblocks && !g->failed; b++) {
        houtl(&g->text, ".L%s_%s:", lpref, tf->blocks[b].label);
        for (size_t j = 0; j < tf->blocks[b].count && !g->failed; j++) {
            c.pat_idx = gidx++;
            /* Fusions ret/cbr : pendant le définisseur certifié, les
             * émetteurs sautent le store mort du résultat ou la
             * matérialisation du booléen. */
            c.suppress_store = ret_fuse_def[c.pat_idx];
            c.defer_cmp = cbr_fuse_def[c.pat_idx];
            translate_instr(&c, tf->blocks[b].instrs[j].text);
            c.suppress_store = false;
            c.defer_cmp = false;
        }
    }
    free(pat_owned);
    free(pat_skip);
    free(pat_ctor);
    free(borrow_skip);
    free(dead_get);
    free(copy_marks);
    free(read_skip);
    free(const_skip);
    free(ret_skip);
    free(ret_fuse_def);
    free(cbr_cond);
    free(cbr_fuse_def);
    if (g->regopt && !g->failed) {
        TomRegFunc *r = ro_add(g, tf->name, ro_beg, g->text.len, false);
        r->framesize = c.framesize;
        r->outbytes = c.outbytes;
        r->nzones = (size_t)c.nvals;
        r->zones = calloc(r->nzones ? r->nzones : 1, sizeof *r->zones);
        if (!r->zones) exit(70);
        for (int i = 0; i < c.nvals; i++) {
            r->zones[i].disp = c.vals[i].disp;
            r->zones[i].size = type_size(g, c.vals[i].ty);
        }
#ifdef TOM_NATWIN
        /* Win64 : tout retour non flottant tient dans %rax (le
         * pointeur caché des retours par sret y est aussi rendu) ;
         * seul Float revient dans %xmm0. Le classifieur System V
         * donnerait 0 pour un agrégat de 8 octets contenant un
         * flottant, que Win64 rend pourtant dans %rax. */
        r->retregs = fi->ret->kind == TK_FLOAT ? 0 : 1;
#else
        int cls[2], n8 = c.ret_sret || fi->ret->kind == TK_UNIT ? 1 : classify(g, fi->ret, cls);
        r->retregs = c.ret_sret || fi->ret->kind == TK_UNIT ? 1 : 0;
        if (!r->retregs)
            for (int k = 0; k < n8; k++) if (cls[k] != CLS_SSE) r->retregs++;
#endif
    }
    for (int i = 0; i < c.nvals; i++) free(c.vals[i].name);
    free(c.vals);
    free(c.hidx);
    free(c.clo_names);
    free(c.clo_targets);
}

/* ------------------------------------------------------------------ */
/* Enveloppes d'export (FFI-G-06, OD-097) et adaptateurs d'entrée      */

/* Analyse une ligne « export def @nom = @interne(params) -> R ». */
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
    return parse_ffi_params(g, lp, rp, pts, modes, npts);
}

/* Génère (une fois par type de fonction) l'adaptateur d'entrée
 * « tom_cbin_<n> » : signature interne des fermetures (environnement
 * = pointeur de fonction C), appelle ce pointeur avec le prototype
 * FFI dérivé du type de la fonction. */
static int gen_cbin(Gen *g, TType *fnty) {
    for (size_t k = 0; k < g->ncbin; k++)
        if (!strcmp(g->cbin_texts[k], fnty->text)) return (int)k;
    int idx = (int)g->ncbin;
    if (g->ncbin == g->capcbin) {
        g->capcbin = g->capcbin ? g->capcbin * 2 : 8;
        g->cbin_texts = realloc(g->cbin_texts, g->capcbin * sizeof *g->cbin_texts);
        if (!g->cbin_texts) exit(70);
    }
    g->cbin_texts[g->ncbin++] = xstrdup(fnty->text);
    char sym[64];
    snprintf(sym, sizeof sym, "tom_cbin_%d", idx);
    SynFn s;
    syn_begin(&s, g);
    Ctx *c = &s.c;
    int n = (int)fnty->nparams;
    ctx_reg(c, "%env", ty_ptr());
    char (*pnames)[32] = calloc((size_t)(n > 0 ? n : 1), sizeof *pnames);
    if (!pnames) exit(70);
    for (int i = 0; i < n; i++) {
        snprintf(pnames[i], sizeof pnames[i], "%%a%d", i);
        ctx_reg(c, pnames[i], fnty->params[i]);
    }
    ctx_reg(c, "%res", fnty->ret);
    ctx_reg(c, "%cret", ty_ptr());
    reg_sret_if_needed(c, fnty->ret);
    c->ret_ty = fnty->ret;
    c->ret_sret = ret_is_sret(g, fnty->ret);
    ctx_seal_frame(c, 1024);
    houtl(&s.out, "%s:", sym);
    ctx_prologue(c);
    {
        int m = n + 1;
        TType **tys = calloc((size_t)m, sizeof *tys);
        char **names = calloc((size_t)m, sizeof *names);
        if (!tys || !names) exit(70);
        tys[0] = ty_ptr();
        names[0] = "%env";
        for (int i = 0; i < n; i++) {
            tys[i + 1] = fnty->params[i];
            names[i + 1] = pnames[i];
        }
        spill_params(c, fnty->ret, tys, names, m);
        free(tys);
        free(names);
    }
    /* Marshalling des arguments vers le prototype C dérivé, puis
     * appel indirect du pointeur « environnement ». */
    {
        int cap = 2 * n + 2;
        TType **ctys = calloc((size_t)cap, sizeof *ctys);
        Src *csrcs = calloc((size_t)cap, sizeof *csrcs);
        if (!ctys || !csrcs) exit(70);
        int nc = 0;
        long cursor = 256;
        for (int q = 0; q < n; q++) {
            TType *pt = fnty->params[q];
            Val *av = ctx_val(c, pnames[q], "cbin");
            if (!av) { free(ctys); free(csrcs); free(pnames); syn_end(&s, g); return idx; }
            if (pt->kind == TK_ARRAY) {
                long off = cursor;
                cursor += 16;
                outf(c, "movq %ld(%%rbp), %s", av->disp, H_ARG0);
                outf(c, "call tom_ffi_arr_data");
                outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off));
                outf(c, "movq %ld(%%rbp), %s", av->disp, H_ARG0);
                outf(c, "call tom_arr_len");
                outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off + 8));
                ctys[nc] = ty_ptr();
                csrcs[nc] = src_scratch(off);
                nc++;
                ctys[nc] = ty_int();
                csrcs[nc] = src_scratch(off + 8);
                nc++;
            } else if (pt->kind == TK_STRING) {
                long off = cursor;
                cursor += 16;
                outf(c, "movq %ld(%%rbp), %s", av->disp, H_ARG0);
                outf(c, "call tom_ffi_str_data");
                outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off));
                outf(c, "movq %ld(%%rbp), %s", av->disp, H_ARG0);
                outf(c, "call tom_b_byte_len");
                outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off + 8));
                ctys[nc] = ty_ptr();
                csrcs[nc] = src_scratch(off);
                nc++;
                ctys[nc] = ty_int();
                csrcs[nc] = src_scratch(off + 8);
                nc++;
            } else if (pt->kind == TK_OPTION && type_is_opaque(g, pt->a)) {
                long off = cursor;
                cursor += 8;
                char lskip[64];
                ctx_label(c, lskip, sizeof lskip);
                outf(c, "movq $0, %ld(%%rbp)", scratch_disp(c, off));
                outf(c, "cmpb $0, %ld(%%rbp)", av->disp);
                outf(c, "je %s", lskip);
                outf(c, "movq %ld(%%rbp), %%rax",
                     av->disp + option_payload_offset(g, pt));
                outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off));
                outl(c, "%s:", lskip);
                ctys[nc] = ty_ptr();
                csrcs[nc] = src_scratch(off);
                nc++;
            } else if (pt->kind == TK_FUNC) {
                /* Le pointeur d'adaptateur de la fermeture (premier
                 * mot), comme le texte du backend LLVM. */
                long off = cursor;
                cursor += 8;
                outf(c, "movq %ld(%%rbp), %%rax", av->disp);
                outf(c, "movq %%rax, %ld(%%rbp)", scratch_disp(c, off));
                ctys[nc] = ty_ptr();
                csrcs[nc] = src_scratch(off);
                nc++;
            } else {
                ctys[nc] = pt;
                csrcs[nc] = src_val(pnames[q], pt);
                nc++;
            }
        }
        Val *env = ctx_val(c, "%env", "cbin");
        if (!env) { free(ctys); free(csrcs); free(pnames); syn_end(&s, g); return idx; }
        outf(c, "movq %ld(%%rbp), %%rax", env->disp);
        if (fnty->ret->kind == TK_OPTION && type_is_opaque(g, fnty->ret->a)) {
            do_call(c, ty_ptr(), ctys, csrcs, nc, NULL, "%cret", "cbin");
            Val *cr = ctx_val(c, "%cret", "cbin");
            Val *res = ctx_val(c, "%res", "cbin");
            if (cr && res) {
                zero_area(c, res->disp, type_size(g, fnty->ret));
                outf(c, "movq %ld(%%rbp), %%rax", cr->disp);
                outf(c, "movq %%rax, %ld(%%rbp)",
                     res->disp + option_payload_offset(g, fnty->ret));
                outf(c, "cmpq $0, %%rax");
                outf(c, "setne %%al");
                outf(c, "movb %%al, %ld(%%rbp)", res->disp);
            }
        } else {
            do_call(c, fnty->ret, ctys, csrcs, nc, NULL, "%res", "cbin");
        }
        free(ctys);
        free(csrcs);
    }
    emit_return(c, "%res", "cbin");
    free(pnames);
    syn_end(&s, g);
    return idx;
}

/* Enveloppe d'export : signature C dérivée, conversions d'entrée,
 * appel de la fonction interne, répercussions « mut »/« out »,
 * retour dérivé (miroir de gen_ffi_adapters du backend LLVM). */
static void gen_export_wrapper(Gen *g, const char *line) {
    char *name = NULL, *internal = NULL;
    TType **pts = NULL, *rt = NULL;
    int *modes = NULL;
    size_t npts = 0;
    if (!parse_export_line(g, line, &name, &internal, &pts, &modes, &npts, &rt)) {
        g->failed = true;
        free(name);
        free(internal);
        return;
    }
    SynFn s;
    syn_begin(&s, g);
    Ctx *c = &s.c;
    /* Paramètres C dérivés et valeurs TOM reconstruites. */
    char (*pnames)[40] = calloc(npts ? npts * 2 : 1, sizeof *pnames);
    char (*vnames)[40] = calloc(npts ? npts : 1, sizeof *vnames);
    if (!pnames || !vnames) exit(70);
    int npc = 0; /* nombre de paramètres C */
    int *pmap = calloc(npts ? npts : 1, sizeof *pmap); /* param TOM → 1er param C */
    if (!pmap) exit(70);
    for (size_t q = 0; q < npts; q++) {
        pmap[q] = npc;
        TType *pt = pts[q];
        snprintf(vnames[q], sizeof vnames[q], "%%v%zu", q);
        if (modes[q] == FFI_OUT || pt->kind == TK_FUNC) {
            snprintf(pnames[npc], sizeof pnames[npc], "%%p%zu", q);
            ctx_reg(c, pnames[npc], ty_ptr());
            npc++;
        } else if (pt->kind == TK_ARRAY || pt->kind == TK_STRING) {
            snprintf(pnames[npc], sizeof pnames[npc], "%%p%zu", q);
            ctx_reg(c, pnames[npc], ty_ptr());
            npc++;
            snprintf(pnames[npc], sizeof pnames[npc], "%%p%zu_len", q);
            ctx_reg(c, pnames[npc], ty_int());
            npc++;
        } else {
            snprintf(pnames[npc], sizeof pnames[npc], "%%p%zu", q);
            ctx_reg(c, pnames[npc], pt);
            npc++;
        }
        ctx_reg(c, vnames[q], pt);
    }
    ctx_reg(c, "%res", rt);
    ctx_reg(c, "%cret", ty_ptr());
    ctx_reg(c, "%unit", type_named("Unit"));
    /* Le retour C : Unit → void (retour Unit interne), Option →
     * pointeur, sinon le type TOM tel quel. */
    TType *cret_ty = rt;
    if (rt->kind == TK_OPTION) cret_ty = ty_ptr();
    reg_sret_if_needed(c, cret_ty);
    c->ret_ty = cret_ty;
    c->ret_sret = ret_is_sret(g, cret_ty);
    ctx_seal_frame(c, 1024);
    houtl(&s.out, "");
    houtl(&s.out, "\t.globl %s", name);
#ifdef TOM_NATWIN
    houtl(&s.out, "\t.def %s; .scl 2; .type 32; .endef", name);
#else
    houtl(&s.out, "\t.type %s, @function", name);
#endif
    houtl(&s.out, "%s:", name);
    ctx_prologue(c);
    {
        TType **tys = calloc((size_t)(npc > 0 ? npc : 1), sizeof *tys);
        char **names = calloc((size_t)(npc > 0 ? npc : 1), sizeof *names);
        if (!tys || !names) exit(70);
        int k = 0;
        for (size_t q = 0; q < npts; q++) {
            TType *pt = pts[q];
            if (modes[q] == FFI_OUT || pt->kind == TK_FUNC) {
                tys[k] = ty_ptr();
                names[k] = pnames[k];
                k++;
            } else if (pt->kind == TK_ARRAY || pt->kind == TK_STRING) {
                tys[k] = ty_ptr();
                names[k] = pnames[k];
                k++;
                tys[k] = ty_int();
                names[k] = pnames[k];
                k++;
            } else {
                tys[k] = pt;
                names[k] = pnames[k];
                k++;
            }
        }
        spill_params(c, cret_ty, tys, names, npc);
        free(tys);
        free(names);
    }
    /* Conversions d'entrée. */
    for (size_t q = 0; q < npts; q++) {
        TType *pt = pts[q];
        int mode = modes[q];
        Val *v = ctx_val(c, vnames[q], "export");
        Val *p = ctx_val(c, pnames[pmap[q]], "export");
        if (!v || !p) { g->failed = true; syn_end(&s, g); return; }
        if (pt->kind == TK_FUNC && mode != FFI_OUT) {
            int ci = gen_cbin(g, pt);
            char csym[64];
            snprintf(csym, sizeof csym, "tom_cbin_%d", ci);
            outf(c, "leaq %s(%%rip), %%rax", csym);
            outf(c, "movq %%rax, %ld(%%rbp)", v->disp);
            outf(c, "movq %ld(%%rbp), %%rax", p->disp);
            outf(c, "movq %%rax, %ld(%%rbp)", v->disp + 8);
        } else if (mode == FFI_OUT && pt->kind == TK_OPTION) {
            outf(c, "movq %ld(%%rbp), %%rax", p->disp);
            outf(c, "movq (%%rax), %%rax");
            zero_area(c, v->disp, type_size(g, pt));
            outf(c, "movq %%rax, %ld(%%rbp)", v->disp + option_payload_offset(g, pt));
            outf(c, "cmpq $0, %%rax");
            outf(c, "setne %%al");
            outf(c, "movb %%al, %ld(%%rbp)", v->disp);
        } else if (mode == FFI_OUT && type_is_extern_struct(g, pt)) {
            /* Boîte fraîche si *p est NULL, puis retain (équilibre
             * la libération du paramètre par l'appelé). */
            long msz = 0, mal = 1;
            UDecl *du = decl_of_type(g, pt);
            layout_of(g, du->fields, du->nfields, &msz, &mal);
            char lcont[64];
            ctx_label(c, lcont, sizeof lcont);
            outf(c, "movq %ld(%%rbp), %%rax", p->disp);
            outf(c, "movq (%%rax), %%rax");
            outf(c, "movq %%rax, %ld(%%rbp)", v->disp);
            outf(c, "cmpq $0, %%rax");
            outf(c, "jne %s", lcont);
            outf(c, "movq $%ld, %s", msz, H_ARG0);
            outf(c, "call tom_ffi_alloc");
            outf(c, "movq %%rax, %ld(%%rbp)", v->disp);
            outl(c, "%s:", lcont);
            outf(c, "movq %ld(%%rbp), %s", v->disp, H_ARG0);
            outf(c, "call tom_ffi_retain");
        } else if (mode == FFI_OUT) {
            outf(c, "movq %ld(%%rbp), %%rax", p->disp);
            copy_mem(c, "%rbp", v->disp, "%rax", 0, type_size(g, pt));
        } else if (pt->kind == TK_ARRAY) {
            Val *plen = ctx_val(c, pnames[pmap[q] + 1], "export");
            Src ss[3] = {src_val(pnames[pmap[q]], ty_ptr()),
                         src_val(pnames[pmap[q] + 1], ty_int()), src_imm(0)};
            ss[2] = src_imm(type_size(g, pt->a));
            rt_call(c, "tom_ffi_arr_from", ss, 3, vnames[q]);
            if (mode == FFI_MUT) {
                Src rs[1] = {src_val(vnames[q], pt)};
                rt_call(c, "tom_arr_retain", rs, 1, "%unit");
            }
            (void)plen;
        } else if (pt->kind == TK_STRING) {
            Src ss[2] = {src_val(pnames[pmap[q]], ty_ptr()),
                         src_val(pnames[pmap[q] + 1], ty_int())};
            rt_call(c, "tom_ffi_str_from", ss, 2, vnames[q]);
            if (mode == FFI_MUT) {
                Src rs[1] = {src_val(vnames[q], pt)};
                rt_call(c, "tom_str_retain", rs, 1, "%unit");
            }
        } else if (pt->kind == TK_OPTION) {
            zero_area(c, v->disp, type_size(g, pt));
            outf(c, "movq %ld(%%rbp), %%rax", p->disp);
            outf(c, "movq %%rax, %ld(%%rbp)", v->disp + option_payload_offset(g, pt));
            outf(c, "cmpq $0, %%rax");
            outf(c, "setne %%al");
            outf(c, "movb %%al, %ld(%%rbp)", v->disp);
        } else if (type_is_extern_struct(g, pt) && mode != FFI_OWNED) {
            copy_val(c, vnames[q], pnames[pmap[q]], "export");
            Src rs[1] = {src_val(vnames[q], pt)};
            rt_call(c, "tom_ffi_retain", rs, 1, "%unit");
        } else {
            copy_val(c, vnames[q], pnames[pmap[q]], "export");
        }
    }
    /* Appel de la fonction interne. */
    {
        Src *srcs = calloc(npts ? npts : 1, sizeof *srcs);
        if (!srcs) exit(70);
        for (size_t q = 0; q < npts; q++) srcs[q] = src_val(vnames[q], pts[q]);
        do_call(c, rt, pts, srcs, (int)npts, internal, "%res", "export");
        free(srcs);
    }
    /* Répercussions « mut » / « out ». */
    for (size_t q = 0; q < npts; q++) {
        TType *pt = pts[q];
        int mode = modes[q];
        Val *v = ctx_val(c, vnames[q], "export");
        Val *p = ctx_val(c, pnames[pmap[q]], "export");
        if (!v || !p) { g->failed = true; syn_end(&s, g); return; }
        if (mode == FFI_OUT) {
            if (pt->kind == TK_OPTION) {
                outf(c, "movq %ld(%%rbp), %%rax", v->disp + option_payload_offset(g, pt));
                outf(c, "cmpb $0, %ld(%%rbp)", v->disp);
                char lz[64];
                ctx_label(c, lz, sizeof lz);
                outf(c, "jne %s", lz);
                outf(c, "xorl %%eax, %%eax");
                outl(c, "%s:", lz);
                outf(c, "movq %ld(%%rbp), %%rcx", p->disp);
                outf(c, "movq %%rax, (%%rcx)");
            } else {
                outf(c, "movq %ld(%%rbp), %%rcx", p->disp);
                copy_mem(c, "%rcx", 0, "%rbp", v->disp, type_size(g, pt));
            }
        } else if (mode == FFI_MUT && pt->kind == TK_ARRAY) {
            Val *plen = ctx_val(c, pnames[pmap[q] + 1], "export");
            if (!plen) { g->failed = true; syn_end(&s, g); return; }
            Src ss[1] = {src_val(vnames[q], pt)};
            rt_call(c, "tom_ffi_arr_data", ss, 1, "%cret");
            Val *cr = ctx_val(c, "%cret", "export");
            outf(c, "movq %ld(%%rbp), %s", p->disp, H_ARG0);
            outf(c, "movq %ld(%%rbp), %s", cr->disp, H_ARG1);
            outf(c, "movq %ld(%%rbp), %%rax", plen->disp);
            outf(c, "imulq $%ld, %%rax", type_size(g, pt->a));
            outf(c, "movq %%rax, %s", H_ARG2);
            outf(c, "call memcpy");
            Src rs[1] = {src_val(vnames[q], pt)};
            rt_call(c, "tom_arr_release", rs, 1, "%unit");
        } else if (mode == FFI_MUT && pt->kind == TK_STRING) {
            Src ss[1] = {src_val(vnames[q], pt)};
            rt_call(c, "tom_ffi_str_data", ss, 1, "%cret");
            Val *cr = ctx_val(c, "%cret", "export");
            Val *plen = ctx_val(c, pnames[pmap[q] + 1], "export");
            if (!cr || !plen) { g->failed = true; syn_end(&s, g); return; }
            outf(c, "movq %ld(%%rbp), %s", p->disp, H_ARG0);
            outf(c, "movq %ld(%%rbp), %s", cr->disp, H_ARG1);
            outf(c, "movq %ld(%%rbp), %s", plen->disp, H_ARG2);
            outf(c, "call memcpy");
            Src rs[1] = {src_val(vnames[q], pt)};
            rt_call(c, "tom_str_release", rs, 1, "%unit");
        }
    }
    /* Retour dérivé. */
    if (rt->kind == TK_OPTION) {
        Val *res = ctx_val(c, "%res", "export");
        outf(c, "movq %ld(%%rbp), %%rax", res->disp + option_payload_offset(g, rt));
        outf(c, "cmpb $0, %ld(%%rbp)", res->disp);
        char lz[64];
        ctx_label(c, lz, sizeof lz);
        outf(c, "jne %s", lz);
        outf(c, "xorl %%eax, %%eax");
        outl(c, "%s:", lz);
        outl(c, "\tleave");
        outl(c, "\tret");
    } else {
        emit_return(c, "%res", "export");
    }
    free(pnames);
    free(vnames);
    free(pmap);
    free(name);
    free(internal);
    syn_end(&s, g);
}

/* ------------------------------------------------------------------ */
/* Inlining de fonctions feuilles mono-bloc (v1)                       */
/*                                                                     */
/* Callee éligible : un seul bloc de 3–24 instructions, 1–4 paramètres */
/* et résultat scalaires Int/UInt, aucun appel, aucun branchement,     */
/* allocs scalaires uniquement, aucun store vers un paramètre, dernier */
/* instr « ret %t » avec %t non-paramètre, non exportée, non-entry, et */
/* exactement UN site d'appel dans tout le module. À ce site           */
/* « %lhs = call @f(%args…) : T », on épisse le corps renommé :        */
/* temporaires préfixés « %x<site>_ », params → args, opérande du ret  */
/* → %lhs (l'instr ret est supprimée : le contrôle coule vers           */
/* l'instruction suivante du caller). Les positions @ligne:col sont    */
/* préservées (diagnostics corrects). La callee reste émise (code mort */
/* inoffensif). v1 mono-bloc : les callees à branches necessiteront le */
/* renommage d'étiquettes (v2).                                        */

typedef struct { const char *from; const char *to; } RenamePair;

/* Remplace les jetons « %nom » du texte selon la table ; tous les autres
 * octets (positions, ponctuation) sont copiés tels quels. Rend une
 * chaîne allouée (le buyer la libère). */
static char *rename_tokens(const char *text, const RenamePair *map, size_t nmap) {
    Str out;
    str_init(&out);
    const char *p = text;
    while (*p) {
        if (*p == '%') {
            const char *q = p + 1;
            while (isalnum((unsigned char)*q) || *q == '_') q++;
            size_t len = (size_t)(q - p);
            const char *rep = NULL;
            for (size_t i = 0; i < nmap; i++)
                if (strlen(map[i].from) == len && !strncmp(map[i].from, p, len)) {
                    rep = map[i].to;
                    break;
                }
            if (rep) str_add(&out, rep);
            else str_addn(&out, p, len);
            p = q;
        } else {
            str_addn(&out, p, 1);
            p++;
        }
    }
    return out.buf;
}

static size_t count_call_sites(TomIrFunc **funcs, size_t nfuncs, const char *name) {
    char needle[300];
    snprintf(needle, sizeof needle, "call @%s(", name);
    size_t n = 0;
    for (size_t i = 0; i < nfuncs; i++) {
        TomIrFunc *f = funcs[i];
        for (size_t b = 0; b < f->nblocks; b++)
            for (size_t j = 0; j < f->blocks[b].count; j++)
                if (strstr(f->blocks[b].instrs[j].text, needle)) n++;
    }
    return n;
}

static bool leaf_eligible(Gen *g, const TomIrModule *m, size_t i,
                          char *retname, size_t retcap) {
    const TomIrFunc *f = &m->funcs[i];
    FuncInfo *fi = &g->funcs[i];
    if (strlen(f->name) > 200) return false;
    if (f->nblocks != 1) return false;
    const TomIrBlock *blk = &f->blocks[0];
    if (blk->count < 3 || blk->count > 24) return false;
    if (fi->nparams < 1 || fi->nparams > 4) return false;
    for (size_t k = 0; k < fi->nparams; k++)
        if (fi->ptypes[k]->kind != TK_INT && fi->ptypes[k]->kind != TK_UINT) return false;
    if (fi->ret->kind != TK_INT && fi->ret->kind != TK_UINT) return false;
    if (m->entry && !strcmp(f->name, m->entry)) return false;
    for (size_t e = 0; e < m->nexports; e++)
        if (strstr(m->exports[e], f->name)) return false;
    for (size_t j = 0; j < blk->count; j++) {
        const char *t = blk->instrs[j].text;
        if (strstr(t, "call ") || strstr(t, "cbr ") || strstr(t, "br ->") ||
            strstr(t, "unreachable") || strstr(t, "retain ") || strstr(t, "release ") ||
            strstr(t, "make."))
            return false;
        if (!strncmp(t, "store %a", 8)) return false; /* store vers un param */
        const char *al = strstr(t, " = alloc : ");
        if (al) {
            const char *ty = al + 11;
            if (strncmp(ty, "Int", 3) && strncmp(ty, "UInt", 4) && strncmp(ty, "Bool", 4))
                return false;
        }
    }
    /* dernier instr : « ret %nom » (position éventuelle ignorée) ;
     * l'opérande ne doit pas être un paramètre. */
    char *last = xstrdup(blk->instrs[blk->count - 1].text);
    long pl, pc;
    strip_position(last, &pl, &pc);
    bool ok = false;
    if (!strncmp(last, "ret ", 4) && last[4] == '%') {
        const char *p = last + 4;
        size_t n = 0;
        while ((isalnum((unsigned char)*p) || *p == '_' || *p == '%') && n + 1 < retcap)
            retname[n++] = *p++;
        retname[n] = '\0';
        while (*p == ' ') p++;
        ok = (*p == '\0') && n > 1;
        for (size_t k = 0; k < fi->nparams && ok; k++)
            if (!strcmp(retname, fi->pnames[k])) ok = false;
    }
    free(last);
    return ok;
}

/* Trouve l'unique site « %lhs = call @name(%args…) : T » dans les
 * fonctions effectives. Rend false si introuvable ou forme inattendue. */
static bool find_call_site(TomIrFunc **funcs, size_t nfuncs, const char *name,
                           size_t *fi_out, size_t *bi_out, size_t *ji_out,
                           char *lhs, size_t lhsz, char args[][128], int *nargs_out) {
    char needle[300];
    snprintf(needle, sizeof needle, " = call @%s(", name);
    for (size_t i = 0; i < nfuncs; i++) {
        TomIrFunc *f = funcs[i];
        for (size_t b = 0; b < f->nblocks; b++) {
            TomIrBlock *blk = &f->blocks[b];
            for (size_t j = 0; j < blk->count; j++) {
                const char *t = blk->instrs[j].text;
                const char *hit = strstr(t, needle);
                if (!hit) continue;
                /* lhs = texte avant « = call » (espaces finaux retirés) */
                size_t llen = (size_t)(hit - t);
                while (llen > 0 && t[llen - 1] == ' ') llen--;
                if (llen == 0 || llen >= lhsz || t[0] != '%') return false;
                memcpy(lhs, t, llen);
                lhs[llen] = '\0';
                const char *lp = hit + strlen(needle) - 1; /* sur « ( » */
                const char *rp = match_paren(lp);
                if (!rp) return false;
                char *argstr = xstrndup(lp + 1, (size_t)(rp - lp - 1));
                char **an = NULL;
                int na = argstr[0] ? parse_names_dyn(argstr, &an) : 0;
                free(argstr);
                if (na < 1 || na > 4) {
                    for (int q = 0; q < na; q++) free(an[q]);
                    free(an);
                    return false;
                }
                for (int q = 0; q < na; q++) {
                    if (strlen(an[q]) >= 128) { /* nom trop long : abandon */
                        for (int r = 0; r < na; r++) free(an[r]);
                        free(an);
                        return false;
                    }
                    strcpy(args[q], an[q]);
                    free(an[q]);
                }
                free(an);
                *fi_out = i; *bi_out = b; *ji_out = j;
                *nargs_out = na;
                return true;
            }
        }
    }
    return false;
}

static void free_func_copy(TomIrFunc *f) {
    if (!f) return;
    free(f->name);
    free(f->header);
    for (size_t b = 0; b < f->nblocks; b++) {
        free(f->blocks[b].label);
        for (size_t j = 0; j < f->blocks[b].count; j++) free(f->blocks[b].instrs[j].text);
        free(f->blocks[b].instrs);
    }
    free(f->blocks);
    free(f);
}

/* Copie profonde du caller avec le corps renommé de la callee épissé à
 * la place de l'instruction d'appel (ji) du bloc bi. */
static TomIrFunc *build_inlined_caller(TomIrFunc *caller, size_t bi, size_t ji,
                                       const TomIrFunc *callee, FuncInfo *cfi,
                                       const char *retname, const char *lhs,
                                       char args[][128], int nargs, int site) {
    const TomIrBlock *cblk = &callee->blocks[0];
    /* table de renommage */
    RenamePair map[256];
    size_t nmap = 0;
    char (*pref_names)[160] = calloc(256, sizeof *pref_names);
    size_t npref = 0;
    if (!pref_names) exit(70);
    char pref[32];
    snprintf(pref, sizeof pref, "%%x%d_", site);
    map[nmap].from = retname; map[nmap].to = lhs; nmap++;
    for (int k = 0; k < nargs; k++) {
        map[nmap].from = cfi->pnames[k];
        map[nmap].to = args[k];
        nmap++;
    }
    /* Substitution du triple paramètre « alloc %sK ; store %sK,%aJ ;
     * %tN = load %sK » : quand le slot %sK n'a que ces trois occurrences
     * dans le corps, il ne fait que copier l'argument — on supprime les
     * trois instructions et on renomme %tN directement vers l'argument de
     * l'appelant (args[J]), ce qui supprime la chaîne de copie paramètre
     * (store + copie du load + rechargement de l'opérande). Gardes :
     * %tN différent de retname (sinon le lhs de l'appel ne serait plus
     * défini) et absent de la table ; les callees éligibles n'ont que des
     * paramètres scalaires Int/UInt sans retain/release (leaf_eligible),
     * donc aucune discipline de compteur n'est en jeu. */
    bool drop[64] = {false};
    size_t ndrop = 0;
    for (size_t j = 0; j + 1 < cblk->count && j < 64; j++) {
        const char *t = cblk->instrs[j].text;
        if (strncmp(t, "store %", 7) != 0) continue;
        /* « store %sK, %src » : extrait les deux noms */
        const char *p = t + 7, *q = p;
        while (isalnum((unsigned char)*q) || *q == '_') q++;
        if (q == p || q[0] != ',' || q[1] != ' ') continue;
        const char *r = q + 2;
        if (r[0] != '%') continue;
        const char *s = r + 1;
        while (isalnum((unsigned char)*s) || *s == '_') s++;
        if (s == r + 1) continue;
        char slot[128], src[128];
        if ((size_t)(q - p) + 1 >= sizeof slot || (size_t)(s - r) >= sizeof src) continue;
        slot[0] = '%';
        memcpy(slot + 1, p, (size_t)(q - p));
        slot[q - p + 1] = '\0';
        memcpy(src, r, (size_t)(s - r));
        src[s - r] = '\0';
        /* la source doit être un paramètre de la callee */
        int J = -1;
        for (int k = 0; k < nargs; k++)
            if (!strcmp(src, cfi->pnames[k])) { J = k; break; }
        if (J < 0) continue;
        /* le slot ne doit avoir que 3 occurrences : alloc + store + load */
        size_t occ = 0;
        for (size_t u = 0; u < cblk->count; u++) {
            char **tk = NULL;
            size_t nt = ir_name_tokens(cblk->instrs[u].text, &tk);
            for (size_t z = 0; z < nt; z++) {
                if (!strcmp(tk[z], slot)) occ++;
                free(tk[z]);
            }
            free(tk);
        }
        if (occ != 3) continue;
        /* repère l'alloc et le load du slot */
        size_t ia = (size_t)-1, il = (size_t)-1;
        char lhsname[128] = "";
        size_t slen = strlen(slot);
        for (size_t u = 0; u + 1 < cblk->count; u++) {
            const char *w = cblk->instrs[u].text;
            if (!strncmp(w, slot, slen) && !strncmp(w + slen, " = alloc : ", 11))
                ia = u;
            const char *eq = strstr(w, " = load ");
            if (eq && w[0] == '%') {
                const char *ls = eq + 8;
                if (!strncmp(ls, slot, slen) &&
                    (ls[slen] == ' ' || ls[slen] == '\0')) {
                    size_t ll = (size_t)(eq - w);
                    if (ll > 0 && ll < sizeof lhsname) {
                        memcpy(lhsname, w, ll);
                        lhsname[ll] = '\0';
                        il = u;
                    }
                }
            }
        }
        if (ia == (size_t)-1 || il == (size_t)-1 || !lhsname[0]) continue;
        if (!strcmp(lhsname, retname)) continue; /* lhs de l'appel à préserver */
        bool known = false;
        for (size_t r2 = 0; r2 < nmap; r2++)
            if (!strcmp(map[r2].from, lhsname)) { known = true; break; }
        if (known || nmap >= 256) continue;
        map[nmap].from = xstrdup(lhsname);
        map[nmap].to = args[J];
        nmap++;
        if (!drop[ia]) { drop[ia] = true; ndrop++; }
        if (!drop[j]) { drop[j] = true; ndrop++; }
        if (!drop[il]) { drop[il] = true; ndrop++; }
    }
    /* autres noms du corps → préfixés (dédoublonnés contre toute la table) */
    for (size_t j = 0; j + 1 < cblk->count; j++) {
        char *tmp = xstrdup(cblk->instrs[j].text);
        char **tk = NULL;
        size_t nt = ir_name_tokens(tmp, &tk);
        for (size_t q = 0; q < nt; q++) {
            bool known = false;
            for (size_t r = 0; r < nmap; r++)
                if (!strcmp(map[r].from, tk[q])) { known = true; break; }
            if (!known && nmap < 256 && npref < 256) {
                snprintf(pref_names[npref], 160, "%s%s", pref, tk[q] + 1);
                map[nmap].from = xstrdup(tk[q]); /* copie : tk est libéré */
                map[nmap].to = pref_names[npref];
                nmap++;
                npref++;
            }
            free(tk[q]);
        }
        free(tk);
        free(tmp);
    }
    /* copie profonde + épissure */
    TomIrFunc *out = calloc(1, sizeof *out);
    if (!out) exit(70);
    out->name = xstrdup(caller->name);
    out->header = xstrdup(caller->header);
    out->nblocks = out->capblocks = caller->nblocks;
    out->blocks = calloc(out->nblocks, sizeof *out->blocks);
    if (!out->blocks) exit(70);
    for (size_t b = 0; b < caller->nblocks; b++) {
        TomIrBlock *ob = &out->blocks[b];
        const TomIrBlock *cb = &caller->blocks[b];
        ob->label = xstrdup(cb->label);
        if (b != bi) {
            ob->count = ob->cap = cb->count;
            ob->instrs = calloc(cb->count ? cb->count : 1, sizeof *ob->instrs);
            if (!ob->instrs) exit(70);
            for (size_t j = 0; j < cb->count; j++)
                ob->instrs[j].text = xstrdup(cb->instrs[j].text);
        } else {
            size_t nnew = cb->count - 1 + (cblk->count - 1) - ndrop;
            ob->count = ob->cap = nnew;
            ob->instrs = calloc(nnew ? nnew : 1, sizeof *ob->instrs);
            if (!ob->instrs) exit(70);
            size_t w = 0;
            for (size_t j = 0; j < ji; j++)
                ob->instrs[w++].text = xstrdup(cb->instrs[j].text);
            for (size_t k = 0; k + 1 < cblk->count; k++) {
                if (k < 64 && drop[k]) continue;
                ob->instrs[w++].text = rename_tokens(cblk->instrs[k].text, map, nmap);
            }
            for (size_t j = ji + 1; j < cb->count; j++)
                ob->instrs[w++].text = xstrdup(cb->instrs[j].text);
        }
    }
    /* libère les « from » alloués (map[0]=retname et map[1..nargs]=pnames
     * pointent vers des chaînes du buyer, non allouées ici) */
    for (size_t r = 1 + (size_t)nargs; r < nmap; r++) free((void *)map[r].from);
    free(pref_names);
    return out;
}

/* Passe d'inlining : rend le tableau des fonctions effectives à traduisre
 * (pointeurs originaux ou copies modifiées, à libérer par free_func_copy). */
static TomIrFunc **inline_leaf_pass(Gen *g, const TomIrModule *m) {
    size_t n = m->nfuncs;
    TomIrFunc **eff = malloc((n ? n : 1) * sizeof *eff);
    if (!eff) exit(70);
    for (size_t i = 0; i < n; i++) eff[i] = &m->funcs[i];
    int site = 0;
    for (size_t i = 0; i < n; i++) {
        char retname[128];
        if (!leaf_eligible(g, m, i, retname, sizeof retname)) continue;
        if (count_call_sites(eff, n, m->funcs[i].name) != 1) continue;
        size_t fi, bi, ji;
        char lhs[128];
        char args[4][128];
        int nargs = 0;
        if (!find_call_site(eff, n, m->funcs[i].name, &fi, &bi, &ji,
                            lhs, sizeof lhs, args, &nargs))
            continue;
        if (fi == i) continue; /* récursion (garde) */
        if (nargs != (int)g->funcs[i].nparams) continue;
        TomIrFunc *mod = build_inlined_caller(eff[fi], bi, ji, &m->funcs[i],
                                              &g->funcs[i], retname, lhs,
                                              args, nargs, site);
        if (!mod) continue;
        if (eff[fi] != &m->funcs[fi]) free_func_copy(eff[fi]);
        eff[fi] = mod;
        site++;
    }
    return eff;
}

/* ------------------------------------------------------------------ */
/* Point d'entrée du backend                                           */

/* Fonctions puis aides dans un seul texte, passé à regopt.c. */
static void write_optimized(Gen *g, FILE *out) {
    size_t tl = g->text.len;
    str_addn(&g->text, g->helpers.buf, g->helpers.len);
    TomRegFunc *fs = calloc(g->nrof ? g->nrof : 1, sizeof *fs);
    if (!fs) exit(70);
    size_t n = 0;
    for (size_t i = 0; i < g->nrof; i++) if (!g->ro_helper[i]) fs[n++] = g->ro_fn[i];
    for (size_t i = 0; i < g->nrof; i++)
        if (g->ro_helper[i]) {
            fs[n] = g->ro_fn[i];
            fs[n].beg += tl;
            fs[n++].end += tl;
        }
    char *txt = tom_regopt(g->text.buf, g->text.len, fs, n);
    fputs(txt, out);
    free(txt);
    for (size_t i = 0; i < g->nrof; i++) {
        free((char *)g->ro_fn[i].name);
        free(g->ro_fn[i].zones);
    }
    free(fs);
    free(g->ro_fn);
    free(g->ro_helper);
}

bool tom_nativegen(FILE *out, const TomIrModule *m, const char *source_path, int main_line,
                   int main_col) {
    Gen g;
    memset(&g, 0, sizeof g);
    g.m = m;
    /* TOM_NATIF_DIRECT=1 : assembleur direct, sans allocation de
     * registres (comparaison et mise au point). */
    g.regopt = getenv("TOM_NATIF_DIRECT") == NULL;
    str_init(&g.rodata);
    str_init(&g.text);
    str_init(&g.helpers);
    g.decls = calloc(m->ntypes ? m->ntypes : 1, sizeof *g.decls);
    if (!g.decls) exit(70);
    for (size_t i = 0; i < m->ntypes; i++) parse_decl(&g, &m->types[i]);
    g.ndecls = m->ntypes;
    g.funcs = calloc(m->nfuncs ? m->nfuncs : 1, sizeof *g.funcs);
    if (!g.funcs) exit(70);
    g.nfuncs = m->nfuncs;
    for (size_t i = 0; i < m->nfuncs; i++) parse_header(&g, &m->funcs[i], &g.funcs[i]);
    parse_externs(&g);
    /* Inlining des feuilles mono-bloc : traduit les copies modifiées. */
    TomIrFunc **eff = inline_leaf_pass(&g, m);
    for (size_t i = 0; i < m->nfuncs && !g.failed; i++)
        translate_func(&g, eff[i], (int)i);
    for (size_t i = 0; i < m->nfuncs; i++)
        if (eff[i] != &m->funcs[i]) free_func_copy(eff[i]);
    free(eff);
    for (size_t e = 0; e < m->nexports && !g.failed; e++) gen_export_wrapper(&g, m->exports[e]);
    if (!g.failed && !m->entry) g.failed = true;
    if (!g.failed) {
        /* main C : initialisation du runtime, appel de l'entrée TOM,
         * code de sortie selon le résultat (miroir du backend LLVM ;
         * argc/argv de main sont transmis tels quels dans %edi/%rsi). */
        char plabel[64];
        rodata_bytes(&g, (const unsigned char *)source_path, strlen(source_path), true,
                     plabel, sizeof plabel);
#ifdef TOM_NATWIN
        /* main C Win64 : le CRT remet argc dans %ecx, argv dans %rdx
         * (et envp dans %r8). tom_rt_init(argc, argv, file) reçoit
         * donc argc/argv déjà en place (rcx/rdx) ; file passe en r8.
         * L'ombre de 32 octets est réservée par le subq du prologue
         * (entrée rsp≡8 mod 16, push rbp → 0, subq 32 → 0 : aligné
         * pour les appels). tom_rt_exit_code(v, l, c) : rcx, edx, r8d. */
        str_add(&g.text, "\n\t.globl main\n\t.def main; .scl 2; .type 32; .endef\nmain:\n");
        str_add(&g.text, "\tpushq %rbp\n\tmovq %rsp, %rbp\n\tsubq $32, %rsp\n");
        str_addf(&g.text, "\tleaq %s(%%rip), %%r8\n", plabel);
        str_add(&g.text, "\tcall tom_rt_init\n");
        str_addf(&g.text, "\tcall %s\n", m->entry);
        str_add(&g.text, "\tmovq %rax, %rcx\n");
        str_addf(&g.text, "\tmovl $%d, %%edx\n\tmovl $%d, %%r8d\n", main_line, main_col);
        str_add(&g.text, "\tcall tom_rt_exit_code\n\tleave\n\tret\n");
#else
        str_add(&g.text, "\n\t.globl main\n\t.type main, @function\nmain:\n");
        str_add(&g.text, "\tpushq %rbp\n\tmovq %rsp, %rbp\n");
        str_addf(&g.text, "\tleaq %s(%%rip), %%rdx\n", plabel);
        str_add(&g.text, "\tcall tom_rt_init\n");
        str_addf(&g.text, "\tcall %s\n", m->entry);
        str_add(&g.text, "\tmovq %rax, %rdi\n");
        str_addf(&g.text, "\tmovl $%d, %%esi\n\tmovl $%d, %%edx\n", main_line, main_col);
        str_add(&g.text, "\tcall tom_rt_exit_code\n\tleave\n\tret\n");
#endif
    }
    if (!g.failed) {
        const char *base = strrchr(source_path, '/');
        base = base ? base + 1 : source_path;
        fprintf(out,
                "# TOM — assembleur x86-64 produit par le backend natif "
                "(TOM 2.0, \xc3\xa9tape 2)\n# source : %s\n\n\t.text\n",
                base);
        if (g.regopt) write_optimized(&g, out);
        else {
            fwrite(g.text.buf, 1, g.text.len, out);
            fwrite(g.helpers.buf, 1, g.helpers.len, out);
        }
#ifdef TOM_NATWIN
        fprintf(out, "\n\t.section .rdata,\"dr\"\n");
#else
        fprintf(out, "\n\t.section .rodata\n");
#endif
        fprintf(out, ".Lcode011:\n\t.byte 84, 79, 77, 45, 82, 85, 78, 45, 48, 49, 49, 0\n");
        fprintf(out, ".Lpcts:\n\t.byte 37, 115, 0\n");
        fwrite(g.rodata.buf, 1, g.rodata.len, out);
#ifndef TOM_NATWIN
        fprintf(out, "\n\t.section .note.GNU-stack,\"\",@progbits\n");
#endif
    }
    if (g.failed && getenv("TOM_NATIVEGEN_DEBUG") && g.dbg_line)
        fprintf(stderr, "[nativegen] \xc3\xa9" "chec sur : %s\n", g.dbg_line);
    free(g.decls);
    free(g.funcs);
    free(g.exts);
    census_reset();
    str_free(&g.rodata);
    str_free(&g.text);
    str_free(&g.helpers);
    return !g.failed;
}
