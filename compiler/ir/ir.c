/* TOM — passe 5 (fin) : émetteur TOM-IR (0.6, DR-09 option B, OD-077).
 * Voir ir.h pour l'interface et spec/ir.md pour le format.
 *
 * L'émetteur suit le backend C11 (compiler/backend_c11/codegen.c) pas à
 * pas : la collecte des spécialisations (mêmes fonctions walk_* /
 * enqueue_*, même file de travail, même plafond), la substitution des
 * types, les noms manglés (unit_func_name, lambda_names, wrappers),
 * la discipline de propriété et l'instrumentation des contrats sont des
 * ports directs ; seul l'abaissement change de cible (blocs de base et
 * instructions de spec/ir.md §4 au lieu de C). Les variables locales
 * vivent dans des emplacements (%sN, alloc dans le bloc entry, load /
 * store) et les expressions produisent des temporaires SSA (%tN), sans
 * nœud phi : les valeurs qui traversent les blocs (if, and/or, for)
 * transitent par des emplacements temporaires créés par l'émetteur. */
#include "ir.h"
#include "optimizer.h" /* 1.5 (OD-099) : couche TOM Optimizer */

#include "../typecheck/typecheck.h"
#include "../verifier/verifier.h" /* PGO 1.2 : TomPgoInfo / tom_pgo_proven */

#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Chaînes dynamiques (même utilitaire que le backend C11)             */

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
} Str;

static void str_init(Str *s) {
    s->cap = 64;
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

static void str_addf(Str *s, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;

static void str_addf(Str *s, const char *fmt, ...) {
    char tmp[1024];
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

static char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (!p) exit(70);
    memcpy(p, s, n);
    return p;
}

/* Corps d'un littéral de chaîne TOM-IR (sans les guillemets) :
 * échappement déterministe — guillemet et barre oblique inversée
 * échappés, tout octet hors ASCII imprimable en octal \ooo. */
static void str_ir_string_body(Str *s, const char *v, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)v[i];
        if (c == '"' || c == '\\') str_addf(s, "\\%c", c);
        else if (c >= 0x20 && c < 0x7F) {
            char b[2];
            b[0] = (char)c;
            b[1] = '\0';
            str_add(s, b);
        } else str_addf(s, "\\%03o", c);
    }
}

static void str_ir_string(Str *s, const char *v, size_t n) {
    str_add(s, "\"");
    str_ir_string_body(s, v, n);
    str_add(s, "\"");
}

/* ------------------------------------------------------------------ */
/* État de l'émetteur                                                  */

typedef struct IrGen IrGen;

struct IrGen {
    const TomProgram *prog;
    bool pgo; /* 1.2 (OD-096) : formes natives « n » des opérations prouvées */
    const TomModule *module;
    const TomAst *ast;
    const TomResolution *res;
    const TomTypes *ty;
    const unsigned char *src; /* source TOM de l'unité courante */
    size_t src_len;
    /* Collecte des spécialisations (port du backend C11). */
    struct {
        const TomNode *fn;
        const TomModule *mod;
        TomType args[16];
        size_t nargs;
    } *specs;
    size_t nspecs, capspecs;
    struct {
        const TomNode *lambda;
        const TomNode *enclosing;
        const TomModule *mod;
        TomType args[16];
        size_t nargs;
    } *lspecs;
    size_t nlspecs, caplspecs;
    struct {
        const TomNode *fn; /* FUNC référencée (NULL si builtin) */
        const TomModule *mod;
        int builtin;       /* TomBuiltinId ou -1 */
    } *fnrefs;
    size_t nfnrefs, capfnrefs;
    /* Contexte d'émission d'une fonction (port du backend C11). */
    TomType ret;
    const TomNode *cur_fn;
    const TomNodeList *cur_tparams;
    const TomType *spec_args;
    size_t nspec_args;
    /* Construction en mémoire. */
    TomIrModule *out;
    TomIrFunc *fn;      /* fonction en cours de construction */
    int cur_blk;        /* bloc courant */
    bool cur_term;      /* le bloc courant est terminé */
    unsigned tmp;       /* compteur des temporaires %tN */
    unsigned nslots;    /* compteur des emplacements %sN */
    TomType *slot_types;
    size_t slot_cap;
    int32_t *sym_slot;  /* par id de symbole : emplacement + 1 */
    int32_t *node_slot; /* par id de nœud : premier emplacement + 1 */
    char fn_name[768];  /* nom manglé de la fonction courante */
    int result_slot;    /* emplacement de « result », -1 si aucun */
    /* Portées de liaisons nommées vivantes (libérations) : pile de
     * listes (emplacement, type), comme les portées du backend C11. */
    struct {
        int slots[256];
        TomType types[256];
        size_t count;
    } scopes[64];
    int nscopes;
    /* Boucles englobantes : étiquettes des blocs de sortie / reprise,
     * tableau figé d'un « for » — sa libération normale n'a lieu que
     * dans le bloc de sortie de boucle, les sorties anticipées
     * (return, propagation par « ? ») doivent la faire elles-mêmes —
     * et première portée ouverte par la boucle, borne des
     * libérations émises sur les arêtes break/continue. */
    struct {
        int break_blk;
        int cont_blk;
        int arr_slot;
        TomType arr_ty;
        int scope_base;
    } loops[64];
    int nloops;
    /* Scrutateurs des « match » englobants : le temporaire du
     * scrutateur possède une référence que les bras ne libèrent pas
     * (les liaisons de motif retiennent leurs propres charges). Elle
     * est libérée dans le bloc de jonction du match, et par les
     * sorties anticipées des bras (return, propagation par « ? »,
     * break/continue) via release_match_scruts — miroir de la pile
     * ctemp du backend C11 (gen_match). Sans cela, tout match sur une
     * valeur fraîche (résultat d'appel : Result/Option, struct
     * porteur de tableaux…) fuit la référence du scrutateur à chaque
     * exécution (~16 Mo par recherche sur un moteur d'échecs dont la
     * boucle UCI matche le Result de la recherche). */
    struct {
        unsigned tmp;
        TomType type;
        int scope_depth;
    } scruts[64];
    int nscruts;
    /* ZÊTA : contexte de l'exécution « run » en cours d'abaissement —
     * signature fusionnée et valeurs %tN des injections, par indice. */
    TomCtxId zeta_ctx;
    unsigned zeta_vals[64];
    /* ZÊTA : emplacements de fusion des « >>? », indexés par (unité,
     * nœud) — les nœuds d'une chaîne déclarée appartiennent à leur
     * unité, pas à la fonction qui les abaisse : node_slot, indexé par
     * le seul id, ne peut pas les distinguer. Table réinitialisée à
     * chaque fonction. */
    struct {
        const TomModule *mod;
        uint32_t id;
        int slot;
    } zslots[256];
    size_t nzslots;
    /* 1.3 niveau B : emplacements des arguments « mut » Array[T]
     * exprimés (non identifiants) d'appels « extern » — l'argument est
     * rangé dans l'emplacement, détaché (copie à l'écriture), puis
     * relu pour l'appel, miroir du temporaire adressable du backend
     * C11. Indexés par (unité, nœud d'appel, indice d'argument). */
    struct {
        const TomModule *mod;
        uint32_t id;
        int arg;
        int slot;
    } mslots[256];
    size_t nmslots;
};

/* ------------------------------------------------------------------ */
/* Types : substitution, noms, comptage de références                  */
/* (ports du backend C11 : mêmes règles, mêmes internements)           */

static TomType subst_type(TomType t, const TomType *args, size_t nargs) {
    TomTypeKind k = tom_type_kind(t);
    if (k == TOM_TYK_TYPE_PARAM) {
        uint32_t i = tom_type_param_index(t);
        return i < nargs ? args[i] : TOM_TY_ERROR;
    }
    if (k == TOM_TYK_OPTION) return tom_type_option(subst_type(tom_type_arg(t, 0), args, nargs));
    if (k == TOM_TYK_RESULT)
        return tom_type_result(subst_type(tom_type_arg(t, 0), args, nargs),
                               subst_type(tom_type_arg(t, 1), args, nargs));
    if (k == TOM_TYK_ARRAY) return tom_type_array(subst_type(tom_type_arg(t, 0), args, nargs));
    if (k == TOM_TYK_FUNC) {
        size_t n = tom_type_nparams(t);
        TomType buf[16];
        if (n > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < n; i++) buf[i] = subst_type(tom_type_arg(t, (int)i), args, nargs);
        return tom_type_func(buf, n, subst_type(tom_type_func_ret(t), args, nargs));
    }
    if (k == TOM_TYK_USER) {
        size_t n = tom_type_nargs(t);
        TomType buf[16];
        if (n > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < n; i++) buf[i] = subst_type(tom_type_arg(t, (int)i), args, nargs);
        size_t len = 0;
        const char *nm = tom_type_user_name(t, &len);
        size_t mlen = 0;
        const char *mod = tom_type_user_module(t, &mlen);
        return tom_type_user_mod(mod, mlen, nm, len, buf, n);
    }
    return t;
}

static bool type_has_param(TomType t) {
    TomTypeKind k = tom_type_kind(t);
    if (k == TOM_TYK_TYPE_PARAM) return true;
    if (k == TOM_TYK_OPTION) return type_has_param(tom_type_arg(t, 0));
    if (k == TOM_TYK_RESULT)
        return type_has_param(tom_type_arg(t, 0)) || type_has_param(tom_type_arg(t, 1));
    if (k == TOM_TYK_ARRAY) return type_has_param(tom_type_arg(t, 0));
    if (k == TOM_TYK_FUNC) {
        if (type_has_param(tom_type_func_ret(t))) return true;
        for (size_t i = 0; i < tom_type_nparams(t); i++)
            if (type_has_param(tom_type_arg(t, (int)i))) return true;
        return false;
    }
    if (k == TOM_TYK_USER) {
        for (size_t i = 0; i < tom_type_nargs(t); i++)
            if (type_has_param(tom_type_arg(t, (int)i))) return true;
    }
    return false;
}

static TomType type_of(const IrGen *g, const TomNode *n) {
    TomType t = g->ty->node_type[n->id];
    if (g->nspec_args == 0) return t;
    return subst_type(t, g->spec_args, g->nspec_args);
}

static void gen_use_unit(IrGen *g, const TomModule *m) {
    g->module = m;
    g->ast = &m->ast;
    g->res = &m->res;
    g->ty = m->types;
    g->src = m->src;
    g->src_len = m->len;
}

/* PGO (1.2, OD-096, spec/pgo.md §4) : l'opération portée par le nœud
 * `at` est-elle prouvée par la passe 5 de l'unité courante ? Faux si
 * le PGO est désactivé (--no-pgo). */
static bool ir_pgo_proven(const IrGen *g, const TomNode *at) {
    if (!g->pgo || !g->module || !g->module->ver) return false;
    return tom_pgo_proven(g->module->ver, at->id);
}

static int gen_unit_index(const IrGen *g, const TomModule *m) {
    if (!g->prog || !m) return 0;
    for (size_t i = 0; i < g->prog->nmodules; i++)
        if (g->prog->modules[i] == m) return (int)i;
    return 0;
}

static const TomModule *gen_alias_module(const IrGen *g, const char *name, uint32_t len) {
    if (!g->module) return NULL;
    const TomNodeList *items = &g->module->ast.root->list;
    size_t k = 0;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *imp = items->items[i];
        if (imp->kind != TOM_N_IMPORT) continue;
        const TomModule *target = k < g->module->nimports ? g->module->imports[k] : NULL;
        k++;
        if (!target) continue;
        const char *alias = imp->name;
        uint32_t alen = imp->name_len;
        for (uint32_t j = 0; j < imp->name_len; j++)
            if (imp->name[j] == '.') {
                alias = imp->name + j + 1;
                alen = imp->name_len - j - 1;
            }
        if (alen == len && memcmp(alias, name, len) == 0) return target;
    }
    return NULL;
}

static TomType eval_type(IrGen *g, const TomNode *t) {
    if (g->cur_tparams) {
        const TomNodeList *tps = g->cur_tparams;
        for (size_t i = 0; i < tps->count; i++) {
            const TomNode *tp = tps->items[i];
            if (t->name_len == tp->name_len && memcmp(t->name, tp->name, t->name_len) == 0)
                return i < g->nspec_args ? g->spec_args[i] : TOM_TY_ERROR;
        }
    }
    if (t->name_len == 2 && memcmp(t->name, "fn", 2) == 0) {
        TomType params[16];
        if (t->list.count > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < t->list.count; i++) params[i] = eval_type(g, t->list.items[i]);
        return tom_type_func(params, t->list.count, eval_type(g, t->a));
    }
    TomType out = TOM_TY_ERROR;
    int arity = 0;
    int k = tom_type_lookup(t->name, t->name_len, &out, &arity);
    if (k == 1) return out;
    if (k == 3) {
        TomType a0 = eval_type(g, t->list.items[0]);
        if (arity == 1) {
            if (t->name_len == 5 && memcmp(t->name, "Array", 5) == 0)
                return tom_type_array(a0);
            return tom_type_option(a0);
        }
        TomType a1 = eval_type(g, t->list.items[1]);
        return tom_type_result(a0, a1);
    }
    TomType args[16];
    if (t->list.count > 16) return TOM_TY_ERROR;
    for (size_t i = 0; i < t->list.count; i++) args[i] = eval_type(g, t->list.items[i]);
    const TomModule *tm = g->module;
    if (t->mod) tm = gen_alias_module(g, t->mod, t->mod_len);
    return tom_type_user_mod(tm ? tm->name : NULL, tm ? tm->name_len : 0, t->name, t->name_len,
                             args, t->list.count);
}

static const TomTypeInfo *user_decl_of(const IrGen *g, TomType t) {
    size_t len = 0;
    const char *nm = tom_type_user_name(t, &len);
    if (!nm) return NULL;
    size_t mlen = 0;
    const char *mod = tom_type_user_module(t, &mlen);
    if (mod) return tom_type_decl_of_mod(g->prog, mod, (uint32_t)mlen, nm, (uint32_t)len);
    return tom_type_decl_of(g->res, nm, (uint32_t)len);
}

static size_t user_charges(const IrGen *g, TomType t, const TomNode *decl, int variant,
                           TomType *out, size_t cap) {
    const TomTypeInfo *info = user_decl_of(g, t);
    const TomTypes *dt = info && info->module ? info->module->types : g->ty;
    size_t nargs = tom_type_nargs(t);
    TomType targs[16];
    if (nargs > 16) return 0;
    for (size_t i = 0; i < nargs; i++) targs[i] = tom_type_arg(t, (int)i);
    if (decl->is_enum) {
        const TomNode *v = decl->list.items[(size_t)variant];
        size_t n = v->list.count;
        for (size_t i = 0; i < n && i < cap; i++)
            out[i] = subst_type(dt->node_type[v->list.items[i]->id], targs, nargs);
        return n;
    }
    size_t n = decl->list.count;
    for (size_t i = 0; i < n && i < cap; i++)
        out[i] = subst_type(dt->node_type[decl->list.items[i]->a->id], targs, nargs);
    return n;
}

static bool has_refcount_rec(const IrGen *g, TomType t, bool *vis) {
    if (t >= tom_type_count() || vis[t]) return false;
    vis[t] = true;
    TomTypeKind k = tom_type_kind(t);
    if (k == TOM_TYK_BASE) return t == TOM_TY_STRING;
    if (k == TOM_TYK_ARRAY) return true;
    if (k == TOM_TYK_TYPE_PARAM) return false;
    if (k == TOM_TYK_OPTION) return has_refcount_rec(g, tom_type_arg(t, 0), vis);
    if (k == TOM_TYK_RESULT)
        return has_refcount_rec(g, tom_type_arg(t, 0), vis) ||
               has_refcount_rec(g, tom_type_arg(t, 1), vis);
    if (k == TOM_TYK_USER) {
        const TomTypeInfo *info = user_decl_of(g, t);
        if (!info) return false;
        /* 1.3 (FFI-E-03, FFI-E-10) : opaque sans gestion ; boîte
         * d'« extern struct » à compteur. */
        if (info->is_opaque) return false;
        if (info->is_extern_struct) return true;
        TomType buf[64];
        size_t n;
        if (info->is_enum) {
            for (size_t v = 0; v < info->decl->list.count; v++) {
                n = user_charges(g, t, info->decl, (int)v, buf, 64);
                for (size_t i = 0; i < n; i++)
                    if (has_refcount_rec(g, buf[i], vis)) return true;
            }
            return false;
        }
        n = user_charges(g, t, info->decl, -1, buf, 64);
        for (size_t i = 0; i < n; i++)
            if (has_refcount_rec(g, buf[i], vis)) return true;
        return false;
    }
    return false;
}

static bool has_refcount(const IrGen *g, TomType t) {
    size_t n = tom_type_count();
    bool *vis = calloc(n ? n : 1, sizeof *vis);
    if (!vis) exit(70);
    bool r = has_refcount_rec(g, t, vis);
    free(vis);
    return r;
}

/* Nom TOM d'un type (spec/ir.md §2) : syntaxe TOM ; les types
 * utilisateur sont qualifiés par le dernier segment de leur module
 * (« geo.Point », « Pile[Int] »). */
static void type_str(TomType t, Str *s) {
    switch (t) {
    case TOM_TY_INT: str_add(s, "Int"); return;
    case TOM_TY_UINT: str_add(s, "UInt"); return;
    case TOM_TY_FLOAT: str_add(s, "Float"); return;
    case TOM_TY_BOOL: str_add(s, "Bool"); return;
    case TOM_TY_STRING: str_add(s, "String"); return;
    case TOM_TY_UNIT: str_add(s, "Unit"); return;
    case TOM_TY_IOERROR: str_add(s, "IoError"); return;
    case TOM_TY_PARSEERROR: str_add(s, "ParseError"); return;
    case TOM_TY_BYTE: str_add(s, "Byte"); return; /* 1.3 (FFI-C-03) */
    case TOM_TY_CSTRING: str_add(s, "CString"); return; /* 1.3 (FFI-E-16) */
    case TOM_TY_ERROR: str_add(s, "?"); return;
    default: break;
    }
    TomTypeKind k = tom_type_kind(t);
    if (k == TOM_TYK_OPTION) {
        str_add(s, "Option[");
        type_str(tom_type_arg(t, 0), s);
        str_add(s, "]");
        return;
    }
    if (k == TOM_TYK_RESULT) {
        str_add(s, "Result[");
        type_str(tom_type_arg(t, 0), s);
        str_add(s, ", ");
        type_str(tom_type_arg(t, 1), s);
        str_add(s, "]");
        return;
    }
    if (k == TOM_TYK_ARRAY) {
        str_add(s, "Array[");
        type_str(tom_type_arg(t, 0), s);
        str_add(s, "]");
        return;
    }
    if (k == TOM_TYK_FUNC) {
        size_t n = tom_type_nparams(t);
        str_add(s, "fn(");
        for (size_t i = 0; i < n; i++) {
            if (i) str_add(s, ", ");
            type_str(tom_type_arg(t, (int)i), s);
        }
        str_add(s, ") -> ");
        type_str(tom_type_func_ret(t), s);
        return;
    }
    if (k == TOM_TYK_USER) {
        size_t mlen = 0;
        const char *mod = tom_type_user_module(t, &mlen);
        if (mod) {
            size_t start = 0;
            for (size_t i = 0; i < mlen; i++)
                if (mod[i] == '.') start = i + 1;
            str_addn(s, mod + start, mlen - start);
            str_add(s, ".");
        }
        size_t len = 0;
        const char *nm = tom_type_user_name(t, &len);
        str_addn(s, nm, len);
        size_t n = tom_type_nargs(t);
        if (n) {
            str_add(s, "[");
            for (size_t i = 0; i < n; i++) {
                if (i) str_add(s, ", ");
                type_str(tom_type_arg(t, (int)i), s);
            }
            str_add(s, "]");
        }
        return;
    }
    str_add(s, tom_type_name(t)); /* paramètre de type : son nom */
}

/* ------------------------------------------------------------------ */
/* Noms manglés (ports du backend C11)                                 */

static void func_c_name(const char *name, size_t name_len, const TomType *args, size_t nargs,
                        char *buf, size_t cap) {
    int w = snprintf(buf, cap, "tom_f_%.*s", (int)name_len, name);
    if (w < 0) return;
    size_t k = (size_t)w;
    for (size_t i = 0; i < nargs; i++) {
        w = snprintf(buf + k, cap - k, "__%s", tom_type_mangle(args[i]));
        if (w > 0) k += (size_t)w;
    }
}

static const TomNode *impl_parent_of(const TomModule *mod, const TomNode *fn) {
    if (!mod) return NULL;
    const TomNodeList *items = &mod->ast.root->list;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_IMPL) continue;
        for (size_t j = 0; j < d->list.count; j++)
            if (d->list.items[j] == fn) return d;
    }
    return NULL;
}

static void unit_func_name(const IrGen *g, const TomModule *mod, const TomNode *fn,
                           const TomType *args, size_t nargs, char *buf, size_t cap) {
    const TomNode *impl = impl_parent_of(mod, fn);
    if (impl && mod && mod->types) {
        TomType target = subst_type(mod->types->impl_target[impl->id], args, nargs);
        char suf[512];
        suf[0] = '\0';
        size_t sk = 0;
        for (size_t i = 0; i < nargs; i++) {
            int w = snprintf(suf + sk, sizeof suf - sk, "__%s", tom_type_mangle(args[i]));
            if (w > 0) sk += (size_t)w;
        }
        if (!g->prog) {
            snprintf(buf, cap, "tom_m_%s_%.*s%s", tom_type_mangle(target), (int)fn->name_len,
                     fn->name, suf);
            return;
        }
        snprintf(buf, cap, "tom_u%d_m_%s_%.*s%s", gen_unit_index(g, mod),
                 tom_type_mangle(target), (int)fn->name_len, fn->name, suf);
        return;
    }
    if (!g->prog) {
        func_c_name(fn->name, fn->name_len, args, nargs, buf, cap);
        return;
    }
    if (mod == g->prog->entry && fn->name_len == 4 && memcmp(fn->name, "main", 4) == 0 &&
        nargs == 0) {
        snprintf(buf, cap, "tom_f_main");
        return;
    }
    char base[1024];
    func_c_name(fn->name, fn->name_len, args, nargs, base, sizeof base);
    snprintf(buf, cap, "tom_u%d_%.*s", gen_unit_index(g, mod), (int)cap - 16, base);
}

static void call_c_name(IrGen *g, const TomModule *fmod, const TomNode *fn, const TomNode *call,
                        char *buf, size_t cap) {
    if (fn->list3.count == 0) {
        unit_func_name(g, fmod, fn, NULL, 0, buf, cap);
        return;
    }
    TomType args[16];
    size_t n = call->list3.count < 16 ? call->list3.count : 16;
    for (size_t i = 0; i < n; i++) args[i] = eval_type(g, call->list3.items[i]);
    unit_func_name(g, fmod, fn, args, n, buf, cap);
}

static void spec_suffix(const TomType *args, size_t nargs, char *buf, size_t cap) {
    size_t k = 0;
    if (cap) buf[0] = '\0';
    for (size_t i = 0; i < nargs; i++) {
        int w = snprintf(buf + k, cap - k, "__%s", tom_type_mangle(args[i]));
        if (w > 0) k += (size_t)w;
    }
}

static void wrap_func_name(const IrGen *g, const TomModule *mod, const TomNode *fn, char *buf,
                           size_t cap) {
    if (!g->prog) {
        snprintf(buf, cap, "tom_wrap_%.*s", (int)fn->name_len, fn->name);
        return;
    }
    snprintf(buf, cap, "tom_wrap_u%d_%.*s", gen_unit_index(g, mod), (int)fn->name_len,
             fn->name);
}

static void wrap_builtin_name(TomBuiltinId b, char *buf, size_t cap) {
    snprintf(buf, cap, "tom_wrap_b_%s", tom_builtin(b)->name);
}

static void lambda_names(const IrGen *g, const TomModule *mod, const TomNode *lambda,
                         const TomType *args, size_t nargs, char *fnname, size_t fcap) {
    char suf[512];
    spec_suffix(args, nargs, suf, sizeof suf);
    if (g->prog)
        snprintf(fnname, fcap, "tom_u%d_lam_%u%s", gen_unit_index(g, mod),
                 (unsigned)lambda->id, suf);
    else
        snprintf(fnname, fcap, "tom_lam_%u%s", (unsigned)lambda->id, suf);
}

/* Type d'une capture de lambda (symbole de l'unité courante). */
static TomType capture_type(IrGen *g, const TomSymbol *s) {
    if (s->kind == TOM_SYM_RESULT) return g->ret;
    return type_of(g, s->decl);
}

/* ------------------------------------------------------------------ */
/* Collecte : file de travail des spécialisations (port du backend C11)*/

static void enqueue_spec(IrGen *g, const TomModule *mod, const TomNode *fn, const TomType *args,
                         size_t nargs) {
    if (g->nspecs >= 1024) {
        fprintf(stderr, "tomc : trop de spécialisations génériques "
                        "(récursion générique sans fin ?)\n");
        exit(70);
    }
    for (size_t i = 0; i < g->nspecs; i++) {
        if (g->specs[i].fn != fn || g->specs[i].mod != mod || g->specs[i].nargs != nargs)
            continue;
        bool same = true;
        for (size_t j = 0; j < nargs; j++)
            if (g->specs[i].args[j] != args[j]) same = false;
        if (same) return;
    }
    if (g->nspecs == g->capspecs) {
        g->capspecs = g->capspecs ? g->capspecs * 2 : 32;
        g->specs = realloc(g->specs, g->capspecs * sizeof *g->specs);
        if (!g->specs) exit(70);
    }
    g->specs[g->nspecs].fn = fn;
    g->specs[g->nspecs].mod = mod;
    g->specs[g->nspecs].nargs = nargs;
    for (size_t j = 0; j < nargs && j < 16; j++) g->specs[g->nspecs].args[j] = args[j];
    g->nspecs++;
}

static void enqueue_lambda(IrGen *g, const TomNode *lambda) {
    for (size_t i = 0; i < g->nlspecs; i++) {
        if (g->lspecs[i].lambda != lambda || g->lspecs[i].mod != g->module ||
            g->lspecs[i].nargs != g->nspec_args)
            continue;
        bool same = true;
        for (size_t j = 0; j < g->nspec_args; j++)
            if (g->lspecs[i].args[j] != g->spec_args[j]) same = false;
        if (same) return;
    }
    if (g->nlspecs == g->caplspecs) {
        g->caplspecs = g->caplspecs ? g->caplspecs * 2 : 16;
        g->lspecs = realloc(g->lspecs, g->caplspecs * sizeof *g->lspecs);
        if (!g->lspecs) exit(70);
    }
    g->lspecs[g->nlspecs].lambda = lambda;
    g->lspecs[g->nlspecs].enclosing = g->cur_fn;
    g->lspecs[g->nlspecs].mod = g->module;
    g->lspecs[g->nlspecs].nargs = g->nspec_args;
    for (size_t j = 0; j < g->nspec_args && j < 16; j++)
        g->lspecs[g->nlspecs].args[j] = g->spec_args[j];
    g->nlspecs++;
}

static void enqueue_fnref(IrGen *g, const TomModule *mod, const TomNode *fn, int builtin) {
    for (size_t i = 0; i < g->nfnrefs; i++)
        if (g->fnrefs[i].fn == fn && g->fnrefs[i].mod == mod && g->fnrefs[i].builtin == builtin)
            return;
    if (g->nfnrefs == g->capfnrefs) {
        g->capfnrefs = g->capfnrefs ? g->capfnrefs * 2 : 16;
        g->fnrefs = realloc(g->fnrefs, g->capfnrefs * sizeof *g->fnrefs);
        if (!g->fnrefs) exit(70);
    }
    g->fnrefs[g->nfnrefs].fn = fn;
    g->fnrefs[g->nfnrefs].mod = mod;
    g->fnrefs[g->nfnrefs].builtin = builtin;
    g->nfnrefs++;
}

/* Unification d'un motif de type cible d'impl avec un type concret
 * (miroir du typecheck, port du backend C11). */
static bool cg_unify(IrGen *g, TomType pattern, TomType concrete, TomType *bind, bool *bound,
                     size_t nbind) {
    TomTypeKind pk = tom_type_kind(pattern);
    if (pk == TOM_TYK_TYPE_PARAM) {
        uint32_t i = tom_type_param_index(pattern);
        if (i >= nbind) return false;
        if (bound[i] && bind[i] != concrete) return false;
        bind[i] = concrete;
        bound[i] = true;
        return true;
    }
    if (tom_type_kind(concrete) == TOM_TYK_TYPE_PARAM) return false;
    if (pk != tom_type_kind(concrete)) return false;
    switch (pk) {
    case TOM_TYK_BASE: return pattern == concrete;
    case TOM_TYK_OPTION:
    case TOM_TYK_ARRAY:
        return cg_unify(g, tom_type_arg(pattern, 0), tom_type_arg(concrete, 0), bind, bound,
                        nbind);
    case TOM_TYK_RESULT:
        return cg_unify(g, tom_type_arg(pattern, 0), tom_type_arg(concrete, 0), bind, bound,
                        nbind) &&
               cg_unify(g, tom_type_arg(pattern, 1), tom_type_arg(concrete, 1), bind, bound,
                        nbind);
    case TOM_TYK_FUNC: {
        if (tom_type_nparams(pattern) != tom_type_nparams(concrete)) return false;
        for (size_t i = 0; i < tom_type_nparams(pattern); i++)
            if (!cg_unify(g, tom_type_arg(pattern, (int)i), tom_type_arg(concrete, (int)i),
                          bind, bound, nbind))
                return false;
        return cg_unify(g, tom_type_func_ret(pattern), tom_type_func_ret(concrete), bind,
                        bound, nbind);
    }
    case TOM_TYK_USER: {
        const TomTypeInfo *pi = user_decl_of(g, pattern);
        const TomTypeInfo *ci = user_decl_of(g, concrete);
        if (!pi || !ci || pi->decl != ci->decl) return false;
        if (tom_type_nargs(pattern) != tom_type_nargs(concrete)) return false;
        for (size_t i = 0; i < tom_type_nargs(pattern); i++)
            if (!cg_unify(g, tom_type_arg(pattern, (int)i), tom_type_arg(concrete, (int)i),
                          bind, bound, nbind))
                return false;
        return true;
    }
    default: return pattern == concrete;
    }
}

static void walk_expr(IrGen *g, const TomNode *e);
static void walk_stmts(IrGen *g, const TomNodeList *l);

static void walk_pattern(IrGen *g, const TomNode *pat) {
    if (!pat) return;
    (void)type_of(g, pat);
    if (pat->kind == TOM_N_PAT_VARIANT)
        for (size_t i = 0; i < pat->list.count; i++) walk_pattern(g, pat->list.items[i]);
}

static void walk_expr(IrGen *g, const TomNode *e) {
    if (!e) return;
    (void)type_of(g, e);
    switch (e->kind) {
    case TOM_N_UNARY:
    case TOM_N_TRY:
        walk_expr(g, e->a);
        break;
    case TOM_N_BINARY:
    case TOM_N_INDEX:
        walk_expr(g, e->a);
        walk_expr(g, e->b);
        break;
    case TOM_N_CALL: {
        const TomNode *callee = e->a;
        const TomModule *smod = NULL;
        const TomSymbol *s = NULL;
        if (callee->kind == TOM_N_MEMBER && callee->parens == 0)
            s = tom_symbol_of_x(g->res, callee, &smod);
        else if (callee->kind == TOM_N_IDENT && callee->parens == 0) {
            s = tom_symbol_of(g->res, callee);
            smod = g->module;
        }
        if (s && s->kind == TOM_SYM_FUNC && s->decl->list3.count > 0) {
            TomType targs[16];
            size_t n = e->list3.count < 16 ? e->list3.count : 16;
            for (size_t i = 0; i < n; i++) targs[i] = eval_type(g, e->list3.items[i]);
            enqueue_spec(g, smod, s->decl, targs, n);
        } else {
            for (size_t i = 0; i < e->list3.count; i++) (void)eval_type(g, e->list3.items[i]);
        }
        if (!s && g->ty->call_impl && g->ty->call_impl[e->id] &&
            !g->ty->call_trait[e->id]) {
            const TomNode *method = g->ty->call_impl[e->id];
            const TomModule *imod = g->ty->call_impl_unit[e->id];
            if (g->prog) {
                for (size_t i = 0; i < g->prog->nimpls; i++) {
                    const TomImplReg *reg = &g->prog->impls[i];
                    if (reg->mod != imod) continue;
                    for (size_t j = 0; j < reg->impl->list.count; j++)
                        if (reg->impl->list.items[j] == method && reg->impl->list3.count > 0) {
                            TomType pattern = imod->types->impl_target[reg->impl->id];
                            TomType concrete = type_of(g, e->list.items[0]);
                            TomType bind[16];
                            bool bound[16] = {false};
                            if (cg_unify(g, pattern, concrete, bind, bound, 16))
                                enqueue_spec(g, imod, method, bind,
                                             reg->impl->list3.count);
                        }
                }
            }
        }
        if (callee->kind != TOM_N_IDENT && callee->kind != TOM_N_MEMBER)
            walk_expr(g, e->a);
        for (size_t i = 0; i < e->list.count; i++) walk_expr(g, e->list.items[i]);
        break;
    }
    case TOM_N_LAMBDA:
        enqueue_lambda(g, e);
        (void)type_of(g, e);
        for (size_t i = 0; i < e->list.count; i++) (void)type_of(g, e->list.items[i]);
        walk_expr(g, e->a);
        break;
    case TOM_N_IDENT: {
        const TomModule *smod = NULL;
        const TomSymbol *s = tom_symbol_of_x(g->res, e, &smod);
        if (s && s->kind == TOM_SYM_FUNC && s->decl->list3.count == 0)
            enqueue_fnref(g, smod, s->decl, -1);
        else if (s && s->kind == TOM_SYM_BUILTIN &&
                 tom_builtin(s->builtin)->ntype_params == 0)
            enqueue_fnref(g, NULL, NULL, (int)s->builtin);
        break;
    }
    case TOM_N_MEMBER: {
        const TomModule *smod = NULL;
        const TomSymbol *s = tom_symbol_of_x(g->res, e, &smod);
        if (s && s->kind == TOM_SYM_FUNC && s->decl->list3.count == 0)
            enqueue_fnref(g, smod, s->decl, -1);
        else
            walk_expr(g, e->a);
        break;
    }
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < e->list.count; i++) walk_expr(g, e->list.items[i]);
        break;
    case TOM_N_INJECT:
        /* ZÊTA : la valeur injectée peut contenir des appels. */
        walk_expr(g, e->a);
        break;
    default:
        break;
    }
}

static void walk_stmt(IrGen *g, const TomNode *n) {
    if (!n) return;
    switch (n->kind) {
    case TOM_N_LET:
        (void)type_of(g, n);
        walk_expr(g, n->b);
        break;
    case TOM_N_ASSIGN:
        walk_expr(g, n->a);
        walk_expr(g, n->b);
        break;
    case TOM_N_RETURN:
    case TOM_N_EXPR_STMT:
        walk_expr(g, n->a);
        break;
    case TOM_N_CONTRACT:
        walk_expr(g, n->a);
        break;
    case TOM_N_IF:
        for (size_t i = 0; i < n->list.count; i++) {
            walk_expr(g, n->list.items[i]->a);
            walk_stmts(g, &n->list.items[i]->list);
        }
        if (n->has_else) walk_stmts(g, &n->list2);
        break;
    case TOM_N_WHILE:
        walk_expr(g, n->a);
        walk_stmts(g, &n->list);
        break;
    case TOM_N_UNSAFE:
        walk_stmts(g, &n->list);
        break;
    case TOM_N_FOR:
        (void)type_of(g, n);
        walk_expr(g, n->a);
        walk_stmts(g, &n->list);
        break;
    case TOM_N_MATCH:
        walk_expr(g, n->a);
        for (size_t i = 0; i < n->list.count; i++) {
            walk_pattern(g, n->list.items[i]->b);
            walk_stmts(g, &n->list.items[i]->list);
        }
        break;
    default:
        break;
    }
}

static void walk_stmts(IrGen *g, const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++) walk_stmt(g, l->items[i]);
}

static const TomNodeList *fn_tparams(IrGen *g, const TomNode *fn) {
    const TomNodeList *items = &g->ast->root->list;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_IMPL) continue;
        for (size_t j = 0; j < d->list.count; j++)
            if (d->list.items[j] == fn) return &d->list3;
    }
    return &fn->list3;
}

static void walk_body(IrGen *g, const TomNode *fn, const TomType *args, size_t nargs) {
    g->cur_fn = fn;
    g->cur_tparams = fn_tparams(g, fn);
    g->spec_args = args;
    g->nspec_args = nargs;
    (void)subst_type(g->ty->fn_ret[fn->id], args, nargs);
    for (size_t i = 0; i < fn->list.count; i++) (void)type_of(g, fn->list.items[i]);
    walk_stmts(g, &fn->list2);
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
}

static void collect_unit(IrGen *g, const TomModule *m) {
    gen_use_unit(g, m);
    const TomNodeList *fns = &g->ast->root->list;
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind == TOM_N_FUNC && f->list3.count == 0) walk_body(g, f, NULL, 0);
        /* ZÊTA : les corps de zêtas sont parcourus comme les corps de
         * fonctions (spécialisations, lambdas). */
        if (f->kind == TOM_N_ZETA_DECL) walk_body(g, f, NULL, 0);
        if (f->kind == TOM_N_IMPL) {
            for (size_t j = 0; j < f->list.count; j++)
                if (f->list3.count == 0) walk_body(g, f->list.items[j], NULL, 0);
        }
    }
}

static void collect(IrGen *g) {
    for (size_t u = 0; u < g->prog->nmodules; u++) collect_unit(g, g->prog->modules[u]);
    for (size_t i = 0; i < g->nspecs; i++) {
        gen_use_unit(g, g->specs[i].mod);
        walk_body(g, g->specs[i].fn, g->specs[i].args, g->specs[i].nargs);
    }
}

/* ------------------------------------------------------------------ */
/* Construction en mémoire : fonctions, blocs, instructions            */

static TomIrFunc *ir_new_func(IrGen *g, const char *name, const char *header) {
    TomIrModule *m = g->out;
    TomIrFunc *nf = realloc(m->funcs, (m->nfuncs + 1) * sizeof *nf);
    if (!nf) exit(70);
    m->funcs = nf;
    TomIrFunc *f = &m->funcs[m->nfuncs++];
    memset(f, 0, sizeof *f);
    f->name = xstrdup(name);
    f->header = xstrdup(header);
    return f;
}

static int ir_new_block(IrGen *g) {
    TomIrFunc *f = g->fn;
    TomIrBlock *nb = realloc(f->blocks, (f->nblocks + 1) * sizeof *nb);
    if (!nb) exit(70);
    f->blocks = nb;
    TomIrBlock *b = &f->blocks[f->nblocks];
    memset(b, 0, sizeof *b);
    if (f->nblocks == 0) b->label = xstrdup("entry");
    else {
        char lb[32];
        snprintf(lb, sizeof lb, "bb%zu", f->nblocks);
        b->label = xstrdup(lb);
    }
    return (int)f->nblocks++;
}

static void ir_go_block(IrGen *g, int idx) {
    g->cur_blk = idx;
    g->cur_term = false;
}

/* Si le bloc courant est terminé, ouvre un bloc frais (code mort
 * éventuel après return / break / propagation par « ? »). */
static void ir_ensure_block(IrGen *g) {
    if (!g->cur_term) return;
    int b = ir_new_block(g);
    ir_go_block(g, b);
}

static const char *ir_label(IrGen *g, int idx) { return g->fn->blocks[idx].label; }

static void ir_push_instr(IrGen *g, char *text, bool term) {
    TomIrBlock *b = &g->fn->blocks[g->cur_blk];
    TomIrInstr *ni = realloc(b->instrs, (b->count + 1) * sizeof *ni);
    if (!ni) exit(70);
    b->instrs = ni;
    b->instrs[b->count++].text = text;
    if (term) g->cur_term = true;
}

static void ir_ins(IrGen *g, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;

static void ir_ins(IrGen *g, const char *fmt, ...) {
    Str s;
    str_init(&s);
    char tmp[2048];
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (w >= 0 && (size_t)w < sizeof tmp) str_addn(&s, tmp, (size_t)w);
    else if (w >= 0) {
        size_t n = (size_t)w + 1;
        char *big = malloc(n);
        if (!big) exit(70);
        va_start(ap, fmt);
        vsnprintf(big, n, fmt, ap);
        va_end(ap);
        str_addn(&s, big, (size_t)w);
        free(big);
    }
    ir_push_instr(g, s.buf, false);
}

static void ir_term(IrGen *g, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;

static void ir_term(IrGen *g, const char *fmt, ...) {
    Str s;
    str_init(&s);
    char tmp[2048];
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (w >= 0 && (size_t)w < sizeof tmp) str_addn(&s, tmp, (size_t)w);
    else if (w >= 0) {
        size_t n = (size_t)w + 1;
        char *big = malloc(n);
        if (!big) exit(70);
        va_start(ap, fmt);
        vsnprintf(big, n, fmt, ap);
        va_end(ap);
        str_addn(&s, big, (size_t)w);
        free(big);
    }
    ir_push_instr(g, s.buf, true);
}

/* Ajoute une instruction déjà construite dans une Str (le tampon est
 * transféré). */
static void ir_ins_str(IrGen *g, Str *s) { ir_push_instr(g, s->buf, false); }

static unsigned ir_new_tmp(IrGen *g) { return ++g->tmp; }

/* Nom TOM d'un type, dans un tampon neuf (à libérer). */
static char *ir_type_dup(TomType t) {
    Str s;
    str_init(&s);
    type_str(t, &s);
    return s.buf;
}

/* retain / release d'une valeur temporaire : exactement aux endroits
 * où le backend C11 émet tom_*_retain / tom_*_release sur la valeur. */
static void ir_retain_val(IrGen *g, TomType t, unsigned tmp) {
    if (!has_refcount(g, t)) return;
    char *tn = ir_type_dup(t);
    ir_ins(g, "retain %%t%u : %s", tmp, tn);
    free(tn);
}

static void ir_release_val(IrGen *g, TomType t, unsigned tmp) {
    if (!has_refcount(g, t)) return;
    char *tn = ir_type_dup(t);
    ir_ins(g, "release %%t%u : %s", tmp, tn);
    free(tn);
}

/* Lecture d'un emplacement dans un temporaire neuf. */
static unsigned ir_load(IrGen *g, int slot, TomType t) {
    unsigned k = ir_new_tmp(g);
    char *tn = ir_type_dup(t);
    ir_ins(g, "%%t%u = load %%s%d : %s", k, slot + 1, tn);
    free(tn);
    return k;
}

static void ir_store(IrGen *g, int slot, unsigned tmp) {
    ir_ins(g, "store %%s%d, %%t%u", slot + 1, tmp);
}

/* Libération de la valeur contenue dans un emplacement. */
static void ir_release_slot(IrGen *g, int slot, TomType t) {
    if (!has_refcount(g, t)) return;
    unsigned k = ir_load(g, slot, t);
    ir_release_val(g, t, k);
}

/* ------------------------------------------------------------------ */
/* Portées de liaisons nommées (libération, port du backend C11)       */

static void scope_push(IrGen *g) {
    if (g->nscopes >= 64) exit(70);
    g->scopes[g->nscopes].count = 0;
    g->nscopes++;
}

static void scope_register(IrGen *g, int slot, TomType t) {
    if (g->nscopes == 0) return;
    size_t n = g->scopes[g->nscopes - 1].count;
    if (n >= 256) exit(70);
    g->scopes[g->nscopes - 1].slots[n] = slot;
    g->scopes[g->nscopes - 1].types[n] = t;
    g->scopes[g->nscopes - 1].count = n + 1;
}

static void scope_release(IrGen *g, int idx) {
    size_t n = g->scopes[idx].count;
    for (size_t i = n; i > 0; i--)
        ir_release_slot(g, g->scopes[idx].slots[i - 1], g->scopes[idx].types[i - 1]);
}

static void scope_pop(IrGen *g) {
    ir_ensure_block(g);
    scope_release(g, g->nscopes - 1);
    g->nscopes--;
}

static void release_all_live(IrGen *g) {
    for (int i = g->nscopes - 1; i >= 0; i--) scope_release(g, i);
}

/* Libère les tableaux figés des boucles « for » englobantes, de la
 * plus interne à la plus externe. Sans cela, un return dans le corps
 * d'une boucle fuit la référence du tableau figé à chaque appel
 * (mesuré : ~93 octets/appel sur un tableau de 3 entiers, soit
 * ~20 Mo par recherche sur un moteur d'échecs en natif Windows).
 * Les compteurs sont indépendants (l'élément de boucle et les
 * variables du corps portent leurs propres retains) : l'ordre
 * vis-à-vis de release_all_live est donc libre. */
static void release_loop_arrays(IrGen *g) {
    for (int i = g->nloops - 1; i >= 0; i--)
        if (g->loops[i].arr_slot >= 0)
            ir_release_slot(g, g->loops[i].arr_slot, g->loops[i].arr_ty);
}

/* Libère les portées ouvertes à l'intérieur de la boucle courante
 * (de la plus interne jusqu'à la première portée de la boucle :
 * variable + corps pour « for », corps pour « while »). Les arêtes
 * break/continue sautent les libérations de fin de corps émises par
 * scope_pop sur le chemin de chute : sans cela, l'élément courant
 * et les variables déclarées dans le corps fuient à chaque
 * break/continue. Émission seulement — les portées restent ouvertes
 * pour les autres chemins, qui émettent leurs propres libérations. */
static void release_loop_scopes(IrGen *g) {
    int base = g->loops[g->nloops - 1].scope_base;
    for (int i = g->nscopes - 1; i >= base; i--) scope_release(g, i);
}

/* Libère les scrutateurs des « match » englobants dont la profondeur
 * de portée dépasse « seuil » (émission seulement — les portées
 * restent ouvertes pour les autres chemins, qui émettent leurs
 * propres libérations, comme release_loop_scopes). Seuil -1 : tous
 * les scrutateurs (return, propagation par « ? » — le chemin quitte
 * la fonction). Seuil = scope_base de la boucle courante
 * (break/continue) : un match intérieur à la boucle a été ouvert
 * après l'enregistrement de la boucle et la poussée de ses portées
 * de corps, sa profondeur est donc strictement supérieure à
 * scope_base ; un match qui englobe la boucle a une profondeur
 * inférieure ou égale et son scrutateur reste vivant après la
 * boucle. Les compteurs sont indépendants (les liaisons de motif
 * portent leurs propres retains) : l'ordre vis-à-vis de
 * release_all_live est libre. */
static void release_match_scruts(IrGen *g, int seuil) {
    for (int i = g->nscruts - 1; i >= 0; i--)
        if (g->scruts[i].scope_depth > seuil)
            ir_release_val(g, g->scruts[i].type, g->scruts[i].tmp);
}

/* Emplacement d'une liaison nommée (paramètre, let, liaison de motif,
 * variable de boucle, capture) dans la fonction en cours. */
static int slot_of_sym(IrGen *g, const TomSymbol *s) {
    if (!s) return -1;
    if (s->kind == TOM_SYM_RESULT && g->result_slot >= 0) return g->result_slot;
    int32_t v = (s->id < g->res->nsyms) ? g->sym_slot[s->id] : 0;
    return v ? (int)v - 1 : -1;
}

static int new_slot(IrGen *g, TomType t) {
    if (g->nslots == g->slot_cap) {
        g->slot_cap = g->slot_cap ? g->slot_cap * 2 : 32;
        g->slot_types = realloc(g->slot_types, g->slot_cap * sizeof *g->slot_types);
        if (!g->slot_types) exit(70);
    }
    g->slot_types[g->nslots] = t;
    return (int)g->nslots++;
}

/* ------------------------------------------------------------------ */
/* Pré-parcours : attribution des emplacements                         */
/* Chaque liaison source reçoit son emplacement avant l'émission (les  */
/* alloc vivent dans le bloc entry) ; les emplacements temporaires de  */
/* l'émetteur (and/or, for, chemins d'affectation) sont attribués ici. */

static void prewalk_expr(IrGen *g, const TomNode *e);
static void prewalk_stmts(IrGen *g, const TomNodeList *l);

static void prewalk_pattern(IrGen *g, const TomNode *pat) {
    if (!pat) return;
    if (pat->kind == TOM_N_PAT_BIND) {
        if (!(pat->name_len == 1 && pat->name[0] == '_')) {
            const TomSymbol *s = tom_symbol_of(g->res, pat);
            if (s) g->sym_slot[s->id] = new_slot(g, type_of(g, pat)) + 1;
        }
        return;
    }
    if (pat->kind == TOM_N_PAT_VARIANT)
        for (size_t i = 0; i < pat->list.count; i++) prewalk_pattern(g, pat->list.items[i]);
}

static void prewalk_expr(IrGen *g, const TomNode *e) {
    if (!e) return;
    switch (e->kind) {
    case TOM_N_LAMBDA:
        return; /* fonction séparée : ses emplacements sont les siens */
    case TOM_N_BINARY:
        if (e->op == TOM_TK_KW_AND || e->op == TOM_TK_KW_OR)
            g->node_slot[e->id] = new_slot(g, TOM_TY_BOOL) + 1;
        if (e->op == TOM_TK_CHAINQ) {
            /* ZÊTA : emplacement du résultat fusionné de « >>? »
             * (du type de sortie de la composition), rangé dans la
             * table (unité, nœud) — voir zslots. */
            int s = new_slot(g, tom_type_arg(type_of(g, e), 1));
            if (g->nzslots < 256) {
                g->zslots[g->nzslots].mod = g->module;
                g->zslots[g->nzslots].id = e->id;
                g->zslots[g->nzslots].slot = s;
                g->nzslots++;
            }
        }
        prewalk_expr(g, e->a);
        prewalk_expr(g, e->b);
        return;
    case TOM_N_IDENT: {
        /* ZÊTA : le membre droit d'une chaîne référencée doit être
         * pré-parcouru (ses « >>? » ont besoin d'emplacements dans la
         * fonction qui abaisse l'exécution). */
        const TomSymbol *s = tom_symbol_of(g->res, e);
        if (s && s->kind == TOM_SYM_CHAIN) prewalk_expr(g, s->decl->a);
        return;
    }
    case TOM_N_MEMBER: {
        const TomModule *fm = NULL;
        const TomSymbol *xs = tom_symbol_of_x(g->res, e, &fm);
        if (xs && xs->kind == TOM_SYM_CHAIN) {
            const TomModule *save = g->module;
            gen_use_unit(g, (TomModule *)fm);
            prewalk_expr(g, xs->decl->a);
            gen_use_unit(g, (TomModule *)save);
        } else if (e->a) {
            prewalk_expr(g, e->a);
        }
        return;
    }
    case TOM_N_INJECT:
        prewalk_expr(g, e->a);
        return;
    case TOM_N_UNARY:
    case TOM_N_TRY:
        prewalk_expr(g, e->a);
        return;
    case TOM_N_INDEX:
        prewalk_expr(g, e->a);
        prewalk_expr(g, e->b);
        return;
    case TOM_N_CALL: {
        if (e->a && e->a->kind != TOM_N_LAMBDA) prewalk_expr(g, e->a);
        /* 1.3 niveau B : un argument « mut » Array[T] d'un appel
         * « extern » qui n'est pas un simple identifiant reçoit un
         * emplacement (détachement avant l'appel, voir mslots). */
        const TomSymbol *cs =
            e->a && e->a->kind == TOM_N_IDENT ? tom_symbol_of(g->res, e->a) : NULL;
        if (cs && cs->kind == TOM_SYM_FUNC && cs->decl->kind == TOM_N_EXTERN) {
            for (size_t i = 0; i < e->list.count && i < cs->decl->list.count; i++) {
                const TomNode *prm = cs->decl->list.items[i];
                if (prm->ffi_mode == TOM_FFI_MUT &&
                    tom_type_kind(type_of(g, prm)) == TOM_TYK_ARRAY &&
                    e->list.items[i]->kind != TOM_N_IDENT && g->nmslots < 256) {
                    g->mslots[g->nmslots].mod = g->module;
                    g->mslots[g->nmslots].id = e->id;
                    g->mslots[g->nmslots].arg = (int)i;
                    g->mslots[g->nmslots].slot = new_slot(g, type_of(g, prm));
                    g->nmslots++;
                }
            }
        }
        for (size_t i = 0; i < e->list.count; i++) prewalk_expr(g, e->list.items[i]);
        return;
    }
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < e->list.count; i++) prewalk_expr(g, e->list.items[i]);
        return;
    default:
        return;
    }
}

/* Nombre d'étapes (MEMBER / INDEX) d'une cible d'affectation. */
static size_t assign_nsteps(const TomNode *target) {
    size_t n = 0;
    const TomNode *c = target;
    while (c && (c->kind == TOM_N_MEMBER || c->kind == TOM_N_INDEX)) {
        n++;
        c = c->a;
    }
    return n;
}

static void prewalk_stmt(IrGen *g, const TomNode *n) {
    if (!n) return;
    switch (n->kind) {
    case TOM_N_LET: {
        const TomSymbol *s = tom_symbol_of(g->res, n);
        /* ZÊTA : une liaison de chaîne n'a ni emplacement ni valeur. */
        if (s && tom_type_kind(type_of(g, n)) != TOM_TYK_ZETA)
            g->sym_slot[s->id] = new_slot(g, type_of(g, n)) + 1;
        prewalk_expr(g, n->b);
        break;
    }
    case TOM_N_ASSIGN: {
        /* Emplacements temporaires du chemin d'écriture : un par
         * étape non finale, du type de la sous-valeur descendue. */
        size_t nsteps = assign_nsteps(n->a);
        if (nsteps > 1) {
            const TomNode *chain[32];
            size_t m = 0;
            const TomNode *c = n->a;
            while (c && (c->kind == TOM_N_MEMBER || c->kind == TOM_N_INDEX) && m < 32) {
                chain[m++] = c;
                c = c->a;
            }
            int base = -1;
            for (size_t j = 0; j + 1 < m; j++) {
                int s = new_slot(g, type_of(g, chain[m - 1 - j]));
                if (base < 0) base = s;
            }
            if (base >= 0) g->node_slot[n->id] = base + 1;
        }
        /* Expressions d'indice de la cible, puis valeur. */
        const TomNode *c = n->a;
        while (c && (c->kind == TOM_N_MEMBER || c->kind == TOM_N_INDEX)) {
            if (c->kind == TOM_N_INDEX) prewalk_expr(g, c->b);
            c = c->a;
        }
        prewalk_expr(g, n->b);
        break;
    }
    case TOM_N_RETURN:
    case TOM_N_EXPR_STMT:
    case TOM_N_CONTRACT:
        prewalk_expr(g, n->a);
        break;
    case TOM_N_IF:
        for (size_t i = 0; i < n->list.count; i++) {
            prewalk_expr(g, n->list.items[i]->a);
            prewalk_stmts(g, &n->list.items[i]->list);
        }
        if (n->has_else) prewalk_stmts(g, &n->list2);
        break;
    case TOM_N_WHILE:
        prewalk_expr(g, n->a);
        prewalk_stmts(g, &n->list);
        break;
    case TOM_N_UNSAFE:
        prewalk_stmts(g, &n->list);
        break;
    case TOM_N_FOR: {
        int base = new_slot(g, type_of(g, n->a)); /* tableau figé */
        (void)new_slot(g, TOM_TY_INT);            /* longueur figée */
        (void)new_slot(g, TOM_TY_INT);            /* indice */
        g->node_slot[n->id] = base + 1;
        const TomSymbol *s = tom_symbol_of(g->res, n);
        if (s) g->sym_slot[s->id] = new_slot(g, type_of(g, n)) + 1;
        prewalk_expr(g, n->a);
        prewalk_stmts(g, &n->list);
        break;
    }
    case TOM_N_MATCH:
        prewalk_expr(g, n->a);
        for (size_t i = 0; i < n->list.count; i++) {
            prewalk_pattern(g, n->list.items[i]->b);
            prewalk_stmts(g, &n->list.items[i]->list);
        }
        break;
    default:
        break;
    }
}

static void prewalk_stmts(IrGen *g, const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++) prewalk_stmt(g, l->items[i]);
}

/* ------------------------------------------------------------------ */
/* Contrats (0.4, DR-08) : contrôles check.contract                    */

static bool fn_has_requires(const TomNode *fn) {
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *n = fn->list2.items[i];
        if (n->kind == TOM_N_CONTRACT && n->is_requires) return true;
    }
    return false;
}

static bool fn_has_ensures(const TomNode *fn) {
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *n = fn->list2.items[i];
        if (n->kind == TOM_N_CONTRACT && !n->is_requires) return true;
    }
    return false;
}

static bool expr_uses_result(IrGen *g, const TomNode *e) {
    if (!e) return false;
    if (e->kind == TOM_N_IDENT) {
        const TomSymbol *s = tom_symbol_of(g->res, e);
        return s && s->kind == TOM_SYM_RESULT;
    }
    if (expr_uses_result(g, e->a)) return true;
    if (expr_uses_result(g, e->b)) return true;
    for (size_t i = 0; i < e->list.count; i++)
        if (expr_uses_result(g, e->list.items[i])) return true;
    return false;
}

static bool fn_ensures_use_result(IrGen *g, const TomNode *fn) {
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *n = fn->list2.items[i];
        if (n->kind == TOM_N_CONTRACT && !n->is_requires && expr_uses_result(g, n->a))
            return true;
    }
    return false;
}

/* Texte source d'une clause (même règle que le vérificateur et le
 * backend C11 : chaque suite de blancs contenant une fin de ligne
 * devient une seule espace). */
static char *clause_text_dup(IrGen *g, const TomNode *cl) {
    uint32_t a = cl->a->span.start, b = cl->a->span.end;
    if (a > g->src_len) a = (uint32_t)g->src_len;
    if (b > g->src_len) b = (uint32_t)g->src_len;
    if (b < a) b = a;
    char *out = malloc((size_t)(b - a) + 1);
    if (!out) exit(70);
    size_t k = 0;
    for (uint32_t i = a; i < b; i++) {
        unsigned char c = g->src[i];
        if (c == '\n' || c == '\r') {
            out[k++] = ' ';
            while (i + 1 < b && (g->src[i + 1] == ' ' || g->src[i + 1] == '\t' ||
                                 g->src[i + 1] == '\n' || g->src[i + 1] == '\r'))
                i++;
        } else {
            out[k++] = (char)c;
        }
    }
    out[k] = '\0';
    return out;
}

static unsigned ir_expr(IrGen *g, const TomNode *e);

static void ir_clause_check(IrGen *g, const TomNode *cl) {
    unsigned v = ir_expr(g, cl->a);
    const TomToken *kw = cl->token;
    int kl = kw ? (int)kw->span.line : (int)cl->span.line;
    int kc = kw ? (int)kw->span.column : (int)cl->span.column;
    char *text = clause_text_dup(g, cl);
    Str s;
    str_init(&s);
    str_addf(&s, "check.contract %s, @%s, ", cl->is_requires ? "requires" : "ensures",
             g->fn_name);
    str_ir_string(&s, text, strlen(text));
    str_addf(&s, ", %%t%u @%d:%d", v, kl, kc);
    ir_ins_str(g, &s);
    free(text);
}

static void ir_requires(IrGen *g, const TomNode *fn) {
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *n = fn->list2.items[i];
        if (n->kind == TOM_N_CONTRACT && n->is_requires) ir_clause_check(g, n);
    }
}

static void ir_ensures(IrGen *g, const TomNode *fn) {
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *n = fn->list2.items[i];
        if (n->kind == TOM_N_CONTRACT && !n->is_requires) ir_clause_check(g, n);
    }
}

/* ------------------------------------------------------------------ */
/* Expressions                                                         */

#define POS(n) (int)(n)->span.line, (int)(n)->span.column

/* Indice d'un champ de struct par son nom (-1 si introuvable). */
static int field_index(IrGen *g, TomType struct_ty, const char *name, uint32_t len,
                       TomType *fty) {
    const TomTypeInfo *info = user_decl_of(g, struct_ty);
    if (!info || info->is_enum) return -1;
    TomType fields[64];
    size_t n = user_charges(g, struct_ty, info->decl, -1, fields, 64);
    for (size_t i = 0; i < n; i++) {
        const TomNode *f = info->decl->list.items[i];
        if (f->name_len == len && memcmp(f->name, name, len) == 0) {
            if (fty) *fty = fields[i];
            return (int)i;
        }
    }
    return -1;
}

static unsigned ir_const_int(IrGen *g, int64_t v, TomType t) {
    unsigned k = ir_new_tmp(g);
    char *tn = ir_type_dup(t);
    if (t == TOM_TY_UINT)
        ir_ins(g, "%%t%u = const %llu : %s", k, (unsigned long long)(uint64_t)v, tn);
    else
        ir_ins(g, "%%t%u = const %lld : %s", k, (long long)v, tn);
    free(tn);
    return k;
}

/* Liste « %t1, %t2, … » ajoutée à une Str. */
static void ir_args_str(Str *s, const unsigned *args, size_t n) {
    for (size_t i = 0; i < n; i++) str_addf(s, "%s%%t%u", i ? ", " : "", args[i]);
}

/* Construction d'un variant (enum utilisateur, Option, Result) suivie
 * du retain du résultat, comme l'appel de constructeur du backend C11.
 * name : nom du variant ; rt : type construit. */
static unsigned ir_make_variant(IrGen *g, TomType rt, const char *name, uint32_t name_len,
                                const unsigned *args, size_t nargs, bool retain) {
    unsigned k = ir_new_tmp(g);
    Str s;
    str_init(&s);
    str_addf(&s, "%%t%u = make.variant <", k);
    type_str(rt, &s);
    str_addf(&s, ">, %.*s(", (int)name_len, name);
    ir_args_str(&s, args, nargs);
    str_add(&s, ") : ");
    type_str(rt, &s);
    ir_ins_str(g, &s);
    if (retain) ir_retain_val(g, rt, k);
    return k;
}

static unsigned ir_call_method_or_value(IrGen *g, const TomNode *e) {
    TomType rt = type_of(g, e);
    if (g->ty->call_impl && g->ty->call_impl[e->id]) {
        const TomNode *method = g->ty->call_impl[e->id];
        const TomModule *imod = g->ty->call_impl_unit[e->id];
        TomType spec[16];
        size_t nspec = 0;
        if (g->ty->call_trait[e->id]) {
            TomType concrete = type_of(g, e->list.items[0]);
            bool found = false;
            if (g->prog) {
                for (size_t i = 0; i < g->prog->nimpls && !found; i++) {
                    const TomImplReg *reg = &g->prog->impls[i];
                    if (reg->trait != g->ty->call_trait[e->id]) continue;
                    TomType pattern = reg->mod->types->impl_target[reg->impl->id];
                    TomType bind[16];
                    bool bound[16] = {false};
                    if (!cg_unify(g, pattern, concrete, bind, bound, 16)) continue;
                    for (size_t j = 0; j < reg->impl->list.count; j++)
                        if (reg->impl->list.items[j]->name_len == method->name_len &&
                            memcmp(reg->impl->list.items[j]->name, method->name,
                                   method->name_len) == 0) {
                            method = reg->impl->list.items[j];
                            imod = reg->mod;
                            nspec = reg->impl->list3.count;
                            for (size_t q = 0; q < nspec; q++) spec[q] = bind[q];
                            found = true;
                        }
                }
            }
            if (!found) return ir_const_int(g, 0, TOM_TY_INT);
        } else if (g->prog) {
            for (size_t i = 0; i < g->prog->nimpls; i++) {
                const TomImplReg *reg = &g->prog->impls[i];
                if (reg->mod != imod) continue;
                for (size_t j = 0; j < reg->impl->list.count; j++)
                    if (reg->impl->list.items[j] == method && reg->impl->list3.count > 0) {
                        TomType pattern = imod->types->impl_target[reg->impl->id];
                        TomType concrete = type_of(g, e->list.items[0]);
                        TomType bind[16];
                        bool bound[16] = {false};
                        if (cg_unify(g, pattern, concrete, bind, bound, 16)) {
                            nspec = reg->impl->list3.count;
                            for (size_t q = 0; q < nspec; q++) spec[q] = bind[q];
                        }
                    }
            }
        }
        unsigned margs[64];
        size_t n = e->list.count < 64 ? e->list.count : 64;
        for (size_t i = 0; i < n; i++) margs[i] = ir_expr(g, e->list.items[i]);
        unsigned k = ir_new_tmp(g);
        char fname[640];
        unit_func_name(g, imod, method, spec, nspec, fname, sizeof fname);
        Str s;
        str_init(&s);
        str_addf(&s, "%%t%u = call @%s(", k, fname);
        ir_args_str(&s, margs, n);
        str_add(&s, ") : ");
        type_str(rt, &s);
        str_addf(&s, " @%d:%d", POS(e));
        ir_ins_str(g, &s);
        return k;
    }
    /* Valeur fonction : l'appelé est évalué d'abord (gauche à droite). */
    unsigned cv = ir_expr(g, e->a);
    unsigned vargs[64];
    size_t n = e->list.count < 64 ? e->list.count : 64;
    for (size_t i = 0; i < n; i++) vargs[i] = ir_expr(g, e->list.items[i]);
    unsigned k = ir_new_tmp(g);
    Str s;
    str_init(&s);
    str_addf(&s, "%%t%u = call.closure %%t%u(", k, cv);
    ir_args_str(&s, vargs, n);
    str_add(&s, ") : ");
    type_str(rt, &s);
    str_addf(&s, " @%d:%d", POS(e));
    ir_ins_str(g, &s);
    return k;
}

static unsigned ir_get_tag(IrGen *g, unsigned v);
static unsigned ir_get_field(IrGen *g, unsigned v, int idx, TomType t);

/* ------------------------------------------------------------------ */
/* ZÊTA : abaissement des chaînes et de « run » (spec/zeta.md §9).    */
/* Comme le backend C11 : aucune valeur Zeta à l'exécution ; les      */
/* étapes deviennent des appels directs, « >>? » un branchement sur   */
/* le discriminant avec fusion par emplacement (patron de « and »).   */

static unsigned ir_zeta_steps(IrGen *g, const TomNode *e, unsigned inval) {
    switch (e->kind) {
    case TOM_N_ZETA_REF: {
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(g->res, e, &fm);
        if (!s) return ir_const_int(g, 0, TOM_TY_INT);
        const TomNode *decl = s->decl;
        const TomTypes *dt = fm ? fm->types : g->ty;
        TomType zt = dt->zeta_type[decl->id];
        TomCtxId dctx = tom_type_zeta_ctx(zt);
        TomType out = tom_type_arg(zt, 1);
        unsigned args[65];
        args[0] = inval;
        size_t na = 1;
        for (size_t i = 0; i < tom_ctx_count(dctx) && na < 65; i++) {
            uint32_t nl = 0;
            const char *nm = tom_ctx_name(dctx, i, &nl);
            int idx = tom_ctx_find(g->zeta_ctx, nm, nl);
            args[na++] = idx >= 0 ? g->zeta_vals[idx] : 0;
            /* La zêta libère ses ressources de contexte à son retour :
             * chaque étape consomme donc sa propre référence, et
             * ir_run_call rend la sienne une seule fois à la fin (même
             * discipline que zeta_leaf du backend C11 ; sans ce retain,
             * un contexte partagé par deux étapes était libéré deux
             * fois). */
            if (idx >= 0) ir_retain_val(g, tom_ctx_type(dctx, i), g->zeta_vals[idx]);
        }
        char fname[640];
        unit_func_name(g, fm, decl, NULL, 0, fname, sizeof fname);
        unsigned k = ir_new_tmp(g);
        Str str;
        str_init(&str);
        str_addf(&str, "%%t%u = call @%s(", k, fname);
        ir_args_str(&str, args, na);
        str_add(&str, ") : ");
        type_str(out, &str);
        str_addf(&str, " @%d:%d", POS(e));
        ir_ins_str(g, &str);
        return k;
    }
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(g->res, e);
        if (s && s->kind == TOM_SYM_CHAIN) return ir_zeta_steps(g, s->decl->a, inval);
        if (s && s->kind == TOM_SYM_LOCAL) return ir_zeta_steps(g, s->decl->b, inval);
        return ir_const_int(g, 0, TOM_TY_INT);
    }
    case TOM_N_MEMBER: {
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(g->res, e, &fm);
        if (s && s->kind == TOM_SYM_CHAIN) {
            const TomModule *save = g->module;
            gen_use_unit(g, (TomModule *)fm);
            unsigned r = ir_zeta_steps(g, s->decl->a, inval);
            gen_use_unit(g, (TomModule *)save);
            return r;
        }
        return ir_const_int(g, 0, TOM_TY_INT);
    }
    case TOM_N_BINARY: {
        TomType lt = type_of(g, e->a);
        if (e->op == TOM_TK_CHAIN) {
            unsigned l = ir_zeta_steps(g, e->a, inval);
            return ir_zeta_steps(g, e->b, l);
        }
        /* « >>? » : court-circuit sur None / Err. */
        unsigned l = ir_zeta_steps(g, e->a, inval);
        TomType lout = tom_type_arg(lt, 1);
        TomType out = tom_type_arg(type_of(g, e), 1);
        bool is_opt = tom_type_kind(lout) == TOM_TYK_OPTION;
        int slot = -1;
        for (size_t i = 0; i < g->nzslots; i++)
            if (g->zslots[i].mod == g->module && g->zslots[i].id == e->id)
                slot = g->zslots[i].slot;
        unsigned tag = ir_get_tag(g, l);
        unsigned one = ir_const_int(g, 1, TOM_TY_INT);
        unsigned alive = ir_new_tmp(g);
        ir_ins(g, "%%t%u = eq %%t%u, %%t%u : Int -> Bool", alive, tag, one);
        int ok_b = ir_new_block(g);
        int sc_b = ir_new_block(g);
        int join_b = ir_new_block(g);
        ir_term(g, "cbr %%t%u -> %s, %s", alive, ir_label(g, ok_b), ir_label(g, sc_b));
        ir_go_block(g, sc_b);
        unsigned r0;
        if (is_opt) {
            r0 = ir_make_variant(g, out, "None", 4, NULL, 0, false);
        } else {
            TomType et = tom_type_arg(lout, 1);
            unsigned ev = ir_get_field(g, l, 0, et);
            ir_retain_val(g, et, ev);
            r0 = ir_make_variant(g, out, "Err", 3, &ev, 1, false);
        }
        ir_store(g, slot, r0);
        /* La valeur de gauche a été consommée par l'extraction de
         * sa charge d'erreur (retenue pour le variant) : sa propre
         * référence est libérée ici, comme le fait le backend C11
         * pour ses temporaires zêta. Sans cela, chaque « >>? »
         * fuit la charge du Result/Option de gauche. */
        ir_release_val(g, lout, l);
        ir_term(g, "br -> %s", ir_label(g, join_b));
        ir_go_block(g, ok_b);
        TomType carried = tom_type_arg(lout, 0);
        unsigned cv = ir_get_field(g, l, 0, carried);
        ir_retain_val(g, carried, cv);
        unsigned w = ir_zeta_steps(g, e->b, cv);
        /* flat_map (DR-13) : sortie de droite déjà monadique = le
         * résultat tel quel ; sinon enveloppe Some / Ok. */
        bool flat = out == tom_type_arg(type_of(g, e->b), 1);
        unsigned r1 = flat ? w
                           : ir_make_variant(g, out, is_opt ? "Some" : "Ok",
                                             is_opt ? 4 : 2, &w, 1, true);
        ir_store(g, slot, r1);
        /* Même libération que sur la branche de court-circuit :
         * la charge utile vit désormais par la référence de « cv »
         * (consommée par les étapes de droite), la référence propre
         * de la valeur de gauche est éteinte ici. */
        ir_release_val(g, lout, l);
        ir_term(g, "br -> %s", ir_label(g, join_b));
        ir_go_block(g, join_b);
        return ir_load(g, slot, out);
    }
    default:
        return ir_const_int(g, 0, TOM_TY_INT);
    }
}

/* Appel « run(chaine, entrée, injections…) » : les arguments sont
 * évalués dans l'ordre du source, puis les étapes sont abaissées. */
static unsigned ir_run_call(IrGen *g, const TomNode *e) {
    TomType ct = type_of(g, e->list.items[0]);
    TomCtxId ctx = tom_type_zeta_ctx(ct);
    unsigned in = ir_expr(g, e->list.items[1]);
    unsigned vals[64];
    for (size_t i = 0; i < 64; i++) vals[i] = 0;
    for (size_t i = 2; i < e->list.count; i++) {
        const TomNode *a = e->list.items[i];
        if (a->kind != TOM_N_INJECT) continue;
        int idx = tom_ctx_find(ctx, a->name, a->name_len);
        if (idx >= 0 && idx < 64) vals[idx] = ir_expr(g, a->a);
    }
    TomCtxId save_ctx = g->zeta_ctx;
    unsigned save_vals[64];
    memcpy(save_vals, g->zeta_vals, sizeof save_vals);
    g->zeta_ctx = ctx;
    memcpy(g->zeta_vals, vals, sizeof vals);
    unsigned r = ir_zeta_steps(g, e->list.items[0], in);
    for (size_t i = 0; i < tom_ctx_count(ctx) && i < 64; i++)
        if (vals[i]) ir_release_val(g, tom_ctx_type(ctx, i), vals[i]);
    g->zeta_ctx = save_ctx;
    memcpy(g->zeta_vals, save_vals, sizeof save_vals);
    return r;
}

/* Emplacement temporaire d'un argument « mut » Array exprimé
 * (voir mslots), ou -1. */
static int mslot_of(IrGen *g, const TomNode *e, int arg) {
    for (size_t i = 0; i < g->nmslots; i++)
        if (g->mslots[i].mod == g->module && g->mslots[i].id == e->id &&
            g->mslots[i].arg == arg)
            return g->mslots[i].slot;
    return -1;
}

/* 1.3 niveau B (§6) : appel « extern » à modes — chemin dédié, miroir
 * du backend C11. « mut » Array[T] : « detach » de l'emplacement de
 * la variable (argument identifiant) ou de l'emplacement temporaire
 * de l'argument exprimé, avant l'appel. « out » : l'argument n'est
 * pas évalué ; le jeton d'argument de l'instruction « call » est
 * l'emplacement « %sN » de la variable, dont le backend prend
 * l'adresse ; pour un « extern struct », l'ancienne boîte est
 * relâchée et une boîte fraîche (make.struct à zéro champ) est
 * rangée dans l'emplacement avant l'appel. « owned » : aucun effet
 * ici (la référence est transférée à C, FFI-F-04). Validation zlib
 * 1.3 (2026-12-11) : pour les autres modes, un « release » de
 * chaque temporaire d'argument à compteur est émis APRÈS l'appel —
 * comme en C11 : l'appelé C ne relâche aucun paramètre TOM, et
 * sans cette relâche chaque emprunt fuyait une référence par appel
 * (constat LSan sur les corpus ffi, boîtes et tableaux). */
static unsigned ir_extern_call(IrGen *g, const TomNode *e, const TomSymbol *s) {
    const TomNode *decl = s->decl;
    size_t n = e->list.count < 64 ? e->list.count : 64;
    char argtok[64][24];
    unsigned argvs[64];
    for (size_t i = 0; i < 64; i++) argvs[i] = 0;
    for (size_t i = 0; i < n; i++) {
        const TomNode *prm = decl->list.items[i];
        TomType pt = type_of(g, prm);
        if (prm->ffi_mode == TOM_FFI_MUT && tom_type_kind(pt) == TOM_TYK_ARRAY &&
            e->list.items[i]->kind == TOM_N_IDENT) {
            const TomSymbol *as = tom_symbol_of(g->res, e->list.items[i]);
            int slot = as ? slot_of_sym(g, as) : -1;
            if (slot >= 0) {
                char *tn = ir_type_dup(pt);
                ir_ins(g, "detach %%s%d : %s", slot + 1, tn);
                free(tn);
            }
        }
    }
    for (size_t i = 0; i < n; i++) {
        const TomNode *prm = decl->list.items[i];
        TomType pt = type_of(g, prm);
        const TomNode *arg = e->list.items[i];
        if (prm->ffi_mode == TOM_FFI_OUT) {
            const TomSymbol *as = tom_symbol_of(g->res, arg);
            int slot = as ? slot_of_sym(g, as) : -1;
            const TomTypeInfo *info =
                tom_type_kind(pt) == TOM_TYK_USER ? user_decl_of(g, pt) : NULL;
            if (info && info->is_extern_struct && slot >= 0) {
                ir_release_slot(g, slot, pt);
                unsigned bk = ir_new_tmp(g);
                char *tn = ir_type_dup(pt);
                ir_ins(g, "%%t%u = make.struct @%s() : %s", bk, tom_type_mangle(pt),
                       tn);
                free(tn);
                ir_store(g, slot, bk);
            }
            snprintf(argtok[i], sizeof argtok[i], "%%s%d", slot + 1);
            continue;
        }
        unsigned v = ir_expr(g, arg);
        argvs[i] = v;
        if (prm->ffi_mode == TOM_FFI_MUT && tom_type_kind(pt) == TOM_TYK_ARRAY &&
            arg->kind != TOM_N_IDENT) {
            int slot = mslot_of(g, e, (int)i);
            if (slot >= 0) {
                ir_store(g, slot, v);
                char *tn = ir_type_dup(pt);
                ir_ins(g, "detach %%s%d : %s", slot + 1, tn);
                free(tn);
                v = ir_load(g, slot, pt);
                argvs[i] = v;
            }
        }
        snprintf(argtok[i], sizeof argtok[i], "%%t%u", v);
    }
    TomType rt = type_of(g, e);
    unsigned k = ir_new_tmp(g);
    Str str;
    str_init(&str);
    str_addf(&str, "%%t%u = call @%.*s(", k, (int)s->name_len, s->name);
    for (size_t i = 0; i < n; i++) {
        if (i) str_add(&str, ", ");
        str_add(&str, argtok[i]);
    }
    str_add(&str, ") : ");
    type_str(rt, &str);
    str_addf(&str, " @%d:%d", POS(e));
    ir_ins_str(g, &str);
    /* Validation zlib 1.3 : relâche post-appel des temporaires
     * d'arguments prêtés (voir l'en-tête de la fonction). */
    for (size_t i = 0; i < n; i++) {
        const TomNode *prm = decl->list.items[i];
        if (prm->ffi_mode == TOM_FFI_OWNED || prm->ffi_mode == TOM_FFI_OUT) continue;
        if (tom_type_kind(type_of(g, prm)) == TOM_TYK_FUNC) continue;
        ir_release_val(g, type_of(g, e->list.items[i]), argvs[i]);
    }
    return k;
}

/* Ops fonctionnelles (0.6) dont le helper emprunte une charge de
 * l'argument 0 dans son résultat (miroir de la discipline du backend
 * C11, qui ne libère jamais les arguments de ces helpers) :
 * unwrap_or_* rend la charge (ou le défaut, emprunté lui aussi) ;
 * filter_option rend l'Option d'entrée (branche Some) ;
 * map_result/flat_map_result rendent l'erreur d'entrée (branche Err) ;
 * map_error_result rend la charge d'entrée (branche Ok).
 * Le retain du temporaire d'argument est donc TRANSFÉRÉ au résultat :
 * il faut omettre le release post-appel, sinon le résultat pendouille
 * dès la libération du conteneur (UAF constaté : corruption du tas
 * 0xC0000374 sur string_from_bytes + unwrap_or_result en backend
 * natif, repro déterministe 5/5). Les autres ops (map_option,
 * flat_map_option, map_array, flat_map_array, filter_array) rendent
 * des valeurs fraîches : leur release post-appel reste émis. */
static bool ir_op_borrows_arg0(TomBuiltinId b) {
    switch (b) {
    case TOM_B_UNWRAP_OR_OPTION:
    case TOM_B_UNWRAP_OR_RESULT:
    case TOM_B_FILTER_OPTION:
    case TOM_B_MAP_RESULT:
    case TOM_B_FLAT_MAP_RESULT:
    case TOM_B_MAP_ERROR_RESULT:
        return true;
    default:
        return false;
    }
}

static unsigned ir_call(IrGen *g, const TomNode *e) {
    const TomNode *callee = e->a;
    const TomModule *smod = NULL;
    const TomSymbol *s = NULL;
    if (callee->kind == TOM_N_MEMBER && callee->parens == 0)
        s = tom_symbol_of_x(g->res, callee, &smod);
    else if (callee->kind == TOM_N_IDENT && callee->parens == 0) {
        s = tom_symbol_of(g->res, callee);
        smod = g->module;
    }
    /* ZÊTA : la forme « run » abaisse la chaîne au site d'appel. */
    if (s && s->kind == TOM_SYM_ZETA_RUN) return ir_run_call(g, e);
    /* 1.3 niveau B : les appels « extern » ont leur chemin dédié
     * (modes de propriété, §6). */
    if (s && s->kind == TOM_SYM_FUNC && s->decl->kind == TOM_N_EXTERN)
        return ir_extern_call(g, e, s);
    if (!s || (s->kind != TOM_SYM_CTOR && s->kind != TOM_SYM_USER_CTOR &&
               s->kind != TOM_SYM_BUILTIN && s->kind != TOM_SYM_FUNC))
        return ir_call_method_or_value(g, e);
    unsigned args[64];
    size_t n = e->list.count < 64 ? e->list.count : 64;
    for (size_t i = 0; i < n; i++) args[i] = ir_expr(g, e->list.items[i]);
    TomType rt = type_of(g, e);
    if (s->kind == TOM_SYM_CTOR) {
        const char *vn = tom_ctor_names[s->ctor];
        return ir_make_variant(g, rt, vn, (uint32_t)strlen(vn), args,
                               s->ctor == TOM_C_NONE ? 0 : n, true);
    }
    if (s->kind == TOM_SYM_USER_CTOR) {
        const TomNode *d = s->type_decl;
        if (d->is_enum)
            return ir_make_variant(g, rt, s->decl->name, s->decl->name_len, args, n, true);
        unsigned k = ir_new_tmp(g);
        Str str;
        str_init(&str);
        str_addf(&str, "%%t%u = make.struct @%s(", k, tom_type_mangle(rt));
        ir_args_str(&str, args, n);
        str_add(&str, ") : ");
        type_str(rt, &str);
        ir_ins_str(g, &str);
        /* 1.3 (FFI-E-09, FFI-E-11) : construction d'un « extern
         * struct » — miroir du backend C11 : aucun retain du
         * résultat (la référence de la boîte fraîche, compteur à 1,
         * est celle du résultat) et relâche des temporaires
         * d'arguments après la copie par valeur des champs. Le
         * retain générique ci-dessous, qui retient la boîte
         * elle-même, laissait une référence orpheline par
         * construction (constat LSan, validation zlib 1.3). */
        const TomTypeInfo *cinfo = user_decl_of(g, rt);
        if (cinfo && cinfo->is_extern_struct) {
            for (size_t i = 0; i < n; i++)
                ir_release_val(g, type_of(g, e->list.items[i]), args[i]);
        } else {
            ir_retain_val(g, rt, k);
        }
        return k;
    }
    unsigned k = ir_new_tmp(g);
    Str str;
    str_init(&str);
    if (s->kind == TOM_SYM_BUILTIN) {
        str_addf(&str, "%%t%u = call @builtin.%s(", k, tom_builtin(s->builtin)->name);
    } else if (s->kind == TOM_SYM_FUNC && s->decl->kind == TOM_N_EXTERN) {
        /* 0.6 (OD-079) : appel externe — nom TOM brut, sans préfixe
         * tom_f_ ni préfixe d'unité (déclaré dans l'en-tête extern). */
        str_addf(&str, "%%t%u = call @%.*s(", k, (int)s->name_len, s->name);
    } else {
        char fname[640];
        call_c_name(g, smod, s->decl, e, fname, sizeof fname);
        str_addf(&str, "%%t%u = call @%s(", k, fname);
    }
    ir_args_str(&str, args, n);
    str_add(&str, ") : ");
    type_str(rt, &str);
    str_addf(&str, " @%d:%d", POS(e));
    ir_ins_str(g, &str);
    /* Audit 1.2 (proposition testee, a valider) : pour un appel a une
     * fonction TOM, le retain du temporaire d'argument est TRANSFERE a
     * l'appele, qui libere son parametre (convention du backend C11 :
     * retain avant l'appel, aucun release chez l'appelant). Pour un
     * builtin du runtime (@builtin.* abaisse en appel tom_b_* direct),
     * l'appele C n'a pas de parametre TOM et ne libere rien : la
     * reference du temporaire reste chez l'appelant et doit etre
     * liberee apres l'appel, comme le fait le backend C11 pour les
     * builtins (retain avant / release apres). Sans ce release, chaque
     * argument a compteur passe a un builtin fuit une reference dans
     * le backend LLVM (mesure LSan, audit 1.2). */
    if (s->kind == TOM_SYM_BUILTIN) {
        /* Exception : helpers d'opérations qui empruntent (voir
         * ir_op_borrows_arg0) — le retain de l'argument 0 est transféré
         * au résultat emprunté, son release est omis. unwrap_or_*
         * emprunte aussi l'argument 1 (le défaut rendu sur la branche
         * Err/None) : son release est omis également. Omettre un
         * release ne peut qu'augmenter un compteur (fuite, sans danger) ;
         * l'émettre là où la charge est empruntée provoque un UAF. */
        bool borrow0 = ir_op_borrows_arg0(s->builtin);
        bool borrow1 = s->builtin == TOM_B_UNWRAP_OR_OPTION ||
                       s->builtin == TOM_B_UNWRAP_OR_RESULT;
        for (size_t i = 0; i < n; i++) {
            if ((i == 0 && borrow0) || (i == 1 && borrow1)) continue;
            ir_release_val(g, type_of(g, e->list.items[i]), args[i]);
        }
    }
    return k;
}

static unsigned ir_expr(IrGen *g, const TomNode *e) {
    TomType t = type_of(g, e);
    unsigned k;
    switch (e->kind) {
    case TOM_N_INT:
        return ir_const_int(g, (int64_t)e->token->int_value, t);
    case TOM_N_FLOAT: {
        k = ir_new_tmp(g);
        char *tn = ir_type_dup(t);
        ir_ins(g, "%%t%u = const %a : %s", k, e->token->float_value, tn);
        free(tn);
        return k;
    }
    case TOM_N_STRING: {
        k = ir_new_tmp(g);
        Str s;
        str_init(&s);
        str_addf(&s, "%%t%u = const ", k);
        str_ir_string(&s, e->token->str_value, e->token->str_len);
        str_add(&s, " : String");
        ir_ins_str(g, &s);
        return k;
    }
    case TOM_N_BOOL:
        k = ir_new_tmp(g);
        ir_ins(g, "%%t%u = const %s : Bool", k, e->bool_value ? "true" : "false");
        return k;
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(g->res, e);
        if (s && (s->kind == TOM_SYM_ZETA || s->kind == TOM_SYM_CHAIN ||
                  s->kind == TOM_SYM_ZETA_RUN)) {
            /* ZÊTA : aucune valeur d'exécution (voir ir_zeta_steps). */
            return ir_const_int(g, 0, TOM_TY_INT);
        }
        if (s && s->kind == TOM_SYM_RESULT) {
            k = ir_load(g, g->result_slot, t);
            ir_retain_val(g, t, k);
            return k;
        }
        if (s && s->kind == TOM_SYM_FUNC) {
            char wn[640];
            wrap_func_name(g, g->module, s->decl, wn, sizeof wn);
            k = ir_new_tmp(g);
            Str str;
            str_init(&str);
            str_addf(&str, "%%t%u = closure @%s, [] : ", k, wn);
            type_str(t, &str);
            ir_ins_str(g, &str);
            return k;
        }
        if (s && s->kind == TOM_SYM_BUILTIN) {
            char wn[640];
            wrap_builtin_name(s->builtin, wn, sizeof wn);
            k = ir_new_tmp(g);
            Str str;
            str_init(&str);
            str_addf(&str, "%%t%u = closure @%s, [] : ", k, wn);
            type_str(t, &str);
            ir_ins_str(g, &str);
            return k;
        }
        if (s && s->kind == TOM_SYM_CTOR) {
            /* None, seul constructeur nu du prélude. */
            return ir_make_variant(g, t, "None", 4, NULL, 0, false);
        }
        if (s && s->kind == TOM_SYM_USER_CTOR) {
            /* Variant nu (sans charge). */
            return ir_make_variant(g, t, s->decl->name, s->decl->name_len, NULL, 0, false);
        }
        if (s) {
            k = ir_load(g, slot_of_sym(g, s), t);
            ir_retain_val(g, t, k);
            return k;
        }
        return ir_const_int(g, 0, TOM_TY_INT); /* identifiant inconnu */
    }
    case TOM_N_MEMBER: {
        const TomModule *fm = NULL;
        const TomSymbol *xs = tom_symbol_of_x(g->res, e, &fm);
        if (xs && xs->kind == TOM_SYM_CHAIN) {
            /* ZÊTA : une chaîne étrangère n'a pas de valeur (voir
             * ir_zeta_steps). */
            return ir_const_int(g, 0, TOM_TY_INT);
        }
        if (xs && xs->kind == TOM_SYM_FUNC) {
            char wn[640];
            wrap_func_name(g, fm, xs->decl, wn, sizeof wn);
            k = ir_new_tmp(g);
            Str str;
            str_init(&str);
            str_addf(&str, "%%t%u = closure @%s, [] : ", k, wn);
            type_str(t, &str);
            ir_ins_str(g, &str);
            return k;
        }
        if (xs && xs->kind == TOM_SYM_USER_CTOR)
            return ir_make_variant(g, t, xs->decl->name, xs->decl->name_len, NULL, 0, false);
        unsigned a = ir_expr(g, e->a);
        TomType fty = TOM_TY_ERROR;
        int idx = field_index(g, type_of(g, e->a), e->name, e->name_len, &fty);
        k = ir_new_tmp(g);
        char *tn = ir_type_dup(t);
        ir_ins(g, "%%t%u = get.field %%t%u, %d : %s", k, a, idx, tn);
        free(tn);
        /* Validation zlib 1.3 (2026-12-11) : champ « extern struct »
         * imbriqué lu depuis un « extern struct » — le backend
         * matérialise une boîte copie fraîche (compteur à 1, détenue
         * par ce temporaire) ; un retain la porterait à 2 sans
         * consommateur pour la seconde référence (fuite LSan de la
         * boîte copie, corpus struct_remplie en LLVM). Les autres
         * champs à compteur sont partagés : retain ordinaire. */
        const TomTypeInfo *binfo =
            tom_type_kind(type_of(g, e->a)) == TOM_TYK_USER
                ? user_decl_of(g, type_of(g, e->a))
                : NULL;
        const TomTypeInfo *finfo =
            tom_type_kind(t) == TOM_TYK_USER ? user_decl_of(g, t) : NULL;
        if (!(binfo && binfo->is_extern_struct && finfo && finfo->is_extern_struct))
            ir_retain_val(g, t, k);
        /* Validation zlib 1.3 (2026-12-11) : le temporaire de base
         * a été retenu par son évaluation (identifiant chargé) ; la
         * projection copie la valeur du champ (déjà retenue
         * ci-dessus si elle est à compteur) — la référence de la
         * base doit être relâchée, comme le backend C11 qui n'en
         * prend aucune. Sans ce release, chaque accès de champ sur
         * une valeur à compteur (boîte d'« extern struct », struct
         * à champs retenus…) fuyait une référence dans le backend
         * LLVM (constat LSan, y compris hors FFI : indexation d'un
         * Array nommé). */
        ir_release_val(g, type_of(g, e->a), a);
        return k;
    }
    case TOM_N_INDEX: {
        unsigned a = ir_expr(g, e->a);
        unsigned b = ir_expr(g, e->b);
        k = ir_new_tmp(g);
        char *tn = ir_type_dup(t);
        ir_ins(g, "%%t%u = get.index %%t%u, %%t%u : %s @%d:%d", k, a, b, tn, POS(e));
        free(tn);
        ir_retain_val(g, t, k);
        /* Validation zlib 1.3 : même discipline que get.field —
         * relâche des temporaires de base et d'indice après la
         * projection (l'élément produit est retenu ci-dessus). */
        ir_release_val(g, type_of(g, e->a), a);
        ir_release_val(g, type_of(g, e->b), b);
        return k;
    }
    case TOM_N_LAMBDA: {
        const TomCaptureList *cl = &g->res->captures[e->id];
        unsigned caps[64];
        TomType ctypes[64];
        size_t nc = cl->count < 64 ? cl->count : 64;
        for (size_t i = 0; i < nc; i++) {
            const TomSymbol *cs = &g->res->syms[cl->syms[i]];
            ctypes[i] = capture_type(g, cs);
            caps[i] = ir_load(g, slot_of_sym(g, cs), ctypes[i]);
        }
        char lamname[768];
        lambda_names(g, g->module, e, g->spec_args, g->nspec_args, lamname, sizeof lamname);
        k = ir_new_tmp(g);
        Str str;
        str_init(&str);
        str_addf(&str, "%%t%u = closure @%s, [", k, lamname);
        ir_args_str(&str, caps, nc);
        str_add(&str, "] : ");
        type_str(t, &str);
        ir_ins_str(g, &str);
        /* Les captures sont retenues, comme les champs de
         * l'environnement du backend C11. */
        for (size_t i = 0; i < nc; i++) ir_retain_val(g, ctypes[i], caps[i]);
        return k;
    }
    case TOM_N_ARRAY_LIT: {
        TomType elem = tom_type_arg(t, 0);
        unsigned elems[1024];
        size_t n = e->list.count < 1024 ? e->list.count : 1024;
        k = ir_new_tmp(g);
        for (size_t i = 0; i < n; i++) elems[i] = ir_expr(g, e->list.items[i]);
        Str str;
        str_init(&str);
        str_addf(&str, "%%t%u = make.array [", k);
        ir_args_str(&str, elems, n);
        str_add(&str, "] : ");
        type_str(t, &str);
        ir_ins_str(g, &str);
        for (size_t i = 0; i < n; i++) ir_retain_val(g, elem, elems[i]);
        return k;
    }
    case TOM_N_TRY: {
        unsigned a = ir_expr(g, e->a);
        TomType ot = type_of(g, e->a);
        bool is_opt = tom_type_kind(ot) == TOM_TYK_OPTION;
        unsigned tag = ir_new_tmp(g);
        ir_ins(g, "%%t%u = get.tag %%t%u : Int", tag, a);
        unsigned zero = ir_const_int(g, 0, TOM_TY_INT);
        unsigned is_none = ir_new_tmp(g);
        ir_ins(g, "%%t%u = eq %%t%u, %%t%u : Int -> Bool", is_none, tag, zero);
        int prop_b = ir_new_block(g);
        int ok_b = ir_new_block(g);
        ir_term(g, "cbr %%t%u -> %s, %s", is_none, ir_label(g, prop_b), ir_label(g, ok_b));
        ir_go_block(g, prop_b);
        unsigned pv;
        if (is_opt) {
            pv = ir_make_variant(g, g->ret, "None", 4, NULL, 0, false);
        } else {
            TomType et = tom_type_arg(ot, 1);
            unsigned ev = ir_new_tmp(g);
            char *etn = ir_type_dup(et);
            ir_ins(g, "%%t%u = get.field %%t%u, 0 : %s", ev, a, etn);
            free(etn);
            pv = ir_make_variant(g, g->ret, "Err", 3, &ev, 1, false);
        }
        if (g->cur_fn && fn_has_ensures(g->cur_fn)) {
            /* Propagation par « ? » : la valeur propagée devient
             * « result », les ensures sont vérifiés, puis elle est
             * rendue — après libération des portées et des tableaux
             * figés des boucles englobantes, comme un return. */
            ir_store(g, g->result_slot, pv);
            ir_ensures(g, g->cur_fn);
            release_all_live(g);
            release_loop_arrays(g);
            release_match_scruts(g, -1);
            unsigned rv = ir_load(g, g->result_slot, g->ret);
            ir_term(g, "ret %%t%u", rv);
        } else {
            release_all_live(g);
            release_loop_arrays(g);
            release_match_scruts(g, -1);
            ir_term(g, "ret %%t%u", pv);
        }
        ir_go_block(g, ok_b);
        k = ir_new_tmp(g);
        char *tn = ir_type_dup(t);
        ir_ins(g, "%%t%u = get.field %%t%u, 0 : %s", k, a, tn);
        free(tn);
        ir_retain_val(g, t, k);
        return k;
    }
    case TOM_N_UNARY: {
        if (g->ty->neg_literal[e->id]) {
            uint64_t v = e->a->token->int_value;
            if (v == (uint64_t)INT64_MAX + 1u) return ir_const_int(g, INT64_MIN, t);
            return ir_const_int(g, -(int64_t)v, t);
        }
        unsigned a = ir_expr(g, e->a);
        k = ir_new_tmp(g);
        if (e->op == TOM_TK_KW_NOT) ir_ins(g, "%%t%u = not %%t%u : Bool", k, a);
        else if (t == TOM_TY_FLOAT) ir_ins(g, "%%t%u = fneg %%t%u : Float", k, a);
        /* PGO (1.2) : moins unaire prouvé -> forme native « inegn ». */
        else if (ir_pgo_proven(g, e)) ir_ins(g, "%%t%u = inegn %%t%u : Int @%d:%d", k, a, POS(e));
        else ir_ins(g, "%%t%u = ineg %%t%u : Int @%d:%d", k, a, POS(e));
        return k;
    }
    case TOM_N_BINARY: {
        TomTokenKind op = e->op;
        if (op == TOM_TK_CHAIN || op == TOM_TK_CHAINQ) {
            /* ZÊTA : composition hors « run » — aucune valeur (les
             * positions utiles passent par ir_zeta_steps). */
            return ir_const_int(g, 0, TOM_TY_INT);
        }
        if (op == TOM_TK_KW_AND || op == TOM_TK_KW_OR) {
            int slot = (int)g->node_slot[e->id] - 1;
            unsigned a = ir_expr(g, e->a);
            ir_store(g, slot, a);
            int rhs_b = ir_new_block(g);
            int join_b = ir_new_block(g);
            if (op == TOM_TK_KW_AND)
                ir_term(g, "cbr %%t%u -> %s, %s", a, ir_label(g, rhs_b), ir_label(g, join_b));
            else
                ir_term(g, "cbr %%t%u -> %s, %s", a, ir_label(g, join_b), ir_label(g, rhs_b));
            ir_go_block(g, rhs_b);
            unsigned b = ir_expr(g, e->b);
            ir_store(g, slot, b);
            ir_term(g, "br -> %s", ir_label(g, join_b));
            ir_go_block(g, join_b);
            return ir_load(g, slot, TOM_TY_BOOL);
        }
        unsigned a = ir_expr(g, e->a), b = ir_expr(g, e->b);
        TomType ot = type_of(g, e->a);
        k = ir_new_tmp(g);
        char *otn = ir_type_dup(ot);
        switch (op) {
        case TOM_TK_EQ:
            ir_ins(g, "%%t%u = eq %%t%u, %%t%u : %s -> Bool", k, a, b, otn);
            break;
        case TOM_TK_NE: {
            ir_ins(g, "%%t%u = eq %%t%u, %%t%u : %s -> Bool", k, a, b, otn);
            unsigned nk = ir_new_tmp(g);
            ir_ins(g, "%%t%u = not %%t%u : Bool", nk, k);
            k = nk;
            break;
        }
        case TOM_TK_LT:
            ir_ins(g, "%%t%u = cmp lt %%t%u, %%t%u : %s -> Bool", k, a, b, otn);
            break;
        case TOM_TK_LE:
            ir_ins(g, "%%t%u = cmp le %%t%u, %%t%u : %s -> Bool", k, a, b, otn);
            break;
        case TOM_TK_GT:
            ir_ins(g, "%%t%u = cmp gt %%t%u, %%t%u : %s -> Bool", k, a, b, otn);
            break;
        case TOM_TK_GE:
            ir_ins(g, "%%t%u = cmp ge %%t%u, %%t%u : %s -> Bool", k, a, b, otn);
            break;
        default: {
            const char *mn = "?";
            char mnbuf[8];
            bool pos = true;
            if (ot == TOM_TY_INT)
                mn = op == TOM_TK_PLUS ? "iadd" : op == TOM_TK_MINUS ? "isub"
                     : op == TOM_TK_STAR ? "imul" : op == TOM_TK_SLASH ? "idiv" : "imod";
            else if (ot == TOM_TY_UINT)
                mn = op == TOM_TK_PLUS ? "uadd" : op == TOM_TK_MINUS ? "usub"
                     : op == TOM_TK_STAR ? "umul" : op == TOM_TK_SLASH ? "udiv" : "umod";
            else {
                mn = op == TOM_TK_PLUS ? "fadd" : op == TOM_TK_MINUS ? "fsub"
                     : op == TOM_TK_STAR ? "fmul" : "fdiv";
                pos = false;
            }
            /* PGO (1.2) : opération prouvée -> forme native suffixée « n ». */
            if (pos && ir_pgo_proven(g, e)) {
                snprintf(mnbuf, sizeof mnbuf, "%sn", mn);
                mn = mnbuf;
            }
            char *tn = ir_type_dup(t);
            if (pos) ir_ins(g, "%%t%u = %s %%t%u, %%t%u : %s @%d:%d", k, mn, a, b, tn, POS(e));
            else ir_ins(g, "%%t%u = %s %%t%u, %%t%u : %s", k, mn, a, b, tn);
            free(tn);
            break;
        }
        }
        free(otn);
        return k;
    }
    case TOM_N_CALL: return ir_call(g, e);
    default:
        return ir_const_int(g, 0, TOM_TY_INT); /* construction non supportée */
    }
}

/* ------------------------------------------------------------------ */
/* Instructions                                                        */

static void ir_stmts(IrGen *g, const TomNodeList *l);

static unsigned ir_const_unit(IrGen *g) {
    unsigned k = ir_new_tmp(g);
    ir_ins(g, "%%t%u = const unit : Unit", k);
    return k;
}

/* Arithmétique d'une affectation composée (miroir de arith() du
 * backend C11 : mêmes formes, position du nœud d'affectation). */
static unsigned ir_op_assign_arith(IrGen *g, TomType t, TomTokenKind op, unsigned a, unsigned b,
                                   const TomNode *at) {
    unsigned k = ir_new_tmp(g);
    char *tn = ir_type_dup(t);
    const char *mn = "?";
    char mnbuf[8];
    bool pos = true;
    if (t == TOM_TY_INT)
        mn = op == TOM_TK_PLUS_ASSIGN ? "iadd" : op == TOM_TK_MINUS_ASSIGN ? "isub"
             : op == TOM_TK_STAR_ASSIGN ? "imul" : op == TOM_TK_SLASH_ASSIGN ? "idiv" : "imod";
    else if (t == TOM_TY_UINT)
        mn = op == TOM_TK_PLUS_ASSIGN ? "uadd" : op == TOM_TK_MINUS_ASSIGN ? "usub"
             : op == TOM_TK_STAR_ASSIGN ? "umul" : op == TOM_TK_SLASH_ASSIGN ? "udiv" : "umod";
    else {
        mn = op == TOM_TK_PLUS_ASSIGN ? "fadd" : op == TOM_TK_MINUS_ASSIGN ? "fsub"
             : op == TOM_TK_STAR_ASSIGN ? "fmul" : "fdiv";
        pos = false;
    }
    /* PGO (1.2) : l'opération est portée par le nœud d'affectation. */
    if (pos && ir_pgo_proven(g, at)) {
        snprintf(mnbuf, sizeof mnbuf, "%sn", mn);
        mn = mnbuf;
    }
    if (pos) ir_ins(g, "%%t%u = %s %%t%u, %%t%u : %s @%d:%d", k, mn, a, b, tn, POS(at));
    else ir_ins(g, "%%t%u = %s %%t%u, %%t%u : %s", k, mn, a, b, tn);
    free(tn);
    return k;
}

/* Une étape d'un chemin d'affectation (de la racine vers la feuille). */
typedef struct {
    const TomNode *node; /* nœud MEMBER ou INDEX de l'étape */
    bool is_index;
    int field_idx;       /* étapes MEMBER */
    TomType cont_ty;     /* type du contenant avant l'étape */
    TomType step_ty;     /* type de la valeur produite par l'étape */
    unsigned idx_tmp;    /* étapes INDEX : temporaire de l'indice */
} IrStep;

static void ir_write_path(IrGen *g, int slot, IrStep *steps, size_t n, size_t i, unsigned value,
                          const TomNode *assign_node) {
    if (i == n) {
        ir_store(g, slot, value);
        return;
    }
    IrStep *st = &steps[i];
    bool last = i + 1 == n;
    int ts = (int)g->node_slot[assign_node->id] - 1 + (int)i;
    if (!st->is_index) {
        if (last) {
            ir_ins(g, "set.field %%s%d, %d, %%t%u", slot + 1, st->field_idx, value);
            return;
        }
        unsigned cur = ir_load(g, slot, st->cont_ty);
        unsigned fld = ir_new_tmp(g);
        char *ftn = ir_type_dup(st->step_ty);
        ir_ins(g, "%%t%u = get.field %%t%u, %d : %s", fld, cur, st->field_idx, ftn);
        free(ftn);
        ir_store(g, ts, fld);
        ir_write_path(g, ts, steps, n, i + 1, value, assign_node);
        unsigned back = ir_load(g, ts, st->step_ty);
        ir_ins(g, "set.field %%s%d, %d, %%t%u", slot + 1, st->field_idx, back);
        return;
    }
    if (last) {
        ir_ins(g, "set.index %%s%d, %%t%u, %%t%u @%d:%d", slot + 1, st->idx_tmp, value,
               (int)st->node->span.line, (int)st->node->span.column);
        return;
    }
    /* Cascade de copie à l'écriture (miroir du backend C11, qui
     * détache la lvalue à chaque niveau) : le tableau contenant est
     * détaché dans son emplacement avant la projection, afin que le
     * compteur de l'élément descendu reflète le partage au niveau du
     * contenant et que l'étape suivante détache à son tour. Sans ce
     * détachement, une écriture imbriquée (a[i][j] = v, ctx.tt[b][i])
     * modifie en place un tableau partagé dès que le compteur de
     * l'élément ne porte pas la trace du partage du contenant. */
    {
        char *ctn = ir_type_dup(st->cont_ty);
        ir_ins(g, "detach %%s%d : %s", slot + 1, ctn);
        free(ctn);
    }
    unsigned arr = ir_load(g, slot, st->cont_ty);
    unsigned el = ir_new_tmp(g);
    char *etn = ir_type_dup(st->step_ty);
    ir_ins(g, "%%t%u = get.index %%t%u, %%t%u : %s @%d:%d", el, arr, st->idx_tmp, etn,
           (int)st->node->span.line, (int)st->node->span.column);
    free(etn);
    ir_store(g, ts, el);
    ir_write_path(g, ts, steps, n, i + 1, value, assign_node);
    unsigned back = ir_load(g, ts, st->step_ty);
    ir_ins(g, "set.index %%s%d, %%t%u, %%t%u @%d:%d", slot + 1, st->idx_tmp, back,
           (int)st->node->span.line, (int)st->node->span.column);
}

/* Affectation : miroir de gen_assign du backend C11. Les indices sont
 * évalués de la racine vers la feuille, puis la descente de préparation
 * vérifie les bornes (get.index) avant l'évaluation de la valeur —
 * TOM-RUN-008 prime donc sur les erreurs de la valeur, comme en C11.
 * L'ancienne valeur de la cible est libérée après l'écriture (les
 * détachements du chemin d'écriture la retiennent d'abord, comme le
 * detach de la lvalue précède emit_release_lv en C11). */
static void ir_assign(IrGen *g, const TomNode *n) {
    /* Chaîne des étapes, de la racine vers la feuille. */
    const TomNode *chain[32];
    size_t m = 0;
    const TomNode *c = n->a;
    while (c && (c->kind == TOM_N_MEMBER || c->kind == TOM_N_INDEX) && m < 32) {
        chain[m++] = c;
        c = c->a;
    }
    const TomNode *root = c; /* TOM_N_IDENT */
    const TomSymbol *rs = root ? tom_symbol_of(g->res, root) : NULL;
    int root_slot = slot_of_sym(g, rs);
    TomType root_ty = root ? type_of(g, root) : TOM_TY_ERROR;
    TomType tt = type_of(g, n->a);
    IrStep steps[32];
    size_t nsteps = m;
    for (size_t j = 0; j < m; j++) {
        const TomNode *sn = chain[m - 1 - j];
        steps[j].node = sn;
        steps[j].is_index = sn->kind == TOM_N_INDEX;
        steps[j].cont_ty = type_of(g, sn->a);
        steps[j].step_ty = type_of(g, sn);
        steps[j].field_idx = -1;
        steps[j].idx_tmp = 0;
        if (!steps[j].is_index) {
            TomType fty = TOM_TY_ERROR;
            steps[j].field_idx = field_index(g, steps[j].cont_ty, sn->name, sn->name_len, &fty);
        }
    }
    /* 1. indices, de la racine vers la feuille. */
    for (size_t j = 0; j < nsteps; j++)
        if (steps[j].is_index) steps[j].idx_tmp = ir_expr(g, steps[j].node->b);
    /* 2. descente de préparation : ancienne valeur + bornes. */
    unsigned old = ir_load(g, root_slot, root_ty);
    for (size_t j = 0; j < nsteps; j++) {
        IrStep *st = &steps[j];
        unsigned cur = ir_new_tmp(g);
        char *tn = ir_type_dup(st->step_ty);
        if (st->is_index)
            ir_ins(g, "%%t%u = get.index %%t%u, %%t%u : %s @%d:%d", cur, old, st->idx_tmp, tn,
                   (int)st->node->span.line, (int)st->node->span.column);
        else
            ir_ins(g, "%%t%u = get.field %%t%u, %d : %s", cur, old, st->field_idx, tn);
        free(tn);
        old = cur;
    }
    /* 3. valeur (et calcul composé sur l'ancienne valeur). */
    unsigned final;
    if (n->op == TOM_TK_ASSIGN) {
        final = ir_expr(g, n->b);
    } else {
        unsigned v = ir_expr(g, n->b);
        final = ir_op_assign_arith(g, tt, n->op, old, v, n);
    }
    /* 4. écriture par le chemin (détachements en cascade inclus). */
    ir_write_path(g, root_slot, steps, nsteps, 0, final, n);
    /* 5. libération de l'ancienne valeur de la cible, APRÈS l'écriture :
     * les détachements du chemin retiennent les éléments du contenant
     * copié (l'ancienne valeur comprise) avant que cette libération ne
     * décompte — c'est l'ordre du backend C11 (détacher, évaluer,
     * libérer, ranger). Libérer avant le chemin laisserait le detach
     * recopier et retenir une valeur déjà libérée (corruption de tas
     * sur les écritures imbriquées dans un struct copié). */
    ir_release_val(g, tt, old);
}

static void ir_if(IrGen *g, const TomNode *n) {
    int join = -1;
    for (size_t i = 0; i < n->list.count; i++) {
        const TomNode *br = n->list.items[i];
        ir_ensure_block(g);
        unsigned c = ir_expr(g, br->a);
        int then_b = ir_new_block(g);
        int else_b = ir_new_block(g);
        ir_term(g, "cbr %%t%u -> %s, %s", c, ir_label(g, then_b), ir_label(g, else_b));
        ir_go_block(g, then_b);
        scope_push(g);
        ir_stmts(g, &br->list);
        scope_pop(g);
        if (join < 0) join = ir_new_block(g);
        ir_term(g, "br -> %s", ir_label(g, join));
        ir_go_block(g, else_b);
    }
    if (n->has_else) {
        scope_push(g);
        ir_stmts(g, &n->list2);
        scope_pop(g);
        if (join < 0) join = ir_new_block(g);
        ir_term(g, "br -> %s", ir_label(g, join));
    }
    if (join < 0) join = ir_new_block(g);
    if (!g->cur_term) ir_term(g, "br -> %s", ir_label(g, join));
    ir_go_block(g, join);
}

static void ir_while(IrGen *g, const TomNode *n) {
    int cond_b = ir_new_block(g);
    int body_b = ir_new_block(g);
    int exit_b = ir_new_block(g);
    ir_term(g, "br -> %s", ir_label(g, cond_b));
    ir_go_block(g, cond_b);
    unsigned c = ir_expr(g, n->a);
    ir_term(g, "cbr %%t%u -> %s, %s", c, ir_label(g, body_b), ir_label(g, exit_b));
    ir_go_block(g, body_b);
    if (g->nloops >= 64) exit(70);
    g->loops[g->nloops].break_blk = exit_b;
    g->loops[g->nloops].cont_blk = cond_b;
    g->loops[g->nloops].arr_slot = -1;
    g->loops[g->nloops].scope_base = g->nscopes;
    g->nloops++;
    scope_push(g);
    ir_stmts(g, &n->list);
    g->nloops--;
    scope_pop(g);
    ir_term(g, "br -> %s", ir_label(g, cond_b));
    ir_go_block(g, exit_b);
}

static void ir_for(IrGen *g, const TomNode *n) {
    TomType arr_ty = type_of(g, n->a);
    TomType elem = type_of(g, n);
    int base = (int)g->node_slot[n->id] - 1;
    int arr_slot = base, len_slot = base + 1, idx_slot = base + 2;
    const TomSymbol *vsym = tom_symbol_of(g->res, n);
    int var_slot = slot_of_sym(g, vsym);
    unsigned ta = ir_expr(g, n->a);
    ir_store(g, arr_slot, ta);
    unsigned tl = ir_new_tmp(g);
    ir_ins(g, "%%t%u = call @builtin.array_len(%%t%u) : Int @%d:%d", tl, ta, POS(n));
    ir_store(g, len_slot, tl);
    unsigned z = ir_const_int(g, 0, TOM_TY_INT);
    ir_store(g, idx_slot, z);
    int cond_b = ir_new_block(g);
    int body_b = ir_new_block(g);
    int incr_b = ir_new_block(g);
    int exit_b = ir_new_block(g);
    ir_term(g, "br -> %s", ir_label(g, cond_b));
    ir_go_block(g, cond_b);
    unsigned li = ir_load(g, idx_slot, TOM_TY_INT);
    unsigned ll = ir_load(g, len_slot, TOM_TY_INT);
    unsigned cc = ir_new_tmp(g);
    ir_ins(g, "%%t%u = cmp lt %%t%u, %%t%u : Int -> Bool", cc, li, ll);
    ir_term(g, "cbr %%t%u -> %s, %s", cc, ir_label(g, body_b), ir_label(g, exit_b));
    ir_go_block(g, body_b);
    unsigned la = ir_load(g, arr_slot, arr_ty);
    unsigned li2 = ir_load(g, idx_slot, TOM_TY_INT);
    unsigned el = ir_new_tmp(g);
    char *etn = ir_type_dup(elem);
    ir_ins(g, "%%t%u = get.index %%t%u, %%t%u : %s @%d:%d", el, la, li2, etn, POS(n));
    free(etn);
    ir_retain_val(g, elem, el);
    ir_store(g, var_slot, el);
    if (g->nloops >= 64) exit(70);
    g->loops[g->nloops].break_blk = exit_b;
    g->loops[g->nloops].cont_blk = incr_b;
    g->loops[g->nloops].arr_slot = arr_slot;
    g->loops[g->nloops].arr_ty = arr_ty;
    g->loops[g->nloops].scope_base = g->nscopes;
    g->nloops++;
    scope_push(g);
    scope_register(g, var_slot, elem);
    scope_push(g);
    ir_stmts(g, &n->list);
    g->nloops--;
    scope_pop(g); /* portée du corps */
    scope_pop(g); /* portée de la variable de boucle */
    ir_term(g, "br -> %s", ir_label(g, incr_b));
    ir_go_block(g, incr_b);
    unsigned li3 = ir_load(g, idx_slot, TOM_TY_INT);
    unsigned one = ir_const_int(g, 1, TOM_TY_INT);
    unsigned nx = ir_new_tmp(g);
    ir_ins(g, "%%t%u = iadd %%t%u, %%t%u : Int @%d:%d", nx, li3, one, POS(n));
    ir_store(g, idx_slot, nx);
    ir_term(g, "br -> %s", ir_label(g, cond_b));
    ir_go_block(g, exit_b);
    /* Le tableau figé est libéré à la sortie de boucle (y compris par
     * break), comme le temporaire du backend C11. */
    ir_release_slot(g, arr_slot, arr_ty);
}

/* ------------------------------------------------------------------ */
/* Motifs (match étendu)                                               */

typedef struct {
    int slot;
    unsigned tmp;
    TomType type;
} IrBind;

typedef struct {
    IrBind *items;
    size_t count, cap;
} IrBinds;

static void ir_binds_push(IrBinds *b, int slot, unsigned tmp, TomType type) {
    if (b->count == b->cap) {
        b->cap = b->cap ? b->cap * 2 : 8;
        b->items = realloc(b->items, b->cap * sizeof *b->items);
        if (!b->items) exit(70);
    }
    b->items[b->count].slot = slot;
    b->items[b->count].tmp = tmp;
    b->items[b->count].type = type;
    b->count++;
}

static unsigned ir_get_tag(IrGen *g, unsigned v) {
    unsigned k = ir_new_tmp(g);
    ir_ins(g, "%%t%u = get.tag %%t%u : Int", k, v);
    return k;
}

static unsigned ir_get_field(IrGen *g, unsigned v, int idx, TomType t) {
    unsigned k = ir_new_tmp(g);
    char *tn = ir_type_dup(t);
    ir_ins(g, "%%t%u = get.field %%t%u, %d : %s", k, v, idx, tn);
    free(tn);
    return k;
}

/* Test de discriminant : si la valeur v n'a pas le discriminant want,
 * saut au bloc d'échec ; sinon le bloc courant devient le bloc de
 * continuation du test. */
static void ir_tag_test(IrGen *g, unsigned v, int want, int fail_blk) {
    unsigned tag = ir_get_tag(g, v);
    unsigned wc = ir_const_int(g, want, TOM_TY_INT);
    unsigned eq = ir_new_tmp(g);
    ir_ins(g, "%%t%u = eq %%t%u, %%t%u : Int -> Bool", eq, tag, wc);
    int next_b = ir_new_block(g);
    ir_term(g, "cbr %%t%u -> %s, %s", eq, ir_label(g, next_b), ir_label(g, fail_blk));
    ir_go_block(g, next_b);
}

/* Tests d'un motif sur la valeur v (de type ty) : chaîne de cbr vers
 * fail_blk ; en cas de succès, les liaisons sont dans binds et le bloc
 * courant est le bloc de continuation. Miroir de pat_cond (backend
 * C11) : mêmes tests, dans le même ordre. */
static void ir_pat_test(IrGen *g, const TomNode *pat, unsigned v, TomType ty, int fail_blk,
                        IrBinds *binds) {
    switch (pat->kind) {
    case TOM_N_PAT_BIND: {
        if (!(pat->name_len == 1 && pat->name[0] == '_')) {
            const TomSymbol *s = tom_symbol_of(g->res, pat);
            ir_binds_push(binds, slot_of_sym(g, s), v, type_of(g, pat));
        }
        return;
    }
    case TOM_N_PAT_LIT: {
        unsigned lit;
        const TomToken *tok = pat->token;
        if (!tok) {
            lit = ir_new_tmp(g);
            ir_ins(g, "%%t%u = const %s : Bool", lit, pat->bool_value ? "true" : "false");
        } else if (tok->kind == TOM_TK_INT) {
            lit = ir_const_int(g, (int64_t)tok->int_value, ty);
        } else if (tok->kind == TOM_TK_FLOAT) {
            lit = ir_new_tmp(g);
            ir_ins(g, "%%t%u = const %a : Float", lit, tok->float_value);
        } else if (tok->kind == TOM_TK_STRING) {
            lit = ir_new_tmp(g);
            Str s;
            str_init(&s);
            str_addf(&s, "%%t%u = const ", lit);
            str_ir_string(&s, tok->str_value, tok->str_len);
            str_add(&s, " : String");
            ir_ins_str(g, &s);
        } else {
            return;
        }
        unsigned eq = ir_new_tmp(g);
        char *tn = ir_type_dup(ty);
        ir_ins(g, "%%t%u = eq %%t%u, %%t%u : %s -> Bool", eq, v, lit, tn);
        free(tn);
        int next_b = ir_new_block(g);
        ir_term(g, "cbr %%t%u -> %s, %s", eq, ir_label(g, next_b), ir_label(g, fail_blk));
        ir_go_block(g, next_b);
        return;
    }
    case TOM_N_PAT_VARIANT: {
        TomTypeKind sk = tom_type_kind(ty);
        if (sk == TOM_TYK_OPTION) {
            bool some = pat->name_len == 4 && memcmp(pat->name, "Some", 4) == 0;
            ir_tag_test(g, v, some ? 1 : 0, fail_blk);
            if (some && pat->list.count > 0) {
                unsigned sub = ir_get_field(g, v, 0, tom_type_arg(ty, 0));
                ir_pat_test(g, pat->list.items[0], sub, tom_type_arg(ty, 0), fail_blk, binds);
            }
            return;
        }
        if (sk == TOM_TYK_RESULT) {
            bool ok = pat->name_len == 2 && memcmp(pat->name, "Ok", 2) == 0;
            ir_tag_test(g, v, ok ? 1 : 0, fail_blk);
            if (pat->list.count > 0) {
                unsigned sub = ir_get_field(g, v, 0, tom_type_arg(ty, ok ? 0 : 1));
                ir_pat_test(g, pat->list.items[0], sub, tom_type_arg(ty, ok ? 0 : 1),
                            fail_blk, binds);
            }
            return;
        }
        if (sk == TOM_TYK_USER) {
            const TomTypeInfo *info = user_decl_of(g, ty);
            if (!info) return;
            if (info->is_enum) {
                int vindex = -1;
                for (size_t i = 0; i < info->decl->list.count; i++) {
                    const TomNode *vv = info->decl->list.items[i];
                    if (vv->name_len == pat->name_len &&
                        memcmp(vv->name, pat->name, pat->name_len) == 0) {
                        vindex = (int)i;
                        break;
                    }
                }
                if (vindex < 0) {
                    ir_term(g, "br -> %s", ir_label(g, fail_blk));
                    return;
                }
                ir_tag_test(g, v, vindex, fail_blk);
                TomType charges[64];
                size_t n = user_charges(g, ty, info->decl, vindex, charges, 64);
                for (size_t i = 0; i < pat->list.count && i < n; i++) {
                    unsigned sub = ir_get_field(g, v, (int)i, charges[i]);
                    ir_pat_test(g, pat->list.items[i], sub, charges[i], fail_blk, binds);
                }
                return;
            }
            TomType fields[64];
            size_t n = user_charges(g, ty, info->decl, -1, fields, 64);
            for (size_t i = 0; i < pat->list.count && i < n; i++) {
                unsigned sub = ir_get_field(g, v, (int)i, fields[i]);
                ir_pat_test(g, pat->list.items[i], sub, fields[i], fail_blk, binds);
            }
            return;
        }
        return;
    }
    default:
        return;
    }
}

static void ir_match(IrGen *g, const TomNode *n) {
    unsigned sv = ir_expr(g, n->a);
    TomType scrut = type_of(g, n->a);
    /* Le scrutateur est empilé : sa référence est libérée dans le
     * bloc de jonction (chemin normal) et par les sorties anticipées
     * des bras via release_match_scruts (voir la pile « scruts »). */
    if (g->nscruts >= 64) exit(70);
    g->scruts[g->nscruts].tmp = sv;
    g->scruts[g->nscruts].type = scrut;
    g->scruts[g->nscruts].scope_depth = g->nscopes;
    g->nscruts++;
    int join = -1;
    for (size_t i = 0; i < n->list.count; i++) {
        const TomNode *arm = n->list.items[i];
        ir_ensure_block(g);
        int fail_b = ir_new_block(g);
        IrBinds binds = {0};
        ir_pat_test(g, arm->b, sv, scrut, fail_b, &binds);
        scope_push(g);
        for (size_t j = 0; j < binds.count; j++) {
            ir_store(g, binds.items[j].slot, binds.items[j].tmp);
            ir_retain_val(g, binds.items[j].type, binds.items[j].tmp);
            scope_register(g, binds.items[j].slot, binds.items[j].type);
        }
        ir_stmts(g, &arm->list);
        scope_pop(g);
        if (join < 0) join = ir_new_block(g);
        ir_term(g, "br -> %s", ir_label(g, join));
        ir_go_block(g, fail_b);
        free(binds.items);
    }
    /* Le typecheck garantit l'exhaustivité : ce bloc est mort. */
    ir_term(g, "unreachable @%d:%d", POS(n));
    if (join < 0) join = ir_new_block(g);
    ir_go_block(g, join);
    /* Chemin normal : les bras ont consommé le scrutateur (leurs
     * liaisons ont retenu leurs charges) — sa référence est libérée
     * ici, une fois par exécution du match. */
    ir_release_val(g, scrut, sv);
    g->nscruts--;
}

static void ir_stmt(IrGen *g, const TomNode *n) {
    ir_ensure_block(g);
    switch (n->kind) {
    case TOM_N_LET: {
        /* ZÊTA : une liaison de chaîne est résolue statiquement par
         * l'abaissement des « run » — aucune instruction. */
        if (tom_type_kind(type_of(g, n)) == TOM_TYK_ZETA) break;
        unsigned v = ir_expr(g, n->b);
        TomType t = type_of(g, n);
        const TomSymbol *s = tom_symbol_of(g->res, n);
        int slot = slot_of_sym(g, s);
        ir_store(g, slot, v);
        scope_register(g, slot, t);
        break;
    }
    case TOM_N_ASSIGN:
        ir_assign(g, n);
        break;
    case TOM_N_RETURN: {
        bool has_ens = g->cur_fn && fn_has_ensures(g->cur_fn);
        if (n->a) {
            unsigned v = ir_expr(g, n->a);
            if (has_ens) {
                ir_store(g, g->result_slot, v);
                ir_ensures(g, g->cur_fn);
                release_all_live(g);
                release_loop_arrays(g);
                release_match_scruts(g, -1);
                unsigned rv = ir_load(g, g->result_slot, g->ret);
                ir_term(g, "ret %%t%u", rv);
            } else {
                release_all_live(g);
                release_loop_arrays(g);
                release_match_scruts(g, -1);
                ir_term(g, "ret %%t%u", v);
            }
        } else {
            if (has_ens) {
                if (fn_ensures_use_result(g, g->cur_fn)) {
                    unsigned u = ir_const_unit(g);
                    ir_store(g, g->result_slot, u);
                }
                ir_ensures(g, g->cur_fn);
            }
            release_all_live(g);
            release_loop_arrays(g);
            release_match_scruts(g, -1);
            ir_term(g, "ret unit");
        }
        break;
    }
    case TOM_N_BREAK:
        release_loop_scopes(g);
        release_match_scruts(g, g->loops[g->nloops - 1].scope_base);
        ir_term(g, "br -> %s", ir_label(g, g->loops[g->nloops - 1].break_blk));
        break;
    case TOM_N_CONTINUE:
        release_loop_scopes(g);
        release_match_scruts(g, g->loops[g->nloops - 1].scope_base);
        ir_term(g, "br -> %s", ir_label(g, g->loops[g->nloops - 1].cont_blk));
        break;
    case TOM_N_EXPR_STMT:
        (void)ir_expr(g, n->a);
        break;
    case TOM_N_UNSAFE:
        /* 0.6 (OD-079) : bloc transparent après typage — portée propre
         * pour la libération des variables déclarées dedans. */
        scope_push(g);
        ir_stmts(g, &n->list);
        scope_pop(g);
        break;
    case TOM_N_IF: ir_if(g, n); break;
    case TOM_N_WHILE: ir_while(g, n); break;
    case TOM_N_FOR: ir_for(g, n); break;
    case TOM_N_MATCH: ir_match(g, n); break;
    default: break;
    }
}

static void ir_stmts(IrGen *g, const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++) {
        /* Les clauses sont émises par ir_requires / ir_ensures. */
        if (l->items[i]->kind == TOM_N_CONTRACT) continue;
        ir_stmt(g, l->items[i]);
    }
}

/* ------------------------------------------------------------------ */
/* Émission des fonctions, lambdas et wrappers                         */

static void ir_fn_reset(IrGen *g) {
    g->tmp = 0;
    g->nslots = 0;
    g->nscopes = 0;
    g->nloops = 0;
    g->nscruts = 0;
    g->nzslots = 0;
    g->nmslots = 0;
    g->result_slot = -1;
    g->cur_term = false;
    g->cur_blk = 0;
    free(g->sym_slot);
    free(g->node_slot);
    g->sym_slot = calloc(g->res->nsyms ? g->res->nsyms : 1, sizeof *g->sym_slot);
    g->node_slot = calloc(g->ty->nnodes ? g->ty->nnodes : 1, sizeof *g->node_slot);
    if (!g->sym_slot || !g->node_slot) exit(70);
}

static void ir_fn_finish(IrGen *g) {
    free(g->sym_slot);
    free(g->node_slot);
    g->sym_slot = NULL;
    g->node_slot = NULL;
}

static void ir_emit_allocs(IrGen *g) {
    for (unsigned i = 0; i < g->nslots; i++) {
        char *tn = ir_type_dup(g->slot_types[i]);
        ir_ins(g, "%%s%u = alloc : %s", i + 1, tn);
        free(tn);
    }
}

static void ir_emit_function(IrGen *g, const TomModule *mod, const TomNode *f,
                             const TomType *args, size_t nargs, const char *name) {
    gen_use_unit(g, (TomModule *)mod);
    g->cur_fn = f;
    g->cur_tparams = fn_tparams(g, f);
    g->spec_args = args;
    g->nspec_args = nargs;
    g->ret = subst_type(g->ty->fn_ret[f->id], args, nargs);
    snprintf(g->fn_name, sizeof g->fn_name, "%s", name);
    ir_fn_reset(g);
    for (size_t i = 0; i < f->list.count; i++) {
        const TomSymbol *s = tom_symbol_of(g->res, f->list.items[i]);
        if (s) g->sym_slot[s->id] = new_slot(g, type_of(g, f->list.items[i])) + 1;
    }
    bool has_ens = fn_has_ensures(f);
    if (has_ens) g->result_slot = new_slot(g, g->ret);
    prewalk_stmts(g, &f->list2);
    Str h;
    str_init(&h);
    str_addf(&h, "def @%s(", name);
    for (size_t i = 0; i < f->list.count; i++) {
        if (i) str_add(&h, ", ");
        str_addf(&h, "%%a%zu: ", i);
        type_str(type_of(g, f->list.items[i]), &h);
    }
    str_add(&h, ") -> ");
    type_str(g->ret, &h);
    str_add(&h, ":");
    g->fn = ir_new_func(g, name, h.buf);
    str_free(&h);
    int b0 = ir_new_block(g);
    ir_go_block(g, b0);
    ir_emit_allocs(g);
    for (size_t i = 0; i < f->list.count; i++) {
        const TomSymbol *s = tom_symbol_of(g->res, f->list.items[i]);
        ir_ins(g, "store %%s%d, %%a%zu", slot_of_sym(g, s) + 1, i);
    }
    scope_push(g);
    for (size_t i = 0; i < f->list.count; i++) {
        const TomSymbol *s = tom_symbol_of(g->res, f->list.items[i]);
        scope_register(g, slot_of_sym(g, s), type_of(g, f->list.items[i]));
    }
    if (fn_has_requires(f)) ir_requires(g, f);
    ir_stmts(g, &f->list2);
    /* Fin implicite : seulement si le corps peut y tomber (sinon le
     * dernier bloc est déjà terminé par un ret). */
    if (!g->cur_term) {
        if (g->ret == TOM_TY_UNIT) {
            if (has_ens) {
                if (fn_ensures_use_result(g, f)) {
                    unsigned u = ir_const_unit(g);
                    ir_store(g, g->result_slot, u);
                }
                ir_ensures(g, f);
            }
            scope_pop(g);
            ir_term(g, "ret unit");
        } else {
            scope_pop(g);
            ir_term(g, "unreachable @%d:%d", POS(f));
        }
    }
    ir_fn_finish(g);
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
}

/* ZÊTA : ressource de contexte déclarée par la zêta « f » sous ce
 * nom (même recherche que le backend C11). */
static const TomNode *ir_zeta_ctx_node(const TomNode *f, const char *name, uint32_t len) {
    for (size_t j = 0; j < f->list2.count; j++) {
        const TomNode *cl = f->list2.items[j];
        if (cl->kind != TOM_N_ZETA_CLAUSE || cl->op != TOM_TK_KW_CONTEXT) continue;
        for (size_t k = 0; k < cl->list.count; k++)
            if (cl->list.items[k]->name_len == len &&
                memcmp(cl->list.items[k]->name, name, len) == 0)
                return cl->list.items[k];
    }
    return NULL;
}

/* ZÊTA : émission d'une zêta comme une fonction dont les paramètres
 * sont l'entrée puis les ressources du contexte (ordre trié). */
static void ir_emit_zeta_function(IrGen *g, const TomModule *mod, const TomNode *f,
                                  const char *name) {
    gen_use_unit(g, (TomModule *)mod);
    g->cur_fn = f;
    g->cur_tparams = &f->list3;
    g->spec_args = NULL;
    g->nspec_args = 0;
    g->ret = g->ty->fn_ret[f->id];
    snprintf(g->fn_name, sizeof g->fn_name, "%s", name);
    ir_fn_reset(g);
    TomCtxId ctx = tom_type_zeta_ctx(g->ty->zeta_type[f->id]);
    size_t nctx = tom_ctx_count(ctx);
    const TomNode *params[65];
    TomType ptypes[65];
    size_t np = 0;
    if (f->list.count) {
        params[np] = f->list.items[0];
        ptypes[np] = type_of(g, f->list.items[0]);
        np++;
    }
    for (size_t i = 0; i < nctx && np < 65; i++) {
        uint32_t nl = 0;
        const char *nm = tom_ctx_name(ctx, i, &nl);
        params[np] = ir_zeta_ctx_node(f, nm, nl);
        ptypes[np] = tom_ctx_type(ctx, i);
        np++;
    }
    for (size_t i = 0; i < np; i++) {
        if (!params[i]) continue;
        const TomSymbol *s = tom_symbol_of(g->res, params[i]);
        if (s) g->sym_slot[s->id] = new_slot(g, ptypes[i]) + 1;
    }
    bool has_ens = fn_has_ensures(f);
    if (has_ens) g->result_slot = new_slot(g, g->ret);
    prewalk_stmts(g, &f->list2);
    Str h;
    str_init(&h);
    str_addf(&h, "def @%s(", name);
    for (size_t i = 0; i < np; i++) {
        if (i) str_add(&h, ", ");
        str_addf(&h, "%%a%zu: ", i);
        type_str(ptypes[i], &h);
    }
    str_add(&h, ") -> ");
    type_str(g->ret, &h);
    str_add(&h, ":");
    g->fn = ir_new_func(g, name, h.buf);
    str_free(&h);
    int b0 = ir_new_block(g);
    ir_go_block(g, b0);
    ir_emit_allocs(g);
    for (size_t i = 0; i < np; i++) {
        if (!params[i]) continue;
        const TomSymbol *s = tom_symbol_of(g->res, params[i]);
        if (s) ir_ins(g, "store %%s%d, %%a%zu", slot_of_sym(g, s) + 1, i);
    }
    scope_push(g);
    for (size_t i = 0; i < np; i++) {
        if (!params[i]) continue;
        const TomSymbol *s = tom_symbol_of(g->res, params[i]);
        if (s) scope_register(g, slot_of_sym(g, s), ptypes[i]);
    }
    if (fn_has_requires(f)) ir_requires(g, f);
    ir_stmts(g, &f->list2);
    if (!g->cur_term) {
        if (g->ret == TOM_TY_UNIT) {
            if (has_ens) {
                if (fn_ensures_use_result(g, f)) {
                    unsigned u = ir_const_unit(g);
                    ir_store(g, g->result_slot, u);
                }
                ir_ensures(g, f);
            }
            scope_pop(g);
            ir_term(g, "ret unit");
        } else {
            scope_pop(g);
            ir_term(g, "unreachable @%d:%d", POS(f));
        }
    }
    ir_fn_finish(g);
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
}

static void ir_emit_lambda(IrGen *g, size_t li) {
    gen_use_unit(g, (TomModule *)g->lspecs[li].mod);
    const TomNode *lambda = g->lspecs[li].lambda;
    const TomNode *enclosing = g->lspecs[li].enclosing;
    g->cur_fn = NULL; /* pas de contrats de la fonction englobante ici */
    g->cur_tparams = enclosing ? fn_tparams(g, enclosing) : NULL;
    g->spec_args = g->lspecs[li].args;
    g->nspec_args = g->lspecs[li].nargs;
    TomType fnty = type_of(g, lambda);
    g->ret = tom_type_func_ret(fnty);
    char lamname[768];
    lambda_names(g, g->module, lambda, g->spec_args, g->nspec_args, lamname, sizeof lamname);
    snprintf(g->fn_name, sizeof g->fn_name, "%s", lamname);
    ir_fn_reset(g);
    const TomCaptureList *cl = &g->res->captures[lambda->id];
    for (size_t i = 0; i < cl->count; i++) {
        const TomSymbol *cs = &g->res->syms[cl->syms[i]];
        g->sym_slot[cs->id] = new_slot(g, capture_type(g, cs)) + 1;
    }
    for (size_t i = 0; i < lambda->list.count; i++) {
        const TomSymbol *s = tom_symbol_of(g->res, lambda->list.items[i]);
        if (s) g->sym_slot[s->id] = new_slot(g, type_of(g, lambda->list.items[i])) + 1;
    }
    prewalk_expr(g, lambda->a);
    Str h;
    str_init(&h);
    str_addf(&h, "def @%s(", lamname);
    bool first = true;
    for (size_t i = 0; i < cl->count; i++) {
        const TomSymbol *cs = &g->res->syms[cl->syms[i]];
        if (!first) str_add(&h, ", ");
        first = false;
        str_addf(&h, "%%c%zu: ", i);
        type_str(capture_type(g, cs), &h);
    }
    for (size_t i = 0; i < lambda->list.count; i++) {
        if (!first) str_add(&h, ", ");
        first = false;
        str_addf(&h, "%%a%zu: ", i);
        type_str(type_of(g, lambda->list.items[i]), &h);
    }
    str_add(&h, ") -> ");
    type_str(g->ret, &h);
    str_add(&h, ":");
    g->fn = ir_new_func(g, lamname, h.buf);
    str_free(&h);
    int b0 = ir_new_block(g);
    ir_go_block(g, b0);
    ir_emit_allocs(g);
    for (size_t i = 0; i < cl->count; i++) {
        const TomSymbol *cs = &g->res->syms[cl->syms[i]];
        ir_ins(g, "store %%s%d, %%c%zu", (int)g->sym_slot[cs->id], i);
    }
    for (size_t i = 0; i < lambda->list.count; i++) {
        const TomSymbol *s = tom_symbol_of(g->res, lambda->list.items[i]);
        if (s) ir_ins(g, "store %%s%d, %%a%zu", (int)g->sym_slot[s->id], i);
    }
    /* Corps = une expression ; aucune libération (backend C11). */
    unsigned r = ir_expr(g, lambda->a);
    ir_ensure_block(g);
    ir_term(g, "ret %%t%u", r);
    ir_fn_finish(g);
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
}

/* Wrappers de fermeture des fonctions nommées et des builtins utilisés
 * comme valeurs : le corps appelle la cible. Les appels internes
 * portent la position 0:0, comme les positions (0, 0) du backend C11. */
static void ir_emit_wrapper(IrGen *g, size_t fi) {
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
    if (g->fnrefs[fi].builtin >= 0) {
        TomBuiltinId b = (TomBuiltinId)g->fnrefs[fi].builtin;
        const TomBuiltin *bi = tom_builtin(b);
        char name[640];
        wrap_builtin_name(b, name, sizeof name);
        snprintf(g->fn_name, sizeof g->fn_name, "%s", name);
        ir_fn_reset(g);
        Str h;
        str_init(&h);
        str_addf(&h, "def @%s(", name);
        for (int i = 0; i < bi->nparams; i++) {
            if (i) str_add(&h, ", ");
            str_addf(&h, "%%a%d: ", i);
            type_str(bi->params[i], &h);
        }
        str_add(&h, ") -> ");
        type_str(bi->ret, &h);
        str_add(&h, ":");
        g->fn = ir_new_func(g, name, h.buf);
        str_free(&h);
        int b0 = ir_new_block(g);
        ir_go_block(g, b0);
        unsigned k = ir_new_tmp(g);
        Str s;
        str_init(&s);
        str_addf(&s, "%%t%u = call @builtin.%s(", k, bi->name);
        for (int i = 0; i < bi->nparams; i++) str_addf(&s, "%s%%a%d", i ? ", " : "", i);
        str_add(&s, ") : ");
        type_str(bi->ret, &s);
        str_add(&s, " @0:0");
        ir_ins_str(g, &s);
        if (bi->ret == TOM_TY_UNIT) ir_term(g, "ret unit");
        else ir_term(g, "ret %%t%u", k);
        ir_fn_finish(g);
        return;
    }
    const TomNode *f = g->fnrefs[fi].fn;
    const TomModule *fmod = g->fnrefs[fi].mod;
    if (fmod) gen_use_unit(g, (TomModule *)fmod);
    const TomTypes *ft = fmod ? fmod->types : g->ty;
    char name[640];
    wrap_func_name(g, fmod, f, name, sizeof name);
    snprintf(g->fn_name, sizeof g->fn_name, "%s", name);
    ir_fn_reset(g);
    TomType ret = ft->fn_ret[f->id];
    Str h;
    str_init(&h);
    str_addf(&h, "def @%s(", name);
    for (size_t i = 0; i < f->list.count; i++) {
        if (i) str_add(&h, ", ");
        str_addf(&h, "%%a%zu: ", i);
        type_str(ft->node_type[f->list.items[i]->id], &h);
    }
    str_add(&h, ") -> ");
    type_str(ret, &h);
    str_add(&h, ":");
    g->fn = ir_new_func(g, name, h.buf);
    str_free(&h);
    int b0 = ir_new_block(g);
    ir_go_block(g, b0);
    char fname[640];
    unit_func_name(g, fmod, f, NULL, 0, fname, sizeof fname);
    unsigned k = ir_new_tmp(g);
    Str s;
    str_init(&s);
    str_addf(&s, "%%t%u = call @%s(", k, fname);
    for (size_t i = 0; i < f->list.count; i++) str_addf(&s, "%s%%a%zu", i ? ", " : "", i);
    str_add(&s, ") : ");
    type_str(ret, &s);
    str_add(&s, " @0:0");
    ir_ins_str(g, &s);
    if (ret == TOM_TY_UNIT) ir_term(g, "ret unit");
    else ir_term(g, "ret %%t%u", k);
    ir_fn_finish(g);
}

/* ------------------------------------------------------------------ */
/* Déclarations de types                                               */

static int cmp_typedecl(const void *a, const void *b) {
    return strcmp(((const TomIrTypeDecl *)a)->name, ((const TomIrTypeDecl *)b)->name);
}

static void collect_type_decls(IrGen *g) {
    /* Point fixe : la disposition d'un type interne les types de ses
     * champs/charges, qui peuvent être de nouveaux types spécialisés. */
    size_t prev = 0;
    while (prev != tom_type_count()) {
        prev = tom_type_count();
        for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
            if (tom_type_kind(t) != TOM_TYK_USER || type_has_param(t)) continue;
            const TomTypeInfo *info = user_decl_of(g, t);
            if (!info) continue;
            TomType buf[64];
            if (info->is_enum) {
                for (size_t v = 0; v < info->decl->list.count; v++)
                    (void)user_charges(g, t, info->decl, (int)v, buf, 64);
            } else {
                (void)user_charges(g, t, info->decl, -1, buf, 64);
            }
        }
    }
    TomIrModule *m = g->out;
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        if (tom_type_kind(t) != TOM_TYK_USER || type_has_param(t)) continue;
        const TomTypeInfo *info = user_decl_of(g, t);
        if (!info) continue;
        const TomNode *d = info->decl;
        Str s;
        str_init(&s);
        str_addf(&s, "type @%s = ", tom_type_mangle(t));
        if (info->is_opaque) {
            /* 1.3 (FFI-E-02) : un type opaque n'a ni champs ni
             * disposition connus : la déclaration IR le dit tel quel,
             * le backend LLVM le traduit en « ptr ». */
            str_add(&s, "opaque");
        } else if (!d->is_enum) {
            if (info->is_extern_struct) str_add(&s, "extern ");
            /* suite : « struct { … } » comme un struct ordinaire */
            TomType fields[64];
            size_t n = user_charges(g, t, d, -1, fields, 64);
            str_add(&s, "struct {");
            for (size_t i = 0; i < n; i++) {
                str_addf(&s, "%s%.*s: ", i ? ", " : " ", (int)d->list.items[i]->name_len,
                         d->list.items[i]->name);
                type_str(fields[i], &s);
            }
            str_add(&s, " }");
        } else {
            str_add(&s, "enum {");
            for (size_t v = 0; v < d->list.count; v++) {
                const TomNode *vv = d->list.items[v];
                str_addf(&s, "%s%.*s", v ? ", " : " ", (int)vv->name_len, vv->name);
                if (vv->list.count) {
                    TomType charges[64];
                    size_t n = user_charges(g, t, d, (int)v, charges, 64);
                    str_add(&s, "(");
                    for (size_t i = 0; i < n; i++) {
                        if (i) str_add(&s, ", ");
                        type_str(charges[i], &s);
                    }
                    str_add(&s, ")");
                }
            }
            str_add(&s, " }");
        }
        TomIrTypeDecl *nd = realloc(m->types, (m->ntypes + 1) * sizeof *nd);
        if (!nd) exit(70);
        m->types = nd;
        m->types[m->ntypes].name = xstrdup(tom_type_mangle(t));
        m->types[m->ntypes].text = s.buf;
        m->ntypes++;
    }
    if (m->ntypes > 1) qsort(m->types, m->ntypes, sizeof *m->types, cmp_typedecl);
}

/* ------------------------------------------------------------------ */
/* Construction, sérialisation, libération                             */

TomIrModule *tom_ir_build(const TomProgram *prog, const char *source_name, bool pgo, bool opt) {
    IrGen g;
    memset(&g, 0, sizeof g);
    g.prog = prog;
    g.pgo = pgo;
    TomIrModule *m = calloc(1, sizeof *m);
    if (!m) exit(70);
    m->source_name = xstrdup(source_name);
    g.out = m;
    collect(&g);
    /* 0.6 (OD-079) : en-tête extern — une ligne par déclaration
     * « extern def », dans l'ordre des modules puis des déclarations :
     * « extern def @<nom TOM>(<types>) -> <R> » (nom brut). */
    for (size_t u = 0; u < prog->nmodules; u++) {
        const TomModule *mod = prog->modules[u];
        gen_use_unit(&g, (TomModule *)mod);
        const TomNodeList *decls = &mod->ast.root->list;
        for (size_t i = 0; i < decls->count; i++) {
            const TomNode *d = decls->items[i];
            if (d->kind != TOM_N_EXTERN) continue;
            Str str;
            str_init(&str);
            str_addf(&str, "extern def @%.*s(", (int)d->name_len, d->name);
            for (size_t j = 0; j < d->list.count; j++) {
                if (j) str_add(&str, ", ");
                /* 1.3 niveau B : le mode de chaque paramètre précède
                 * son type (« mut Array[Int] », « out Int »…) — le
                 * backend LLVM en dérive le prototype et le
                 * marshalling, à parité avec le backend C11. */
                if (d->list.items[j]->ffi_mode != TOM_FFI_BORROW)
                    str_addf(&str, "%s ", tom_ffi_mode_name(d->list.items[j]->ffi_mode));
                type_str(mod->types->node_type[d->list.items[j]->id], &str);
            }
            str_add(&str, ") -> ");
            type_str(mod->types->fn_ret[d->id], &str);
            char **ne = realloc(m->externs, (m->nexterns + 1) * sizeof *ne);
            if (!ne) exit(70);
            m->externs = ne;
            m->externs[m->nexterns++] = str.buf;
        }
    }
    /* 1.3 niveau C (FFI-G-06) : en-tête export — une ligne par
     * « export def » du module principal (le typage les refuse
     * ailleurs, TOM-TYPE-034) : « export def @<nom exact> =
     * @<nom interne manglé>(<types, modes en préfixe>) -> <R> ».
     * Le backend consommateur en dérive l'enveloppe C du symbole
     * exact, comme il dérive les prototypes des « extern ». */
    {
        const TomModule *mod = prog->entry;
        gen_use_unit(&g, (TomModule *)mod);
        const TomNodeList *decls = &mod->ast.root->list;
        for (size_t i = 0; i < decls->count; i++) {
            const TomNode *d = decls->items[i];
            if (d->kind != TOM_N_FUNC || !d->is_export) continue;
            char inm[768];
            unit_func_name(&g, mod, d, NULL, 0, inm, sizeof inm);
            Str str;
            str_init(&str);
            str_addf(&str, "export def @%.*s = @%s(", (int)d->name_len, d->name, inm);
            for (size_t j = 0; j < d->list.count; j++) {
                if (j) str_add(&str, ", ");
                if (d->list.items[j]->ffi_mode != TOM_FFI_BORROW)
                    str_addf(&str, "%s ", tom_ffi_mode_name(d->list.items[j]->ffi_mode));
                type_str(mod->types->node_type[d->list.items[j]->id], &str);
            }
            str_add(&str, ") -> ");
            type_str(mod->types->fn_ret[d->id], &str);
            char **ne = realloc(m->exports, (m->nexports + 1) * sizeof *ne);
            if (!ne) exit(70);
            m->exports = ne;
            m->exports[m->nexports++] = str.buf;
        }
    }
    gen_use_unit(&g, (TomModule *)prog->entry);
    collect_type_decls(&g);
    const TomNode *main_fn = prog->entry->res.main_fn;
    if (main_fn) {
        char nm[768];
        unit_func_name(&g, prog->entry, main_fn, NULL, 0, nm, sizeof nm);
        m->entry = xstrdup(nm);
        ir_emit_function(&g, prog->entry, main_fn, NULL, 0, nm);
    }
    /* Fonctions ordinaires, dans l'ordre des unités puis du source
     * (ordre d'émission du backend C11), fonction d'entrée exceptée. */
    for (size_t u = 0; u < prog->nmodules; u++) {
        const TomModule *mod = prog->modules[u];
        gen_use_unit(&g, (TomModule *)mod);
        const TomNodeList *fns = &mod->ast.root->list;
        for (size_t i = 0; i < fns->count; i++) {
            const TomNode *f = fns->items[i];
            if (f->kind == TOM_N_FUNC && f->list3.count == 0 && f != main_fn) {
                char nm[768];
                unit_func_name(&g, mod, f, NULL, 0, nm, sizeof nm);
                ir_emit_function(&g, mod, f, NULL, 0, nm);
            }
            if (f->kind == TOM_N_ZETA_DECL) {
                /* ZÊTA : la zêta devient une fonction de l'IR. */
                char nm[768];
                unit_func_name(&g, mod, f, NULL, 0, nm, sizeof nm);
                ir_emit_zeta_function(&g, mod, f, nm);
            }
            if (f->kind == TOM_N_IMPL && f->list3.count == 0) {
                for (size_t j = 0; j < f->list.count; j++) {
                    char nm[768];
                    unit_func_name(&g, mod, f->list.items[j], NULL, 0, nm, sizeof nm);
                    ir_emit_function(&g, mod, f->list.items[j], NULL, 0, nm);
                }
            }
        }
    }
    /* Spécialisations génériques, dans l'ordre de découverte en
     * largeur de la file de travail. */
    for (size_t i = 0; i < g.nspecs; i++) {
        char nm[768];
        gen_use_unit(&g, (TomModule *)g.specs[i].mod);
        unit_func_name(&g, g.specs[i].mod, g.specs[i].fn, g.specs[i].args, g.specs[i].nargs,
                       nm, sizeof nm);
        ir_emit_function(&g, g.specs[i].mod, g.specs[i].fn, g.specs[i].args,
                         g.specs[i].nargs, nm);
    }
    for (size_t i = 0; i < g.nlspecs; i++) ir_emit_lambda(&g, i);
    for (size_t i = 0; i < g.nfnrefs; i++) ir_emit_wrapper(&g, i);
    free(g.specs);
    free(g.lspecs);
    free(g.fnrefs);
    free(g.slot_types);
    free(g.sym_slot);
    free(g.node_slot);
    /* 1.5 (OD-099, spec/optimizer.md) : couche TOM Optimizer, en fin
     * de passe 5, une seule fois pour tous les consommateurs de
     * l'IR. --no-opt (opt == false) : module de la 1.4.0, inchangé. */
    if (opt) tom_ir_optimize(m);
    return m;
}

void tom_ir_write(FILE *out, const TomIrModule *m) {
    fprintf(out, "; TOM-IR 0.6\n; source : %s\n\n", m->source_name);
    for (size_t i = 0; i < m->nexterns; i++) fprintf(out, "%s\n", m->externs[i]);
    if (m->nexterns) fputc('\n', out);
    for (size_t i = 0; i < m->nexports; i++) fprintf(out, "%s\n", m->exports[i]);
    if (m->nexports) fputc('\n', out);
    for (size_t i = 0; i < m->ntypes; i++) fprintf(out, "%s\n", m->types[i].text);
    if (m->ntypes) fputc('\n', out);
    if (m->entry) fprintf(out, "entry @%s\n\n", m->entry);
    for (size_t i = 0; i < m->nfuncs; i++) {
        const TomIrFunc *f = &m->funcs[i];
        if (i) fputc('\n', out);
        fprintf(out, "%s\n", f->header);
        for (size_t b = 0; b < f->nblocks; b++) {
            const TomIrBlock *blk = &f->blocks[b];
            fprintf(out, "%s:\n", blk->label);
            for (size_t j = 0; j < blk->count; j++) fprintf(out, "    %s\n", blk->instrs[j].text);
        }
    }
}

void tom_ir_free(TomIrModule *m) {
    if (!m) return;
    free(m->source_name);
    free(m->entry);
    for (size_t i = 0; i < m->nexterns; i++) free(m->externs[i]);
    free(m->externs);
    for (size_t i = 0; i < m->nexports; i++) free(m->exports[i]);
    free(m->exports);
    for (size_t i = 0; i < m->ntypes; i++) {
        free(m->types[i].name);
        free(m->types[i].text);
    }
    free(m->types);
    for (size_t i = 0; i < m->nfuncs; i++) {
        TomIrFunc *f = &m->funcs[i];
        free(f->name);
        free(f->header);
        for (size_t b = 0; b < f->nblocks; b++) {
            free(f->blocks[b].label);
            for (size_t j = 0; j < f->blocks[b].count; j++) free(f->blocks[b].instrs[j].text);
            free(f->blocks[b].instrs);
        }
        free(f->blocks);
    }
    free(m->funcs);
    free(m);
}

void tom_ir_program(FILE *out, const TomProgram *prog, const char *source_name, bool pgo, bool opt) {
    TomIrModule *m = tom_ir_build(prog, source_name, pgo, opt);
    tom_ir_write(out, m);
    tom_ir_free(m);
}
