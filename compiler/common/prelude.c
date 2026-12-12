#include "prelude.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Table des types internés                                            */
/* Égalité par identifiant (== sur TomType). Un type USER est identifié
 * par le nom de sa déclaration (unique dans le fichier, OD-045) et ses
 * arguments de type ; un TYPE_PARAM par son indice dans sa déclaration.
 * La table est globale au processus (tomc traite un fichier par
 * processus) ; les noms de déclarations utilisateur y sont recopiés. */

typedef struct {
    TomTypeKind kind;
    TomType a, b;              /* OPTION / RESULT / ARRAY (a = argument unique) ;
                                  FUNC : a = type de retour */
    const char *uname;         /* USER : nom de la déclaration (copie possédée) */
    uint32_t uname_len;
    const char *modname;       /* USER : module d'origine (copie possédée),
                                  NULL si aucun (0.5, OD-070) */
    uint32_t modname_len;
    TomType *args;             /* USER : arguments de type (copie possédée) ;
                                  FUNC : paramètres, dans l'ordre (copie possédée) */
    size_t nargs;
    uint32_t tp;               /* TYPE_PARAM : indice du paramètre */
    TomCtxId ctx;              /* ZETA : signature de contexte internée */
    uint32_t eff;              /* ZETA : masque d'effets (TOM_EFF_*) */
    char *name;                /* nom TOM, ex. « Array[Int] », « Pile[Int] », « T » */
    char *mangle;              /* nom C, ex. « arr__int », « user__pile__int », « tp0 » */
} TypeEntry;

static TypeEntry *types;
static size_t ntypes, captypes;

static char *dup(const char *s) {
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (!d) exit(70);
    memcpy(d, s, n);
    return d;
}

static char *dupn(const char *s, size_t n) {
    char *d = malloc(n + 1);
    if (!d) exit(70);
    memcpy(d, s, n);
    d[n] = '\0';
    return d;
}

static void init_types(void) {
    if (types) return;
    static const char *const names[TOM_TY__BASE_COUNT] = {
        "<erreur>", "Int", "UInt", "Float", "Bool", "String", "Unit", "IoError", "ParseError", "Byte",
        "CString"};
    static const char *const mangles[TOM_TY__BASE_COUNT] = {
        "err", "int", "uint", "float", "bool", "str", "unit", "ioerror", "parseerror", "byte",
        "cstr"};
    captypes = 64;
    types = calloc(captypes, sizeof *types);
    if (!types) exit(70);
    for (size_t i = 0; i < TOM_TY__BASE_COUNT; i++) {
        types[i].kind = TOM_TYK_BASE;
        types[i].name = dup(names[i]);
        types[i].mangle = dup(mangles[i]);
    }
    ntypes = TOM_TY__BASE_COUNT;
}

static bool args_equal(const TomType *x, const TomType *y, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (x[i] != y[i]) return false;
    return true;
}

/* Internement général. Pour USER, uname/args (et le module, OD-070) sont
 * recopiés ; pour FUNC, les paramètres sont recopiés dans args et le type
 * de retour est dans a ; pour les autres kinds ils sont ignorés (NULL/0).
 * Un module NULL ou de longueur 0 vaut « aucun module ». */
static TomType intern_full(TomTypeKind kind, TomType a, TomType b, const char *uname,
                           uint32_t uname_len, const TomType *args, size_t nargs, uint32_t tp,
                           const char *mod, uint32_t modlen) {
    if (!mod) modlen = 0;
    init_types();
    for (size_t i = TOM_TY__BASE_COUNT; i < ntypes; i++) {
        TypeEntry *e = &types[i];
        if (e->kind != kind) continue;
        if (kind == TOM_TYK_USER) {
            if (e->uname_len == uname_len && memcmp(e->uname, uname, uname_len) == 0 &&
                e->modname_len == modlen &&
                (modlen == 0 || memcmp(e->modname, mod, modlen) == 0) &&
                e->nargs == nargs && args_equal(e->args, args, nargs))
                return (TomType)i;
        } else if (kind == TOM_TYK_TYPE_PARAM) {
            if (e->tp == tp) return (TomType)i;
        } else if (kind == TOM_TYK_FUNC) {
            if (e->a == a && e->nargs == nargs && args_equal(e->args, args, nargs))
                return (TomType)i;
        } else if (e->a == a && e->b == b) {
            return (TomType)i;
        }
    }
    if (ntypes == captypes) {
        captypes *= 2;
        TypeEntry *nt = realloc(types, captypes * sizeof *nt);
        if (!nt) exit(70);
        types = nt;
    }
    TypeEntry *e = &types[ntypes];
    memset(e, 0, sizeof *e);
    e->kind = kind;
    e->a = a;
    e->b = b;
    e->tp = tp;
    /* Nom et mangle : on dimensionne largement (noms d'arguments inclus). */
    size_t n = 32;
    if (kind == TOM_TYK_USER) {
        e->uname = dupn(uname, uname_len);
        e->uname_len = uname_len;
        if (modlen) {
            e->modname = dupn(mod, modlen);
            e->modname_len = modlen;
        }
        if (nargs) {
            e->args = malloc(nargs * sizeof *e->args);
            if (!e->args) exit(70);
            memcpy(e->args, args, nargs * sizeof *e->args);
            e->nargs = nargs;
        }
        for (size_t i = 0; i < nargs; i++)
            n += strlen(types[args[i]].name) + strlen(types[args[i]].mangle) + 4;
        n += uname_len + modlen + 12;
    } else if (kind == TOM_TYK_FUNC) {
        if (nargs) {
            e->args = malloc(nargs * sizeof *e->args);
            if (!e->args) exit(70);
            memcpy(e->args, args, nargs * sizeof *e->args);
            e->nargs = nargs;
        }
        for (size_t i = 0; i < nargs; i++)
            n += strlen(types[args[i]].name) + strlen(types[args[i]].mangle) + 4;
        n += strlen(types[a].name) + strlen(types[a].mangle) + 16;
    } else {
        n += strlen(types[a].name) + strlen(types[b].name) + strlen(types[a].mangle) +
             strlen(types[b].mangle) + 32;
    }
    e->name = malloc(n);
    e->mangle = malloc(n);
    if (!e->name || !e->mangle) exit(70);
    switch (kind) {
    case TOM_TYK_OPTION:
        snprintf(e->name, n, "Option[%s]", types[a].name);
        snprintf(e->mangle, n, "opt__%s", types[a].mangle);
        break;
    case TOM_TYK_RESULT:
        snprintf(e->name, n, "Result[%s, %s]", types[a].name, types[b].name);
        snprintf(e->mangle, n, "res__%s__%s", types[a].mangle, types[b].mangle);
        break;
    case TOM_TYK_ARRAY:
        snprintf(e->name, n, "Array[%s]", types[a].name);
        snprintf(e->mangle, n, "arr__%s", types[a].mangle);
        break;
    case TOM_TYK_USER: {
        size_t k = 0;
        /* Nom : « Pile[Int, String] » ou « Point ». */
        int w = snprintf(e->name + k, n - k, "%.*s", (int)uname_len, uname);
        if (w > 0) k += (size_t)w;
        if (nargs) {
            w = snprintf(e->name + k, n - k, "[");
            if (w > 0) k += (size_t)w;
            for (size_t i = 0; i < nargs; i++) {
                w = snprintf(e->name + k, n - k, "%s%s", i ? ", " : "", types[args[i]].name);
                if (w > 0) k += (size_t)w;
            }
            w = snprintf(e->name + k, n - k, "]");
            if (w > 0) k += (size_t)w;
        }
        /* Mangle : « user__pile__int__string » ou « user__point » ; avec
         * module (OD-070) : « user__std_text__point » — le module est
         * assaini (minuscules, tout caractère hors [a-z0-9] devient '_').
         * Le nom affiché (e->name, ci-dessus) ne porte jamais le module. */
        k = 0;
        w = snprintf(e->mangle, n, "user__");
        if (w > 0) k += (size_t)w;
        if (e->modname) {
            for (uint32_t i = 0; i < e->modname_len && k + 1 < n; i++) {
                char ch = e->modname[i];
                if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
                else if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))) ch = '_';
                e->mangle[k++] = ch;
            }
            e->mangle[k] = '\0';
            w = snprintf(e->mangle + k, n - k, "__");
            if (w > 0) k += (size_t)w;
        }
        size_t name_off = k; /* début du nom de la déclaration dans le mangle */
        w = snprintf(e->mangle + k, n - k, "%.*s", (int)uname_len, uname);
        if (w > 0) k += (size_t)w;
        for (size_t i = 0; i < nargs; i++) {
            /* Minuscules : les noms TOM sont capitalisés, le mangle C les
             * met en minuscules pour rester homogène avec opt__/res__. */
            const char *m = types[args[i]].mangle;
            w = snprintf(e->mangle + k, n - k, "__%s", m);
            if (w > 0) k += (size_t)w;
        }
        /* Le nom de la déclaration dans le mangle : minuscules. */
        for (char *p = e->mangle + name_off;
             *p && p < e->mangle + name_off + (ptrdiff_t)uname_len; p++)
            if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
        break;
    }
    case TOM_TYK_FUNC: {
        size_t k = 0;
        /* Nom : « fn(Int, Bool) -> String », « fn() -> Int ». */
        int w = snprintf(e->name, n, "fn(");
        if (w > 0) k += (size_t)w;
        for (size_t i = 0; i < nargs; i++) {
            w = snprintf(e->name + k, n - k, "%s%s", i ? ", " : "", types[args[i]].name);
            if (w > 0) k += (size_t)w;
        }
        w = snprintf(e->name + k, n - k, ") -> %s", types[a].name);
        if (w > 0) k += (size_t)w;
        /* Mangle : « fn__int__bool__ret_str », « fn__ret_int ». */
        k = 0;
        w = snprintf(e->mangle, n, "fn");
        if (w > 0) k += (size_t)w;
        for (size_t i = 0; i < nargs; i++) {
            w = snprintf(e->mangle + k, n - k, "__%s", types[args[i]].mangle);
            if (w > 0) k += (size_t)w;
        }
        w = snprintf(e->mangle + k, n - k, "__ret_%s", types[a].mangle);
        if (w > 0) k += (size_t)w;
        break;
    }
    case TOM_TYK_TYPE_PARAM: {
        /* Le nom affiché est celui du paramètre ; le mangle ne retient
         * que l'indice (tp0, tp1, …) : après substitution, un paramètre
         * abstrait ne subsiste jamais dans le C émis. */
        char tmp[32];
        snprintf(tmp, sizeof tmp, "T%u", tp);
        snprintf(e->name, n, "%s", uname ? uname : tmp);
        snprintf(e->mangle, n, "tp%u", tp);
        break;
    }
    default:
        snprintf(e->name, n, "?");
        snprintf(e->mangle, n, "err");
        break;
    }
    return (TomType)ntypes++;
}

static TomType intern(TomTypeKind kind, TomType a, TomType b) {
    return intern_full(kind, a, b, NULL, 0, NULL, 0, 0, NULL, 0);
}

/* ------------------------------------------------------------------ */
/* ZÊTA : signatures de contexte internées (spec/zeta.md §2.1, §6)     */

typedef struct {
    char *name; /* copie possédée */
    uint32_t name_len;
    TomType type;
} CtxRes;

typedef struct {
    CtxRes *items; /* triés par nom */
    size_t count;
} CtxSig;

static CtxSig *ctxs; /* ctxs[0] = signature vide */
static size_t nctxs, capctxs;

static void ctx_init(void) {
    if (ctxs) return;
    capctxs = 16;
    ctxs = calloc(capctxs, sizeof *ctxs);
    if (!ctxs) exit(70);
    nctxs = 1; /* l'identifiant 0 est la signature vide */
}

static int ctx_res_cmp(const void *x, const void *y) {
    const CtxRes *a = x, *b = y;
    uint32_t n = a->name_len < b->name_len ? a->name_len : b->name_len;
    int c = memcmp(a->name, b->name, n);
    if (c) return c;
    return a->name_len < b->name_len ? -1 : a->name_len > b->name_len ? 1 : 0;
}

TomCtxId tom_ctx_intern(const char *const *names, const uint32_t *name_lens,
                        const TomType *types_, size_t n) {
    ctx_init();
    if (n == 0) return 0;
    CtxRes *tmp = malloc(n * sizeof *tmp);
    if (!tmp) exit(70);
    for (size_t i = 0; i < n; i++) {
        tmp[i].name = dupn(names[i], name_lens[i]);
        tmp[i].name_len = name_lens[i];
        tmp[i].type = types_[i];
    }
    qsort(tmp, n, sizeof *tmp, ctx_res_cmp);
    for (size_t id = 1; id < nctxs; id++) {
        if (ctxs[id].count != n) continue;
        bool same = true;
        for (size_t i = 0; i < n; i++)
            if (ctxs[id].items[i].name_len != tmp[i].name_len ||
                memcmp(ctxs[id].items[i].name, tmp[i].name, tmp[i].name_len) != 0 ||
                ctxs[id].items[i].type != tmp[i].type) {
                same = false;
                break;
            }
        if (same) {
            for (size_t i = 0; i < n; i++) free(tmp[i].name);
            free(tmp);
            return (TomCtxId)id;
        }
    }
    if (nctxs == capctxs) {
        capctxs *= 2;
        CtxSig *nt = realloc(ctxs, capctxs * sizeof *nt);
        if (!nt) exit(70);
        ctxs = nt;
    }
    ctxs[nctxs].items = tmp;
    ctxs[nctxs].count = n;
    return (TomCtxId)nctxs++;
}

size_t tom_ctx_count(TomCtxId id) {
    ctx_init();
    return id < nctxs ? ctxs[id].count : 0;
}

const char *tom_ctx_name(TomCtxId id, size_t i, uint32_t *len) {
    ctx_init();
    if (id >= nctxs || i >= ctxs[id].count) {
        if (len) *len = 0;
        return NULL;
    }
    if (len) *len = ctxs[id].items[i].name_len;
    return ctxs[id].items[i].name;
}

TomType tom_ctx_type(TomCtxId id, size_t i) {
    ctx_init();
    if (id >= nctxs || i >= ctxs[id].count) return TOM_TY_ERROR;
    return ctxs[id].items[i].type;
}

int tom_ctx_find(TomCtxId id, const char *name, uint32_t len) {
    ctx_init();
    if (id >= nctxs) return -1;
    for (size_t i = 0; i < ctxs[id].count; i++)
        if (ctxs[id].items[i].name_len == len &&
            memcmp(ctxs[id].items[i].name, name, len) == 0)
            return (int)i;
    return -1;
}

TomCtxId tom_ctx_union(TomCtxId a, TomCtxId b, bool *conflict, const char **cname,
                       uint32_t *clen) {
    ctx_init();
    if (conflict) *conflict = false;
    size_t na = tom_ctx_count(a), nb = tom_ctx_count(b);
    if (na == 0) return b;
    if (nb == 0) return a;
    const char **names = malloc((na + nb) * sizeof *names);
    uint32_t *lens = malloc((na + nb) * sizeof *lens);
    TomType *tys = malloc((na + nb) * sizeof *tys);
    if (!names || !lens || !tys) exit(70);
    size_t n = 0;
    for (size_t i = 0; i < na; i++) {
        uint32_t l;
        names[n] = tom_ctx_name(a, i, &l);
        lens[n] = l;
        tys[n] = tom_ctx_type(a, i);
        n++;
    }
    for (size_t j = 0; j < nb; j++) {
        uint32_t l;
        const char *nm = tom_ctx_name(b, j, &l);
        int found = -1;
        for (size_t i = 0; i < n; i++)
            if (lens[i] == l && memcmp(names[i], nm, l) == 0) found = (int)i;
        if (found >= 0) {
            if (tys[found] != tom_ctx_type(b, j)) {
                if (conflict) {
                    *conflict = true;
                    if (cname) *cname = nm;
                    if (clen) *clen = l;
                }
                free(names);
                free(lens);
                free(tys);
                return 0;
            }
        } else {
            names[n] = nm;
            lens[n] = l;
            tys[n] = tom_ctx_type(b, j);
            n++;
        }
    }
    TomCtxId r = tom_ctx_intern(names, lens, tys, n);
    free(names);
    free(lens);
    free(tys);
    return r;
}

/* ------------------------------------------------------------------ */
/* ZÊTA : catégories d'effets (ensemble fermé, OD-090)                */

bool tom_effect_from_name(const char *name, uint32_t len, uint32_t *mask, bool *is_pure) {
    static const struct { const char *n; uint32_t bit; } cats[] = {
        {"IO", TOM_EFF_IO},           {"State", TOM_EFF_STATE},
        {"Database", TOM_EFF_DATABASE}, {"Network", TOM_EFF_NETWORK},
        {"Unsafe", TOM_EFF_UNSAFE},
    };
    if (is_pure) *is_pure = false;
    if (len == 4 && memcmp(name, "Pure", 4) == 0) {
        if (mask) *mask = 0;
        if (is_pure) *is_pure = true;
        return true;
    }
    for (size_t i = 0; i < sizeof cats / sizeof cats[0]; i++)
        if (strlen(cats[i].n) == len && memcmp(name, cats[i].n, len) == 0) {
            if (mask) *mask = cats[i].bit;
            return true;
        }
    return false;
}

const char *tom_effect_name(uint32_t bit) {
    switch (bit) {
    case TOM_EFF_IO: return "IO";
    case TOM_EFF_STATE: return "State";
    case TOM_EFF_DATABASE: return "Database";
    case TOM_EFF_NETWORK: return "Network";
    case TOM_EFF_UNSAFE: return "Unsafe";
    default: return "?";
    }
}

/* ------------------------------------------------------------------ */
/* ZÊTA : type Zeta (sorte dédiée, OD-088)                            */

TomType tom_type_zeta(TomType input, TomType output, TomCtxId ctx, uint32_t effects) {
    init_types();
    for (size_t i = TOM_TY__BASE_COUNT; i < ntypes; i++) {
        TypeEntry *e = &types[i];
        if (e->kind == TOM_TYK_ZETA && e->a == input && e->b == output && e->ctx == ctx &&
            e->eff == effects)
            return (TomType)i;
    }
    if (ntypes == captypes) {
        captypes *= 2;
        TypeEntry *nt = realloc(types, captypes * sizeof *nt);
        if (!nt) exit(70);
        types = nt;
    }
    TypeEntry *e = &types[ntypes];
    memset(e, 0, sizeof *e);
    e->kind = TOM_TYK_ZETA;
    e->a = input;
    e->b = output;
    e->ctx = ctx;
    e->eff = effects;
    size_t n = strlen(types[input].name) + strlen(types[output].name) +
               strlen(types[input].mangle) + strlen(types[output].mangle) + 48;
    e->name = malloc(n);
    e->mangle = malloc(n);
    if (!e->name || !e->mangle) exit(70);
    /* Nom : « Zeta[String, String] » (contexte et effets non affichés,
     * comme le fixe spec/zeta.md §3). Mangle : jamais matérialisé au
     * runtime ; le suffixe __c<ctx>__e<eff> distingue les variantes. */
    snprintf(e->name, n, "Zeta[%s, %s]", types[input].name, types[output].name);
    snprintf(e->mangle, n, "zeta__%s__%s__c%u__e%u", types[input].mangle,
             types[output].mangle, (unsigned)ctx, (unsigned)effects);
    return (TomType)ntypes++;
}

TomCtxId tom_type_zeta_ctx(TomType t) {
    init_types();
    if (t >= ntypes || types[t].kind != TOM_TYK_ZETA) return 0;
    return types[t].ctx;
}

uint32_t tom_type_zeta_effects(TomType t) {
    init_types();
    if (t >= ntypes || types[t].kind != TOM_TYK_ZETA) return 0;
    return types[t].eff;
}

TomType tom_type_option(TomType elem) { return intern(TOM_TYK_OPTION, elem, 0); }
TomType tom_type_result(TomType ok, TomType err) { return intern(TOM_TYK_RESULT, ok, err); }
TomType tom_type_array(TomType elem) { return intern(TOM_TYK_ARRAY, elem, 0); }

TomType tom_type_func(const TomType *params, size_t nparams, TomType ret) {
    return intern_full(TOM_TYK_FUNC, ret, 0, NULL, 0, params, nparams, 0, NULL, 0);
}

TomType tom_type_user(const char *name, size_t len, const TomType *args, size_t nargs) {
    return intern_full(TOM_TYK_USER, 0, 0, name, (uint32_t)len, args, nargs, 0, NULL, 0);
}

TomType tom_type_user_mod(const char *mod, size_t modlen, const char *name, size_t len,
                          const TomType *args, size_t nargs) {
    if (!mod || modlen == 0) return tom_type_user(name, len, args, nargs);
    return intern_full(TOM_TYK_USER, 0, 0, name, (uint32_t)len, args, nargs, 0, mod,
                       (uint32_t)modlen);
}

TomType tom_type_param(uint32_t index, const char *name, size_t len) {
    /* Le nom sert à l'affichage ; l'identité est l'indice. On le recopie
     * dans une chaîne temporaire le temps de l'internement : intern_full
     * ne conserve le nom que pour TYPE_PARAM via e->name, construit ici. */
    char buf[64];
    if (len < sizeof buf) {
        memcpy(buf, name, len);
        buf[len] = '\0';
        return intern_full(TOM_TYK_TYPE_PARAM, 0, 0, buf, (uint32_t)len, NULL, 0, index, NULL, 0);
    }
    return intern_full(TOM_TYK_TYPE_PARAM, 0, 0, NULL, 0, NULL, 0, index, NULL, 0);
}

TomTypeKind tom_type_kind(TomType t) {
    init_types();
    return t < ntypes ? types[t].kind : TOM_TYK_BASE;
}

TomType tom_type_arg(TomType t, int i) {
    init_types();
    if (t >= ntypes) return TOM_TY_ERROR;
    TomTypeKind k = types[t].kind;
    if (k == TOM_TYK_BASE || k == TOM_TYK_TYPE_PARAM) return TOM_TY_ERROR;
    if (k == TOM_TYK_USER || k == TOM_TYK_FUNC) {
        if (i < 0 || (size_t)i >= types[t].nargs) return TOM_TY_ERROR;
        return types[t].args[i];
    }
    return i == 0 ? types[t].a : types[t].b;
}

TomType tom_type_func_ret(TomType t) {
    init_types();
    if (t >= ntypes || types[t].kind != TOM_TYK_FUNC) return TOM_TY_ERROR;
    return types[t].a;
}

size_t tom_type_nparams(TomType t) {
    init_types();
    if (t >= ntypes || types[t].kind != TOM_TYK_FUNC) return 0;
    return types[t].nargs;
}

size_t tom_type_nargs(TomType t) {
    init_types();
    if (t >= ntypes || types[t].kind != TOM_TYK_USER) return 0;
    return types[t].nargs;
}

const char *tom_type_user_name(TomType t, size_t *len) {
    init_types();
    if (t >= ntypes || types[t].kind != TOM_TYK_USER) {
        if (len) *len = 0;
        return NULL;
    }
    if (len) *len = types[t].uname_len;
    return types[t].uname;
}

const char *tom_type_user_module(TomType t, size_t *len) {
    init_types();
    if (t >= ntypes || types[t].kind != TOM_TYK_USER || !types[t].modname) {
        if (len) *len = 0;
        return NULL;
    }
    if (len) *len = types[t].modname_len;
    return types[t].modname;
}

uint32_t tom_type_param_index(TomType t) {
    init_types();
    if (t >= ntypes || types[t].kind != TOM_TYK_TYPE_PARAM) return 0;
    return types[t].tp;
}

const char *tom_type_name(TomType t) {
    init_types();
    return t < ntypes ? types[t].name : "?";
}

const char *tom_type_mangle(TomType t) {
    init_types();
    return t < ntypes ? types[t].mangle : "err";
}

size_t tom_type_count(void) {
    init_types();
    return ntypes;
}

static bool eq(const char *a, size_t n, const char *b) {
    return strlen(b) == n && memcmp(a, b, n) == 0;
}

int tom_type_lookup(const char *name, size_t len, TomType *out, int *arity) {
    static const struct { const char *n; TomType t; } usable[] = {
        {"Int", TOM_TY_INT},       {"UInt", TOM_TY_UINT},     {"Float", TOM_TY_FLOAT},
        {"Bool", TOM_TY_BOOL},     {"String", TOM_TY_STRING}, {"Unit", TOM_TY_UNIT},
        {"IoError", TOM_TY_IOERROR}, {"ParseError", TOM_TY_PARSEERROR},
        {"Byte", TOM_TY_BYTE},
        {"CString", TOM_TY_CSTRING}, /* 1.3 (FFI-E-16) : type FFI, filtré par le typecheck */
    };
    /* 0.5 : Instant et Duration sont des struct de std.time, plus des
     * noms déclarés du prélude ; seul Map reste seulement déclaré. */
    static const char *const declared_only[] = {"Map"};
    for (size_t i = 0; i < sizeof usable / sizeof usable[0]; i++)
        if (eq(name, len, usable[i].n)) {
            *out = usable[i].t;
            return 1;
        }
    if (eq(name, len, "Option")) { *arity = 1; return 3; }
    if (eq(name, len, "Result")) { *arity = 2; return 3; }
    if (eq(name, len, "Array")) { *arity = 1; return 3; } /* 0.3 (DR-06) */
    for (size_t i = 0; i < sizeof declared_only / sizeof declared_only[0]; i++)
        if (eq(name, len, declared_only[i])) return 2;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Prélude                                                             */

const char *const tom_ctor_names[TOM_C__COUNT] = {"Some", "None", "Ok", "Err"};

static TomBuiltin builtins[TOM_B__COUNT];
static bool builtins_ready;

static void def(TomBuiltinId id, const char *name, TomType ret, int np, TomType p0,
                TomType p1, bool pure) {
    builtins[id] = (TomBuiltin){.name = name,
                                .ret = ret,
                                .nparams = np,
                                .params = {p0, p1},
                                .pure = pure,
                                .ntype_params = 0};
}

/* Fonction générique du prélude (un seul paramètre de type, indice 0). */
static void defg(TomBuiltinId id, const char *name, TomType ret, int np, TomType p0, TomType p1,
                 bool pure) {
    def(id, name, ret, np, p0, p1, pure);
    builtins[id].ntype_params = 1;
}

/* Fonction générique du prélude à ntp paramètres de type (0.6, OD-076 :
 * les opérations fonctionnelles en ont 1 à 3). */
static void defgn(TomBuiltinId id, const char *name, TomType ret, int np, TomType p0, TomType p1,
                  bool pure, int ntp) {
    def(id, name, ret, np, p0, p1, pure);
    builtins[id].ntype_params = ntp;
}

void tom_prelude_init(void) {
    if (builtins_ready) return;
    init_types();
    const TomType E = TOM_TY_ERROR;
    def(TOM_B_TO_STRING, "to_string", TOM_TY_STRING, 1, TOM_TY_INT, E, true);
    def(TOM_B_ASSERT, "assert", TOM_TY_UNIT, 2, TOM_TY_BOOL, TOM_TY_STRING, true);
    def(TOM_B_STDOUT_WRITE, "stdout_write", tom_type_result(TOM_TY_UNIT, TOM_TY_IOERROR), 1,
        TOM_TY_STRING, E, false);
    def(TOM_B_ABS, "abs", TOM_TY_INT, 1, TOM_TY_INT, E, true);
    def(TOM_B_SQRT, "sqrt", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_SIN, "sin", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_COS, "cos", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_LOG, "log", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_POW, "pow", TOM_TY_FLOAT, 2, TOM_TY_FLOAT, TOM_TY_FLOAT, true);
    def(TOM_B_STDIN_READ_LINE, "stdin_read_line", tom_type_result(TOM_TY_STRING, TOM_TY_IOERROR),
        0, E, E, false);
    def(TOM_B_PARSE_INT, "parse_int", tom_type_result(TOM_TY_INT, TOM_TY_PARSEERROR), 1,
        TOM_TY_STRING, E, true);
    def(TOM_B_ARG_COUNT, "arg_count", TOM_TY_INT, 0, E, E, true);
    def(TOM_B_ARG, "arg", tom_type_option(TOM_TY_STRING), 1, TOM_TY_INT, E, true);
    def(TOM_B_RANDOM_INT, "random_int", TOM_TY_INT, 2, TOM_TY_INT, TOM_TY_INT, false);
    def(TOM_B_MIN, "min", TOM_TY_INT, 2, TOM_TY_INT, TOM_TY_INT, true);
    def(TOM_B_MAX, "max", TOM_TY_INT, 2, TOM_TY_INT, TOM_TY_INT, true);
    def(TOM_B_INT_TO_FLOAT, "int_to_float", TOM_TY_FLOAT, 1, TOM_TY_INT, E, true);
    def(TOM_B_FLOAT_TO_INT, "float_to_int", TOM_TY_INT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_INT_TO_UINT, "int_to_uint", TOM_TY_UINT, 1, TOM_TY_INT, E, true);
    def(TOM_B_UINT_TO_INT, "uint_to_int", TOM_TY_INT, 1, TOM_TY_UINT, E, true);
    def(TOM_B_INT_TO_BYTE, "int_to_byte", TOM_TY_BYTE, 1, TOM_TY_INT, E, true);
    def(TOM_B_BYTE_TO_INT, "byte_to_int", TOM_TY_INT, 1, TOM_TY_BYTE, E, true);
    /* 1.3 (FFI-E-17) : fonctions FFI du prélude — impures au sens de la
     * pureté, et le typecheck exige un bloc « unsafe: » (TOM-TYPE-021). */
    def(TOM_B_CSTR_TO_STRING, "cstr_to_string", TOM_TY_STRING, 1, TOM_TY_CSTRING, E, false);
    def(TOM_B_STR_AS_CSTR, "str_as_cstr", TOM_TY_CSTRING, 1, TOM_TY_STRING, E, false);
    def(TOM_B_FLOAT_TO_STRING, "float_to_string", TOM_TY_STRING, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_UINT_TO_STRING, "uint_to_string", TOM_TY_STRING, 1, TOM_TY_UINT, E, true);
    def(TOM_B_BOOL_TO_STRING, "bool_to_string", TOM_TY_STRING, 1, TOM_TY_BOOL, E, true);
    def(TOM_B_CONCAT, "concat", TOM_TY_STRING, 2, TOM_TY_STRING, TOM_TY_STRING, true);
    def(TOM_B_BYTE_LEN, "byte_len", TOM_TY_INT, 1, TOM_TY_STRING, E, true);
    def(TOM_B_PARSE_FLOAT, "parse_float", tom_type_result(TOM_TY_FLOAT, TOM_TY_PARSEERROR), 1,
        TOM_TY_STRING, E, true);
    def(TOM_B_BIT_AND, "bit_and", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    def(TOM_B_BIT_OR, "bit_or", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    def(TOM_B_BIT_XOR, "bit_xor", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    def(TOM_B_BIT_NOT, "bit_not", TOM_TY_UINT, 1, TOM_TY_UINT, E, true);
    def(TOM_B_SHL, "shl", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    def(TOM_B_SHR, "shr", TOM_TY_UINT, 2, TOM_TY_UINT, TOM_TY_UINT, true);
    /* Prélude 0.3 (DR-06, OD-007) : fonctions génériques, pures ; l'appel
     * exige les crochets avec un argument de type (TOM-TYPE-014 sinon). */
    TomType tp0 = tom_type_param(0, "T", 1);
    TomType arr_t = tom_type_array(tp0);
    defg(TOM_B_ARRAY_NEW, "array_new", arr_t, 0, E, E, true);
    defg(TOM_B_ARRAY_LEN, "array_len", TOM_TY_INT, 1, arr_t, E, true);
    defg(TOM_B_ARRAY_PUSH, "array_push", arr_t, 2, arr_t, tp0, true);
    /* Prélude 0.5 ([prelude_0_5]) : fichiers, octets des chaînes, horloge
     * monotone. Impures : read_file, write_file, read_file_text,
     * write_file_text, monotonic_ns ; pures : string_bytes,
     * string_from_bytes, byte_at. */
    TomType arr_uint = tom_type_array(TOM_TY_UINT);
    def(TOM_B_READ_FILE, "read_file", tom_type_result(arr_uint, TOM_TY_IOERROR), 1,
        TOM_TY_STRING, E, false);
    def(TOM_B_WRITE_FILE, "write_file", tom_type_result(TOM_TY_UNIT, TOM_TY_IOERROR), 2,
        TOM_TY_STRING, arr_uint, false);
    def(TOM_B_READ_FILE_TEXT, "read_file_text", tom_type_result(TOM_TY_STRING, TOM_TY_IOERROR),
        1, TOM_TY_STRING, E, false);
    def(TOM_B_WRITE_FILE_TEXT, "write_file_text", tom_type_result(TOM_TY_UNIT, TOM_TY_IOERROR),
        2, TOM_TY_STRING, TOM_TY_STRING, false);
    def(TOM_B_STRING_BYTES, "string_bytes", arr_uint, 1, TOM_TY_STRING, E, true);
    def(TOM_B_STRING_FROM_BYTES, "string_from_bytes",
        tom_type_result(TOM_TY_STRING, TOM_TY_PARSEERROR), 1, arr_uint, E, true);
    def(TOM_B_BYTE_AT, "byte_at", TOM_TY_INT, 2, TOM_TY_STRING, TOM_TY_INT, true);
    def(TOM_B_MONOTONIC_NS, "monotonic_ns", TOM_TY_INT, 0, E, E, false);
    /* Prélude 1.4 ([prelude_1_4], OD-098 point 7) : existence, nature et
     * contenu des répertoires. Toutes impures. */
    TomType arr_str = tom_type_array(TOM_TY_STRING);
    def(TOM_B_PATH_EXISTS, "path_exists", TOM_TY_BOOL, 1, TOM_TY_STRING, E, false);
    def(TOM_B_PATH_IS_DIR, "path_is_dir", TOM_TY_BOOL, 1, TOM_TY_STRING, E, false);
    def(TOM_B_LIST_DIR, "list_dir", tom_type_result(arr_str, TOM_TY_IOERROR), 1,
        TOM_TY_STRING, E, false);
    def(TOM_B_CREATE_DIR, "create_dir", tom_type_result(TOM_TY_UNIT, TOM_TY_IOERROR), 1,
        TOM_TY_STRING, E, false);
    def(TOM_B_REMOVE_FILE, "remove_file", tom_type_result(TOM_TY_UNIT, TOM_TY_IOERROR), 1,
        TOM_TY_STRING, E, false);
    def(TOM_B_REMOVE_DIR, "remove_dir", tom_type_result(TOM_TY_UNIT, TOM_TY_IOERROR), 1,
        TOM_TY_STRING, E, false);
    /* Prélude 1.5 ([prelude_1_5], OD-100 points 1 et 2) : fonctions
     * libm manquantes, pures (sémantique IEEE-754/libm, comme sqrt,
     * sin, cos, log, pow), et horloge temps réel, impure. */
    def(TOM_B_EXP, "exp", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_TAN, "tan", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_ASIN, "asin", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_ACOS, "acos", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_ATAN, "atan", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_ATAN2, "atan2", TOM_TY_FLOAT, 2, TOM_TY_FLOAT, TOM_TY_FLOAT, true);
    def(TOM_B_HYPOT, "hypot", TOM_TY_FLOAT, 2, TOM_TY_FLOAT, TOM_TY_FLOAT, true);
    def(TOM_B_FLOOR, "floor", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_CEIL, "ceil", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_TRUNC, "trunc", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_ROUND, "round", TOM_TY_FLOAT, 1, TOM_TY_FLOAT, E, true);
    def(TOM_B_REALTIME_NS, "realtime_ns", TOM_TY_INT, 0, E, E, false);
    /* Prélude 0.6 (DR-13, OD-076 ; spec/stdlib-api.toml
     * [functional_ops_0_6]) : opérations fonctionnelles. Les paramètres
     * de type sont numérotés dans l'ordre de la signature ; les types
     * fn(...) qui les mentionnent sont substitués par le typecheck
     * (subst couvre TOM_TYK_FUNC). Impures : toutes celles qui prennent
     * une valeur fonction ; pures : unwrap_or_option, unwrap_or_result. */
    {
        TomType tp1 = tom_type_param(1, "U", 1);
        TomType tp2 = tom_type_param(2, "E", 1);
        TomType opt_t = tom_type_option(tp0);
        TomType opt_u = tom_type_option(tp1);
        TomType fn_t_u = tom_type_func(&tp0, 1, tp1);
        TomType fn_t_optu = tom_type_func(&tp0, 1, opt_u);
        TomType fn_t_bool = tom_type_func(&tp0, 1, TOM_TY_BOOL);
        defgn(TOM_B_MAP_OPTION, "map_option", opt_u, 2, opt_t, fn_t_u, false, 2);
        defgn(TOM_B_FLAT_MAP_OPTION, "flat_map_option", opt_u, 2, opt_t, fn_t_optu, false, 2);
        defgn(TOM_B_FILTER_OPTION, "filter_option", opt_t, 2, opt_t, fn_t_bool, false, 1);
        defgn(TOM_B_UNWRAP_OR_OPTION, "unwrap_or_option", tp0, 2, opt_t, tp0, true, 1);
        /* Result : map/flat_map sont [T, U, E] (E en indice 2) ;
         * map_error est [T, E, F] (E en indice 1, F en indice 2). */
        TomType res_te = tom_type_result(tp0, tp2);
        TomType res_ue = tom_type_result(tp1, tp2);
        TomType fn_t_resue = tom_type_func(&tp0, 1, res_ue);
        defgn(TOM_B_MAP_RESULT, "map_result", res_ue, 2, res_te, fn_t_u, false, 3);
        defgn(TOM_B_FLAT_MAP_RESULT, "flat_map_result", res_ue, 2, res_te, fn_t_resue, false, 3);
        TomType res_te1 = tom_type_result(tp0, tp1);
        TomType res_tf = tom_type_result(tp0, tp2);
        TomType fn_e_f = tom_type_func(&tp1, 1, tp2);
        defgn(TOM_B_MAP_ERROR_RESULT, "map_error_result", res_tf, 2, res_te1, fn_e_f, false, 3);
        defgn(TOM_B_UNWRAP_OR_RESULT, "unwrap_or_result", tp0, 2, res_te1, tp0, true, 2);
        TomType arr_u = tom_type_array(tp1);
        TomType fn_t_arru = tom_type_func(&tp0, 1, arr_u);
        defgn(TOM_B_MAP_ARRAY, "map_array", arr_u, 2, arr_t, fn_t_u, false, 2);
        defgn(TOM_B_FLAT_MAP_ARRAY, "flat_map_array", arr_u, 2, arr_t, fn_t_arru, false, 2);
        defgn(TOM_B_FILTER_ARRAY, "filter_array", arr_t, 2, arr_t, fn_t_bool, false, 1);
    }
    builtins_ready = true;
}

const TomBuiltin *tom_builtin(TomBuiltinId id) {
    tom_prelude_init();
    return &builtins[id];
}
