/* TOM — passe 6 : backend C11 (bootstrap, OD-055), jalon 0.3.
 * Lowering : chaque sous-expression est calculée dans un temporaire, dans
 * l'ordre du source, ce qui garantit l'évaluation de gauche à droite
 * (OD-048) indépendamment des choix du compilateur C ; and/or deviennent
 * des branchements (court-circuit). Arithmétique entière vérifiée par le
 * runtime (OD-053).
 *
 * 0.3 (DR-02, DR-06, OD-007) : enum/struct par valeur, Array[T] par
 * pointeur vers un en-tête à compteur, monomorphisation des fonctions et
 * des types génériques, match étendu, boucle for, comptage de références
 * et copie à l'écriture (voir docs/COMPILER.md, sections « Monomorphisation »
 * et « Comptage de références et copie à l'écriture »).
 *
 * Conception (résumé) : le corps d'une fonction générique est vérifié une
 * fois avec des paramètres de type abstraits ; le codegen ne stocke pas de
 * table de types par spécialisation — il re-dérive chaque type de nœud par
 * substitution (subst_type) avec les arguments de la spécialisation
 * courante. Une passe de collecte précède l'émission : elle parcourt les
 * corps (fonctions ordinaires + spécialisations découvertes par file de
 * travail) et interne tous les types concrets utilisés, pour que les
 * typedefs C puissent être émis avant les fonctions. */
#include "codegen.h"

#include "../verifier/verifier.h" /* PGO 1.2 : TomPgoInfo / tom_pgo_proven */

#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Chaînes dynamiques (construction des lvalues et des conditions)     */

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
    /* Rare (lvalue très longue) : dimensionner exactement. */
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

/* Littéral de chaîne C ajouté à une Str (même échappement que c_string). */
static void str_c_string(Str *s, const char *v, size_t n) {
    str_add(s, "\"");
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)v[i];
        if (c == '"' || c == '\\' || c == '?') str_addf(s, "\\%c", c);
        else if (c >= 0x20 && c < 0x7F) {
            char b[2];
            b[0] = (char)c;
            b[1] = '\0';
            str_add(s, b);
        } else str_addf(s, "\\%03o", c);
    }
    str_add(s, "\"");
}

/* ------------------------------------------------------------------ */
/* Types : substitution et comptage de références                      */

typedef struct Gen Gen;

/* Substitution des paramètres de type (miroir de typecheck.c) : remplace
 * chaque TYPE_PARAM(i) par args[i]. Interne les types produits. */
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

/* Spécialisation d'une opération fonctionnelle (0.6, DR-13 / OD-076) :
 * op, types x/y/z (signification par opération, voir op_ntypes et les
 * sites d'appel) et type de la valeur fonction ft (TOM_TY_ERROR pour
 * les unwrap_or, sans fonction). */
typedef struct {
    TomBuiltinId op;
    TomType x, y, z;
    TomType ft;
} OpSpec;

struct Gen {
    FILE *out;
    const TomAst *ast;
    const TomResolution *res;
    const TomTypes *ty;
    /* 0.5 : programme et unité courante (prog NULL en mode une unité). */
    const TomProgram *prog;
    const TomModule *module;
    int ind;
    unsigned tmp;
    TomType ret; /* type de retour (substitué) de la spécialisation courante */
    const TomNode *cur_fn; /* fonction en cours d'émission ou de collecte */
    const TomNodeList *cur_tparams; /* paramètres de type effectifs de cur_fn
                                       (ceux de l'impl pour une méthode) */
    const TomType *spec_args; /* arguments de type de la spécialisation courante */
    size_t nspec_args;
    const unsigned char *src; /* source TOM (texte des clauses de contrat) */
    size_t src_len;
    /* Portées de variables nommées (pour la libération en sortie de
     * portée et au retour) : pile de listes (symbole, type). */
    struct {
        uint32_t ids[256];
        TomType types[256];
        size_t count;
    } scopes[64];
    int nscopes;
    /* Temporaires de construction vivants à travers un corps (itérable
     * de « for », scrutateur de « match ») : leur libération normale est
     * émise après la construction ; un « return » dans le corps doit
     * l'émettre à leur place, à la bonne profondeur (voir
     * release_all_live_ct). « depth » est le nombre de portées ouvertes
     * à l'entrée de la construction. */
    struct {
        unsigned tmp;
        TomType type;
        int depth;
    } ctemps[64];
    int nctemps;
    /* File de travail des spécialisations (monomorphisation), partagée
     * entre unités (0.5) : chaque entrée porte son unité propriétaire. */
    struct {
        const TomNode *fn;
        const TomModule *mod;
        TomType args[16];
        size_t nargs;
    } *specs;
    size_t nspecs, capspecs;
    /* 0.5 : lambdas à émettre (par nœud, unité et spécialisation du
     * contexte englobant), et références de fonctions nommées utilisées
     * comme valeurs (wrappers de fermetures). */
    struct {
        const TomNode *lambda;
        const TomNode *enclosing;
        const TomModule *mod;
        TomType args[16];
        size_t nargs;
    } *lspecs;
    size_t nlspecs, caplspecs;
    struct {
        const TomNode *fn;      /* FUNC référencée (NULL si builtin) */
        const TomModule *mod;
        int builtin;            /* TomBuiltinId ou -1 */
    } *fnrefs;
    size_t nfnrefs, capfnrefs;
    /* 0.6 : spécialisations des opérations fonctionnelles à émettre. */
    OpSpec *opspecs;
    size_t nopspecs, capopspecs;
    /* ZÊTA : trace demandée (--zeta-trace) ; sites « run » collectés
     * (un helper statique d'exécution par site) ; contexte du helper
     * en cours d'émission et temporaires d'étapes (propriété suivie
     * comme dans les corps : un temporaire passé à une étape est
     * transféré, les autres sont libérés en fin de helper). */
    bool zeta_trace;
    bool pgo; /* 1.2 (OD-096) : émission native des opérations prouvées */
    bool shared; /* 1.3 niveau C (FFI-G-11) : mode --shared — aucun
                    * point d'entrée C « main » n'est émis */
    /* 1.3 niveau C (FFI-G-02) : trampolines de callbacks — un par
     * cible utilisée comme argument callback d'un appel « extern ».
     * La cible est une « def » nommée (is_lambda faux) ou une lambda
     * sans capture (is_lambda vrai) ; tramp/target sont les noms C
     * calculés au contexte de collecte (spécialisation englobante
     * comprise pour les lambdas). */
    struct {
        const TomNode *fn;   /* def cible ou nœud LAMBDA */
        const TomModule *mod;
        bool is_lambda;
        TomType fnty;        /* type « fn(…) -> … » du paramètre callback */
        char tramp[768];
        char target[768];
    } *cbs;
    size_t ncbs, capcbs;
    /* 1.3 niveau C (FFI-G-06) : adaptateurs d'entrée des callbacks C
     * reçus en paramètre par un « export def » — un par type
     * fonction distinct (la fermeture TOM fabriquée par l'enveloppe
     * pointe sur l'adaptateur, l'environnement est le pointeur C). */
    TomType *cbins;
    size_t ncbins, capcbins;
    unsigned zeta_seq;
    struct {
        const TomNode *call;
        const TomModule *mod;
    } *runsites;
    size_t nrunsites, caprunsites;
    TomCtxId zeta_ctx;
    struct {
        unsigned tmp;
        TomType type;
        bool done;
    } ztmps[512];
    size_t nztmps;
    /* Types déjà émis en typedef (indexés par identifiant de type). */
    bool *type_emitted;
    size_t type_emitted_cap;
};

/* Type d'un nœud, substitué pour la spécialisation courante. */
static TomType type_of(const Gen *g, const TomNode *n) {
    TomType t = g->ty->node_type[n->id];
    if (g->nspec_args == 0) return t;
    return subst_type(t, g->spec_args, g->nspec_args);
}

/* Bascule le contexte du générateur sur une unité (ses tables). */
static void gen_use_unit(Gen *g, const TomModule *m) {
    g->module = m;
    g->ast = &m->ast;
    g->res = &m->res;
    g->ty = m->types;
    g->src = m->src;
    g->src_len = m->len;
}

/* Indice d'une unité dans le programme (0 en mode une unité). */
static int gen_unit_index(const Gen *g, const TomModule *m) {
    if (!g->prog || !m) return 0;
    for (size_t i = 0; i < g->prog->nmodules; i++)
        if (g->prog->modules[i] == m) return (int)i;
    return 0;
}

/* Unité importée sous un alias dans l'unité courante (ou NULL). */
static const TomModule *gen_alias_module(const Gen *g, const char *name, uint32_t len) {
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

/* Interprète un nœud TOM_N_TYPE dans le contexte de la spécialisation
 * courante (paramètres de type de cur_fn remplacés par spec_args). */
static TomType eval_type(Gen *g, const TomNode *t) {
    if (g->cur_tparams) {
        const TomNodeList *tps = g->cur_tparams;
        for (size_t i = 0; i < tps->count; i++) {
            const TomNode *tp = tps->items[i];
            if (t->name_len == tp->name_len && memcmp(t->name, tp->name, t->name_len) == 0)
                return i < g->nspec_args ? g->spec_args[i] : TOM_TY_ERROR;
        }
    }
    /* 0.5 : type fonction. */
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
    /* 0.5 : le module du type — qualifié, ou l'unité courante. */
    const TomModule *tm = g->module;
    if (t->mod) tm = gen_alias_module(g, t->mod, t->mod_len);
    return tom_type_user_mod(tm ? tm->name : NULL, tm ? tm->name_len : 0, t->name, t->name_len,
                             args, t->list.count);
}

/* Déclaration de type utilisateur d'un type USER (NULL si inconnue). */
static const TomTypeInfo *user_decl_of(const Gen *g, TomType t) {
    size_t len = 0;
    const char *nm = tom_type_user_name(t, &len);
    if (!nm) return NULL;
    size_t mlen = 0;
    const char *mod = tom_type_user_module(t, &mlen);
    if (mod) return tom_type_decl_of_mod(g->prog, mod, (uint32_t)mlen, nm, (uint32_t)len);
    return tom_type_decl_of(g->res, nm, (uint32_t)len);
}

/* Types des charges d'un variant d'enum (variant >= 0) ou des champs d'un
 * struct (variant == -1), après substitution des arguments de type du
 * type utilisateur t. Renvoie le nombre de charges/champs. Les types des
 * nœuds de la déclaration vivent dans les TomTypes de son unité. */
static size_t user_charges(const Gen *g, TomType t, const TomNode *decl, int variant,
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

/* Le type contient-il une composante à compteur (String, Array, ou un
 * type composite qui en contient une) ? vis évite les cycles sur les
 * types récursifs (ex. Liste via Array[Liste]). */
static bool has_refcount_rec(const Gen *g, TomType t, bool *vis) {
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
        /* 1.3 (FFI-E-03, FFI-E-10) : un opaque n'est jamais géré (pas
         * de retain) ; une boîte d'« extern struct » est à compteur. */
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

static bool has_refcount(const Gen *g, TomType t) {
    size_t n = tom_type_count();
    bool *vis = calloc(n ? n : 1, sizeof *vis);
    if (!vis) exit(70);
    bool r = has_refcount_rec(g, t, vis);
    free(vis);
    return r;
}

/* ------------------------------------------------------------------ */
/* Noms C                                                              */

/* 1.3 (FFI) : ctype() n'a pas de Gen sous la main ; le contexte
 * d'émission courant est mémorisé par gen_emit_all pour résoudre les
 * types opaques et les « extern struct » (leurs noms C ne se déduisent
 * pas du seul mangle). */
static const Gen *ffi_gen_ctx;

/* Nom C de la structure miroir d'un « extern struct » (FFI-E-12). */
static void mirror_name(TomType t, char *buf, size_t cap) {
    snprintf(buf, cap, "tom_mirror_%s", tom_type_mangle(t));
}

/* Nom C d'un type (déjà substitué par l'appelant). */
static const char *ctype(TomType t) {
    static char buf[8][512];
    static int k;
    switch (t) {
    case TOM_TY_INT: return "int64_t";
    case TOM_TY_UINT: return "uint64_t";
    case TOM_TY_FLOAT: return "double";
    case TOM_TY_BOOL: return "bool";
    case TOM_TY_STRING: return "tom_str";
    case TOM_TY_UNIT: return "tom_unit";
    case TOM_TY_IOERROR: return "tom_ioerror";
    case TOM_TY_PARSEERROR: return "tom_parseerror";
    case TOM_TY_BYTE: return "uint8_t"; /* 1.3 (FFI-C-08) */
    case TOM_TY_CSTRING: return "const char *"; /* 1.3 (FFI-D-04) */
    case TOM_TY_ERROR: return "int /* type invalide */";
    default: break;
    }
    /* 1.3 (FFI-E-02, FFI-E-09) : un type opaque vaut son typedef
     * « Nom » (pointeur) ; un « extern struct » vaut un pointeur sur
     * sa structure miroir (la valeur TOM est le pointeur de boîte). */
    if (tom_type_kind(t) == TOM_TYK_USER && ffi_gen_ctx) {
        const TomTypeInfo *info = user_decl_of(ffi_gen_ctx, t);
        if (info && info->is_opaque) {
            char *b = buf[k++ % 8];
            snprintf(b, sizeof buf[0], "%.*s", (int)info->name_len, info->name);
            return b;
        }
        if (info && info->is_extern_struct) {
            char *b = buf[k++ % 8];
            char mn[256];
            mirror_name(t, mn, sizeof mn);
            snprintf(b, sizeof buf[0], "%s *", mn);
            return b;
        }
    }
    if (tom_type_kind(t) == TOM_TYK_ARRAY) return "tom_arr";
    if (tom_type_kind(t) == TOM_TYK_TYPE_PARAM) return "int /* paramètre de type */";
    char *b = buf[k++ % 8];
    snprintf(b, sizeof buf[0], "tom_%s", tom_type_mangle(t));
    return b;
}
/* Nom C d'une fonction (spécialisation) : tom_f_<nom> ou
 * tom_f_<nom>__<mangle(arg0)>__... pour une fonction générique.
 * 0.5 : dans un programme, les fonctions sont préfixées par leur unité
 * (tom_u<k>_f_<nom>), sauf « main » de l'unité d'entrée (tom_f_main). */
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

/* 0.5 : si fn est une méthode d'impl de l'unité mod, rend le nœud IMPL
 * parent (les méthodes sont distinguées par le type cible : plusieurs
 * implémentations d'un même trait portent le même nom). */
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

static void unit_func_name(const Gen *g, const TomModule *mod, const TomNode *fn,
                           const TomType *args, size_t nargs, char *buf, size_t cap) {
    const TomNode *impl = impl_parent_of(mod, fn);
    if (impl && mod && mod->types) {
        /* Méthode : tom_m_<cible>_<nom><suffixe des arguments d'impl>. */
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

/* Nom C d'une fonction appelée (list3 du site d'appel évaluée sous la
 * spécialisation courante). */
static void call_c_name(Gen *g, const TomModule *fmod, const TomNode *fn, const TomNode *call,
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

/* Noms des fonctions de retain/release d'un élément de tableau. */
static void arr_cb_name(TomType elem, char *ret, size_t ret_cap, char *rel, size_t rel_cap) {
    snprintf(ret, ret_cap, "tom_arr_retain_%s", tom_type_mangle(elem));
    snprintf(rel, rel_cap, "tom_arr_release_%s", tom_type_mangle(elem));
}

/* ------------------------------------------------------------------ */
/* Émission des typedefs (ordre topologique) et des helpers            */

/* Structures déjà définies par le runtime (résultats des fonctions du prélude). */
static bool predefined(TomType t) {
    const char *m = tom_type_mangle(t);
    return !strcmp(m, "res__unit__ioerror") || !strcmp(m, "res__str__ioerror") ||
           !strcmp(m, "res__int__parseerror") || !strcmp(m, "res__float__parseerror") ||
           !strcmp(m, "res__arr__uint__ioerror") || !strcmp(m, "res__str__parseerror") ||
           !strcmp(m, "res__arr__str__ioerror") || !strcmp(m, "opt__str");
}

static void ensure_type_emitted(Gen *g, size_t n) {
    if (g->type_emitted_cap >= n) return;
    size_t nc = g->type_emitted_cap ? g->type_emitted_cap * 2 : 256;
    while (nc < n) nc *= 2;
    g->type_emitted = realloc(g->type_emitted, nc * sizeof *g->type_emitted);
    if (!g->type_emitted) exit(70);
    for (size_t i = g->type_emitted_cap; i < nc; i++) g->type_emitted[i] = false;
    g->type_emitted_cap = nc;
}

static void emit_type_rec(Gen *g, TomType t);

/* Émet le typedef d'un type utilisateur (struct ou enum). */
static void emit_user_typedef(Gen *g, TomType t) {
    const TomTypeInfo *info = user_decl_of(g, t);
    if (!info) return;
    const TomNode *d = info->decl;
    FILE *out = g->out;
    if (info->is_opaque) {
        /* 1.3 (FFI-E-02) : pointeur vers une structure incomplète
         * distincte par type opaque. */
        fprintf(out, "typedef struct tom_opaque_%.*s *%.*s; /* %s */\n",
                (int)info->name_len, info->name, (int)info->name_len, info->name,
                tom_type_name(t));
        return;
    }
    if (!d->is_enum) {
        TomType fields[64];
        size_t n = user_charges(g, t, d, -1, fields, 64);
        if (info->is_extern_struct) {
            /* 1.3 (FFI-E-12) : structure C miroir — mêmes champs, mêmes
             * types C ; le compilateur C décide de la disposition. Un
             * champ « extern struct » imbriqué y figure PAR VALEUR
             * (type miroir nu, sans pointeur). */
            char mn[512];
            mirror_name(t, mn, sizeof mn);
            fprintf(out, "typedef struct { ");
            for (size_t i = 0; i < n; i++) {
                const TomTypeInfo *fi =
                    tom_type_kind(fields[i]) == TOM_TYK_USER ? user_decl_of(g, fields[i]) : NULL;
                if (fi && fi->is_extern_struct) {
                    char fm[512];
                    mirror_name(fields[i], fm, sizeof fm);
                    fprintf(out, "%s %.*s; ", fm, (int)d->list.items[i]->name_len,
                            d->list.items[i]->name);
                } else {
                    fprintf(out, "%s %.*s; ", ctype(fields[i]),
                            (int)d->list.items[i]->name_len, d->list.items[i]->name);
                }
            }
            fprintf(out, "} %s; /* %s */\n", mn, tom_type_name(t));
            return;
        }
        fprintf(out, "typedef struct { ");
        for (size_t i = 0; i < n; i++)
            fprintf(out, "%s %.*s; ", ctype(fields[i]), (int)d->list.items[i]->name_len,
                    d->list.items[i]->name);
        fprintf(out, "} %s; /* %s */\n", ctype(t), tom_type_name(t));
        return;
    }
    /* Enum : struct { int tag ; union { struct { charges } v<i> ; ... } } ;
     * un variant sans charge n'a pas de membre d'union ; sans aucune charge,
     * pas d'union du tout (une union vide est interdite en C11 strict). */
    bool any_charge = false;
    for (size_t i = 0; i < d->list.count; i++)
        if (d->list.items[i]->list.count > 0) any_charge = true;
    fprintf(out, "typedef struct { int tag;");
    if (any_charge) {
        fputs(" union {", out);
        for (size_t i = 0; i < d->list.count; i++) {
            const TomNode *v = d->list.items[i];
            if (v->list.count == 0) continue;
            TomType charges[64];
            size_t n = user_charges(g, t, d, (int)i, charges, 64);
            fprintf(out, " struct {");
            for (size_t j = 0; j < n; j++) fprintf(out, " %s _%zu;", ctype(charges[j]), j);
            fprintf(out, " } v%zu;", i);
        }
        fputs(" };", out);
    }
    fprintf(out, " } %s; /* %s */\n", ctype(t), tom_type_name(t));
}

static void emit_type_rec(Gen *g, TomType t) {
    ensure_type_emitted(g, (size_t)t + 1);
    if (g->type_emitted[t]) return;
    g->type_emitted[t] = true; /* avant les dépendances : coupe les cycles */
    /* Correctif 1.5.2 (suite) : un type contenant un paramètre de type
     * est une spécialisation abstraite — jamais émise, pour tous les
     * genres composites. Les branches OPTION/RESULT/FUNC émettaient
     * leur typedef en référençant le type abstrait de l'argument
     * (par exemple Option[Boite[T]]), que la branche USER refusait
     * déjà d'émettre : TOM-BUILD-001. Seules les spécialisations
     * concrètes sont émises. */
    if (type_has_param(t)) return;
    TomTypeKind k = tom_type_kind(t);
    if (k == TOM_TYK_BASE || k == TOM_TYK_ARRAY || k == TOM_TYK_TYPE_PARAM) return;
    if (predefined(t)) return;
    if (k == TOM_TYK_OPTION) {
        emit_type_rec(g, tom_type_arg(t, 0));
        fprintf(g->out, "typedef struct { bool some; %s value; } %s; /* %s */\n",
                ctype(tom_type_arg(t, 0)), ctype(t), tom_type_name(t));
        return;
    }
    if (k == TOM_TYK_RESULT) {
        emit_type_rec(g, tom_type_arg(t, 0));
        emit_type_rec(g, tom_type_arg(t, 1));
        fprintf(g->out, "typedef struct { bool ok; %s value; %s error; } %s; /* %s */\n",
                ctype(tom_type_arg(t, 0)), ctype(tom_type_arg(t, 1)), ctype(t),
                tom_type_name(t));
        return;
    }
    if (k == TOM_TYK_FUNC) {
        /* 0.5 (OD-071) : fermeture { call, env }. */
        size_t np = tom_type_nparams(t);
        for (size_t i = 0; i < np; i++) emit_type_rec(g, tom_type_arg(t, (int)i));
        emit_type_rec(g, tom_type_func_ret(t));
        fprintf(g->out, "typedef struct { %s (*call)(void *env", ctype(tom_type_func_ret(t)));
        for (size_t i = 0; i < np; i++) fprintf(g->out, ", %s", ctype(tom_type_arg(t, (int)i)));
        fprintf(g->out, "); void *env; } %s; /* %s */\n", ctype(t), tom_type_name(t));
        return;
    }
    if (k == TOM_TYK_USER) {
        /* (les types abstraits sont déjà écartés par le garde d'entrée) */
        const TomTypeInfo *info = user_decl_of(g, t);
        if (!info) return;
        /* Dépendances d'abord (types des champs/charges). */
        TomType buf[64];
        if (info->is_enum) {
            for (size_t v = 0; v < info->decl->list.count; v++) {
                size_t n = user_charges(g, t, info->decl, (int)v, buf, 64);
                for (size_t i = 0; i < n; i++) emit_type_rec(g, buf[i]);
            }
        } else {
            size_t n = user_charges(g, t, info->decl, -1, buf, 64);
            for (size_t i = 0; i < n; i++) emit_type_rec(g, buf[i]);
        }
        emit_user_typedef(g, t);
        return;
    }
}

static void emit_types(Gen *g) {
    /* La collecte peut interner de nouveaux types pendant l'émission
     * (types des champs) : on boucle jusqu'à épuisement de la table. */
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) emit_type_rec(g, t);
}

static void line(Gen *g) {
    for (int i = 0; i < g->ind; i++) fputs("    ", g->out);
}

/* Émet le retain (ou release, si release est vrai) des composantes à
 * compteur de la valeur désignée par l'expression C lv, de type t. */
static void emit_ref_op(Gen *g, TomType t, const char *lv, bool release) {
    if (!has_refcount(g, t)) return;
    line(g);
    if (t == TOM_TY_STRING) {
        fprintf(g->out, "tom_str_%s(%s);\n", release ? "release" : "retain", lv);
        return;
    }
    if (tom_type_kind(t) == TOM_TYK_ARRAY) {
        fprintf(g->out, "tom_arr_%s(%s);\n", release ? "release" : "retain", lv);
        return;
    }
    fprintf(g->out, "tom_%s_%s(&(%s));\n", release ? "release" : "retain", tom_type_mangle(t),
            lv);
}

static void emit_retain_lv(Gen *g, TomType t, const char *lv) { emit_ref_op(g, t, lv, false); }
static void emit_release_lv(Gen *g, TomType t, const char *lv) { emit_ref_op(g, t, lv, true); }

/* ------------------------------------------------------------------ */
/* Portées de variables nommées (libération)                           */

static void scope_push(Gen *g) {
    if (g->nscopes >= 64) exit(70);
    g->scopes[g->nscopes].count = 0;
    g->nscopes++;
}

static void scope_register(Gen *g, const TomSymbol *s, TomType t) {
    if (g->nscopes == 0) return;
    size_t n = g->scopes[g->nscopes - 1].count;
    if (n >= 256) exit(70);
    g->scopes[g->nscopes - 1].ids[n] = s->id;
    g->scopes[g->nscopes - 1].types[n] = t;
    g->scopes[g->nscopes - 1].count = n + 1;
}

static void scope_release(Gen *g, int idx) {
    size_t n = g->scopes[idx].count;
    for (size_t i = n; i > 0; i--) {
        const TomSymbol *s = &g->res->syms[g->scopes[idx].ids[i - 1]];
        char vn[192];
        snprintf(vn, sizeof vn, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
        emit_release_lv(g, g->scopes[idx].types[i - 1], vn);
    }
}

static void scope_pop(Gen *g) {
    scope_release(g, g->nscopes - 1);
    g->nscopes--;
}

/* Enregistre un temporaire de construction (voir le champ ctemps). */
static void ctemp_push(Gen *g, unsigned tmp, TomType t) {
    if (g->nctemps >= 64) exit(70);
    g->ctemps[g->nctemps].tmp = tmp;
    g->ctemps[g->nctemps].type = t;
    g->ctemps[g->nctemps].depth = g->nscopes;
    g->nctemps++;
}

static void ctemp_pop(Gen *g) {
    g->nctemps--;
}

/* ------------------------------------------------------------------ */
/* Contrats (0.4, DR-08)                                               */

/* La fonction a-t-elle des clauses requires / ensures ? */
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

/* L'expression mentionne-t-elle `result` (symbole TOM_SYM_RESULT) ? */
static bool expr_uses_result(Gen *g, const TomNode *e) {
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

/* Les `ensures` de la fonction mentionnent-ils `result` ? Si non, lier
 * tom_result avant leur évaluation serait une affectation morte, que le
 * C produit signalerait en mode strict (-Wunused-but-set-variable). */
static bool fn_ensures_use_result(Gen *g, const TomNode *fn) {
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *n = fn->list2.items[i];
        if (n->kind == TOM_N_CONTRACT && !n->is_requires && expr_uses_result(g, n->a))
            return true;
    }
    return false;
}

static void emit_ensures(Gen *g, const TomNode *fn);

/* ------------------------------------------------------------------ */
/* Collecte : file de travail des spécialisations                      */

static void enqueue_spec(Gen *g, const TomModule *mod, const TomNode *fn, const TomType *args,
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

/* 0.5 : enregistre une lambda à émettre (contexte englobant courant). */
static void enqueue_lambda(Gen *g, const TomNode *lambda) {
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

/* 1.3 niveau C : trampolines et adaptateurs de callbacks (définitions
 * plus bas, près de lambda_names). */
static void enqueue_cb(Gen *g, const TomNode *arg, const TomSymbol *defsym, TomType fnty);
static void enqueue_cbin(Gen *g, TomType fnty);

/* 0.5 : enregistre une référence de fonction nommée utilisée comme
 * valeur (un wrapper de fermeture sera émis). */
static void enqueue_fnref(Gen *g, const TomModule *mod, const TomNode *fn, int builtin) {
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
 * (miroir du typecheck) : lie les paramètres de type de l'impl. */
static bool cg_unify(Gen *g, TomType pattern, TomType concrete, TomType *bind, bool *bound,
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

static void walk_expr(Gen *g, const TomNode *e);
static void walk_stmts(Gen *g, const TomNodeList *l);

static void walk_pattern(Gen *g, const TomNode *pat) {
    if (!pat) return;
    (void)type_of(g, pat);
    if (pat->kind == TOM_N_PAT_VARIANT)
        for (size_t i = 0; i < pat->list.count; i++) walk_pattern(g, pat->list.items[i]);
}

static void walk_expr(Gen *g, const TomNode *e) {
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
        /* 1.3 niveau C (FFI-G-02) : arguments callbacks d'un appel
         * « extern » — un trampoline par cible (def nommée ou lambda
         * sans capture ; le typage a refusé toute autre forme,
         * TOM-TYPE-033). Les paramètres « fn » des « export def » de
         * l'unité reçoivent un adaptateur d'entrée (voir collect). */
        if (s && s->kind == TOM_SYM_FUNC && s->decl->kind == TOM_N_EXTERN) {
            for (size_t i = 0; i < e->list.count && i < s->decl->list.count; i++) {
                TomType pt = type_of(g, s->decl->list.items[i]);
                if (tom_type_kind(pt) != TOM_TYK_FUNC) continue;
                const TomNode *arg = e->list.items[i];
                if (arg->kind == TOM_N_LAMBDA) {
                    enqueue_cb(g, arg, NULL, pt);
                } else if (arg->kind == TOM_N_IDENT && arg->parens == 0) {
                    const TomSymbol *as = tom_symbol_of(g->res, arg);
                    if (as && as->kind == TOM_SYM_FUNC && as->decl->kind == TOM_N_FUNC)
                        enqueue_cb(g, arg, as, pt);
                }
            }
        }
        if (s && s->kind == TOM_SYM_ZETA_RUN) {
            /* ZÊTA : un helper d'exécution par site « run ». */
            bool seen = false;
            for (size_t i = 0; i < g->nrunsites; i++)
                if (g->runsites[i].call == e) seen = true;
            if (!seen) {
                if (g->nrunsites == g->caprunsites) {
                    g->caprunsites = g->caprunsites ? g->caprunsites * 2 : 16;
                    g->runsites = realloc(g->runsites,
                                          g->caprunsites * sizeof *g->runsites);
                    if (!g->runsites) exit(70);
                }
                g->runsites[g->nrunsites].call = e;
                g->runsites[g->nrunsites].mod = g->module;
                g->nrunsites++;
            }
        }
        if (s && s->kind == TOM_SYM_FUNC && s->decl->list3.count > 0) {
            TomType targs[16];
            size_t n = e->list3.count < 16 ? e->list3.count : 16;
            for (size_t i = 0; i < n; i++) targs[i] = eval_type(g, e->list3.items[i]);
            enqueue_spec(g, smod, s->decl, targs, n);
        } else {
            for (size_t i = 0; i < e->list3.count; i++) (void)eval_type(g, e->list3.items[i]);
        }
        /* Appel de méthode de trait résolu par le typecheck : la
         * fonction d'implémentation peut être générique (impl [T]). */
        if (!s && g->ty->call_impl && g->ty->call_impl[e->id] &&
            !g->ty->call_trait[e->id]) {
            const TomNode *method = g->ty->call_impl[e->id];
            const TomModule *imod = g->ty->call_impl_unit[e->id];
            /* Retrouver l'impl propriétaire de la méthode. */
            if (g->prog) {
                for (size_t i = 0; i < g->prog->nimpls; i++) {
                    const TomImplReg *reg = &g->prog->impls[i];
                    if (reg->mod != imod) continue;
                    for (size_t j = 0; j < reg->impl->list.count; j++)
                        if (reg->impl->list.items[j] == method && reg->impl->list3.count > 0) {
                            /* Arguments : unification motif/type du
                             * premier argument, comme au typecheck. */
                            TomType pattern =
                                imod->types->impl_target[reg->impl->id];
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
        /* Référence de fonction nommée utilisée comme valeur. */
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

static void walk_stmt(Gen *g, const TomNode *n) {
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

static void walk_stmts(Gen *g, const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++) walk_stmt(g, l->items[i]);
}

/* Parcourt un corps de fonction sous une spécialisation (ou sans
 * arguments pour une fonction ordinaire) : interne tous les types
 * concrets rencontrés et enfile les spécialisations appelées. */
/* Paramètres de type effectifs d'une fonction : ceux de l'impl qui la
 * contient si c'est une méthode, sinon les siens. */
static const TomNodeList *fn_tparams(Gen *g, const TomNode *fn) {
    const TomNodeList *items = &g->ast->root->list;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_IMPL) continue;
        for (size_t j = 0; j < d->list.count; j++)
            if (d->list.items[j] == fn) return &d->list3;
    }
    return &fn->list3;
}

static void walk_body(Gen *g, const TomNode *fn, const TomType *args, size_t nargs) {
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

static void collect_unit(Gen *g, const TomModule *m) {
    gen_use_unit(g, m);
    const TomNodeList *fns = &g->ast->root->list;
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        /* 1.3 niveau C : les paramètres « fn » d'un « export def »
         * reçoivent un adaptateur d'entrée par type fonction. */
        if (f->kind == TOM_N_FUNC && f->is_export) {
            for (size_t j = 0; j < f->list.count; j++) {
                TomType pt = type_of(g, f->list.items[j]);
                if (tom_type_kind(pt) == TOM_TYK_FUNC) enqueue_cbin(g, pt);
            }
        }
        if (f->kind == TOM_N_FUNC && f->list3.count == 0) walk_body(g, f, NULL, 0);
        /* ZÊTA : les corps de zêtas sont parcourus comme les corps de
         * fonctions (spécialisations, lambdas, sites « run »). */
        if (f->kind == TOM_N_ZETA_DECL) walk_body(g, f, NULL, 0);
        if (f->kind == TOM_N_IMPL) {
            /* Les méthodes non génériques sont parcourues aussi (leurs
             * types et appels doivent être collectés). */
            for (size_t j = 0; j < f->list.count; j++)
                if (f->list3.count == 0) walk_body(g, f->list.items[j], NULL, 0);
        }
    }
}

static void collect(Gen *g) {
    if (g->prog) {
        for (size_t u = 0; u < g->prog->nmodules; u++) collect_unit(g, g->prog->modules[u]);
    } else {
        const TomNodeList *fns = &g->ast->root->list;
        for (size_t i = 0; i < fns->count; i++) {
            const TomNode *f = fns->items[i];
            if (f->kind == TOM_N_ZETA_DECL) {
                walk_body(g, f, NULL, 0);
                continue;
            }
            if (f->kind != TOM_N_FUNC || f->list3.count > 0) continue;
            walk_body(g, f, NULL, 0);
        }
    }
    /* Spécialisations génériques, par file de travail partagée. */
    for (size_t i = 0; i < g->nspecs; i++) {
        if (g->prog) gen_use_unit(g, g->specs[i].mod);
        walk_body(g, g->specs[i].fn, g->specs[i].args, g->specs[i].nargs);
    }
}

/* ------------------------------------------------------------------ */
/* Helpers de retain/release (définitions)                             */

/* Émet, à l'indentation courante, le retain/release d'une composante
 * désignée par lv (expression C) de type t — version « en ligne »,
 * utilisée dans les corps des helpers (pas de line() redondante). */
static void emit_ref_op_inline(Gen *g, TomType t, const char *lv, bool release) {
    if (!has_refcount(g, t)) return;
    if (t == TOM_TY_STRING) {
        fprintf(g->out, "tom_str_%s(%s);\n", release ? "release" : "retain", lv);
        return;
    }
    if (tom_type_kind(t) == TOM_TYK_ARRAY) {
        fprintf(g->out, "tom_arr_%s(%s);\n", release ? "release" : "retain", lv);
        return;
    }
    fprintf(g->out, "tom_%s_%s(&(%s));\n", release ? "release" : "retain", tom_type_mangle(t),
            lv);
}

static void emit_helpers(Gen *g) {
    FILE *out = g->out;
    /* Prototypes des helpers (ils se référencent entre eux). */
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        TomTypeKind k = tom_type_kind(t);
        if (k != TOM_TYK_OPTION && k != TOM_TYK_RESULT && k != TOM_TYK_USER) continue;
        /* Les types prédéfinis ont leur typedef dans le runtime, mais
         * leurs helpers sont émis ici comme les autres (correctif :
         * lier un Result[String, IoError] nommé les référençait sans
         * qu'ils existent). */
        if (type_has_param(t) || !has_refcount(g, t)) continue;
        fprintf(out, "static void tom_retain_%s(%s *v);\n", tom_type_mangle(t), ctype(t));
        fprintf(out, "static void tom_release_%s(%s *v);\n", tom_type_mangle(t), ctype(t));
    }
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        if (tom_type_kind(t) != TOM_TYK_ARRAY) continue;
        TomType elem = tom_type_arg(t, 0);
        /* Correctif 1.5.2 : même discipline que les typedefs et les
         * helpers composites ci-dessus — un élément contenant un
         * paramètre de type désigne une spécialisation abstraite, qui
         * n'est jamais émise ; ses spécialisations concrètes émettent
         * leurs propres callbacks. Sans ce garde, le callback émis
         * référençait le type abstrait et ses aides retain/release,
         * inexistants (TOM-BUILD-001 sur tout corps générique
         * manipulant un tableau d'un type générique à composante
         * comptée, par exemple une struct générique à champ Array). */
        if (type_has_param(elem)) continue;
        if (!has_refcount(g, elem)) continue;
        char rb[256], lb[256];
        arr_cb_name(elem, rb, sizeof rb, lb, sizeof lb);
        fprintf(out, "static void %s(void *p);\n", rb);
        fprintf(out, "static void %s(void *p);\n", lb);
    }
    /* Définitions des helpers de types composites. */
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        TomTypeKind k = tom_type_kind(t);
        if (k != TOM_TYK_OPTION && k != TOM_TYK_RESULT && k != TOM_TYK_USER) continue;
        if (type_has_param(t) || !has_refcount(g, t)) continue;
        for (int rel = 0; rel < 2; rel++) {
            bool release = rel == 1;
            fprintf(out, "static void tom_%s_%s(%s *v) {\n", release ? "release" : "retain",
                    tom_type_mangle(t), ctype(t));
            g->ind++;
            line(g);
            fputs("if (!v) return;\n", out);
            if (k == TOM_TYK_OPTION) {
                TomType elem = tom_type_arg(t, 0);
                if (has_refcount(g, elem)) {
                    line(g);
                    fputs("if (v->some) ", out);
                    emit_ref_op_inline(g, elem, "v->value", release);
                }
            } else if (k == TOM_TYK_RESULT) {
                TomType ok = tom_type_arg(t, 0), er = tom_type_arg(t, 1);
                if (has_refcount(g, ok) || has_refcount(g, er)) {
                    line(g);
                    fputs("if (v->ok) ", out);
                    if (has_refcount(g, ok)) emit_ref_op_inline(g, ok, "v->value", release);
                    else fputs("{ }\n", out);
                    if (has_refcount(g, er)) {
                        line(g);
                        fputs("else ", out);
                        emit_ref_op_inline(g, er, "v->error", release);
                    }
                }
            } else {
                const TomTypeInfo *info = user_decl_of(g, t);
                if (info && info->is_extern_struct) {
                    /* 1.3 (FFI-E-10) : la boîte est à compteur ; ses
                     * champs n'ont aucune composante à compteur (les
                     * « extern struct » imbriqués sont par valeur). */
                    line(g);
                    fprintf(out, "if (*v) tom_ffi_%s(*v);\n", release ? "free" : "retain");
                } else if (info && !info->is_enum) {
                    TomType fields[64];
                    size_t n = user_charges(g, t, info->decl, -1, fields, 64);
                    for (size_t i = 0; i < n; i++) {
                        if (!has_refcount(g, fields[i])) continue;
                        char lv[256];
                        snprintf(lv, sizeof lv, "v->%.*s", (int)info->decl->list.items[i]->name_len,
                                 info->decl->list.items[i]->name);
                        line(g);
                        emit_ref_op_inline(g, fields[i], lv, release);
                    }
                } else if (info) {
                    line(g);
                    fputs("switch (v->tag) {\n", out);
                    g->ind++;
                    for (size_t vi = 0; vi < info->decl->list.count; vi++) {
                        TomType charges[64];
                        size_t n = user_charges(g, t, info->decl, (int)vi, charges, 64);
                        bool any = false;
                        for (size_t i = 0; i < n; i++)
                            if (has_refcount(g, charges[i])) any = true;
                        if (!any) continue;
                        line(g);
                        fprintf(out, "case %zu:\n", vi);
                        g->ind++;
                        for (size_t i = 0; i < n; i++) {
                            if (!has_refcount(g, charges[i])) continue;
                            char lv[256];
                            snprintf(lv, sizeof lv, "v->v%zu._%zu", vi, i);
                            line(g);
                            emit_ref_op_inline(g, charges[i], lv, release);
                        }
                        line(g);
                        fputs("break;\n", out);
                        g->ind--;
                    }
                    line(g);
                    fputs("default: break;\n", out);
                    g->ind--;
                    line(g);
                    fputs("}\n", out);
                }
            }
            g->ind--;
            line(g);
            fputs("}\n", out);
        }
    }
    /* Fonctions de retain/release d'un élément de tableau (callbacks). */
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        if (tom_type_kind(t) != TOM_TYK_ARRAY) continue;
        TomType elem = tom_type_arg(t, 0);
        if (type_has_param(elem)) continue; /* correctif 1.5.2 : voir les prototypes */
        if (!has_refcount(g, elem)) continue;
        char rb[256], lb[256];
        arr_cb_name(elem, rb, sizeof rb, lb, sizeof lb);
        for (int rel = 0; rel < 2; rel++) {
            bool release = rel == 1;
            fprintf(out, "static void %s(void *p) {\n", release ? lb : rb);
            g->ind++;
            line(g);
            char lv[320];
            snprintf(lv, sizeof lv, "(*(%s *)p)", ctype(elem));
            emit_ref_op_inline(g, elem, lv, release);
            g->ind--;
            line(g);
            fputs("}\n", out);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Égalité structurelle (0.5, OD-073)                                  */

/* Miroir du comparable() du typecheck : == est-il défini pour t ? */
static bool cg_comparable(Gen *g, TomType t, TomType *vis, size_t nvis) {
    TomTypeKind k = tom_type_kind(t);
    switch (k) {
    case TOM_TYK_BASE:
        return t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT || t == TOM_TY_BOOL ||
               t == TOM_TY_STRING || t == TOM_TY_BYTE || t == TOM_TY_ERROR;
    case TOM_TYK_OPTION:
    case TOM_TYK_ARRAY:
        return cg_comparable(g, tom_type_arg(t, 0), vis, nvis);
    case TOM_TYK_RESULT:
        return cg_comparable(g, tom_type_arg(t, 0), vis, nvis) &&
               cg_comparable(g, tom_type_arg(t, 1), vis, nvis);
    case TOM_TYK_USER: {
        for (size_t i = 0; i < nvis; i++)
            if (vis[i] == t) return true;
        if (nvis >= 64) return false;
        vis[nvis] = t;
        const TomTypeInfo *info = user_decl_of(g, t);
        if (!info) return false;
        TomType buf[64];
        if (info->is_enum) {
            for (size_t v = 0; v < info->decl->list.count; v++) {
                size_t n = user_charges(g, t, info->decl, (int)v, buf, 64);
                for (size_t i = 0; i < n; i++)
                    if (!cg_comparable(g, buf[i], vis, nvis + 1)) return false;
            }
            return true;
        }
        size_t n = user_charges(g, t, info->decl, -1, buf, 64);
        for (size_t i = 0; i < n; i++)
            if (!cg_comparable(g, buf[i], vis, nvis + 1)) return false;
        return true;
    }
    default:
        return false;
    }
}

static bool type_comparable(Gen *g, TomType t) {
    TomType vis[64];
    return cg_comparable(g, t, vis, 0);
}

static bool needs_eq_helper(TomType t) {
    TomTypeKind k = tom_type_kind(t);
    return k == TOM_TYK_OPTION || k == TOM_TYK_RESULT || k == TOM_TYK_USER ||
           k == TOM_TYK_ARRAY;
}

/* Expression C de comparaison de deux valeurs désignées par a et b. */
static void eq_expr(Gen *g, TomType t, const char *a, const char *b, Str *out) {
    if (t == TOM_TY_STRING) {
        str_addf(out, "tom_str_eq(%s, %s)", a, b);
        return;
    }
    if (needs_eq_helper(t) && type_comparable(g, t)) {
        str_addf(out, "tom_eq__%s(%s, %s)", tom_type_mangle(t), a, b);
        return;
    }
    str_addf(out, "(%s == %s)", a, b);
}

static void emit_eq_helpers(Gen *g) {
    FILE *out = g->out;
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        if (!needs_eq_helper(t) || type_has_param(t) || !type_comparable(g, t)) continue;
        fprintf(out, "static bool tom_eq__%s(%s a, %s b);\n", tom_type_mangle(t), ctype(t),
                ctype(t));
    }
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        if (!needs_eq_helper(t) || type_has_param(t) || !type_comparable(g, t)) continue;
        TomTypeKind k = tom_type_kind(t);
        fprintf(out, "static bool tom_eq__%s(%s a, %s b) {\n", tom_type_mangle(t), ctype(t),
                ctype(t));
        g->ind++;
        if (k == TOM_TYK_ARRAY) {
            TomType elem = tom_type_arg(t, 0);
            line(g);
            fputs("if (a->len != b->len) return false;\n", out);
            line(g);
            fprintf(out, "for (int64_t i = 0; i < a->len; i++) {\n");
            g->ind++;
            Str cmp;
            str_init(&cmp);
            /* Correctif 1.5.2 (défaut voisin) : l'expression d'accès à
             * l'élément était formée dans un tampon de 64 octets ; un
             * nom C de type plus long (module ou déclaration longs,
             * génériques imbriqués) la tronquait en plein milieu et le
             * C émis ne compilait pas (TOM-BUILD-001). Les noms C de
             * types sont de longueur non bornée : construction
             * dynamique, comme pour cmp. */
            Str ea, eb;
            str_init(&ea);
            str_init(&eb);
            str_addf(&ea, "((%s *)a->data)[i]", ctype(elem));
            str_addf(&eb, "((%s *)b->data)[i]", ctype(elem));
            eq_expr(g, elem, ea.buf, eb.buf, &cmp);
            str_free(&ea);
            str_free(&eb);
            line(g);
            fprintf(out, "if (!(%s)) return false;\n", cmp.buf);
            str_free(&cmp);
            g->ind--;
            line(g);
            fputs("}\n", out);
            line(g);
            fputs("return true;\n", out);
        } else if (k == TOM_TYK_OPTION) {
            Str cmp;
            str_init(&cmp);
            eq_expr(g, tom_type_arg(t, 0), "a.value", "b.value", &cmp);
            line(g);
            fprintf(out, "return a.some == b.some && (!a.some || (%s));\n", cmp.buf);
            str_free(&cmp);
        } else if (k == TOM_TYK_RESULT) {
            Str cv, ce;
            str_init(&cv);
            str_init(&ce);
            eq_expr(g, tom_type_arg(t, 0), "a.value", "b.value", &cv);
            eq_expr(g, tom_type_arg(t, 1), "a.error", "b.error", &ce);
            line(g);
            fprintf(out, "return a.ok == b.ok && (a.ok ? (%s) : (%s));\n", cv.buf, ce.buf);
            str_free(&cv);
            str_free(&ce);
        } else {
            const TomTypeInfo *info = user_decl_of(g, t);
            if (!info) {
                line(g);
                fputs("return true;\n", out);
            } else if (info->is_opaque) {
                /* 1.3 (FFI-E-04) : seule l'identité du pointeur compte. */
                line(g);
                fputs("return a == b;\n", out);
            } else if (!info->is_enum) {
                TomType fields[64];
                size_t n = user_charges(g, t, info->decl, -1, fields, 64);
                Str all;
                str_init(&all);
                str_add(&all, "return ");
                if (n == 0) str_add(&all, "true");
                for (size_t i = 0; i < n; i++) {
                    char fa[256], fb[256];
                    /* « extern struct » : a et b sont des pointeurs de
                     * boîte. Champ « extern struct » imbriqué : l'aide
                     * d'égalité attend le pointeur de boîte ; le champ
                     * est par valeur, on passe l'adresse du champ. */
                    bool wrap = false;
                    if (info->is_extern_struct &&
                        tom_type_kind(fields[i]) == TOM_TYK_USER) {
                        const TomTypeInfo *fi = user_decl_of(g, fields[i]);
                        wrap = fi && fi->is_extern_struct;
                    }
                    {
                        const TomNode *fld = info->decl->list.items[i];
                        if (wrap) {
                            snprintf(fa, sizeof fa, "(&a->%.*s)", (int)fld->name_len,
                                     fld->name);
                            snprintf(fb, sizeof fb, "(&b->%.*s)", (int)fld->name_len,
                                     fld->name);
                        } else if (info->is_extern_struct) {
                            snprintf(fa, sizeof fa, "a->%.*s", (int)fld->name_len, fld->name);
                            snprintf(fb, sizeof fb, "b->%.*s", (int)fld->name_len, fld->name);
                        } else {
                            snprintf(fa, sizeof fa, "a.%.*s", (int)fld->name_len, fld->name);
                            snprintf(fb, sizeof fb, "b.%.*s", (int)fld->name_len, fld->name);
                        }
                    }
                    if (i) str_add(&all, " && ");
                    eq_expr(g, fields[i], fa, fb, &all);
                }
                str_add(&all, ";\n");
                line(g);
                fputs(all.buf, out);
                str_free(&all);
            } else {
                line(g);
                fputs("if (a.tag != b.tag) return false;\n", out);
                line(g);
                fputs("switch (a.tag) {\n", out);
                g->ind++;
                for (size_t v = 0; v < info->decl->list.count; v++) {
                    TomType charges[64];
                    size_t n = user_charges(g, t, info->decl, (int)v, charges, 64);
                    if (n == 0) continue;
                    line(g);
                    fprintf(out, "case %zu: return ", v);
                    for (size_t i = 0; i < n; i++) {
                        char fa[64], fb[64];
                        snprintf(fa, sizeof fa, "a.v%zu._%zu", v, i);
                        snprintf(fb, sizeof fb, "b.v%zu._%zu", v, i);
                        Str one;
                        str_init(&one);
                        eq_expr(g, charges[i], fa, fb, &one);
                        fprintf(out, "%s%s", i ? " && " : "", one.buf);
                        str_free(&one);
                    }
                    fputs(";\n", out);
                }
                line(g);
                fputs("default: return true;\n", out);
                g->ind--;
                line(g);
                fputs("}\n", out);
            }
        }
        g->ind--;
        line(g);
        fputs("}\n", out);
    }
}

/* ------------------------------------------------------------------ */
/* Opérations fonctionnelles (0.6, DR-13 / OD-076)                     */

static int op_ntypes(TomBuiltinId op) {
    switch (op) {
    case TOM_B_FILTER_OPTION:
    case TOM_B_UNWRAP_OR_OPTION:
    case TOM_B_FILTER_ARRAY: return 1;
    case TOM_B_MAP_OPTION:
    case TOM_B_FLAT_MAP_OPTION:
    case TOM_B_UNWRAP_OR_RESULT:
    case TOM_B_MAP_ARRAY:
    case TOM_B_FLAT_MAP_ARRAY: return 2;
    default: return 3; /* map_result, flat_map_result, map_error_result */
    }
}

/* Nom C du helper d'une spécialisation : tom_op_<nom>__<mangles>. */
static void op_helper_name(TomBuiltinId op, TomType x, TomType y, TomType z, char *buf,
                           size_t cap) {
    TomType ts[3] = {x, y, z};
    int w = snprintf(buf, cap, "tom_op_%s", tom_builtin(op)->name);
    size_t k = w > 0 ? (size_t)w : 0;
    for (int i = 0; i < op_ntypes(op); i++) {
        w = snprintf(buf + k, cap - k, "__%s", tom_type_mangle(ts[i]));
        if (w > 0) k += (size_t)w;
    }
}

/* Corps d'un helper : la sémantique de spec/stdlib-api.toml
 * [functional_ops_0_6] — la fonction n'est appelée que lorsque la
 * valeur la demande (Some/Ok pour map et flat_map d'Option/Result,
 * Err pour map_error), dans l'ordre des éléments pour les tableaux ;
 * le tableau d'entrée n'est jamais modifié (les résultats sont de
 * nouveaux tableaux, construits comme les littéraux : affectation
 * directe + retain de l'élément, ou tom_arr_push qui retient). */
static void emit_op_helper(Gen *g, const OpSpec *sp) {
    FILE *out = g->out;
    char name[768];
    op_helper_name(sp->op, sp->x, sp->y, sp->z, name, sizeof name);
    TomType T = sp->x, U = sp->y;
    switch (sp->op) {
    case TOM_B_MAP_OPTION:
    case TOM_B_FLAT_MAP_OPTION: {
        TomType rt = tom_type_option(U);
        fprintf(out, "static %s %s(%s v, %s f) {\n", ctype(rt), name, ctype(tom_type_option(T)),
                ctype(sp->ft));
        g->ind++;
        line(g);
        fprintf(out, "if (!v.some) return (%s){ .some = false };\n", ctype(rt));
        line(g);
        if (sp->op == TOM_B_MAP_OPTION)
            fprintf(out, "return (%s){ .some = true, .value = f.call(f.env, v.value) };\n",
                    ctype(rt));
        else
            fputs("return f.call(f.env, v.value);\n", out);
        break;
    }
    case TOM_B_FILTER_OPTION: {
        TomType rt = tom_type_option(T);
        fprintf(out, "static %s %s(%s v, %s f) {\n", ctype(rt), name, ctype(rt), ctype(sp->ft));
        g->ind++;
        line(g);
        fputs("if (v.some && f.call(f.env, v.value)) return v;\n", out);
        line(g);
        fprintf(out, "return (%s){ .some = false };\n", ctype(rt));
        break;
    }
    case TOM_B_UNWRAP_OR_OPTION:
        fprintf(out, "static %s %s(%s v, %s def) {\n", ctype(T), name, ctype(tom_type_option(T)),
                ctype(T));
        g->ind++;
        line(g);
        fputs("return v.some ? v.value : def;\n", out);
        break;
    case TOM_B_MAP_RESULT:
    case TOM_B_FLAT_MAP_RESULT: {
        TomType E = sp->z;
        TomType rt = tom_type_result(U, E);
        fprintf(out, "static %s %s(%s v, %s f) {\n", ctype(rt), name,
                ctype(tom_type_result(T, E)), ctype(sp->ft));
        g->ind++;
        line(g);
        fprintf(out, "if (!v.ok) return (%s){ .ok = false, .error = v.error };\n", ctype(rt));
        line(g);
        if (sp->op == TOM_B_MAP_RESULT)
            fprintf(out, "return (%s){ .ok = true, .value = f.call(f.env, v.value) };\n",
                    ctype(rt));
        else
            fputs("return f.call(f.env, v.value);\n", out);
        break;
    }
    case TOM_B_MAP_ERROR_RESULT: {
        TomType E = sp->y, F = sp->z;
        TomType rt = tom_type_result(T, F);
        fprintf(out, "static %s %s(%s v, %s f) {\n", ctype(rt), name,
                ctype(tom_type_result(T, E)), ctype(sp->ft));
        g->ind++;
        line(g);
        fprintf(out, "if (v.ok) return (%s){ .ok = true, .value = v.value };\n", ctype(rt));
        line(g);
        fprintf(out, "return (%s){ .ok = false, .error = f.call(f.env, v.error) };\n",
                ctype(rt));
        break;
    }
    case TOM_B_UNWRAP_OR_RESULT: {
        TomType E = sp->y;
        fprintf(out, "static %s %s(%s v, %s def) {\n", ctype(T), name,
                ctype(tom_type_result(T, E)), ctype(T));
        g->ind++;
        line(g);
        fputs("return v.ok ? v.value : def;\n", out);
        break;
    }
    case TOM_B_MAP_ARRAY: {
        char rb[256], lb[256];
        if (has_refcount(g, U)) arr_cb_name(U, rb, sizeof rb, lb, sizeof lb);
        else { snprintf(rb, sizeof rb, "NULL"); snprintf(lb, sizeof lb, "NULL"); }
        fprintf(out, "static tom_arr %s(tom_arr v, %s f) {\n", name, ctype(sp->ft));
        g->ind++;
        line(g);
        fprintf(out, "tom_arr r = tom_arr_new(tom_arr_len(v), sizeof(%s), %s, %s);\n",
                ctype(U), rb, lb);
        line(g);
        fputs("for (int64_t i = 0; i < tom_arr_len(v); i++) {\n", out);
        g->ind++;
        line(g);
        fprintf(out, "%s y = f.call(f.env, ((%s *)v->data)[i]);\n", ctype(U), ctype(T));
        line(g);
        fprintf(out, "((%s *)r->data)[i] = y;\n", ctype(U));
        if (has_refcount(g, U)) {
            char lv[320];
            snprintf(lv, sizeof lv, "((%s *)r->data)[i]", ctype(U));
            line(g);
            emit_ref_op_inline(g, U, lv, false);
        }
        g->ind--;
        line(g);
        fputs("}\n", out);
        line(g);
        fputs("return r;\n", out);
        break;
    }
    case TOM_B_FLAT_MAP_ARRAY: {
        char rb[256], lb[256];
        if (has_refcount(g, U)) arr_cb_name(U, rb, sizeof rb, lb, sizeof lb);
        else { snprintf(rb, sizeof rb, "NULL"); snprintf(lb, sizeof lb, "NULL"); }
        fprintf(out, "static tom_arr %s(tom_arr v, %s f) {\n", name, ctype(sp->ft));
        g->ind++;
        line(g);
        fprintf(out, "tom_arr r = tom_arr_new(INT64_C(0), sizeof(%s), %s, %s);\n", ctype(U), rb,
                lb);
        line(g);
        fputs("for (int64_t i = 0; i < tom_arr_len(v); i++) {\n", out);
        g->ind++;
        line(g);
        fprintf(out, "tom_arr sub = f.call(f.env, ((%s *)v->data)[i]);\n", ctype(T));
        line(g);
        fputs("for (int64_t j = 0; j < tom_arr_len(sub); j++)\n", out);
        g->ind++;
        line(g);
        fprintf(out, "r = tom_arr_push_owned(r, &((%s *)sub->data)[j]);\n", ctype(U));
        g->ind--;
        g->ind--;
        line(g);
        fputs("}\n", out);
        line(g);
        fputs("return r;\n", out);
        break;
    }
    case TOM_B_FILTER_ARRAY: {
        char rb[256], lb[256];
        if (has_refcount(g, T)) arr_cb_name(T, rb, sizeof rb, lb, sizeof lb);
        else { snprintf(rb, sizeof rb, "NULL"); snprintf(lb, sizeof lb, "NULL"); }
        fprintf(out, "static tom_arr %s(tom_arr v, %s f) {\n", name, ctype(sp->ft));
        g->ind++;
        line(g);
        fprintf(out, "tom_arr r = tom_arr_new(INT64_C(0), sizeof(%s), %s, %s);\n", ctype(T), rb,
                lb);
        line(g);
        fputs("for (int64_t i = 0; i < tom_arr_len(v); i++)\n", out);
        g->ind++;
        line(g);
        fprintf(out, "if (f.call(f.env, ((%s *)v->data)[i]))\n", ctype(T));
        g->ind++;
        line(g);
        fprintf(out, "r = tom_arr_push_owned(r, &((%s *)v->data)[i]);\n", ctype(T));
        g->ind--;
        g->ind--;
        line(g);
        fputs("return r;\n", out);
        break;
    }
    default: return;
    }
    g->ind--;
    line(g);
    fputs("}\n", out);
}

/* Collecte les spécialisations à émettre : un type conteneur
 * (Option/Result/Array de T) croisé avec chaque type fonction à un
 * paramètre compatible, parmi les types présents après la collecte
 * des spécialisations génériques — même principe que les helpers
 * d'égalité, émis par type présent. Cette collecte a lieu AVANT
 * l'émission des typedefs : elle interne les types résultats des
 * spécialisations (Option[U], Result[U, E], Array[U]…), qui ne sont
 * pas tous présents dans le programme (croisements non appelés), afin
 * que leurs typedefs et helpers de retain/release soient émis. */
static void collect_op_specs(Gen *g) {
    size_t n0 = tom_type_count();
    /* Ajout dédupliqué (op, x, y, z, ft) + internement du type résultat. */
#define OP_ADD(OP_, X_, Y_, Z_, FT_)                                                       \
    do {                                                                                   \
        OpSpec cand_ = {(OP_), (X_), (Y_), (Z_), (FT_)};                                   \
        bool dup_ = false;                                                                 \
        for (size_t q_ = 0; q_ < g->nopspecs; q_++)                                        \
            if (g->opspecs[q_].op == cand_.op && g->opspecs[q_].x == cand_.x &&            \
                g->opspecs[q_].y == cand_.y && g->opspecs[q_].z == cand_.z &&              \
                g->opspecs[q_].ft == cand_.ft)                                             \
                dup_ = true;                                                               \
        if (!dup_) {                                                                       \
            if (g->nopspecs == g->capopspecs) {                                            \
                g->capopspecs = g->capopspecs ? g->capopspecs * 2 : 32;                    \
                g->opspecs = realloc(g->opspecs, g->capopspecs * sizeof *g->opspecs);      \
                if (!g->opspecs) exit(70);                                                 \
            }                                                                              \
            g->opspecs[g->nopspecs++] = cand_;                                             \
            switch (cand_.op) {                                                            \
            case TOM_B_MAP_OPTION:                                                         \
            case TOM_B_FLAT_MAP_OPTION: (void)tom_type_option(cand_.y); break;             \
            case TOM_B_MAP_RESULT:                                                         \
            case TOM_B_FLAT_MAP_RESULT: (void)tom_type_result(cand_.y, cand_.z); break;    \
            case TOM_B_MAP_ERROR_RESULT: (void)tom_type_result(cand_.x, cand_.z); break;   \
            case TOM_B_MAP_ARRAY:                                                          \
            case TOM_B_FLAT_MAP_ARRAY: (void)tom_type_array(cand_.y); break;               \
            default: break;                                                                \
            }                                                                              \
        }                                                                                  \
    } while (0)
    for (TomType s = TOM_TY__BASE_COUNT; s < n0; s++) {
        if (type_has_param(s)) continue;
        TomTypeKind k = tom_type_kind(s);
        if (k == TOM_TYK_OPTION) {
            TomType T = tom_type_arg(s, 0);
            OP_ADD(TOM_B_UNWRAP_OR_OPTION, T, 0, 0, TOM_TY_ERROR);
            for (TomType f = TOM_TY__BASE_COUNT; f < n0; f++) {
                if (tom_type_kind(f) != TOM_TYK_FUNC || tom_type_nparams(f) != 1 ||
                    tom_type_arg(f, 0) != T || type_has_param(f))
                    continue;
                TomType R = tom_type_func_ret(f);
                OP_ADD(TOM_B_MAP_OPTION, T, R, 0, f);
                if (tom_type_kind(R) == TOM_TYK_OPTION)
                    OP_ADD(TOM_B_FLAT_MAP_OPTION, T, tom_type_arg(R, 0), 0, f);
                if (R == TOM_TY_BOOL) OP_ADD(TOM_B_FILTER_OPTION, T, 0, 0, f);
            }
        } else if (k == TOM_TYK_RESULT) {
            TomType T = tom_type_arg(s, 0), E = tom_type_arg(s, 1);
            OP_ADD(TOM_B_UNWRAP_OR_RESULT, T, E, 0, TOM_TY_ERROR);
            for (TomType f = TOM_TY__BASE_COUNT; f < n0; f++) {
                if (tom_type_kind(f) != TOM_TYK_FUNC || tom_type_nparams(f) != 1 ||
                    type_has_param(f))
                    continue;
                TomType R = tom_type_func_ret(f);
                if (tom_type_arg(f, 0) == T) {
                    OP_ADD(TOM_B_MAP_RESULT, T, R, E, f);
                    if (tom_type_kind(R) == TOM_TYK_RESULT && tom_type_arg(R, 1) == E)
                        OP_ADD(TOM_B_FLAT_MAP_RESULT, T, tom_type_arg(R, 0), E, f);
                }
                if (tom_type_arg(f, 0) == E) OP_ADD(TOM_B_MAP_ERROR_RESULT, T, E, R, f);
            }
        } else if (k == TOM_TYK_ARRAY) {
            TomType T = tom_type_arg(s, 0);
            for (TomType f = TOM_TY__BASE_COUNT; f < n0; f++) {
                if (tom_type_kind(f) != TOM_TYK_FUNC || tom_type_nparams(f) != 1 ||
                    tom_type_arg(f, 0) != T || type_has_param(f))
                    continue;
                TomType R = tom_type_func_ret(f);
                OP_ADD(TOM_B_MAP_ARRAY, T, R, 0, f);
                if (tom_type_kind(R) == TOM_TYK_ARRAY)
                    OP_ADD(TOM_B_FLAT_MAP_ARRAY, T, tom_type_arg(R, 0), 0, f);
                if (R == TOM_TY_BOOL) OP_ADD(TOM_B_FILTER_ARRAY, T, 0, 0, f);
            }
        }
    }
#undef OP_ADD
}

/* Émet un helper par spécialisation collectée par collect_op_specs. */
static void emit_op_helpers(Gen *g) {
    for (size_t i = 0; i < g->nopspecs; i++) emit_op_helper(g, &g->opspecs[i]);
}

/* ------------------------------------------------------------------ */
/* Génération des expressions                                          */

/* Littéral de chaîne C : ASCII imprimable tel quel, le reste en octal ;
 * « ? » échappé (trigraphes possibles en C11 strict). */
static void c_string(FILE *out, const char *s, size_t n) {
    fputc('"', out);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\' || c == '?') fprintf(out, "\\%c", c);
        else if (c >= 0x20 && c < 0x7F) fputc(c, out);
        else fprintf(out, "\\%03o", c);
    }
    fputc('"', out);
}

static void var_name(Gen *g, const TomSymbol *s) {
    fprintf(g->out, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
}

static unsigned new_tmp(Gen *g, TomType t) {
    unsigned k = g->tmp++;
    line(g);
    fprintf(g->out, "%s t%u = ", ctype(t), k);
    return k;
}

#define POS(n) (int)(n)->span.line, (int)(n)->span.column

/* 0.5 : noms des wrappers de fermeture et des lambdas. */
static void spec_suffix(const TomType *args, size_t nargs, char *buf, size_t cap) {
    size_t k = 0;
    if (cap) buf[0] = '\0';
    for (size_t i = 0; i < nargs; i++) {
        int w = snprintf(buf + k, cap - k, "__%s", tom_type_mangle(args[i]));
        if (w > 0) k += (size_t)w;
    }
}

static void wrap_func_name(const Gen *g, const TomModule *mod, const TomNode *fn, char *buf,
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

static void lambda_names(const Gen *g, const TomModule *mod, const TomNode *lambda,
                         const TomType *args, size_t nargs, char *fnname, size_t fcap,
                         char *envname, size_t ecap) {
    char suf[512];
    spec_suffix(args, nargs, suf, sizeof suf);
    if (g->prog)
        snprintf(fnname, fcap, "tom_u%d_lam_%u%s", gen_unit_index(g, mod),
                 (unsigned)lambda->id, suf);
    else
        snprintf(fnname, fcap, "tom_lam_%u%s", (unsigned)lambda->id, suf);
    if (g->prog)
        snprintf(envname, ecap, "tom_env_u%d_%u%s", gen_unit_index(g, mod),
                 (unsigned)lambda->id, suf);
    else
        snprintf(envname, ecap, "tom_env_%u%s", (unsigned)lambda->id, suf);
}

/* 1.3 niveau C (FFI-G-02) : noms du trampoline de callback et de sa
 * cible pour un argument callback (nœud IDENT d'une « def » ou nœud
 * LAMBDA), au contexte courant (unité et spécialisation englobante).
 * Mécanisme : les fonctions TOM générées ne sont pas directement des
 * pointeurs C du type du callback — une « def » est « static » et
 * rend « tom_unit » pour Unit, une lambda générée reçoit un paramètre
 * d'environnement « void * » en tête. Le trampoline est une fonction
 * C ordinaire, sans environnement, de signature exactement celle du
 * callback (§3), qui appelle la cible : la « def » interne, ou la
 * lambda interne avec un environnement NULL (elle est sans capture,
 * TOM-TYPE-033 l'a vérifié). Le pointeur transmis à C est celui du
 * trampoline, stable pendant toute l'exécution (FFI-G-03). */
static void cb_names_for(Gen *g, const TomNode *arg, const TomSymbol *defsym, char *tramp,
                         size_t tcap, char *tgt, size_t gcap) {
    if (arg->kind == TOM_N_LAMBDA) {
        char envn[768];
        lambda_names(g, g->module, arg, g->spec_args, g->nspec_args, tgt, gcap, envn,
                     sizeof envn);
        snprintf(tramp, tcap, "%s_cb", tgt);
        return;
    }
    const TomNode *def = defsym->decl;
    unit_func_name(g, g->module, def, NULL, 0, tgt, gcap);
    if (g->prog)
        snprintf(tramp, tcap, "tom_cb_u%d_%.*s", gen_unit_index(g, g->module),
                 (int)def->name_len, def->name);
    else
        snprintf(tramp, tcap, "tom_cb_%.*s", (int)def->name_len, def->name);
}

static void enqueue_cb(Gen *g, const TomNode *arg, const TomSymbol *defsym, TomType fnty) {
    char tramp[768], tgt[768];
    cb_names_for(g, arg, defsym, tramp, sizeof tramp, tgt, sizeof tgt);
    for (size_t i = 0; i < g->ncbs; i++)
        if (!strcmp(g->cbs[i].tramp, tramp)) return;
    if (g->ncbs == g->capcbs) {
        g->capcbs = g->capcbs ? g->capcbs * 2 : 16;
        g->cbs = realloc(g->cbs, g->capcbs * sizeof *g->cbs);
        if (!g->cbs) exit(70);
    }
    g->cbs[g->ncbs].fn = arg->kind == TOM_N_LAMBDA ? arg : defsym->decl;
    g->cbs[g->ncbs].mod = g->module;
    g->cbs[g->ncbs].is_lambda = arg->kind == TOM_N_LAMBDA;
    g->cbs[g->ncbs].fnty = fnty;
    snprintf(g->cbs[g->ncbs].tramp, sizeof g->cbs[g->ncbs].tramp, "%s", tramp);
    snprintf(g->cbs[g->ncbs].target, sizeof g->cbs[g->ncbs].target, "%s", tgt);
    g->ncbs++;
}

/* 1.3 niveau C (FFI-G-06) : nom de l'adaptateur d'entrée d'un type
 * callback reçu par un export — « tom_cbin_<mangle du type> ». */
static void cbin_name(TomType fnty, char *buf, size_t cap) {
    snprintf(buf, cap, "tom_cbin_%s", tom_type_mangle(fnty));
}

static void enqueue_cbin(Gen *g, TomType fnty) {
    for (size_t i = 0; i < g->ncbins; i++)
        if (g->cbins[i] == fnty) return;
    if (g->ncbins == g->capcbins) {
        g->capcbins = g->capcbins ? g->capcbins * 2 : 8;
        g->cbins = realloc(g->cbins, g->capcbins * sizeof *g->cbins);
        if (!g->cbins) exit(70);
    }
    g->cbins[g->ncbins++] = fnty;
}

/* Type d'une capture de lambda (symbole de l'unité courante). */
static TomType capture_type(Gen *g, const TomSymbol *s) {
    if (s->kind == TOM_SYM_RESULT) return g->ret;
    return type_of(g, s->decl);
}

static unsigned expr(Gen *g, const TomNode *e);

static const char *arith_fn(TomTokenKind op) {
    switch (op) {
    case TOM_TK_PLUS: case TOM_TK_PLUS_ASSIGN: return "add";
    case TOM_TK_MINUS: case TOM_TK_MINUS_ASSIGN: return "sub";
    case TOM_TK_STAR: case TOM_TK_STAR_ASSIGN: return "mul";
    case TOM_TK_SLASH: case TOM_TK_SLASH_ASSIGN: return "div";
    case TOM_TK_PERCENT: case TOM_TK_PERCENT_ASSIGN: return "mod";
    default: return "?";
    }
}

static char arith_c(TomTokenKind op) {
    switch (op) {
    case TOM_TK_PLUS: case TOM_TK_PLUS_ASSIGN: return '+';
    case TOM_TK_MINUS: case TOM_TK_MINUS_ASSIGN: return '-';
    case TOM_TK_STAR: case TOM_TK_STAR_ASSIGN: return '*';
    /* 1.2 : '%' explicite — le défaut '/' rendait PERCENT fautif dans
     * la forme native (et, déjà, pour les flottants). */
    case TOM_TK_PERCENT: case TOM_TK_PERCENT_ASSIGN: return '%';
    default: return '/';
    }
}

/* PGO (1.2, OD-096, spec/pgo.md §4) : l'opération portée par le nœud
 * `at` est-elle prouvée par la passe 5 de l'unité courante ? Faux si
 * le PGO est désactivé (--no-pgo) ou si l'unité n'a pas de
 * vérification (mode une unité historique). */
static bool pgo_proven(const Gen *g, const TomNode *at) {
    if (!g->pgo || !g->module || !g->module->ver) return false;
    return tom_pgo_proven(g->module->ver, at->id);
}

/* Écrit « a OP b » pour une opération arithmétique de type t.
 * PGO : si l'opération est prouvée, émission de l'opérateur C natif
 * parenthésé ; sinon, l'aide vérifiée habituelle, à la même position.
 * Les contrôles de contrats ne passent pas par ici pour leur propre
 * compte : ils restent émis comme avant (spec/pgo.md §4). */
static void arith(Gen *g, TomType t, TomTokenKind op, const char *a, const char *b, const TomNode *at) {
    if (t == TOM_TY_FLOAT)
        fprintf(g->out, "%s %c %s", a, arith_c(op), b);
    else if (pgo_proven(g, at))
        fprintf(g->out, "(%s %c %s)", a, arith_c(op), b);
    else
        fprintf(g->out, "tom_%s_%s(%s, %s, %d, %d)", arith_fn(op), t == TOM_TY_INT ? "i64" : "u64",
                a, b, POS(at));
}

/* 0.5 : appel de méthode de trait ou de valeur fonction — branches
 * prises quand l'appelé n'est pas un symbole appelable ordinaire. */
static unsigned call_method_or_value(Gen *g, const TomNode *e) {
    TomType rt = type_of(g, e);
    /* Méthode de trait (résolue par le typecheck, ou à résoudre ici
     * pour un appel générique borné : call_trait est posé). */
    if (g->ty->call_impl && g->ty->call_impl[e->id]) {
        const TomNode *method = g->ty->call_impl[e->id];
        const TomModule *imod = g->ty->call_impl_unit[e->id];
        TomType spec[16];
        size_t nspec = 0;
        if (g->ty->call_trait[e->id]) {
            /* Appel borné : l'implémentation dépend du type concret du
             * premier argument sous la spécialisation courante. */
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
            if (!found) {
                unsigned k = new_tmp(g, rt);
                fputs("0; /* implémentation de trait introuvable */\n", g->out);
                return k;
            }
        } else if (g->prog) {
            /* Implémentation concrète : retrouver l'impl pour les
             * arguments de spécialisation éventuels. */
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
        for (size_t i = 0; i < n; i++) margs[i] = expr(g, e->list.items[i]);
        unsigned k = new_tmp(g, rt);
        char fname[640];
        unit_func_name(g, imod, method, spec, nspec, fname, sizeof fname);
        fprintf(g->out, "%s(", fname);
        for (size_t i = 0; i < n; i++) fprintf(g->out, "%st%u", i ? ", " : "", margs[i]);
        fputs(");\n", g->out);
        return k;
    }
    /* Valeur fonction : l'appelé est évalué d'abord (gauche à droite). */
    unsigned cv = expr(g, e->a);
    unsigned vargs[64];
    size_t n = e->list.count < 64 ? e->list.count : 64;
    for (size_t i = 0; i < n; i++) vargs[i] = expr(g, e->list.items[i]);
    unsigned k = new_tmp(g, rt);
    fprintf(g->out, "t%u.call(t%u.env", cv, cv);
    for (size_t i = 0; i < n; i++) fprintf(g->out, ", t%u", vargs[i]);
    fputs(");\n", g->out);
    return k;
}

/* 1.0 : libère la référence portée par un temporaire d'opérande dont
 * l'opération consommatrice ne retient pas la valeur (arithmétique,
 * concaténation, comparaisons, indexation, construction…). C'est le
 * pendant « opérande » de la discipline des variables nommées : sans
 * elle, chaque temporaire fuyait sa référence pour toujours, ce qui
 * rendait les programmes à fort trafic (un compilateur !) quadratiques
 * en mémoire. Sans effet pour les types scalaires. */
static void release_tmp(Gen *g, TomType t, unsigned tmp) {
    char tb[16];
    snprintf(tb, sizeof tb, "t%u", tmp);
    emit_release_lv(g, t, tb);
}

/* Libère toutes les valeurs vivantes avant un « return », de
 * l'intérieur vers l'extérieur, sans dépiler les portées (la génération
 * se poursuit après l'instruction) : les portées nommées, entrelacées
 * avec les temporaires de construction — chacun libéré après les
 * portées poussées à l'intérieur de sa construction (la variable de
 * boucle et les liaisons de motif retiennent des valeurs issues du
 * temporaire) et avant les portées extérieures. Sans cet entrelacement,
 * un retour à l'intérieur d'un « for » ou d'un bras de « match » fuyait
 * l'itérable ou le scrutateur : leur libération normale, émise après la
 * construction, n'est jamais atteinte sur ce chemin. */
static void release_all_live_ct(Gen *g) {
    int ci = g->nctemps - 1;
    while (ci >= 0 && g->ctemps[ci].depth >= g->nscopes) {
        release_tmp(g, g->ctemps[ci].type, g->ctemps[ci].tmp);
        ci--;
    }
    for (int i = g->nscopes - 1; i >= 0; i--) {
        scope_release(g, i);
        while (ci >= 0 && g->ctemps[ci].depth == i) {
            release_tmp(g, g->ctemps[ci].type, g->ctemps[ci].tmp);
            ci--;
        }
    }
    while (ci >= 0) {
        release_tmp(g, g->ctemps[ci].type, g->ctemps[ci].tmp);
        ci--;
    }
}

/* Les builtins d'opérations fonctionnelles (0.6) ont des helpers dont
 * certains (unwrap_or) rendent une charge EMPRUNTÉE au conteneur :
 * leurs arguments ne sont jamais libérés par l'appelant. */
static bool builtin_is_op_helper(TomBuiltinId b) {
    switch (b) {
    case TOM_B_MAP_OPTION: case TOM_B_FLAT_MAP_OPTION:
    case TOM_B_FILTER_OPTION: case TOM_B_UNWRAP_OR_OPTION:
    case TOM_B_MAP_RESULT: case TOM_B_FLAT_MAP_RESULT:
    case TOM_B_MAP_ERROR_RESULT: case TOM_B_UNWRAP_OR_RESULT:
    case TOM_B_MAP_ARRAY: case TOM_B_FLAT_MAP_ARRAY:
    case TOM_B_FILTER_ARRAY:
        return true;
    default:
        return false;
    }
}

/* ------------------------------------------------------------------ */
/* ZÊTA : abaissement des chaînes et de l'exécution « run »            */
/* (spec/zeta.md §9). Aucune valeur Zeta n'existe à l'exécution :     */
/* chaque site « run » devient un helper statique qui enchaîne les    */
/* appels directs aux fonctions des zêtas, dans l'ordre du source.    */

static void open_block(Gen *g);
static void close_block(Gen *g);

/* Nom du helper d'exécution d'un site « run ». */
static void run_helper_name(const Gen *g, const TomModule *m, const TomNode *call,
                            char *buf, size_t cap) {
    if (g->prog)
        snprintf(buf, cap, "tom_zeta_run_u%d_%u", gen_unit_index(g, m),
                 (unsigned)call->id);
    else
        snprintf(buf, cap, "tom_zeta_run_%u", (unsigned)call->id);
}

static void ztmp_record(Gen *g, unsigned tmp, TomType t) {
    if (g->nztmps >= 512) return;
    g->ztmps[g->nztmps].tmp = tmp;
    g->ztmps[g->nztmps].type = t;
    g->ztmps[g->nztmps].done = false;
    g->nztmps++;
}

static void ztmp_consume(Gen *g, unsigned tmp) {
    for (size_t i = 0; i < g->nztmps; i++)
        if (g->ztmps[i].tmp == tmp) g->ztmps[i].done = true;
}

/* Étape feuille : appel direct à la fonction C de la zêta « decl »
 * (unité fm). « inval » est la valeur d'entrée : si « owned_tmp » est
 * un numéro de temporaire, ce temporaire possédé est transféré à
 * l'appel ; sinon « inval » est une lvalue, d'abord copiée avec
 * retain dans un temporaire transféré. Les arguments de contexte
 * sont les paramètres tom_zc<i> du helper, retrouvés par nom dans la
 * signature du contexte de l'étape : chacun est retenu avant l'appel,
 * car la zêta libère ses ressources de contexte à son retour — elle
 * consomme donc cette référence retenue, et le helper libère ensuite
 * sa propre référence une seule fois (audit TOM-LAB, point 6). */
static unsigned zeta_leaf(Gen *g, const TomModule *fm, const TomNode *decl,
                          const char *inval, TomType inty, unsigned owned_tmp) {
    const TomTypes *dt = fm ? fm->types : g->ty;
    TomType zt = dt->zeta_type[decl->id];
    TomCtxId dctx = tom_type_zeta_ctx(zt);
    TomType out = tom_type_arg(zt, 1);
    char argbuf[32];
    if (owned_tmp == (unsigned)-1) {
        unsigned k0 = new_tmp(g, inty);
        fprintf(g->out, "%s;\n", inval);
        char tb[16];
        snprintf(tb, sizeof tb, "t%u", k0);
        emit_retain_lv(g, inty, tb);
        ztmp_record(g, k0, inty);
        snprintf(argbuf, sizeof argbuf, "t%u", k0);
        inval = argbuf;
        ztmp_consume(g, k0); /* transféré à l'appel ci-dessous */
    } else {
        ztmp_consume(g, owned_tmp); /* transféré à l'appel ci-dessous */
    }
    unsigned seq = g->zeta_seq++;
    if (g->zeta_trace) {
        line(g);
        fprintf(g->out, "fprintf(stderr, \"zeta-trace: début %.*s\\n\");\n",
                (int)decl->name_len, decl->name);
        line(g);
        fprintf(g->out, "int64_t tom_zt%u = tom_b_monotonic_ns();\n", seq);
    }
    /* Contexte : transfert explicite, symétrique de la valeur
     * d'entrée. Sans ce retain, la zêta (qui libère son contexte à
     * son retour) et le helper (qui libère tom_zc<i> après les
     * étapes) libéraient deux fois la même référence. */
    for (size_t i = 0; i < tom_ctx_count(dctx); i++) {
        uint32_t nl = 0;
        const char *nm = tom_ctx_name(dctx, i, &nl);
        int idx = tom_ctx_find(g->zeta_ctx, nm, nl);
        if (idx < 0) continue;
        char cb[32];
        snprintf(cb, sizeof cb, "tom_zc%d", idx);
        emit_retain_lv(g, tom_ctx_type(dctx, i), cb);
    }
    char fname[640];
    unit_func_name(g, fm, decl, NULL, 0, fname, sizeof fname);
    unsigned k = new_tmp(g, out);
    fprintf(g->out, "%s(%s", fname, inval);
    for (size_t i = 0; i < tom_ctx_count(dctx); i++) {
        uint32_t nl = 0;
        const char *nm = tom_ctx_name(dctx, i, &nl);
        int idx = tom_ctx_find(g->zeta_ctx, nm, nl);
        fprintf(g->out, ", tom_zc%d", idx);
    }
    fputs(");\n", g->out);
    if (g->zeta_trace) {
        line(g);
        fprintf(g->out,
                "fprintf(stderr, \"zeta-trace: fin %.*s statut=ok duree_ns=%%lld\\n\", "
                "(long long)(tom_b_monotonic_ns() - tom_zt%u));\n",
                (int)decl->name_len, decl->name, seq);
    }
    ztmp_record(g, k, out);
    return k;
}

/* Émet les étapes de l'expression de chaîne « e » (unité courante du
 * générateur = unité propriétaire de « e ») ; rend le temporaire du
 * résultat. « inval »/« inty »/« owned_tmp » : voir zeta_leaf. */
static unsigned zeta_steps(Gen *g, const TomNode *e, const char *inval, TomType inty,
                           unsigned owned_tmp) {
    switch (e->kind) {
    case TOM_N_ZETA_REF: {
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(g->res, e, &fm);
        if (!s) return 0;
        return zeta_leaf(g, fm, s->decl, inval, inty, owned_tmp);
    }
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(g->res, e);
        if (s && s->kind == TOM_SYM_CHAIN)
            return zeta_steps(g, s->decl->a, inval, inty, owned_tmp);
        if (s && s->kind == TOM_SYM_LOCAL)
            /* « let » local liant une chaîne : son membre droit. */
            return zeta_steps(g, s->decl->b, inval, inty, owned_tmp);
        return 0;
    }
    case TOM_N_MEMBER: {
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(g->res, e, &fm);
        if (s && s->kind == TOM_SYM_CHAIN) {
            const TomModule *save_mod = g->module;
            gen_use_unit(g, (TomModule *)fm);
            unsigned r = zeta_steps(g, s->decl->a, inval, inty, owned_tmp);
            gen_use_unit(g, (TomModule *)save_mod);
            return r;
        }
        return 0;
    }
    case TOM_N_BINARY: {
        TomType lt = type_of(g, e->a); /* type Zeta de l'étape de gauche */
        if (e->op == TOM_TK_CHAIN) {
            unsigned l = zeta_steps(g, e->a, inval, inty, owned_tmp);
            char buf[24];
            snprintf(buf, sizeof buf, "t%u", l);
            return zeta_steps(g, e->b, buf, tom_type_arg(lt, 1), l);
        }
        /* « >>? » : court-circuit sur None / Err (spec/zeta.md §6). */
        unsigned l = zeta_steps(g, e->a, inval, inty, owned_tmp);
        TomType lout = tom_type_arg(lt, 1);
        TomType out = tom_type_arg(type_of(g, e), 1);
        bool is_opt = tom_type_kind(lout) == TOM_TYK_OPTION;
        unsigned r = g->tmp++;
        line(g);
        fprintf(g->out, "%s t%u;\n", ctype(out), r);
        line(g);
        fprintf(g->out, "if (t%u.%s) ", l, is_opt ? "some" : "ok");
        open_block(g);
        size_t mark = g->nztmps;
        char vbuf[32];
        snprintf(vbuf, sizeof vbuf, "t%u.value", l);
        unsigned w = zeta_steps(g, e->b, vbuf, tom_type_arg(lout, 0), (unsigned)-1);
        /* flat_map (DR-13) : si la sortie de droite est déjà dans la
         * monade, elle devient le résultat telle quelle, sans
         * enveloppe supplémentaire. */
        bool flat = out == tom_type_arg(type_of(g, e->b), 1);
        line(g);
        if (flat) {
            fprintf(g->out, "t%u = t%u;\n", r, w);
            ztmp_consume(g, w); /* transféré au résultat */
        } else if (is_opt) {
            fprintf(g->out, "t%u = (%s){ .some = true, .value = t%u };\n", r,
                    ctype(out), w);
            char rb[24];
            snprintf(rb, sizeof rb, "t%u", r);
            emit_retain_lv(g, out, rb);
            release_tmp(g, tom_type_arg(type_of(g, e->b), 1), w);
            ztmp_consume(g, w);
        } else {
            fprintf(g->out, "t%u = (%s){ .ok = true, .value = t%u };\n", r, ctype(out),
                    w);
            char rb[24];
            snprintf(rb, sizeof rb, "t%u", r);
            emit_retain_lv(g, out, rb);
            release_tmp(g, tom_type_arg(type_of(g, e->b), 1), w);
            ztmp_consume(g, w);
        }
        /* Temporaires nés dans la branche et non consommés (par
         * exemple le côté gauche d'un « >>? » imbriqué) : ils sont
         * libérés ici, avant la fin de leur portée C. */
        for (size_t i = mark; i < g->nztmps; i++) {
            if (g->ztmps[i].done || g->ztmps[i].tmp == r) continue;
            release_tmp(g, g->ztmps[i].type, g->ztmps[i].tmp);
            g->ztmps[i].done = true;
        }
        close_block(g);
        fputs(" else ", g->out);
        open_block(g);
        line(g);
        if (is_opt) {
            fprintf(g->out, "t%u = (%s){ .some = false };\n", r, ctype(out));
        } else {
            fprintf(g->out, "t%u = (%s){ .ok = false, .error = t%u.error };\n", r,
                    ctype(out), l);
            char rb[24];
            snprintf(rb, sizeof rb, "t%u", r);
            emit_retain_lv(g, out, rb);
        }
        close_block(g);
        fputc('\n', g->out);
        ztmp_record(g, r, out);
        return r;
    }
    default:
        return 0;
    }
}

/* Appel « run(chaine, entrée, injections…) » : les arguments sont
 * évalués dans l'ordre du source, puis transférés au helper. */
static unsigned gen_run_call(Gen *g, const TomNode *e) {
    TomType ct = type_of(g, e->list.items[0]);
    TomCtxId ctx = tom_type_zeta_ctx(ct);
    unsigned in_tmp = expr(g, e->list.items[1]);
    unsigned inj[64];
    for (size_t i = 0; i < 64; i++) inj[i] = 0;
    for (size_t i = 2; i < e->list.count; i++) {
        const TomNode *a = e->list.items[i];
        if (a->kind != TOM_N_INJECT) continue;
        int idx = tom_ctx_find(ctx, a->name, a->name_len);
        if (idx >= 0 && idx < 64) inj[idx] = expr(g, a->a);
    }
    char name[640];
    run_helper_name(g, g->module, e, name, sizeof name);
    unsigned k = new_tmp(g, type_of(g, e));
    fprintf(g->out, "%s(t%u", name, in_tmp);
    for (size_t i = 0; i < tom_ctx_count(ctx); i++) fprintf(g->out, ", t%u", inj[i]);
    fputs(");\n", g->out);
    return k;
}

/* Nom C de la variable désignée par un nœud IDENT (arguments
 * « out » et détachements « mut » : le code produit travaille alors
 * directement sur l'emplacement de la variable). */
static void ffi_var_name(Gen *g, const TomNode *arg, char *buf, size_t cap) {
    const TomSymbol *s = tom_symbol_of(g->res, arg);
    if (s)
        snprintf(buf, cap, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
    else
        snprintf(buf, cap, "/* identifiant inconnu */ v0");
}

/* 1.3 (FFI-D-02, FFI-D-03, FFI-E-05) : arguments C d'un appel
 * « extern », expansés selon le prototype dérivé de la déclaration.
 * Array[T] : (const T *)données, longueur — le tableau TOM garantit
 * des données contiguës, aucune copie. String : données + longueur
 * en octets. Option[opaque] : pointeur ou NULL. « extern struct » :
 * le pointeur de boîte, tel quel.
 * 1.3 niveau B (§6) : « mut » prête le pointeur non const ; « out »
 * passe l'adresse de la variable (pour Option[opaque], l'adresse du
 * temporaire pointeur préparé par l'appelant — voir call) ; « owned »
 * ne change pas l'argument (l'effet est l'absence de relâche). */
static void emit_extern_call_args(Gen *g, const TomNode *e, const TomNode *decl,
                                  const unsigned *args, const unsigned *holders,
                                  size_t n) {
    for (size_t i = 0; i < n; i++) {
        const TomNode *prm = decl->list.items[i];
        TomType pt = type_of(g, prm);
        if (i) fputs(", ", g->out);
        if (tom_type_kind(pt) == TOM_TYK_FUNC) {
            /* 1.3 niveau C (FFI-G-02) : pointeur du trampoline de la
             * cible (def nommée ou lambda sans capture). */
            const TomNode *arg = e->list.items[i];
            const TomSymbol *as =
                arg->kind == TOM_N_IDENT ? tom_symbol_of(g->res, arg) : NULL;
            char tramp[768], tgt[768];
            cb_names_for(g, arg, as, tramp, sizeof tramp, tgt, sizeof tgt);
            fprintf(g->out, "%s", tramp);
        } else if (prm->ffi_mode == TOM_FFI_OUT) {
            if (tom_type_kind(pt) == TOM_TYK_OPTION) {
                fprintf(g->out, "&t%u", holders[i]);
            } else {
                char vn[192];
                ffi_var_name(g, e->list.items[i], vn, sizeof vn);
                fprintf(g->out, "&%s", vn);
            }
        } else if (tom_type_kind(pt) == TOM_TYK_ARRAY) {
            fprintf(g->out, "(%s%s *)t%u->data, t%u->len",
                    prm->ffi_mode == TOM_FFI_MUT ? "" : "const ",
                    ctype(tom_type_arg(pt, 0)), args[i], args[i]);
        } else if (pt == TOM_TY_STRING) {
            fprintf(g->out, "t%u->data, t%u->len", args[i], args[i]);
        } else if (tom_type_kind(pt) == TOM_TYK_OPTION) {
            fprintf(g->out, "t%u.some ? t%u.value : NULL", args[i], args[i]);
        } else {
            fprintf(g->out, "t%u", args[i]);
        }
    }
}

/* 1.3 niveau B (FFI-F-06) : après un appel « extern », répercute les
 * paramètres « out » de type Option[opaque] : le pointeur écrit par C
 * dans le temporaire devient None (NULL) ou Some(pointeur) dans la
 * variable TOM. Les autres types « out » sont écrits par C
 * directement dans la variable (adresse passée à l'appel). */
/* Validation zlib 1.3 (2026-12-11) : après un appel « extern », la
 * référence portée par chaque temporaire d'argument doit être
 * relâchée par l'appelant — contrairement à un appel de fonction
 * TOM, l'appelé C ne relâche aucun paramètre (il n'a pas de
 * paramètre TOM). Sans cette relâche, chaque argument à compteur
 * (Array, String, boîte d'« extern struct »…) prêté en emprunt ou
 * en « mut » fuyait une référence par appel (constat LSan sur les
 * corpus ffi : boîtes tom_ffi_alloc et tableaux jamais libérés).
 * Exceptions : « owned » (la référence est transférée à C, qui la
 * relâche par tom_ffi_free, FFI-F-04), « out » (argument non
 * évalué) et les callbacks (argument non évalué, FFI-G-02). */
static void emit_extern_arg_releases(Gen *g, const TomNode *e, const TomNode *decl,
                                     const unsigned *args, size_t n) {
    for (size_t i = 0; i < n; i++) {
        const TomNode *prm = decl->list.items[i];
        if (prm->ffi_mode == TOM_FFI_OWNED || prm->ffi_mode == TOM_FFI_OUT) continue;
        TomType pt = type_of(g, prm);
        if (tom_type_kind(pt) == TOM_TYK_FUNC) continue;
        release_tmp(g, type_of(g, e->list.items[i]), args[i]);
    }
}

static void emit_extern_out_writebacks(Gen *g, const TomNode *e, const TomNode *decl,
                                       const unsigned *holders, size_t n) {
    for (size_t i = 0; i < n; i++) {
        const TomNode *prm = decl->list.items[i];
        if (prm->ffi_mode != TOM_FFI_OUT) continue;
        TomType pt = type_of(g, prm);
        if (tom_type_kind(pt) != TOM_TYK_OPTION) continue;
        char vn[192];
        ffi_var_name(g, e->list.items[i], vn, sizeof vn);
        line(g);
        fprintf(g->out, "%s = (%s){ .some = t%u != NULL, .value = t%u };\n", vn,
                ctype(pt), holders[i], holders[i]);
    }
}

static unsigned call(Gen *g, const TomNode *e) {
    const TomNode *callee = e->a;
    const TomModule *smod = NULL;
    const TomSymbol *s = NULL;
    if (callee->kind == TOM_N_MEMBER && callee->parens == 0)
        s = tom_symbol_of_x(g->res, callee, &smod);
    else if (callee->kind == TOM_N_IDENT && callee->parens == 0) {
        s = tom_symbol_of(g->res, callee);
        smod = g->module;
    }
    /* ZÊTA : la forme « run » appelle le helper du site. */
    if (s && s->kind == TOM_SYM_ZETA_RUN) return gen_run_call(g, e);
    if (!s || (s->kind != TOM_SYM_CTOR && s->kind != TOM_SYM_USER_CTOR &&
               s->kind != TOM_SYM_BUILTIN && s->kind != TOM_SYM_FUNC))
        return call_method_or_value(g, e);
    unsigned args[64];
    size_t n = e->list.count < 64 ? e->list.count : 64;
    /* 1.3 niveau B (§6) : préparation des appels « extern » à modes.
     * « mut » sur Array[T] : détachement (copie à l'écriture) du
     * tampon prêté AVANT l'évaluation des arguments — si l'argument
     * est une variable, on détache la variable elle-même (la mutation
     * de C sera visible par elle, et seulement par elle : une autre
     * référence au même tableau garde l'ancien tampon) ; si c'est une
     * expression, on détache le temporaire évalué. « out » : les
     * arguments ne sont pas évalués comme des valeurs (le typage a
     * exigé le nom d'une variable « let mut », FFI-F-07). */
    const bool is_extern = s->kind == TOM_SYM_FUNC && s->decl->kind == TOM_N_EXTERN;
    const TomNode *xdecl = is_extern ? s->decl : NULL;
    unsigned holders[64];
    for (size_t i = 0; i < 64; i++) holders[i] = 0;
    if (is_extern) {
        for (size_t i = 0; i < n; i++) {
            const TomNode *prm = xdecl->list.items[i];
            if (prm->ffi_mode == TOM_FFI_MUT &&
                tom_type_kind(type_of(g, prm)) == TOM_TYK_ARRAY &&
                e->list.items[i]->kind == TOM_N_IDENT) {
                char vn[192];
                ffi_var_name(g, e->list.items[i], vn, sizeof vn);
                line(g);
                fprintf(g->out, "tom_arr_detach(&%s);\n", vn);
            }
        }
    }
    for (size_t i = 0; i < n; i++) {
        if (is_extern && xdecl->list.items[i]->ffi_mode == TOM_FFI_OUT) {
            args[i] = 0;
            continue;
        }
        /* 1.3 niveau C (FFI-G-02) : un argument callback n'est pas
         * évalué comme une fermeture — l'argument C est le pointeur
         * du trampoline (emit_extern_call_args). */
        if (is_extern && tom_type_kind(type_of(g, xdecl->list.items[i])) == TOM_TYK_FUNC) {
            args[i] = 0;
            continue;
        }
        args[i] = expr(g, e->list.items[i]);
    }
    if (is_extern) {
        for (size_t i = 0; i < n; i++) {
            const TomNode *prm = xdecl->list.items[i];
            TomType pt = type_of(g, prm);
            if (prm->ffi_mode == TOM_FFI_MUT && tom_type_kind(pt) == TOM_TYK_ARRAY &&
                e->list.items[i]->kind != TOM_N_IDENT) {
                line(g);
                fprintf(g->out, "tom_arr_detach(&t%u);\n", args[i]);
            }
            if (prm->ffi_mode == TOM_FFI_OUT) {
                char vn[192];
                ffi_var_name(g, e->list.items[i], vn, sizeof vn);
                const TomTypeInfo *info =
                    tom_type_kind(pt) == TOM_TYK_USER ? user_decl_of(g, pt) : NULL;
                if (info && info->is_extern_struct) {
                    /* FFI-F-06 : boîte fraîche allouée avant l'appel
                     * et liée à la variable (l'ancienne valeur est
                     * relâchée) ; C écrit les champs par le pointeur
                     * ou remplace la boîte via « &variable ». */
                    char mn[512];
                    mirror_name(pt, mn, sizeof mn);
                    emit_release_lv(g, pt, vn);
                    line(g);
                    fprintf(g->out, "%s = (%s *)tom_ffi_alloc(sizeof(%s));\n", vn, mn,
                            mn);
                } else if (tom_type_kind(pt) == TOM_TYK_OPTION) {
                    /* Option[opaque] : la variable TOM est une
                     * structure { some, value } ; C attend l'adresse
                     * d'un pointeur nu — temporaire pointeur préparé
                     * ici, répercuté dans la variable après l'appel
                     * (emit_extern_out_writebacks). */
                    holders[i] = new_tmp(g, tom_type_arg(pt, 0));
                    fprintf(g->out, "%s.some ? %s.value : NULL;\n", vn, vn);
                }
            }
        }
    }
    TomType rt = type_of(g, e);
    if (is_extern) {
        /* 0.6 (OD-079) : appel FFI — le symbole C est le nom TOM
         * exact, sans mangling ni préfixe d'unité ; la déclaration
         * « extern » est émise avec les prototypes (emit_extern_decl).
         * Un retour Unit est un appel-instruction (fonction C void),
         * la valeur du temporaire est TOM_UNIT.
         * 1.3 (FFI-D, FFI-E-05) : marshalling des prototypes dérivés —
         * Array/String expansés en (pointeur, longueur) sans copie,
         * Option[opaque] aplati en pointeur (NULL ↔ None) dans les
         * deux sens. */
        if (rt == TOM_TY_UNIT) {
            line(g);
            fprintf(g->out, "%.*s(", (int)s->name_len, s->name);
            emit_extern_call_args(g, e, s->decl, args, holders, n);
            fputs(");\n", g->out);
            emit_extern_out_writebacks(g, e, s->decl, holders, n);
            emit_extern_arg_releases(g, e, s->decl, args, n);
            unsigned ku = new_tmp(g, TOM_TY_UNIT);
            fputs("TOM_UNIT;\n", g->out);
            return ku;
        }
        if (tom_type_kind(rt) == TOM_TYK_OPTION) {
            unsigned kr = new_tmp(g, tom_type_arg(rt, 0));
            fprintf(g->out, "%.*s(", (int)s->name_len, s->name);
            emit_extern_call_args(g, e, s->decl, args, holders, n);
            fputs(");\n", g->out);
            emit_extern_out_writebacks(g, e, s->decl, holders, n);
            emit_extern_arg_releases(g, e, s->decl, args, n);
            unsigned ke = new_tmp(g, rt);
            fprintf(g->out, "(%s){ .some = t%u != NULL, .value = t%u };\n", ctype(rt), kr,
                    kr);
            return ke;
        }
        unsigned ke = new_tmp(g, rt);
        fprintf(g->out, "%.*s(", (int)s->name_len, s->name);
        emit_extern_call_args(g, e, s->decl, args, holders, n);
        fputs(");\n", g->out);
        emit_extern_out_writebacks(g, e, s->decl, holders, n);
        emit_extern_arg_releases(g, e, s->decl, args, n);
        return ke;
    }
    unsigned k = new_tmp(g, rt);
    if (s->kind == TOM_SYM_CTOR) {
        const char *ct = ctype(rt);
        switch (s->ctor) {
        case TOM_C_SOME: fprintf(g->out, "(%s){ .some = true, .value = t%u };\n", ct, args[0]); break;
        case TOM_C_OK: fprintf(g->out, "(%s){ .ok = true, .value = t%u };\n", ct, args[0]); break;
        case TOM_C_ERR: fprintf(g->out, "(%s){ .ok = false, .error = t%u };\n", ct, args[0]); break;
        case TOM_C_NONE: case TOM_C__COUNT: fprintf(g->out, "(%s){ .some = false };\n", ct); break;
        }
        char tb[16];
        snprintf(tb, sizeof tb, "t%u", k);
        emit_retain_lv(g, rt, tb);
        /* La construction a retenu la charge dans le résultat :
         * la référence de l'argument temporaire est libérable. */
        if (n > 0) release_tmp(g, type_of(g, e->list.items[0]), args[0]);
        return k;
    }
    if (s->kind == TOM_SYM_USER_CTOR) {
        const TomNode *d = s->type_decl;
        const char *ct = ctype(rt);
        /* 1.3 (FFI-E-09, FFI-E-11) : construction d'un « extern
         * struct » — boîte fraîche zéro-initialisée par tom_ffi_alloc
         * (compteur à 1, détenu par le résultat), puis affectation
         * des champs dans l'ordre ; un champ imbriqué est copié par
         * valeur depuis la boîte argument. Aucun retain : la
         * référence de l'allocation est celle du résultat. */
        const TomTypeInfo *cinfo = user_decl_of(g, rt);
        if (cinfo && cinfo->is_extern_struct) {
            char mn[512];
            mirror_name(rt, mn, sizeof mn);
            fprintf(g->out, "(%s *)tom_ffi_alloc(sizeof(%s));\n", mn, mn);
            for (size_t i = 0; i < n; i++) {
                const TomNode *f = d->list.items[i];
                TomType ft = type_of(g, e->list.items[i]);
                const TomTypeInfo *fi =
                    tom_type_kind(ft) == TOM_TYK_USER ? user_decl_of(g, ft) : NULL;
                line(g);
                if (fi && fi->is_extern_struct)
                    fprintf(g->out, "t%u->%.*s = *t%u;\n", k, (int)f->name_len, f->name,
                            args[i]);
                else
                    fprintf(g->out, "t%u->%.*s = t%u;\n", k, (int)f->name_len, f->name,
                            args[i]);
            }
            for (size_t i = 0; i < n; i++)
                release_tmp(g, type_of(g, e->list.items[i]), args[i]);
            return k;
        }
        if (d->is_enum) {
            if (n == 0) {
                fprintf(g->out, "(%s){ .tag = %u };\n", ct, (unsigned)s->ctor_index);
            } else {
                fprintf(g->out, "(%s){ .tag = %u, .v%u = { ", ct, (unsigned)s->ctor_index,
                        (unsigned)s->ctor_index);
                for (size_t i = 0; i < n; i++) fprintf(g->out, "%st%u", i ? ", " : "", args[i]);
                fputs(" } };\n", g->out);
            }
        } else {
            fprintf(g->out, "(%s){ ", ct);
            for (size_t i = 0; i < n; i++) {
                const TomNode *f = d->list.items[i];
                fprintf(g->out, "%s.%.*s = t%u", i ? ", " : "", (int)f->name_len, f->name, args[i]);
            }
            fputs(" };\n", g->out);
        }
        char tb[16];
        snprintf(tb, sizeof tb, "t%u", k);
        emit_retain_lv(g, rt, tb);
        /* Idem : les champs ont été retenus dans le résultat. */
        for (size_t i = 0; i < n; i++)
            release_tmp(g, type_of(g, e->list.items[i]), args[i]);
        return k;
    }
    if (s->kind == TOM_SYM_BUILTIN) {
        switch (s->builtin) {
        case TOM_B_TO_STRING: fprintf(g->out, "tom_b_to_string(t%u);\n", args[0]); break;
        case TOM_B_ASSERT:
            fprintf(g->out, "tom_b_assert(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        case TOM_B_STDOUT_WRITE: fprintf(g->out, "tom_b_stdout_write(t%u);\n", args[0]); break;
        case TOM_B_ABS: fprintf(g->out, "tom_b_abs(t%u, %d, %d);\n", args[0], POS(e)); break;
        case TOM_B_SQRT: fprintf(g->out, "sqrt(t%u);\n", args[0]); break;
        case TOM_B_SIN: fprintf(g->out, "sin(t%u);\n", args[0]); break;
        case TOM_B_COS: fprintf(g->out, "cos(t%u);\n", args[0]); break;
        case TOM_B_LOG: fprintf(g->out, "log(t%u);\n", args[0]); break;
        case TOM_B_POW: fprintf(g->out, "pow(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_STDIN_READ_LINE: fputs("tom_b_stdin_read_line();\n", g->out); break;
        case TOM_B_PARSE_INT: fprintf(g->out, "tom_b_parse_int(t%u);\n", args[0]); break;
        case TOM_B_ARG_COUNT: fputs("tom_b_arg_count();\n", g->out); break;
        case TOM_B_ARG: fprintf(g->out, "tom_b_arg(t%u);\n", args[0]); break;
        case TOM_B_RANDOM_INT:
            fprintf(g->out, "tom_b_random_int(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        case TOM_B_MIN: fprintf(g->out, "tom_b_min(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_MAX: fprintf(g->out, "tom_b_max(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_INT_TO_FLOAT: fprintf(g->out, "tom_b_int_to_float(t%u);\n", args[0]); break;
        case TOM_B_FLOAT_TO_INT:
            fprintf(g->out, "tom_b_float_to_int(t%u, %d, %d);\n", args[0], POS(e));
            break;
        case TOM_B_INT_TO_UINT:
            fprintf(g->out, "tom_b_int_to_uint(t%u, %d, %d);\n", args[0], POS(e));
            break;
        case TOM_B_UINT_TO_INT:
            fprintf(g->out, "tom_b_uint_to_int(t%u, %d, %d);\n", args[0], POS(e));
            break;
        case TOM_B_INT_TO_BYTE:
            fprintf(g->out, "tom_b_int_to_byte(t%u, %d, %d);\n", args[0], POS(e));
            break;
        case TOM_B_BYTE_TO_INT: fprintf(g->out, "tom_b_byte_to_int(t%u);\n", args[0]); break;
        /* 1.3 (FFI-E-17) : conversions CString du prélude. */
        case TOM_B_CSTR_TO_STRING: fprintf(g->out, "tom_b_cstr_to_string(t%u);\n", args[0]); break;
        case TOM_B_STR_AS_CSTR: fprintf(g->out, "tom_b_str_as_cstr(t%u);\n", args[0]); break;
        case TOM_B_FLOAT_TO_STRING: fprintf(g->out, "tom_b_float_to_string(t%u);\n", args[0]); break;
        case TOM_B_UINT_TO_STRING: fprintf(g->out, "tom_b_uint_to_string(t%u);\n", args[0]); break;
        case TOM_B_BOOL_TO_STRING: fprintf(g->out, "tom_b_bool_to_string(t%u);\n", args[0]); break;
        case TOM_B_CONCAT: fprintf(g->out, "tom_b_concat(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_BYTE_LEN: fprintf(g->out, "tom_b_byte_len(t%u);\n", args[0]); break;
        case TOM_B_PARSE_FLOAT: fprintf(g->out, "tom_b_parse_float(t%u);\n", args[0]); break;
        case TOM_B_BIT_AND: fprintf(g->out, "tom_b_bit_and(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_BIT_OR: fprintf(g->out, "tom_b_bit_or(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_BIT_XOR: fprintf(g->out, "tom_b_bit_xor(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_BIT_NOT: fprintf(g->out, "tom_b_bit_not(t%u);\n", args[0]); break;
        case TOM_B_SHL:
            fprintf(g->out, "tom_b_shl(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        case TOM_B_SHR:
            fprintf(g->out, "tom_b_shr(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        case TOM_B_ARRAY_NEW: {
            TomType elem = tom_type_arg(rt, 0);
            char rb[256], lb[256];
            if (has_refcount(g, elem)) arr_cb_name(elem, rb, sizeof rb, lb, sizeof lb);
            else { snprintf(rb, sizeof rb, "NULL"); snprintf(lb, sizeof lb, "NULL"); }
            fprintf(g->out, "tom_arr_new(INT64_C(0), sizeof(%s), %s, %s);\n", ctype(elem), rb, lb);
            break;
        }
        case TOM_B_ARRAY_LEN: fprintf(g->out, "tom_arr_len(t%u);\n", args[0]); break;
        case TOM_B_ARRAY_PUSH:
            /* 1.0 : variante avec transfert de propriété — la référence
             * du temporaire argument est consommée (croissance en place
             * si propriétaire unique, copie + libération sinon). Sans
             * elle, chaque ajout fuyait le tableau précédent et la
             * construction d'un tableau était quadratique en mémoire. */
            fprintf(g->out, "tom_arr_push_owned(t%u, &t%u);\n", args[0], args[1]);
            break;
        case TOM_B_READ_FILE: fprintf(g->out, "tom_b_read_file(t%u);\n", args[0]); break;
        case TOM_B_WRITE_FILE:
            fprintf(g->out, "tom_b_write_file(t%u, t%u);\n", args[0], args[1]);
            break;
        case TOM_B_READ_FILE_TEXT: fprintf(g->out, "tom_b_read_file_text(t%u);\n", args[0]); break;
        case TOM_B_WRITE_FILE_TEXT:
            fprintf(g->out, "tom_b_write_file_text(t%u, t%u);\n", args[0], args[1]);
            break;
        case TOM_B_STRING_BYTES: fprintf(g->out, "tom_b_string_bytes(t%u);\n", args[0]); break;
        case TOM_B_STRING_FROM_BYTES:
            fprintf(g->out, "tom_b_string_from_bytes(t%u);\n", args[0]);
            break;
        case TOM_B_BYTE_AT:
            fprintf(g->out, "tom_b_byte_at(t%u, t%u, %d, %d);\n", args[0], args[1], POS(e));
            break;
        case TOM_B_MONOTONIC_NS: fputs("tom_b_monotonic_ns();\n", g->out); break;
        case TOM_B_PATH_EXISTS: fprintf(g->out, "tom_b_path_exists(t%u);\n", args[0]); break;
        case TOM_B_PATH_IS_DIR: fprintf(g->out, "tom_b_path_is_dir(t%u);\n", args[0]); break;
        case TOM_B_LIST_DIR: fprintf(g->out, "tom_b_list_dir(t%u);\n", args[0]); break;
        case TOM_B_CREATE_DIR: fprintf(g->out, "tom_b_create_dir(t%u);\n", args[0]); break;
        case TOM_B_REMOVE_FILE: fprintf(g->out, "tom_b_remove_file(t%u);\n", args[0]); break;
        case TOM_B_REMOVE_DIR: fprintf(g->out, "tom_b_remove_dir(t%u);\n", args[0]); break;
        /* 1.5 ([prelude_1_5], OD-100) : libm direct, comme sqrt/sin. */
        case TOM_B_EXP: fprintf(g->out, "exp(t%u);\n", args[0]); break;
        case TOM_B_TAN: fprintf(g->out, "tan(t%u);\n", args[0]); break;
        case TOM_B_ASIN: fprintf(g->out, "asin(t%u);\n", args[0]); break;
        case TOM_B_ACOS: fprintf(g->out, "acos(t%u);\n", args[0]); break;
        case TOM_B_ATAN: fprintf(g->out, "atan(t%u);\n", args[0]); break;
        case TOM_B_ATAN2: fprintf(g->out, "atan2(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_HYPOT: fprintf(g->out, "hypot(t%u, t%u);\n", args[0], args[1]); break;
        case TOM_B_FLOOR: fprintf(g->out, "floor(t%u);\n", args[0]); break;
        case TOM_B_CEIL: fprintf(g->out, "ceil(t%u);\n", args[0]); break;
        case TOM_B_TRUNC: fprintf(g->out, "trunc(t%u);\n", args[0]); break;
        case TOM_B_ROUND: fprintf(g->out, "round(t%u);\n", args[0]); break;
        case TOM_B_REALTIME_NS: fputs("tom_b_realtime_ns();\n", g->out); break;
        case TOM_B_MAP_OPTION:
        case TOM_B_FLAT_MAP_OPTION:
        case TOM_B_FILTER_OPTION:
        case TOM_B_UNWRAP_OR_OPTION:
        case TOM_B_MAP_RESULT:
        case TOM_B_FLAT_MAP_RESULT:
        case TOM_B_MAP_ERROR_RESULT:
        case TOM_B_UNWRAP_OR_RESULT:
        case TOM_B_MAP_ARRAY:
        case TOM_B_FLAT_MAP_ARRAY:
        case TOM_B_FILTER_ARRAY: {
            /* 0.6 (OD-076) : appel du helper spécialisé émis par
             * emit_op_helpers ; x/y/z sont déduits des types (substitués)
             * des arguments du site d'appel. */
            TomType a0 = type_of(g, e->list.items[0]);
            TomType ft = e->list.count > 1 ? type_of(g, e->list.items[1]) : TOM_TY_ERROR;
            TomType x = tom_type_arg(a0, 0), y = 0, z = 0;
            switch (s->builtin) {
            case TOM_B_MAP_OPTION: y = tom_type_func_ret(ft); break;
            case TOM_B_FLAT_MAP_OPTION: y = tom_type_arg(tom_type_func_ret(ft), 0); break;
            case TOM_B_MAP_RESULT: y = tom_type_func_ret(ft); z = tom_type_arg(a0, 1); break;
            case TOM_B_FLAT_MAP_RESULT:
                y = tom_type_arg(tom_type_func_ret(ft), 0);
                z = tom_type_arg(a0, 1);
                break;
            case TOM_B_MAP_ERROR_RESULT:
                y = tom_type_arg(a0, 1);
                z = tom_type_func_ret(ft);
                break;
            case TOM_B_UNWRAP_OR_RESULT: y = tom_type_arg(a0, 1); break;
            case TOM_B_MAP_ARRAY: y = tom_type_func_ret(ft); break;
            case TOM_B_FLAT_MAP_ARRAY: y = tom_type_arg(tom_type_func_ret(ft), 0); break;
            default: break; /* filter_*, unwrap_or_option : x seul */
            }
            char hn[768];
            op_helper_name(s->builtin, x, y, z, hn, sizeof hn);
            fprintf(g->out, "%s(t%u, t%u);\n", hn, args[0], args[1]);
            break;
        }
        case TOM_B__COUNT: break;
        }
        /* 1.0 : les builtins purs ne retiennent pas leurs arguments
         * (ils rendent des valeurs fraîches) — leurs références de
         * temporaires sont libérées ici. Exceptions : l'argument 0
         * d'array_push, consommé par tom_arr_push_owned, et les
         * helpers d'opérations (charges parfois empruntées). */
        if (!builtin_is_op_helper(s->builtin)) {
            for (size_t i = 0; i < n; i++) {
                if (s->builtin == TOM_B_ARRAY_PUSH && i == 0) continue;
                release_tmp(g, type_of(g, e->list.items[i]), args[i]);
            }
        }
        return k;
    }
    char fname[640];
    call_c_name(g, smod, s->decl, e, fname, sizeof fname);
    fprintf(g->out, "%s(", fname);
    for (size_t i = 0; i < n; i++) fprintf(g->out, "%st%u", i ? ", " : "", args[i]);
    fputs(");\n", g->out);
    return k;
}

/* 1.0 : chaîne de membres enracinée sur une variable locale — lvalue C
 * d'accès direct (« v_x_1.champ.sous_champ »), sans copie temporaire de
 * la structure racine. Voir le cas TOM_N_MEMBER d'expr(). */
/* 1.3 (FFI-E-12, FFI-E-13) : état de désignation d'un chemin membre —
 * vrai si la lvalue construite désigne une valeur POINTEUR (variable
 * « extern struct » ou champ « extern struct » d'un struct TOM), faux
 * si elle désigne une valeur struct (struct TOM, ou champ imbriqué
 * par valeur d'un « extern struct »). Le séparateur d'accès en dépend
 * (« -> » sur un pointeur, « . » sur une valeur) et alterne le long
 * d'une chaîne : boîte -> champ imbriqué (valeur) -> champ scalaire. */
static bool member_lvalue(Gen *g, const TomNode *e, Str *out, bool *ptr_state) {
    if (e->parens != 0) return false;
    if (e->kind == TOM_N_IDENT) {
        const TomSymbol *s = tom_symbol_of(g->res, e);
        if (!s || s->kind == TOM_SYM_RESULT || s->kind == TOM_SYM_FUNC ||
            s->kind == TOM_SYM_BUILTIN || s->kind == TOM_SYM_CTOR ||
            s->kind == TOM_SYM_USER_CTOR)
            return false;
        str_addf(out, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
        const TomTypeInfo *info = user_decl_of(g, type_of(g, e));
        *ptr_state = info && info->is_extern_struct;
        return true;
    }
    if (e->kind == TOM_N_MEMBER) {
        if (!member_lvalue(g, e->a, out, ptr_state)) return false;
        str_addf(out, "%s%.*s", *ptr_state ? "->" : ".", (int)e->name_len, e->name);
        const TomTypeInfo *info = user_decl_of(g, type_of(g, e));
        *ptr_state = info && info->is_extern_struct && !*ptr_state;
        return true;
    }
    return false;
}

static unsigned expr(Gen *g, const TomNode *e) {
    TomType t = type_of(g, e);
    unsigned k;
    switch (e->kind) {
    case TOM_N_INT:
        k = new_tmp(g, t);
        fprintf(g->out, t == TOM_TY_UINT ? "UINT64_C(%llu);\n" : "INT64_C(%llu);\n",
                (unsigned long long)e->token->int_value);
        return k;
    case TOM_N_FLOAT:
        k = new_tmp(g, t);
        fprintf(g->out, "%a;\n", e->token->float_value);
        return k;
    case TOM_N_STRING:
        k = new_tmp(g, t);
        fputs("TOM_STR(", g->out);
        c_string(g->out, e->token->str_value, e->token->str_len);
        fprintf(g->out, ", %zu);\n", e->token->str_len);
        return k;
    case TOM_N_BOOL:
        k = new_tmp(g, t);
        fputs(e->bool_value ? "true;\n" : "false;\n", g->out);
        return k;
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(g->res, e);
        if (s && (s->kind == TOM_SYM_ZETA || s->kind == TOM_SYM_CHAIN ||
                  s->kind == TOM_SYM_ZETA_RUN)) {
            /* ZÊTA : ni zêta, ni chaîne, ni « run » n'ont de valeur
             * d'exécution (résolus statiquement par les helpers) ;
             * avant new_tmp, dont le type C n'existe pas. */
            k = new_tmp(g, TOM_TY_INT);
            fputs("0; /* référence zeta : aucune valeur */\n", g->out);
            return k;
        }
        k = new_tmp(g, t);
        if (s && s->kind == TOM_SYM_RESULT) {
            /* 0.4 : `result` désigne la variable C tom_result, liée à la
             * valeur rendue avant l'évaluation des `ensures`. */
            fputs("tom_result;\n", g->out);
            char tb[16];
            snprintf(tb, sizeof tb, "t%u", k);
            emit_retain_lv(g, t, tb);
            return k;
        }
        if (s && s->kind == TOM_SYM_FUNC) {
            /* 0.5 : référence de fonction nommée = fermeture sur un
             * wrapper sans environnement. */
            char wn[640];
            wrap_func_name(g, g->module, s->decl, wn, sizeof wn);
            fprintf(g->out, "(%s){ .call = &%s, .env = NULL };\n", ctype(t), wn);
            return k;
        }
        if (s && s->kind == TOM_SYM_BUILTIN) {
            char wn[640];
            wrap_builtin_name(s->builtin, wn, sizeof wn);
            fprintf(g->out, "(%s){ .call = &%s, .env = NULL };\n", ctype(t), wn);
            return k;
        }
        if (s && s->kind == TOM_SYM_CTOR) {
            fprintf(g->out, "(%s){ .some = false };\n", ctype(t)); /* None */
        } else if (s && s->kind == TOM_SYM_USER_CTOR) {
            /* Variant nu (sans charge) : le typage interdit les autres
             * constructeurs nus. */
            fprintf(g->out, "(%s){ .tag = %u };\n", ctype(t), (unsigned)s->ctor_index);
        } else if (s) {
            var_name(g, s);
            fputs(";\n", g->out);
            char tb[16];
            snprintf(tb, sizeof tb, "t%u", k);
            emit_retain_lv(g, t, tb);
        } else {
            fputs("0; /* identifiant inconnu */\n", g->out);
        }
        return k;
    }
    case TOM_N_MEMBER: {
        /* 0.5 : référence étrangère « alias.nom » (fonction ou
         * constructeur nu d'une autre unité). */
        const TomModule *fm = NULL;
        const TomSymbol *xs = tom_symbol_of_x(g->res, e, &fm);
        if (xs && xs->kind == TOM_SYM_CHAIN) {
            /* ZÊTA : une chaîne étrangère n'a pas de valeur
             * d'exécution (résolue par les helpers « run »). */
            k = new_tmp(g, TOM_TY_INT);
            fputs("0; /* référence zeta : aucune valeur */\n", g->out);
            return k;
        }
        if (xs && xs->kind == TOM_SYM_FUNC) {
            k = new_tmp(g, t);
            char wn[640];
            wrap_func_name(g, fm, xs->decl, wn, sizeof wn);
            fprintf(g->out, "(%s){ .call = &%s, .env = NULL };\n", ctype(t), wn);
            return k;
        }
        if (xs && xs->kind == TOM_SYM_USER_CTOR) {
            k = new_tmp(g, t);
            fprintf(g->out, "(%s){ .tag = %u };\n", ctype(t), (unsigned)xs->ctor_index);
            return k;
        }
        /* 1.0 : chaîne de membres enracinée sur une variable — accès
         * direct à la lvalue C, sans copie temporaire de la structure
         * racine. La copie retenait TOUS les champs frères, et les
         * temporaires n'étant jamais libérés, chaque lecture « st.pos »
         * épinglait à vie la version courante de « st.toks » : tout
         * programme à état enfilé (lexer, parser…) devenait quadratique
         * en mémoire (mesuré : ~1 Go pour 8 000 jetons). Seule la valeur
         * du champ lu est retenue, comme avant. */
        {
            Str lv;
            str_init(&lv);
            bool ptr_state = false;
            if (member_lvalue(g, e, &lv, &ptr_state)) {
                const TomTypeInfo *ti = user_decl_of(g, t);
                if (ti && ti->is_extern_struct && !ptr_state) {
                    /* 1.3 : champ « extern struct » imbriqué lu comme
                     * valeur — la lvalue désigne les données par
                     * valeur, sans en-tête : on matérialise une boîte
                     * copie (référence propre, FFI-E-10). */
                    char mn[512];
                    mirror_name(t, mn, sizeof mn);
                    k = new_tmp(g, t);
                    fprintf(g->out, "(%s *)tom_ffi_alloc(sizeof(%s));\n", mn, mn);
                    line(g);
                    fprintf(g->out, "*t%u = %s;\n", k, lv.buf);
                    str_free(&lv);
                    return k;
                }
                k = new_tmp(g, t);
                fprintf(g->out, "%s;\n", lv.buf);
                char tb[16];
                snprintf(tb, sizeof tb, "t%u", k);
                emit_retain_lv(g, t, tb);
                str_free(&lv);
                return k;
            }
            str_free(&lv);
        }
        unsigned a = expr(g, e->a);
        {
            const TomTypeInfo *bi = user_decl_of(g, type_of(g, e->a));
            const TomTypeInfo *ti = user_decl_of(g, t);
            if (ti && ti->is_extern_struct && bi && bi->is_extern_struct) {
                /* Base non enracinée (ex. résultat de construction) :
                 * champ imbriqué par valeur — boîte copie, comme
                 * ci-dessus. */
                char mn[512];
                mirror_name(t, mn, sizeof mn);
                k = new_tmp(g, t);
                fprintf(g->out, "(%s *)tom_ffi_alloc(sizeof(%s));\n", mn, mn);
                line(g);
                fprintf(g->out, "*t%u = t%u->%.*s;\n", k, a, (int)e->name_len, e->name);
                release_tmp(g, type_of(g, e->a), a);
                return k;
            }
            k = new_tmp(g, t);
            fprintf(g->out, "t%u%s%.*s;\n", a, bi && bi->is_extern_struct ? "->" : ".",
                    (int)e->name_len, e->name);
        }
        char tb[16];
        snprintf(tb, sizeof tb, "t%u", k);
        emit_retain_lv(g, t, tb);
        /* Le champ lu a été retenu dans le résultat : la référence
         * du temporaire de base est libérable. */
        release_tmp(g, type_of(g, e->a), a);
        return k;
    }
    case TOM_N_INDEX: {
        unsigned a = expr(g, e->a);
        unsigned b = expr(g, e->b);
        TomType elem = t;
        k = new_tmp(g, elem);
        fprintf(g->out, "*(%s *)tom_arr_at(t%u, t%u, %d, %d);\n", ctype(elem), a, b, POS(e));
        char tb[16];
        snprintf(tb, sizeof tb, "t%u", k);
        emit_retain_lv(g, elem, tb);
        /* L'élément lu a été retenu dans le résultat : la référence
         * du temporaire de base est libérable. */
        release_tmp(g, type_of(g, e->a), a);
        return k;
    }
    case TOM_N_LAMBDA: {
        /* 0.5 (OD-071) : construction de la fermeture — environnement
         * alloué (jamais libéré, limite documentée), captures figées
         * par valeur et retenues si elles sont à compteur. */
        const TomCaptureList *cl = &g->res->captures[e->id];
        char lamname[768], envname[768];
        lambda_names(g, g->module, e, g->spec_args, g->nspec_args, lamname, sizeof lamname,
                     envname, sizeof envname);
        unsigned envk = 0;
        if (cl->count > 0) {
            envk = g->tmp++;
            line(g);
            fprintf(g->out, "%s *env%u = malloc(sizeof *env%u);\n", envname, envk, envk);
            for (size_t i = 0; i < cl->count; i++) {
                const TomSymbol *cs = &g->res->syms[cl->syms[i]];
                TomType ct = capture_type(g, cs);
                char val[192];
                if (cs->kind == TOM_SYM_RESULT) snprintf(val, sizeof val, "tom_result");
                else
                    snprintf(val, sizeof val, "v_%.*s_%u", (int)cs->name_len, cs->name,
                             (unsigned)cs->id);
                line(g);
                fprintf(g->out, "env%u->f%zu = %s;\n", envk, i, val);
                char field[64];
                snprintf(field, sizeof field, "env%u->f%zu", envk, i);
                emit_retain_lv(g, ct, field);
            }
        }
        k = new_tmp(g, t);
        if (cl->count > 0)
            fprintf(g->out, "(%s){ .call = &%s, .env = env%u };\n", ctype(t), lamname, envk);
        else
            fprintf(g->out, "(%s){ .call = &%s, .env = NULL };\n", ctype(t), lamname);
        return k;
    }
    case TOM_N_ARRAY_LIT: {
        TomType elem = tom_type_arg(t, 0);
        k = new_tmp(g, t);
        char rb[256], lb[256];
        if (has_refcount(g, elem)) arr_cb_name(elem, rb, sizeof rb, lb, sizeof lb);
        else { snprintf(rb, sizeof rb, "NULL"); snprintf(lb, sizeof lb, "NULL"); }
        fprintf(g->out, "tom_arr_new((int64_t)%zu, sizeof(%s), %s, %s);\n", e->list.count,
                ctype(elem), rb, lb);
        for (size_t i = 0; i < e->list.count; i++) {
            unsigned ei = expr(g, e->list.items[i]);
            line(g);
            fprintf(g->out, "((%s *)t%u->data)[%zu] = t%u;\n", ctype(elem), k, i, ei);
            char lv[320];
            snprintf(lv, sizeof lv, "((%s *)t%u->data)[%zu]", ctype(elem), k, i);
            emit_retain_lv(g, elem, lv);
            /* L'élément a été retenu dans le tableau : son
             * temporaire est libérable. */
            release_tmp(g, elem, ei);
        }
        return k;
    }
    case TOM_N_TRY: {
        unsigned a = expr(g, e->a);
        TomType ot = type_of(g, e->a);
        bool ens = g->cur_fn && fn_has_ensures(g->cur_fn);
        line(g);
        if (tom_type_kind(ot) == TOM_TYK_OPTION) {
            if (ens) {
                /* Retour anticipé par `?` : la valeur propagée devient
                 * `result`, les `ensures` sont vérifiés, puis elle est
                 * propagée (spec/contracts.toml §4.2). */
                fprintf(g->out, "if (!t%u.some) {\n", a);
                g->ind++;
                line(g);
                fprintf(g->out, "tom_result = (%s){ .some = false };\n", ctype(g->ret));
                emit_ensures(g, g->cur_fn);
                line(g);
                fputs("return tom_result;\n", g->out);
                g->ind--;
                line(g);
                fputs("}\n", g->out);
            } else {
                fprintf(g->out, "if (!t%u.some) return (%s){ .some = false };\n", a,
                        ctype(g->ret));
            }
        } else if (ens) {
            fprintf(g->out, "if (!t%u.ok) {\n", a);
            g->ind++;
            line(g);
            fprintf(g->out, "tom_result = (%s){ .ok = false, .error = t%u.error };\n",
                    ctype(g->ret), a);
            emit_ensures(g, g->cur_fn);
            line(g);
            fputs("return tom_result;\n", g->out);
            g->ind--;
            line(g);
            fputs("}\n", g->out);
        } else {
            fprintf(g->out, "if (!t%u.ok) return (%s){ .ok = false, .error = t%u.error };\n", a,
                    ctype(g->ret), a);
        }
        k = new_tmp(g, t);
        fprintf(g->out, "t%u.value;\n", a);
        char tb[16];
        snprintf(tb, sizeof tb, "t%u", k);
        emit_retain_lv(g, t, tb);
        return k;
    }
    case TOM_N_UNARY: {
        if (g->ty->neg_literal[e->id]) {
            uint64_t v = e->a->token->int_value;
            k = new_tmp(g, t);
            if (v == (uint64_t)INT64_MAX + 1u) fputs("INT64_MIN;\n", g->out);
            else fprintf(g->out, "-INT64_C(%llu);\n", (unsigned long long)v);
            return k;
        }
        unsigned a = expr(g, e->a);
        k = new_tmp(g, t);
        if (e->op == TOM_TK_KW_NOT) fprintf(g->out, "!t%u;\n", a);
        else if (t == TOM_TY_FLOAT) fprintf(g->out, "-t%u;\n", a);
        /* PGO (1.2) : moins unaire prouvé -> négation C native. */
        else if (pgo_proven(g, e)) fprintf(g->out, "(-t%u);\n", a);
        else fprintf(g->out, "tom_neg_i64(t%u, %d, %d);\n", a, POS(e));
        return k;
    }
    case TOM_N_ZETA_REF:
        /* ZÊTA : une référence de zêta n'a pas de valeur d'exécution ;
         * elle n'apparaît ici que dans les positions déjà résolues
         * statiquement (le typage interdit tout autre usage). */
        k = new_tmp(g, TOM_TY_INT);
        fputs("0; /* référence zeta : aucune valeur */\n", g->out);
        return k;
    case TOM_N_BINARY: {
        TomTokenKind op = e->op;
        if (op == TOM_TK_CHAIN || op == TOM_TK_CHAINQ) {
            /* ZÊTA : composition hors « run »/« let » (instruction
             * expression) : sans effet, aucune étape n'est exécutée. */
            k = new_tmp(g, TOM_TY_INT);
            fputs("0; /* composition zeta : aucune valeur */\n", g->out);
            return k;
        }
        if (op == TOM_TK_KW_AND || op == TOM_TK_KW_OR) {
            unsigned a = expr(g, e->a);
            k = new_tmp(g, TOM_TY_BOOL);
            fprintf(g->out, "t%u;\n", a);
            line(g);
            fprintf(g->out, "if (%st%u) {\n", op == TOM_TK_KW_AND ? "" : "!", k);
            g->ind++;
            unsigned b = expr(g, e->b);
            line(g);
            fprintf(g->out, "t%u = t%u;\n", k, b);
            g->ind--;
            line(g);
            fputs("}\n", g->out);
            return k;
        }
        unsigned a = expr(g, e->a), b = expr(g, e->b);
        TomType ot = type_of(g, e->a);
        char sa[16], sb[16];
        snprintf(sa, sizeof sa, "t%u", a);
        snprintf(sb, sizeof sb, "t%u", b);
        k = new_tmp(g, t);
        switch (op) {
        case TOM_TK_EQ:
        case TOM_TK_NE:
            if (ot == TOM_TY_STRING)
                fprintf(g->out, "%stom_str_eq(%s, %s);\n", op == TOM_TK_NE ? "!" : "", sa, sb);
            else if (needs_eq_helper(ot)) {
                /* 0.5 (OD-073) : égalité structurelle. */
                fprintf(g->out, "%stom_eq__%s(%s, %s);\n", op == TOM_TK_NE ? "!" : "",
                        tom_type_mangle(ot), sa, sb);
            } else
                fprintf(g->out, "%s %s %s;\n", sa, op == TOM_TK_EQ ? "==" : "!=", sb);
            break;
        case TOM_TK_LT: case TOM_TK_LE: case TOM_TK_GT: case TOM_TK_GE:
            fprintf(g->out, "%s %s %s;\n", sa, tom_token_kind_text(op), sb);
            break;
        default:
            arith(g, t, op, sa, sb, e);
            fputs(";\n", g->out);
            break;
        }
        /* Les opérations (arithmétique, concat, comparaisons) ne
         * retiennent pas leurs opérandes : références libérées. */
        release_tmp(g, ot, a);
        release_tmp(g, type_of(g, e->b), b);
        return k;
    }
    case TOM_N_CALL: return call(g, e);
    default:
        k = new_tmp(g, TOM_TY_INT);
        fputs("0; /* construction non supportée */\n", g->out);
        return k;
    }
}

/* ------------------------------------------------------------------ */
/* Contrats : émission des contrôles (0.4, DR-08)                      */

/* Texte source d'une clause (même règle que le vérificateur : chaque
 * suite de blancs contenant une fin de ligne devient une seule espace). */
static char *clause_text_dup(Gen *g, const TomNode *cl) {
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

/* Caractères échappés pour un littéral de chaîne C, sans les guillemets
 * (même échappement que c_string). */
static void c_escaped(FILE *out, const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '\\' || c == '?') fprintf(out, "\\%c", c);
        else if (c >= 0x20 && c < 0x7F) fputc(c, out);
        else fprintf(out, "\\%03o", c);
    }
}

/* Une clause : évaluée exactement une fois, dans l'ordre du source ; si
 * elle est fausse, TOM-RUN-011 à la position du mot-clé (une erreur levée
 * pendant l'évaluation de la clause garde son propre code). */
static void emit_clause_check(Gen *g, const TomNode *fn, const TomNode *cl) {
    unsigned v = expr(g, cl->a);
    const TomToken *kw = cl->token;
    int kl = kw ? (int)kw->span.line : (int)cl->span.line;
    int kc = kw ? (int)kw->span.column : (int)cl->span.column;
    char *text = clause_text_dup(g, cl);
    line(g);
    fprintf(g->out, "if (!t%u) tom_rt_fail(\"TOM-RUN-011\", %d, %d, \"contrat « %s » violé dans « ",
            v, kl, kc, cl->is_requires ? "requires" : "ensures");
    c_escaped(g->out, fn->name, fn->name_len);
    fputs(" » : %s\", ", g->out);
    c_string(g->out, text, strlen(text));
    fputs(");\n", g->out);
    free(text);
}

static void emit_requires(Gen *g, const TomNode *fn) {
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *n = fn->list2.items[i];
        if (n->kind == TOM_N_CONTRACT && n->is_requires) emit_clause_check(g, fn, n);
    }
}

static void emit_ensures(Gen *g, const TomNode *fn) {
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *n = fn->list2.items[i];
        if (n->kind == TOM_N_CONTRACT && !n->is_requires) emit_clause_check(g, fn, n);
    }
}

/* ------------------------------------------------------------------ */
/* Motifs (match étendu)                                               */

typedef struct {
    const TomNode *pat;
    Str value;   /* expression C de la valeur liée */
    TomType type; /* type substitué de la liaison */
} PatBind;

typedef struct {
    PatBind *items;
    size_t count;
    size_t cap;
} PatBinds;

static void patbinds_push(PatBinds *b, const TomNode *pat, const char *value, TomType type) {
    if (b->count == b->cap) {
        b->cap = b->cap ? b->cap * 2 : 8;
        b->items = realloc(b->items, b->cap * sizeof *b->items);
        if (!b->items) exit(70);
    }
    b->items[b->count].pat = pat;
    str_init(&b->items[b->count].value);
    str_add(&b->items[b->count].value, value);
    b->items[b->count].type = type;
    b->count++;
}

static void patbinds_free(PatBinds *b) {
    for (size_t i = 0; i < b->count; i++) str_free(&b->items[i].value);
    free(b->items);
    b->items = NULL;
    b->count = b->cap = 0;
}

static void cond_add(Str *cond, const char *part) {
    if (cond->len > 0) str_add(cond, " && ");
    str_add(cond, part);
}

/* Condition de correspondance d'un motif pour la valeur désignée par
 * l'expression C scrut (de type scrut_ty, substitué) ; les liaisons
 * rencontrées sont enregistrées dans binds (valeur = sous-expression C).
 * Les sous-expressions sont pures (accès champ/charge), donc répétables. */
static void pat_cond(Gen *g, const TomNode *pat, const char *scrut, TomType scrut_ty, Str *cond,
                     PatBinds *binds) {
    switch (pat->kind) {
    case TOM_N_PAT_BIND: {
        if (!(pat->name_len == 1 && pat->name[0] == '_'))
            patbinds_push(binds, pat, scrut, type_of(g, pat));
        cond_add(cond, "1");
        return;
    }
    case TOM_N_PAT_LIT: {
        Str part;
        str_init(&part);
        const TomToken *tok = pat->token;
        if (!tok) {
            str_addf(&part, "%s == %s", scrut, pat->bool_value ? "true" : "false");
        } else if (tok->kind == TOM_TK_INT) {
            if (scrut_ty == TOM_TY_UINT)
                str_addf(&part, "%s == UINT64_C(%llu)", scrut,
                         (unsigned long long)tok->int_value);
            else
                str_addf(&part, "%s == INT64_C(%llu)", scrut,
                         (unsigned long long)tok->int_value);
        } else if (tok->kind == TOM_TK_FLOAT) {
            str_addf(&part, "%s == %a", scrut, tok->float_value);
        } else if (tok->kind == TOM_TK_STRING) {
            str_addf(&part, "tom_str_eq(%s, TOM_STR(", scrut);
            str_c_string(&part, tok->str_value, tok->str_len);
            str_addf(&part, ", %zu))", tok->str_len);
        } else {
            str_add(&part, "1");
        }
        cond_add(cond, part.buf);
        str_free(&part);
        return;
    }
    case TOM_N_PAT_VARIANT: {
        TomTypeKind sk = tom_type_kind(scrut_ty);
        if (sk == TOM_TYK_OPTION) {
            bool some = pat->name_len == 4 && memcmp(pat->name, "Some", 4) == 0;
            Str part;
            str_init(&part);
            str_addf(&part, "%s%s.some", some ? "" : "!", scrut);
            cond_add(cond, part.buf);
            str_free(&part);
            if (some && pat->list.count > 0) {
                Str sub;
                str_init(&sub);
                str_addf(&sub, "%s.value", scrut);
                pat_cond(g, pat->list.items[0], sub.buf, tom_type_arg(scrut_ty, 0), cond, binds);
                str_free(&sub);
            }
            return;
        }
        if (sk == TOM_TYK_RESULT) {
            bool ok = pat->name_len == 2 && memcmp(pat->name, "Ok", 2) == 0;
            Str part;
            str_init(&part);
            str_addf(&part, "%s%s.ok", ok ? "" : "!", scrut);
            cond_add(cond, part.buf);
            str_free(&part);
            if (pat->list.count > 0) {
                Str sub;
                str_init(&sub);
                str_addf(&sub, "%s.%s", scrut, ok ? "value" : "error");
                pat_cond(g, pat->list.items[0], sub.buf,
                         tom_type_arg(scrut_ty, ok ? 0 : 1), cond, binds);
                str_free(&sub);
            }
            return;
        }
        if (sk == TOM_TYK_USER) {
            const TomTypeInfo *info = user_decl_of(g, scrut_ty);
            if (!info) {
                cond_add(cond, "1");
                return;
            }
            if (info->is_enum) {
                int vindex = -1;
                for (size_t i = 0; i < info->decl->list.count; i++) {
                    const TomNode *v = info->decl->list.items[i];
                    if (v->name_len == pat->name_len &&
                        memcmp(v->name, pat->name, pat->name_len) == 0) {
                        vindex = (int)i;
                        break;
                    }
                }
                if (vindex < 0) {
                    cond_add(cond, "0");
                    return;
                }
                Str part;
                str_init(&part);
                str_addf(&part, "%s.tag == %d", scrut, vindex);
                cond_add(cond, part.buf);
                str_free(&part);
                TomType charges[64];
                size_t n = user_charges(g, scrut_ty, info->decl, vindex, charges, 64);
                for (size_t i = 0; i < pat->list.count && i < n; i++) {
                    Str sub;
                    str_init(&sub);
                    str_addf(&sub, "%s.v%d._%zu", scrut, vindex, i);
                    pat_cond(g, pat->list.items[i], sub.buf, charges[i], cond, binds);
                    str_free(&sub);
                }
                return;
            }
            /* Motif struct : une sous-motif par champ, dans l'ordre. */
            TomType fields[64];
            size_t n = user_charges(g, scrut_ty, info->decl, -1, fields, 64);
            for (size_t i = 0; i < pat->list.count && i < n; i++) {
                Str sub;
                str_init(&sub);
                str_addf(&sub, "%s.%.*s", scrut, (int)info->decl->list.items[i]->name_len,
                         info->decl->list.items[i]->name);
                pat_cond(g, pat->list.items[i], sub.buf, fields[i], cond, binds);
                str_free(&sub);
            }
            return;
        }
        cond_add(cond, "1");
        return;
    }
    default:
        cond_add(cond, "1");
        return;
    }
}

/* ------------------------------------------------------------------ */
/* Génération des instructions                                         */

static void stmts(Gen *g, const TomNodeList *l);

static void open_block(Gen *g) {
    fputs("{\n", g->out);
    g->ind++;
}

static void close_block(Gen *g) {
    g->ind--;
    line(g);
    fputs("}", g->out);
}

/* Chemin d'accès d'une cible d'affectation : racine (variable nommée) et
 * étapes (champ ou indice). La base et les indices sont évalués une seule
 * fois, de gauche à droite, dans des temporaires ; les étapes ne font
 * qu'enregistrer les temporaires d'indice, leur type et leur position. */
typedef struct {
    bool is_index;
    bool arrow;     /* 1.3 : étape MEMBER par pointeur (« -> ») */
    unsigned idx;   /* temporaire de l'indice (étapes INDEX) */
    TomType elem;   /* type de l'élément (étapes INDEX) */
    int line, col;  /* position du nœud INDEX */
    char field[64]; /* nom du champ (étapes MEMBER) */
} PathStep;

typedef struct {
    PathStep items[32];
    size_t count;
    bool cur_ptr;   /* 1.3 : la lvalue partielle désigne un pointeur */
    bool final_ptr; /* 1.3 : la lvalue complète désigne un pointeur */
} Path;

static void target_path(Gen *g, const TomNode *n, Str *root, Path *path) {
    switch (n->kind) {
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(g->res, n);
        str_addf(root, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
        const TomTypeInfo *info = user_decl_of(g, type_of(g, n));
        path->cur_ptr = info && info->is_extern_struct;
        path->final_ptr = path->cur_ptr;
        return;
    }
    case TOM_N_MEMBER:
        target_path(g, n->a, root, path);
        if (path->count >= 32) exit(70);
        path->items[path->count].is_index = false;
        path->items[path->count].arrow = path->cur_ptr;
        snprintf(path->items[path->count].field, 64, "%.*s", (int)n->name_len, n->name);
        path->count++;
        {
            const TomTypeInfo *info = user_decl_of(g, type_of(g, n));
            path->cur_ptr = info && info->is_extern_struct && !path->cur_ptr;
            path->final_ptr = path->cur_ptr;
        }
        return;
    case TOM_N_INDEX: {
        target_path(g, n->a, root, path);
        if (path->count >= 32) exit(70);
        unsigned ix = expr(g, n->b);
        PathStep *st = &path->items[path->count++];
        st->is_index = true;
        st->idx = ix;
        st->elem = type_of(g, n);
        st->line = (int)n->span.line;
        st->col = (int)n->span.column;
        return;
    }
    default:
        str_add(root, "0");
        return;
    }
}

/* 1.0 : reconnaissance du patron accumulateur « place = array_push(place, e) ».
 * same_place compare deux chaînes d'accès (identifiant racine résolu,
 * puis membres) ; array_push_parts décompose un appel au builtin. */
static bool same_place(Gen *g, const TomNode *a, const TomNode *b) {
    if (a->kind != b->kind) return false;
    if (a->kind == TOM_N_IDENT) {
        const TomSymbol *sa = tom_symbol_of(g->res, a);
        const TomSymbol *sb = tom_symbol_of(g->res, b);
        return sa && sa == sb;
    }
    if (a->kind == TOM_N_MEMBER) {
        return a->name_len == b->name_len &&
               memcmp(a->name, b->name, a->name_len) == 0 &&
               same_place(g, a->a, b->a);
    }
    return false;
}

static bool array_push_parts(Gen *g, const TomNode *e, const TomNode **arg0,
                             const TomNode **elem) {
    if (e->kind != TOM_N_CALL || e->list.count != 2) return false;
    const TomNode *callee = e->a;
    const TomSymbol *s = NULL;
    if (callee->kind == TOM_N_MEMBER && callee->parens == 0)
        s = tom_symbol_of_x(g->res, callee, NULL);
    else if (callee->kind == TOM_N_IDENT && callee->parens == 0)
        s = tom_symbol_of(g->res, callee);
    if (!s || s->kind != TOM_SYM_BUILTIN || s->builtin != TOM_B_ARRAY_PUSH)
        return false;
    *arg0 = e->list.items[0];
    *elem = e->list.items[1];
    return true;
}

static void gen_assign(Gen *g, const TomNode *n) {
    Str root;
    str_init(&root);
    Path path = {0};
    target_path(g, n->a, &root, &path);
    TomType tt = type_of(g, n->a);
    /* Détachement et vérification des bornes (tom_arr_at), de l'extérieur
     * vers l'intérieur, avant toute évaluation de la valeur : l'oracle
     * vérifie les bornes avant la valeur, donc TOM-RUN-008 prime sur
     * TOM-RUN-001 quand les deux sont en jeu. */
    Str lv;
    str_init(&lv);
    str_add(&lv, root.buf);
    for (size_t i = 0; i < path.count; i++) {
        PathStep *st = &path.items[i];
        if (st->is_index) {
            line(g);
            fprintf(g->out, "tom_arr_detach(&(%s));\n", lv.buf);
            unsigned pt = g->tmp++;
            line(g);
            fprintf(g->out, "%s *t%u = (%s *)tom_arr_at(%s, t%u, %d, %d);\n",
                    ctype(st->elem), pt, ctype(st->elem), lv.buf, st->idx, st->line, st->col);
            str_free(&lv);
            str_init(&lv);
            str_addf(&lv, "(*t%u)", pt);
        } else {
            str_addf(&lv, "%s%s", st->arrow ? "->" : ".", st->field);
        }
    }
    /* 1.0 : patron accumulateur « place = array_push(place, e) » sur une
     * place sans indexation — émission directe par tom_arr_push_owned
     * sur la place elle-même : la référence consommée est celle de la
     * place (immédiatement réécrite), la croissance est en place quand
     * la place est propriétaire unique, et la copie à l'écriture est
     * préservée sinon. Sans ce cas, l'idiome central des programmes
     * TOM (accumuler dans un tableau) est quadratique en temps et en
     * mémoire, ce qui interdisait l'auto-hébergement à l'échelle. */
    const TomNode *push_arg0 = NULL, *push_elem = NULL;
    bool member_only = true;
    for (size_t i = 0; i < path.count; i++)
        if (path.items[i].is_index) member_only = false;
    if (n->op == TOM_TK_ASSIGN && member_only &&
        array_push_parts(g, n->b, &push_arg0, &push_elem) &&
        same_place(g, n->a, push_arg0)) {
        unsigned ve = expr(g, push_elem);
        line(g);
        fprintf(g->out, "%s = tom_arr_push_owned(%s, &t%u);\n", lv.buf, lv.buf, ve);
    } else if (n->op == TOM_TK_ASSIGN) {
        unsigned v = expr(g, n->b);
        const TomTypeInfo *ti = user_decl_of(g, tt);
        if (ti && ti->is_extern_struct && path.count > 0 && !path.final_ptr) {
            /* 1.3 : affectation à un champ « extern struct » imbriqué
             * (par valeur, sans en-tête) : copie des données de la
             * boîte valeur, aucune référence à relâcher. */
            line(g);
            fprintf(g->out, "%s = *t%u;\n", lv.buf, v);
            release_tmp(g, tt, v);
        } else {
            emit_release_lv(g, tt, lv.buf);
            line(g);
            fprintf(g->out, "%s = t%u;\n", lv.buf, v);
        }
    } else {
        unsigned cur = new_tmp(g, tt);
        fprintf(g->out, "%s;\n", lv.buf);
        unsigned v = expr(g, n->b);
        unsigned r = new_tmp(g, tt);
        char sa[16], sb[16];
        snprintf(sa, sizeof sa, "t%u", cur);
        snprintf(sb, sizeof sb, "t%u", v);
        arith(g, tt, n->op, sa, sb, n);
        fputs(";\n", g->out);
        emit_release_lv(g, tt, lv.buf);
        line(g);
        fprintf(g->out, "%s = t%u;\n", lv.buf, r);
    }
    str_free(&root);
    str_free(&lv);
}

static void gen_if(Gen *g, const TomNode *n, size_t i) {
    const TomNode *br = n->list.items[i];
    unsigned c = expr(g, br->a);
    line(g);
    fprintf(g->out, "if (t%u) ", c);
    open_block(g);
    scope_push(g);
    stmts(g, &br->list);
    scope_pop(g);
    close_block(g);
    if (i + 1 < n->list.count) {
        fputs(" else ", g->out);
        open_block(g);
        gen_if(g, n, i + 1);
        close_block(g);
    } else if (n->has_else) {
        fputs(" else ", g->out);
        open_block(g);
        scope_push(g);
        stmts(g, &n->list2);
        scope_pop(g);
        close_block(g);
    }
    fputc('\n', g->out);
}

static void gen_match(Gen *g, const TomNode *n) {
    unsigned sv = expr(g, n->a);
    TomType scrut = type_of(g, n->a);
    ctemp_push(g, sv, scrut);
    char svname[16];
    snprintf(svname, sizeof svname, "t%u", sv);
    for (size_t i = 0; i < n->list.count; i++) {
        const TomNode *arm = n->list.items[i];
        Str cond;
        str_init(&cond);
        PatBinds binds = {0};
        pat_cond(g, arm->b, svname, scrut, &cond, &binds);
        if (i == 0) line(g);
        else fputs(" else ", g->out);
        fprintf(g->out, "if (%s) ", cond.buf);
        open_block(g);
        scope_push(g);
        for (size_t j = 0; j < binds.count; j++) {
            const TomSymbol *s = tom_symbol_of(g->res, binds.items[j].pat);
            line(g);
            fprintf(g->out, "%s ", ctype(binds.items[j].type));
            var_name(g, s);
            fputs(";\n", g->out);
            scope_register(g, s, binds.items[j].type);
            line(g);
            var_name(g, s);
            fprintf(g->out, " = %s;\n", binds.items[j].value.buf);
            char vn[192];
            snprintf(vn, sizeof vn, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
            emit_retain_lv(g, binds.items[j].type, vn);
            /* Une liaison de motif peut ne pas être lue dans le corps :
             * le (void) évite -Wunused-but-set-variable du C strict. */
            line(g);
            fprintf(g->out, "(void)%s;\n", vn);
        }
        stmts(g, &arm->list);
        scope_pop(g);
        close_block(g);
        str_free(&cond);
        patbinds_free(&binds);
    }
    /* Le scrutateur a été consommé par les bras (les liaisons ont
     * retenu leurs charges) : sa référence est libérée ici sur le
     * chemin normal, et par release_all_live_ct sur un retour anticipé
     * dans un bras. */
    release_tmp(g, scrut, sv);
    ctemp_pop(g);
    fputc('\n', g->out);
}

static void stmt(Gen *g, const TomNode *n) {
    line(g);
    fprintf(g->out, "/* %u:%u */\n", (unsigned)n->span.line, (unsigned)n->span.column);
    switch (n->kind) {
    case TOM_N_LET: {
        /* ZÊTA : une liaison de chaîne n'a aucune valeur d'exécution —
         * elle est résolue statiquement par les helpers « run ». */
        if (tom_type_kind(type_of(g, n)) == TOM_TYK_ZETA) break;
        unsigned v = expr(g, n->b);
        TomType t = type_of(g, n);
        const TomSymbol *s = tom_symbol_of(g->res, n);
        line(g);
        fprintf(g->out, "%s ", ctype(t));
        var_name(g, s);
        fprintf(g->out, " = t%u;\n", v);
        scope_register(g, s, t);
        break;
    }
    case TOM_N_ASSIGN:
        gen_assign(g, n);
        break;
    case TOM_N_RETURN: {
        bool has_ens = g->cur_fn && fn_has_ensures(g->cur_fn);
        if (n->a) {
            unsigned v = expr(g, n->a);
            if (has_ens) {
                /* `result` est lié à la valeur rendue, puis les `ensures`
                 * sont vérifiés avant de rendre (spec/contracts.toml §4.2). */
                line(g);
                fprintf(g->out, "tom_result = t%u;\n", v);
                emit_ensures(g, g->cur_fn);
            }
            release_all_live_ct(g);
            line(g);
            if (has_ens) fputs("return tom_result;\n", g->out);
            else fprintf(g->out, "return t%u;\n", v);
        } else {
            if (has_ens) {
                /* `result` n'est lié que si les `ensures` le mentionnent. */
                if (fn_ensures_use_result(g, g->cur_fn)) {
                    line(g);
                    fputs("tom_result = TOM_UNIT;\n", g->out);
                }
                emit_ensures(g, g->cur_fn);
            }
            release_all_live_ct(g);
            line(g);
            fputs("return TOM_UNIT;\n", g->out);
        }
        break;
    }
    case TOM_N_BREAK:
        line(g);
        fputs("break;\n", g->out);
        break;
    case TOM_N_CONTINUE:
        line(g);
        fputs("continue;\n", g->out);
        break;
    case TOM_N_EXPR_STMT: {
        unsigned v = expr(g, n->a);
        line(g);
        fprintf(g->out, "(void)t%u;\n", v);
        /* Le résultat est abandonné : sa référence est libérée
         * (les appels rendant une valeur fraîche ne fuitent plus). */
        release_tmp(g, type_of(g, n->a), v);
        break;
    }
    case TOM_N_UNSAFE: {
        /* 0.6 (OD-079) : bloc transparent — portée C propre, les
         * variables déclarées dedans sont libérées en sortie. */
        line(g);
        open_block(g);
        scope_push(g);
        stmts(g, &n->list);
        scope_pop(g);
        close_block(g);
        fputc('\n', g->out);
        break;
    }
    case TOM_N_IF: gen_if(g, n, 0); break;
    case TOM_N_MATCH: gen_match(g, n); break;
    case TOM_N_WHILE: {
        line(g);
        fputs("for (;;) ", g->out);
        open_block(g);
        scope_push(g);
        unsigned c = expr(g, n->a);
        line(g);
        fprintf(g->out, "if (!t%u) break;\n", c);
        stmts(g, &n->list);
        scope_pop(g);
        close_block(g);
        fputc('\n', g->out);
        break;
    }
    case TOM_N_FOR: {
        TomType arr_ty = type_of(g, n->a);
        TomType elem = type_of(g, n);
        unsigned arr = expr(g, n->a);
        const TomSymbol *vsym = tom_symbol_of(g->res, n);
        line(g);
        fputs("{\n", g->out);
        g->ind++;
        unsigned cap = new_tmp(g, arr_ty);
        fprintf(g->out, "t%u;\n", arr);
        ctemp_push(g, cap, arr_ty);
        unsigned cnt = new_tmp(g, TOM_TY_INT);
        fprintf(g->out, "tom_arr_len(t%u);\n", cap);
        unsigned idx = new_tmp(g, TOM_TY_INT);
        fputs("INT64_C(0);\n", g->out);
        line(g);
        fprintf(g->out, "for (; t%u < t%u; t%u++) ", idx, cnt, idx);
        open_block(g);
        scope_push(g);
        line(g);
        fprintf(g->out, "%s ", ctype(elem));
        var_name(g, vsym);
        fprintf(g->out, " = ((%s *)t%u->data)[t%u];\n", ctype(elem), cap, idx);
        scope_register(g, vsym, elem);
        char vn[192];
        snprintf(vn, sizeof vn, "v_%.*s_%u", (int)vsym->name_len, vsym->name, (unsigned)vsym->id);
        emit_retain_lv(g, elem, vn);
        scope_push(g);
        stmts(g, &n->list);
        scope_pop(g);
        scope_pop(g);
        close_block(g);
        fputc('\n', g->out);
        line(g);
        fprintf(g->out, "tom_arr_release(t%u);\n", cap);
        ctemp_pop(g);
        g->ind--;
        line(g);
        fputs("}\n", g->out);
        break;
    }
    default: break;
    }
}

static void stmts(Gen *g, const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++) {
        /* Les clauses sont émises par emit_requires / emit_ensures, pas
         * comme des instructions du corps. */
        if (l->items[i]->kind == TOM_N_CONTRACT) continue;
        stmt(g, l->items[i]);
    }
}

/* ------------------------------------------------------------------ */
/* Fonctions                                                           */

/* 0.6 (OD-079) : type C d'une signature extern — Unit devient void
 * en retour ; un paramètre Unit (admis par la grammaire des types
 * FFI, sans usage pratique) est émis comme tom_unit, le type unité
 * du runtime embarqué. Les autres types FFI coïncident avec ctype. */
static const char *ffi_ctype(TomType t, bool is_ret) {
    if (t == TOM_TY_UNIT) return is_ret ? "void" : "tom_unit";
    return ctype(t);
}

/* 1.3 (FFI-D) : type C d'un retour « extern » — Option[opaque] vaut
 * le pointeur de l'opaque (NULL ↔ None, FFI-E-05). */
static const char *ffi_ret_ctype(TomType t) {
    if (tom_type_kind(t) == TOM_TYK_OPTION) return ctype(tom_type_arg(t, 0));
    return ffi_ctype(t, true);
}

/* 1.3 (FFI-D) : émet le ou les types C dérivés d'un paramètre
 * « extern » : Array[T] et String contribuent deux paramètres
 * (pointeur const + longueur) ; Option[opaque] vaut le pointeur ;
 * un « extern struct » passe par pointeur (ctype le donne déjà).
 * 1.3 niveau B (FFI-F-02 à FFI-F-06, matrice §6.5) : le mode ajuste
 * le prototype — emprunt lecture : pointeur « const » (Array, String
 * et, désormais, « extern struct » : « const Nom * ») ; « mut » :
 * pointeur non const ; « owned » : prototype inchangé (l'effet est
 * au site d'appel : pas de relâche de la boîte) ; « out » : un niveau
 * de pointeur de plus (scalaire « T * », opaque « Nom * » soit « T ** »
 * au niveau ABI, Option[opaque] « Nom * », « extern struct »
 * « Nom ** »). */
static void emit_extern_param_ctype(Gen *g, TomType t, int mode) {
    if (tom_type_kind(t) == TOM_TYK_FUNC) {
        /* 1.3 niveau C (FFI-G-01) : callback — pointeur de fonction C
         * « R (*)(P, …) » selon les correspondances du §3 (Unit en
         * retour devient « void » par ffi_ctype). */
        fprintf(g->out, "%s (*)( ", ffi_ctype(tom_type_func_ret(t), true));
        size_t np = tom_type_nparams(t);
        if (np == 0) fputs("void", g->out);
        for (size_t i = 0; i < np; i++)
            fprintf(g->out, "%s%s", i ? ", " : "", ffi_ctype(tom_type_arg(t, (int)i), false));
        fputs(" )", g->out);
        return;
    }
    if (mode == TOM_FFI_OUT) {
        if (tom_type_kind(t) == TOM_TYK_OPTION) {
            fprintf(g->out, "%s *", ctype(tom_type_arg(t, 0)));
            return;
        }
        fprintf(g->out, "%s *", ffi_ctype(t, false));
        return;
    }
    if (tom_type_kind(t) == TOM_TYK_ARRAY) {
        fprintf(g->out, "%s%s *, int64_t", mode == TOM_FFI_MUT ? "" : "const ",
                ctype(tom_type_arg(t, 0)));
        return;
    }
    if (t == TOM_TY_STRING) {
        fputs(mode == TOM_FFI_MUT ? "char *, int64_t" : "const char *, int64_t",
              g->out);
        return;
    }
    if (tom_type_kind(t) == TOM_TYK_OPTION) {
        fputs(ctype(tom_type_arg(t, 0)), g->out);
        return;
    }
    if (mode == TOM_FFI_BORROW) {
        const TomTypeInfo *info =
            tom_type_kind(t) == TOM_TYK_USER ? user_decl_of(g, t) : NULL;
        if (info && info->is_extern_struct) {
            fprintf(g->out, "const %s", ffi_ctype(t, false));
            return;
        }
    }
    fputs(ffi_ctype(t, false), g->out);
}

/* Déclaration C d'une fonction externe : « extern <ret> <nom TOM
 * exact>(<params>); » — aucun corps n'est émis. */
static void emit_extern_decl(Gen *g, const TomNode *f) {
    fprintf(g->out, "extern %s %.*s(", ffi_ret_ctype(g->ty->fn_ret[f->id]),
            (int)f->name_len, f->name);
    if (f->list.count == 0) fputs("void", g->out);
    for (size_t i = 0; i < f->list.count; i++) {
        const TomNode *prm = f->list.items[i];
        if (i) fputs(", ", g->out);
        emit_extern_param_ctype(g, type_of(g, prm), prm->ffi_mode);
    }
    fputs(");\n", g->out);
}

/* ------------------------------------------------------------------ */
/* 1.3 niveau C : trampolines de callbacks, adaptateurs d'entrée,    */
/* enveloppes d'export (FFI-G-02, FFI-G-06)                          */

/* Signature C d'un trampoline de callback : types FFI du §3 (Unit en
 * retour devient « void »), paramètres nommés a0, a1, … */
static void cb_ffi_signature(Gen *g, TomType fnty, const char *name) {
    fprintf(g->out, "static %s %s(", ffi_ctype(tom_type_func_ret(fnty), true), name);
    size_t np = tom_type_nparams(fnty);
    if (np == 0) fputs("void", g->out);
    for (size_t i = 0; i < np; i++)
        fprintf(g->out, "%s%s a%zu", i ? ", " : "",
                ffi_ctype(tom_type_arg(fnty, (int)i), false), i);
    fputc(')', g->out);
}

/* Définition d'un trampoline : appelle la cible — la « def » interne
 * directement, la lambda interne avec un environnement NULL (sans
 * capture, vérifié par TOM-TYPE-033). */
static void emit_cb_def(Gen *g, size_t i) {
    gen_use_unit(g, (TomModule *)g->cbs[i].mod);
    TomType fnty = g->cbs[i].fnty;
    TomType rt = tom_type_func_ret(fnty);
    size_t np = tom_type_nparams(fnty);
    fprintf(g->out, "\n/* trampoline de callback (FFI-G-02) */\n");
    cb_ffi_signature(g, fnty, g->cbs[i].tramp);
    fputc(' ', g->out);
    open_block(g);
    line(g);
    if (rt != TOM_TY_UNIT) fputs("return ", g->out);
    fprintf(g->out, "%s(", g->cbs[i].target);
    bool first = true;
    if (g->cbs[i].is_lambda) {
        fputs("NULL", g->out);
        first = false;
    }
    for (size_t j = 0; j < np; j++) fprintf(g->out, "%sa%zu", first ? "" : ", ", j), first = false;
    fputs(");\n", g->out);
    close_block(g);
    fputc('\n', g->out);
}

/* Signature interne (types TOM) de l'adaptateur d'entrée d'un
 * callback C reçu par un export : c'est la signature d'appel des
 * fermetures TOM — « R (void *env, P…) » — où env est le pointeur de
 * fonction C lui-même. */
static void cbin_signature(Gen *g, TomType fnty, const char *name) {
    fprintf(g->out, "static %s %s(void *env", ctype(tom_type_func_ret(fnty)), name);
    size_t np = tom_type_nparams(fnty);
    for (size_t i = 0; i < np; i++)
        fprintf(g->out, ", %s a%zu", ctype(tom_type_arg(fnty, (int)i)), i);
    fputc(')', g->out);
}

static void emit_cbin_def(Gen *g, TomType fnty) {
    char name[768];
    cbin_name(fnty, name, sizeof name);
    TomType rt = tom_type_func_ret(fnty);
    size_t np = tom_type_nparams(fnty);
    fprintf(g->out, "\n/* adaptateur d'entrée de callback C (FFI-G-06) */\n");
    cbin_signature(g, fnty, name);
    fputc(' ', g->out);
    open_block(g);
    line(g);
    if (rt != TOM_TY_UNIT) fputs("return ", g->out);
    fprintf(g->out, "((%s (*)( ", ffi_ctype(rt, true));
    if (np == 0) fputs("void", g->out);
    for (size_t i = 0; i < np; i++)
        fprintf(g->out, "%s%s", i ? ", " : "", ffi_ctype(tom_type_arg(fnty, (int)i), false));
    fprintf(g->out, " ))env)(");
    for (size_t i = 0; i < np; i++) fprintf(g->out, "%sa%zu", i ? ", " : "", i);
    fputs(");\n", g->out);
    if (rt == TOM_TY_UNIT) {
        line(g);
        fputs("return TOM_UNIT;\n", g->out);
    }
    close_block(g);
    fputc('\n', g->out);
}

/* Paramètre C nommé « p<i> » d'une enveloppe d'export : prototype
 * dérivé (§4, modes §6) comme emit_extern_param_ctype, avec les noms
 * (« p<i> » et « p<i>_len » pour les expansions). */
static void emit_export_param_decl(Gen *g, const TomNode *prm, size_t idx) {
    TomType t = type_of(g, prm);
    int mode = prm->ffi_mode;
    if (tom_type_kind(t) == TOM_TYK_FUNC) {
        TomType frt = tom_type_func_ret(t);
        fprintf(g->out, "%s (*p%zu)( ", ffi_ctype(frt, true), idx);
        size_t np = tom_type_nparams(t);
        if (np == 0) fputs("void", g->out);
        for (size_t i = 0; i < np; i++)
            fprintf(g->out, "%s%s", i ? ", " : "",
                    ffi_ctype(tom_type_arg(t, (int)i), false));
        fputs(" )", g->out);
        return;
    }
    if (mode == TOM_FFI_OUT) {
        if (tom_type_kind(t) == TOM_TYK_OPTION)
            fprintf(g->out, "%s *p%zu", ctype(tom_type_arg(t, 0)), idx);
        else
            fprintf(g->out, "%s *p%zu", ffi_ctype(t, false), idx);
        return;
    }
    if (tom_type_kind(t) == TOM_TYK_ARRAY) {
        fprintf(g->out, "%s%s *p%zu, int64_t p%zu_len", mode == TOM_FFI_MUT ? "" : "const ",
                ctype(tom_type_arg(t, 0)), idx, idx);
        return;
    }
    if (t == TOM_TY_STRING) {
        fprintf(g->out, "%schar *p%zu, int64_t p%zu_len", mode == TOM_FFI_MUT ? "" : "const ",
                idx, idx);
        return;
    }
    if (mode == TOM_FFI_BORROW) {
        const TomTypeInfo *info =
            tom_type_kind(t) == TOM_TYK_USER ? user_decl_of(g, t) : NULL;
        if (info && info->is_extern_struct) {
            fprintf(g->out, "const %s p%zu", ffi_ctype(t, false), idx);
            return;
        }
    }
    fprintf(g->out, "%s p%zu", ffi_ctype(t, false), idx);
}

/* Enveloppe C d'un « export def » (FFI-G-06) : fonction non statique
 * de nom EXACTEMENT le nom TOM, au prototype dérivé de la signature.
 * Elle convertit les arguments C en valeurs TOM (Array/String :
 * copie dans une allocation TOM fraîche par tom_ffi_arr_from /
 * tom_ffi_str_from ; « extern struct » emprunté : retenue équilibrant
 * la libération du paramètre par l'appelé ; Option[opaque] : pointeur
 * ou NULL ; callback : fermeture sur l'adaptateur d'entrée, env =
 * pointeur C), appelle la fonction interne, répercute les modes
 * « mut » (recopie des octets) et « out » (valeur finale du
 * paramètre), et convertit le retour (Option[opaque] : pointeur ou
 * NULL ; Unit : void). */
static void emit_export_wrapper(Gen *g, const TomModule *mod, const TomNode *f) {
    gen_use_unit(g, (TomModule *)mod);
    g->cur_fn = f;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
    TomType rt = g->ty->fn_ret[f->id];
    g->ret = rt;
    char iname[640];
    unit_func_name(g, mod, f, NULL, 0, iname, sizeof iname);
    fprintf(g->out, "\n/* export def %.*s — enveloppe C (FFI-G-06) */\n", (int)f->name_len,
            f->name);
    fprintf(g->out, "%s %.*s(", ffi_ret_ctype(rt), (int)f->name_len, f->name);
    if (f->list.count == 0) fputs("void", g->out);
    for (size_t i = 0; i < f->list.count; i++) {
        if (i) fputs(", ", g->out);
        emit_export_param_decl(g, f->list.items[i], i);
    }
    fputc(')', g->out);
    fputc(' ', g->out);
    open_block(g);
    char args[64][64];
    /* Conversions d'entrée, dans l'ordre des paramètres. */
    for (size_t i = 0; i < f->list.count; i++) {
        const TomNode *prm = f->list.items[i];
        TomType t = type_of(g, prm);
        int mode = prm->ffi_mode;
        snprintf(args[i], sizeof args[i], "p%zu", i);
        if (tom_type_kind(t) == TOM_TYK_FUNC) {
            char cn[768];
            cbin_name(t, cn, sizeof cn);
            line(g);
            fprintf(g->out, "%s v%zu = { .call = &%s, .env = (void *)p%zu };\n", ctype(t),
                    i, cn, i);
            snprintf(args[i], sizeof args[i], "v%zu", i);
        } else if (mode == TOM_FFI_OUT) {
            line(g);
            if (tom_type_kind(t) == TOM_TYK_OPTION) {
                fprintf(g->out, "%s v%zu = { .some = *p%zu != NULL, .value = *p%zu };\n",
                        ctype(t), i, i, i);
            } else {
                fprintf(g->out, "%s v%zu = *p%zu;\n", ctype(t), i, i);
                const TomTypeInfo *info =
                    tom_type_kind(t) == TOM_TYK_USER ? user_decl_of(g, t) : NULL;
                if (info && info->is_extern_struct) {
                    char mn[512];
                    mirror_name(t, mn, sizeof mn);
                    line(g);
                    fprintf(g->out,
                            "if (!v%zu) v%zu = (%s *)tom_ffi_alloc(sizeof(%s));\n", i, i,
                            mn, mn);
                    line(g);
                    fprintf(g->out, "tom_ffi_retain(v%zu);\n", i);
                }
            }
            snprintf(args[i], sizeof args[i], "v%zu", i);
        } else if (tom_type_kind(t) == TOM_TYK_ARRAY) {
            line(g);
            fprintf(g->out, "tom_arr v%zu = tom_ffi_arr_from(p%zu, p%zu_len, "
                            "(int64_t)sizeof(%s));\n",
                    i, i, i, ctype(tom_type_arg(t, 0)));
            if (mode == TOM_FFI_MUT) {
                line(g);
                fprintf(g->out, "tom_arr_retain(v%zu);\n", i);
            }
            snprintf(args[i], sizeof args[i], "v%zu", i);
        } else if (t == TOM_TY_STRING) {
            line(g);
            fprintf(g->out, "tom_str v%zu = tom_ffi_str_from(p%zu, p%zu_len);\n", i, i, i);
            if (mode == TOM_FFI_MUT) {
                line(g);
                fprintf(g->out, "tom_str_retain(v%zu);\n", i);
            }
            snprintf(args[i], sizeof args[i], "v%zu", i);
        } else if (tom_type_kind(t) == TOM_TYK_OPTION) {
            line(g);
            fprintf(g->out, "%s v%zu = { .some = p%zu != NULL, .value = p%zu };\n",
                    ctype(t), i, i, i);
            snprintf(args[i], sizeof args[i], "v%zu", i);
        } else {
            const TomTypeInfo *info =
                tom_type_kind(t) == TOM_TYK_USER ? user_decl_of(g, t) : NULL;
            if (info && info->is_extern_struct && mode != TOM_FFI_OWNED) {
                /* Emprunt (lecture ou mut) : la retenue équilibre la
                 * libération du paramètre par la fonction interne ;
                 * en « owned », la référence de C est transférée. */
                line(g);
                fprintf(g->out, "tom_ffi_retain(p%zu);\n", i);
                snprintf(args[i], sizeof args[i], "(%s)p%zu", ctype(t), i);
            }
        }
    }
    /* Appel de la fonction interne. */
    line(g);
    if (rt != TOM_TY_UNIT) fprintf(g->out, "%s tom_r = ", ctype(rt));
    fprintf(g->out, "%s(", iname);
    for (size_t i = 0; i < f->list.count; i++)
        fprintf(g->out, "%s%s", i ? ", " : "", args[i]);
    fputs(");\n", g->out);
    /* Répercussions « mut » / « out », dans l'ordre des paramètres. */
    for (size_t i = 0; i < f->list.count; i++) {
        const TomNode *prm = f->list.items[i];
        TomType t = type_of(g, prm);
        int mode = prm->ffi_mode;
        if (mode == TOM_FFI_OUT) {
            line(g);
            if (tom_type_kind(t) == TOM_TYK_OPTION)
                fprintf(g->out, "*p%zu = v%zu.some ? v%zu.value : NULL;\n", i, i, i);
            else
                fprintf(g->out, "*p%zu = v%zu;\n", i, i);
        } else if (mode == TOM_FFI_MUT && tom_type_kind(t) == TOM_TYK_ARRAY) {
            line(g);
            fprintf(g->out, "memcpy(p%zu, v%zu->data, (size_t)p%zu_len * sizeof(%s));\n",
                    i, i, i, ctype(tom_type_arg(t, 0)));
            line(g);
            fprintf(g->out, "tom_arr_release(v%zu);\n", i);
        } else if (mode == TOM_FFI_MUT && t == TOM_TY_STRING) {
            line(g);
            fprintf(g->out, "memcpy(p%zu, v%zu->data, (size_t)p%zu_len);\n", i, i, i);
            line(g);
            fprintf(g->out, "tom_str_release(v%zu);\n", i);
        }
    }
    if (rt != TOM_TY_UNIT) {
        line(g);
        if (tom_type_kind(rt) == TOM_TYK_OPTION)
            fputs("return tom_r.some ? tom_r.value : NULL;\n", g->out);
        else
            fputs("return tom_r;\n", g->out);
    }
    close_block(g);
    fputc('\n', g->out);
    g->cur_fn = NULL;
}

static void signature(Gen *g, const TomNode *f, const char *name) {
    fprintf(g->out, "static %s %s(", ctype(g->ret), name);
    if (f->list.count == 0) fputs("void", g->out);
    for (size_t i = 0; i < f->list.count; i++) {
        const TomNode *p = f->list.items[i];
        fprintf(g->out, "%s%s ", i ? ", " : "", ctype(type_of(g, p)));
        var_name(g, tom_symbol_of(g->res, p));
    }
    fputc(')', g->out);
}

static void emit_function(Gen *g, const TomNode *f, const TomType *args, size_t nargs,
                          const char *name, const char *source_name) {
    g->cur_fn = f;
    g->cur_tparams = fn_tparams(g, f);
    g->spec_args = args;
    g->nspec_args = nargs;
    g->tmp = 0;
    g->ret = subst_type(g->ty->fn_ret[f->id], args, nargs);
    g->nscopes = 0;
    g->nctemps = 0;
    fprintf(g->out, "\n/* def %.*s — %s:%u */\n", (int)f->name_len, f->name, source_name,
            (unsigned)f->span.line);
    signature(g, f, name);
    fputc(' ', g->out);
    open_block(g);
    scope_push(g);
    for (size_t i = 0; i < f->list.count; i++) {
        const TomNode *p = f->list.items[i];
        scope_register(g, tom_symbol_of(g->res, p), type_of(g, p));
    }
    /* 0.4 : `result` est une variable C par activation (une par fonction,
     * dans la portée C de la fonction) ; les `requires` sont vérifiés à
     * l'entrée, avant le corps. */
    bool has_ens = fn_has_ensures(f);
    if (has_ens) {
        line(g);
        fprintf(g->out, "%s tom_result;\n", ctype(g->ret));
    }
    if (fn_has_requires(f)) emit_requires(g, f);
    stmts(g, &f->list2);
    if (g->ret == TOM_TY_UNIT && has_ens) {
        /* Fin implicite Unit : `result` est Unit, les `ensures` sont
         * vérifiés avant de rendre (avant la libération des paramètres).
         * `result` n'est lié que si les `ensures` le mentionnent. */
        if (fn_ensures_use_result(g, f)) {
            line(g);
            fputs("tom_result = TOM_UNIT;\n", g->out);
        }
        emit_ensures(g, f);
    }
    scope_pop(g);
    line(g);
    if (g->ret == TOM_TY_UNIT) fputs("return TOM_UNIT;\n", g->out);
    else fprintf(g->out, "tom_rt_unreachable(%d, %d);\n", POS(f));
    close_block(g);
    fputc('\n', g->out);
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
}

/* ------------------------------------------------------------------ */
/* ZÊTA : fonctions des zêtas et helpers d'exécution                   */

/* Ressource de contexte déclarée par la zêta « f » sous ce nom. */
static const TomNode *zeta_ctx_node(const TomNode *f, const char *name, uint32_t len) {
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

/* Signature C d'une zêta : le paramètre d'entrée, puis les ressources
 * de son contexte dans l'ordre de la signature internée (triée par
 * nom) — l'ordre d'appel des helpers suit la même signature. */
static void zeta_signature(Gen *g, const TomNode *f, const char *name) {
    fprintf(g->out, "static %s %s(", ctype(g->ret), name);
    const TomNode *p = f->list.count ? f->list.items[0] : NULL;
    if (p) {
        fprintf(g->out, "%s ", ctype(type_of(g, p)));
        var_name(g, tom_symbol_of(g->res, p));
    } else {
        fputs("void", g->out);
    }
    TomCtxId ctx = tom_type_zeta_ctx(g->ty->zeta_type[f->id]);
    for (size_t i = 0; i < tom_ctx_count(ctx); i++) {
        uint32_t nl = 0;
        const char *nm = tom_ctx_name(ctx, i, &nl);
        const TomNode *rn = zeta_ctx_node(f, nm, nl);
        fprintf(g->out, ", %s ", ctype(tom_ctx_type(ctx, i)));
        if (rn) var_name(g, tom_symbol_of(g->res, rn));
        else fprintf(g->out, "tom_zr%zu", i);
    }
    fputc(')', g->out);
}

/* Émission du corps d'une zêta : comme une fonction (contrats
 * compris), avec le paramètre et les ressources en portée. */
static void emit_zeta_function(Gen *g, const TomNode *f, const char *name,
                               const char *source_name) {
    g->cur_fn = f;
    g->cur_tparams = &f->list3;
    g->spec_args = NULL;
    g->nspec_args = 0;
    g->tmp = 0;
    g->ret = g->ty->fn_ret[f->id];
    g->nscopes = 0;
    g->nctemps = 0;
    fprintf(g->out, "\n/* zeta %.*s — %s:%u */\n", (int)f->name_len, f->name,
            source_name, (unsigned)f->span.line);
    zeta_signature(g, f, name);
    fputc(' ', g->out);
    open_block(g);
    scope_push(g);
    if (f->list.count) {
        const TomNode *p = f->list.items[0];
        scope_register(g, tom_symbol_of(g->res, p), type_of(g, p));
    }
    TomCtxId ctx = tom_type_zeta_ctx(g->ty->zeta_type[f->id]);
    for (size_t i = 0; i < tom_ctx_count(ctx); i++) {
        uint32_t nl = 0;
        const char *nm = tom_ctx_name(ctx, i, &nl);
        const TomNode *rn = zeta_ctx_node(f, nm, nl);
        if (rn) scope_register(g, tom_symbol_of(g->res, rn), type_of(g, rn));
    }
    bool has_ens = fn_has_ensures(f);
    if (has_ens) {
        line(g);
        fprintf(g->out, "%s tom_result;\n", ctype(g->ret));
    }
    if (fn_has_requires(f)) emit_requires(g, f);
    stmts(g, &f->list2);
    if (g->ret == TOM_TY_UNIT && has_ens) {
        if (fn_ensures_use_result(g, f)) {
            line(g);
            fputs("tom_result = TOM_UNIT;\n", g->out);
        }
        emit_ensures(g, f);
    }
    scope_pop(g);
    line(g);
    if (g->ret == TOM_TY_UNIT) fputs("return TOM_UNIT;\n", g->out);
    else fprintf(g->out, "tom_rt_unreachable(%d, %d);\n", POS(f));
    close_block(g);
    fputc('\n', g->out);
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
}

/* Prototype ou définition du helper d'un site « run » (definition :
 * émet aussi le corps). Le helper reçoit l'entrée puis les ressources
 * du contexte fusionné de la chaîne, dans l'ordre trié. */
static void emit_run_helper(Gen *g, size_t ri, bool prototype_only) {
    const TomNode *call = g->runsites[ri].call;
    const TomModule *m = g->runsites[ri].mod;
    gen_use_unit(g, (TomModule *)m);
    TomType ct = type_of(g, call->list.items[0]);
    TomType in = tom_type_arg(ct, 0), out = tom_type_arg(ct, 1);
    TomCtxId ctx = tom_type_zeta_ctx(ct);
    char name[640];
    run_helper_name(g, m, call, name, sizeof name);
    fprintf(g->out, "static %s %s(%s tom_zin", ctype(out), name, ctype(in));
    for (size_t i = 0; i < tom_ctx_count(ctx); i++)
        fprintf(g->out, ", %s tom_zc%zu", ctype(tom_ctx_type(ctx, i)), i);
    fputc(')', g->out);
    if (prototype_only) {
        fputs(";\n", g->out);
        return;
    }
    g->tmp = 0;
    g->nztmps = 0;
    g->zeta_ctx = ctx;
    g->ret = out;
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
    g->nscopes = 0;
    g->nctemps = 0;
    fputc(' ', g->out);
    open_block(g);
    unsigned res = zeta_steps(g, call->list.items[0], "tom_zin", in, (unsigned)-1);
    /* Libération des temporaires restants (côtés gauches de « >>? »,
     * notamment), puis des paramètres du helper — le résultat est
     * transféré à l'appelant. */
    for (size_t i = g->nztmps; i-- > 0;) {
        if (g->ztmps[i].done || g->ztmps[i].tmp == res) continue;
        release_tmp(g, g->ztmps[i].type, g->ztmps[i].tmp);
        g->ztmps[i].done = true;
    }
    emit_release_lv(g, in, "tom_zin");
    for (size_t i = 0; i < tom_ctx_count(ctx); i++) {
        char cb[32];
        snprintf(cb, sizeof cb, "tom_zc%zu", i);
        emit_release_lv(g, tom_ctx_type(ctx, i), cb);
    }
    line(g);
    fprintf(g->out, "return t%u;\n", res);
    close_block(g);
    fputc('\n', g->out);
}

/* ------------------------------------------------------------------ */
/* 0.5 : environnements de lambdas, lambdas, wrappers                  */

static void emit_env_typedef(Gen *g, size_t li) {
    const TomModule *save_mod = g->module;
    const TomNode *save_fn = g->cur_fn;
    const TomNodeList *save_tp = g->cur_tparams;
    const TomType *save_args = g->spec_args;
    size_t save_nargs = g->nspec_args;
    TomType save_ret = g->ret;
    gen_use_unit(g, g->lspecs[li].mod);
    const TomNode *lambda = g->lspecs[li].lambda;
    g->cur_fn = g->lspecs[li].enclosing;
    g->cur_tparams = g->lspecs[li].enclosing ? fn_tparams(g, g->lspecs[li].enclosing) : NULL;
    g->spec_args = g->lspecs[li].args;
    g->nspec_args = g->lspecs[li].nargs;
    if (g->lspecs[li].enclosing)
        g->ret = subst_type(g->ty->fn_ret[g->lspecs[li].enclosing->id], g->spec_args,
                            g->nspec_args);
    const TomCaptureList *cl = &g->res->captures[lambda->id];
    if (cl->count > 0) {
        char lamname[768], envname[768];
        lambda_names(g, g->module, lambda, g->spec_args, g->nspec_args, lamname,
                     sizeof lamname, envname, sizeof envname);
        fprintf(g->out, "typedef struct { ");
        for (size_t i = 0; i < cl->count; i++) {
            const TomSymbol *cs = &g->res->syms[cl->syms[i]];
            fprintf(g->out, "%s f%zu; ", ctype(capture_type(g, cs)), i);
        }
        fprintf(g->out, "} %s;\n", envname);
    }
    if (save_mod) gen_use_unit(g, save_mod);
    g->cur_fn = save_fn;
    g->cur_tparams = save_tp;
    g->spec_args = save_args;
    g->nspec_args = save_nargs;
    g->ret = save_ret;
}

static void lambda_signature(Gen *g, const TomNode *lambda, TomType fnty, const char *name) {
    fprintf(g->out, "static %s %s(void *env_", ctype(tom_type_func_ret(fnty)), name);
    for (size_t i = 0; i < lambda->list.count; i++) {
        const TomNode *p = lambda->list.items[i];
        fprintf(g->out, ", %s ", ctype(type_of(g, p)));
        var_name(g, tom_symbol_of(g->res, p));
    }
    fputc(')', g->out);
}

static void emit_lambda_function(Gen *g, size_t li) {
    gen_use_unit(g, g->lspecs[li].mod);
    const TomNode *lambda = g->lspecs[li].lambda;
    const TomNode *enclosing = g->lspecs[li].enclosing;
    g->cur_fn = NULL; /* pas de contrats de la fonction englobante ici */
    g->cur_tparams = enclosing ? fn_tparams(g, enclosing) : NULL;
    g->spec_args = g->lspecs[li].args;
    g->nspec_args = g->lspecs[li].nargs;
    g->tmp = 0;
    g->nscopes = 0;
    g->nctemps = 0;
    TomType fnty = type_of(g, lambda);
    g->ret = tom_type_func_ret(fnty);
    char lamname[768], envname[768];
    lambda_names(g, g->module, lambda, g->spec_args, g->nspec_args, lamname, sizeof lamname,
                 envname, sizeof envname);
    fprintf(g->out, "\n/* lambda — %s:%u */\n", g->module->path, (unsigned)lambda->span.line);
    lambda_signature(g, lambda, fnty, lamname);
    fputc(' ', g->out);
    open_block(g);
    const TomCaptureList *cl = &g->res->captures[lambda->id];
    if (cl->count > 0) {
        line(g);
        fprintf(g->out, "%s *env = env_;\n", envname);
        for (size_t i = 0; i < cl->count; i++) {
            const TomSymbol *cs = &g->res->syms[cl->syms[i]];
            line(g);
            fprintf(g->out, "%s ", ctype(capture_type(g, cs)));
            var_name(g, cs);
            fprintf(g->out, " = env->f%zu;\n", i);
        }
    } else {
        line(g);
        fputs("(void)env_;\n", g->out);
    }
    unsigned r = expr(g, lambda->a);
    line(g);
    fprintf(g->out, "return t%u;\n", r);
    close_block(g);
    fputc('\n', g->out);
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
}

/* Expression d'appel d'un builtin non générique sur les arguments
 * a0/a1 (wrappers de fermeture). Renvoie false pour assert (qui est
 * une instruction et rend Unit). */
static bool builtin_expr(TomBuiltinId b, Str *out) {
    switch (b) {
    case TOM_B_TO_STRING: str_add(out, "tom_b_to_string(a0)"); return true;
    case TOM_B_STDOUT_WRITE: str_add(out, "tom_b_stdout_write(a0)"); return true;
    case TOM_B_ABS: str_add(out, "tom_b_abs(a0, 0, 0)"); return true;
    case TOM_B_SQRT: str_add(out, "sqrt(a0)"); return true;
    case TOM_B_SIN: str_add(out, "sin(a0)"); return true;
    case TOM_B_COS: str_add(out, "cos(a0)"); return true;
    case TOM_B_LOG: str_add(out, "log(a0)"); return true;
    case TOM_B_POW: str_add(out, "pow(a0, a1)"); return true;
    case TOM_B_STDIN_READ_LINE: str_add(out, "tom_b_stdin_read_line()"); return true;
    case TOM_B_PARSE_INT: str_add(out, "tom_b_parse_int(a0)"); return true;
    case TOM_B_ARG_COUNT: str_add(out, "tom_b_arg_count()"); return true;
    case TOM_B_ARG: str_add(out, "tom_b_arg(a0)"); return true;
    case TOM_B_RANDOM_INT: str_add(out, "tom_b_random_int(a0, a1, 0, 0)"); return true;
    case TOM_B_MIN: str_add(out, "tom_b_min(a0, a1)"); return true;
    case TOM_B_MAX: str_add(out, "tom_b_max(a0, a1)"); return true;
    case TOM_B_INT_TO_FLOAT: str_add(out, "tom_b_int_to_float(a0)"); return true;
    case TOM_B_FLOAT_TO_INT: str_add(out, "tom_b_float_to_int(a0, 0, 0)"); return true;
    case TOM_B_INT_TO_UINT: str_add(out, "tom_b_int_to_uint(a0, 0, 0)"); return true;
    case TOM_B_UINT_TO_INT: str_add(out, "tom_b_uint_to_int(a0, 0, 0)"); return true;
    case TOM_B_INT_TO_BYTE: str_add(out, "tom_b_int_to_byte(a0, 0, 0)"); return true;
    case TOM_B_BYTE_TO_INT: str_add(out, "tom_b_byte_to_int(a0)"); return true;
    case TOM_B_CSTR_TO_STRING: str_add(out, "tom_b_cstr_to_string(a0)"); return true;
    case TOM_B_STR_AS_CSTR: str_add(out, "tom_b_str_as_cstr(a0)"); return true;
    case TOM_B_FLOAT_TO_STRING: str_add(out, "tom_b_float_to_string(a0)"); return true;
    case TOM_B_UINT_TO_STRING: str_add(out, "tom_b_uint_to_string(a0)"); return true;
    case TOM_B_BOOL_TO_STRING: str_add(out, "tom_b_bool_to_string(a0)"); return true;
    case TOM_B_CONCAT: str_add(out, "tom_b_concat(a0, a1)"); return true;
    case TOM_B_BYTE_LEN: str_add(out, "tom_b_byte_len(a0)"); return true;
    case TOM_B_PARSE_FLOAT: str_add(out, "tom_b_parse_float(a0)"); return true;
    case TOM_B_BIT_AND: str_add(out, "tom_b_bit_and(a0, a1)"); return true;
    case TOM_B_BIT_OR: str_add(out, "tom_b_bit_or(a0, a1)"); return true;
    case TOM_B_BIT_XOR: str_add(out, "tom_b_bit_xor(a0, a1)"); return true;
    case TOM_B_BIT_NOT: str_add(out, "tom_b_bit_not(a0)"); return true;
    case TOM_B_SHL: str_add(out, "tom_b_shl(a0, a1, 0, 0)"); return true;
    case TOM_B_SHR: str_add(out, "tom_b_shr(a0, a1, 0, 0)"); return true;
    case TOM_B_READ_FILE: str_add(out, "tom_b_read_file(a0)"); return true;
    case TOM_B_WRITE_FILE: str_add(out, "tom_b_write_file(a0, a1)"); return true;
    case TOM_B_READ_FILE_TEXT: str_add(out, "tom_b_read_file_text(a0)"); return true;
    case TOM_B_WRITE_FILE_TEXT: str_add(out, "tom_b_write_file_text(a0, a1)"); return true;
    case TOM_B_STRING_BYTES: str_add(out, "tom_b_string_bytes(a0)"); return true;
    case TOM_B_STRING_FROM_BYTES: str_add(out, "tom_b_string_from_bytes(a0)"); return true;
    case TOM_B_BYTE_AT: str_add(out, "tom_b_byte_at(a0, a1, 0, 0)"); return true;
    case TOM_B_MONOTONIC_NS: str_add(out, "tom_b_monotonic_ns()"); return true;
    case TOM_B_PATH_EXISTS: str_add(out, "tom_b_path_exists(a0)"); return true;
    case TOM_B_PATH_IS_DIR: str_add(out, "tom_b_path_is_dir(a0)"); return true;
    case TOM_B_LIST_DIR: str_add(out, "tom_b_list_dir(a0)"); return true;
    case TOM_B_CREATE_DIR: str_add(out, "tom_b_create_dir(a0)"); return true;
    case TOM_B_REMOVE_FILE: str_add(out, "tom_b_remove_file(a0)"); return true;
    case TOM_B_REMOVE_DIR: str_add(out, "tom_b_remove_dir(a0)"); return true;
    case TOM_B_EXP: str_add(out, "exp(a0)"); return true;
    case TOM_B_TAN: str_add(out, "tan(a0)"); return true;
    case TOM_B_ASIN: str_add(out, "asin(a0)"); return true;
    case TOM_B_ACOS: str_add(out, "acos(a0)"); return true;
    case TOM_B_ATAN: str_add(out, "atan(a0)"); return true;
    case TOM_B_ATAN2: str_add(out, "atan2(a0, a1)"); return true;
    case TOM_B_HYPOT: str_add(out, "hypot(a0, a1)"); return true;
    case TOM_B_FLOOR: str_add(out, "floor(a0)"); return true;
    case TOM_B_CEIL: str_add(out, "ceil(a0)"); return true;
    case TOM_B_TRUNC: str_add(out, "trunc(a0)"); return true;
    case TOM_B_ROUND: str_add(out, "round(a0)"); return true;
    case TOM_B_REALTIME_NS: str_add(out, "tom_b_realtime_ns()"); return true;
    default: return false;
    }
}

static void wrapper_signature(Gen *g, size_t fi, char *name, size_t cap) {
    if (g->fnrefs[fi].builtin >= 0) {
        const TomBuiltin *b = tom_builtin((TomBuiltinId)g->fnrefs[fi].builtin);
        wrap_builtin_name((TomBuiltinId)g->fnrefs[fi].builtin, name, cap);
        fprintf(g->out, "static %s %s(void *env", ctype(b->ret), name);
        for (int i = 0; i < b->nparams; i++)
            fprintf(g->out, ", %s a%d", ctype(b->params[i]), i);
        fputc(')', g->out);
        return;
    }
    const TomNode *f = g->fnrefs[fi].fn;
    wrap_func_name(g, g->fnrefs[fi].mod, f, name, cap);
    const TomTypes *ft = g->fnrefs[fi].mod ? g->fnrefs[fi].mod->types : g->ty;
    fprintf(g->out, "static %s %s(void *env", ctype(ft->fn_ret[f->id]), name);
    for (size_t i = 0; i < f->list.count; i++)
        fprintf(g->out, ", %s a%zu", ctype(ft->node_type[f->list.items[i]->id]), i);
    fputc(')', g->out);
}

static void emit_wrapper(Gen *g, size_t fi) {
    char name[640];
    if (g->fnrefs[fi].builtin >= 0)
        wrap_builtin_name((TomBuiltinId)g->fnrefs[fi].builtin, name, sizeof name);
    else
        wrap_func_name(g, g->fnrefs[fi].mod, g->fnrefs[fi].fn, name, sizeof name);
    fprintf(g->out, "\n/* fermeture de %s */\n", name);
    wrapper_signature(g, fi, name, sizeof name);
    fputc(' ', g->out);
    open_block(g);
    line(g);
    fputs("(void)env;\n", g->out);
    if (g->fnrefs[fi].builtin >= 0) {
        TomBuiltinId b = (TomBuiltinId)g->fnrefs[fi].builtin;
        const TomBuiltin *bi = tom_builtin(b);
        Str call;
        str_init(&call);
        if (builtin_expr(b, &call)) {
            line(g);
            if (bi->ret == TOM_TY_UNIT) fprintf(g->out, "%s;\n", call.buf);
            else fprintf(g->out, "return %s;\n", call.buf);
        } else {
            line(g);
            fputs("tom_b_assert(a0, a1, 0, 0);\n", g->out);
        }
        str_free(&call);
        if (bi->ret == TOM_TY_UNIT) {
            line(g);
            fputs("return TOM_UNIT;\n", g->out);
        }
    } else {
        const TomNode *f = g->fnrefs[fi].fn;
        const TomTypes *ft = g->fnrefs[fi].mod ? g->fnrefs[fi].mod->types : g->ty;
        char fname[640];
        unit_func_name(g, g->fnrefs[fi].mod, f, NULL, 0, fname, sizeof fname);
        line(g);
        if (ft->fn_ret[f->id] != TOM_TY_UNIT) fputs("return ", g->out);
        fprintf(g->out, "%s(", fname);
        for (size_t i = 0; i < f->list.count; i++)
            fprintf(g->out, "%sa%zu", i ? ", " : "", i);
        fputs(");\n", g->out);
        if (ft->fn_ret[f->id] == TOM_TY_UNIT) {
            line(g);
            fputs("return TOM_UNIT;\n", g->out);
        }
    }
    close_block(g);
    fputc('\n', g->out);
}

/* ------------------------------------------------------------------ */
/* Émission d'un programme entier                                     */

static void gen_init(Gen *g, FILE *out, const TomProgram *prog) {
    memset(g, 0, sizeof *g);
    g->out = out;
    g->prog = prog;
}

static void gen_emit_all(Gen *g, const char *runtime_src, const TomModule *entry,
                         const char *entry_source_name) {
    ffi_gen_ctx = g; /* 1.3 : contexte pour ctype() (opaques, extern struct) */
    collect(g);
    collect_op_specs(g);
    fputs("/* Produit par tomc 0.5 (backend C11). Ne pas modifier : régénérer depuis ", g->out);
    fputs("le source TOM. */\n", g->out);
    fputs(runtime_src, g->out);
    fputs("\n/* ---- types du programme ---- */\n", g->out);
    emit_types(g);
    for (size_t i = 0; i < g->nlspecs; i++) emit_env_typedef(g, i);
    fputs("\n/* ---- retain/release ---- */\n", g->out);
    emit_helpers(g);
    fputs("\n/* ---- égalité structurelle ---- */\n", g->out);
    emit_eq_helpers(g);
    fputs("\n/* ---- opérations fonctionnelles ---- */\n", g->out);
    emit_op_helpers(g);
    fputs("\n/* ---- programme ---- */\n\n", g->out);
    size_t nunits = g->prog ? g->prog->nmodules : 1;
    /* Prototypes : fonctions de toutes les unités, spécialisations,
     * lambdas et wrappers. */
    for (size_t u = 0; u < nunits; u++) {
        const TomModule *m = g->prog ? g->prog->modules[u] : g->module;
        gen_use_unit(g, (TomModule *)m);
        const TomNodeList *fns = &g->ast->root->list;
        for (size_t i = 0; i < fns->count; i++) {
            const TomNode *f = fns->items[i];
            if (f->kind == TOM_N_EXTERN) {
                /* 0.6 (OD-079) : déclaration C de l'extern, symbole
                 * verbatim, dans la section des prototypes. */
                g->cur_fn = f;
                g->cur_tparams = NULL;
                g->ret = g->ty->fn_ret[f->id];
                emit_extern_decl(g, f);
            }
            if (f->kind == TOM_N_FUNC && f->list3.count == 0) {
                g->cur_fn = f;
                g->cur_tparams = fn_tparams(g, f);
                g->ret = g->ty->fn_ret[f->id];
                char name[640];
                unit_func_name(g, m, f, NULL, 0, name, sizeof name);
                signature(g, f, name);
                fputs(";\n", g->out);
            }
            if (f->kind == TOM_N_ZETA_DECL) {
                /* ZÊTA : prototype de la fonction de la zêta. */
                g->cur_fn = f;
                g->cur_tparams = &f->list3;
                g->ret = g->ty->fn_ret[f->id];
                char name[640];
                unit_func_name(g, m, f, NULL, 0, name, sizeof name);
                zeta_signature(g, f, name);
                fputs(";\n", g->out);
            }
            if (f->kind == TOM_N_IMPL && f->list3.count == 0) {
                for (size_t j = 0; j < f->list.count; j++) {
                    const TomNode *f2 = f->list.items[j];
                    g->cur_fn = f2;
                    g->cur_tparams = fn_tparams(g, f2);
                    g->ret = g->ty->fn_ret[f2->id];
                    char name[640];
                    unit_func_name(g, m, f2, NULL, 0, name, sizeof name);
                    signature(g, f2, name);
                    fputs(";\n", g->out);
                }
            }
        }
    }
    for (size_t i = 0; i < g->nspecs; i++) {
        const TomNode *f = g->specs[i].fn;
        gen_use_unit(g, (TomModule *)g->specs[i].mod);
        g->cur_fn = f;
        g->cur_tparams = fn_tparams(g, f);
        g->spec_args = g->specs[i].args;
        g->nspec_args = g->specs[i].nargs;
        g->ret = subst_type(g->ty->fn_ret[f->id], g->specs[i].args, g->specs[i].nargs);
        char name[640];
        unit_func_name(g, g->specs[i].mod, f, g->specs[i].args, g->specs[i].nargs, name,
                       sizeof name);
        signature(g, f, name);
        fputs(";\n", g->out);
    }
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
    for (size_t i = 0; i < g->nlspecs; i++) {
        gen_use_unit(g, (TomModule *)g->lspecs[i].mod);
        const TomNode *lambda = g->lspecs[i].lambda;
        g->cur_fn = g->lspecs[i].enclosing;
        g->cur_tparams =
            g->lspecs[i].enclosing ? fn_tparams(g, g->lspecs[i].enclosing) : NULL;
        g->spec_args = g->lspecs[i].args;
        g->nspec_args = g->lspecs[i].nargs;
        TomType fnty = type_of(g, lambda);
        char lamname[768], envname[768];
        lambda_names(g, g->module, lambda, g->spec_args, g->nspec_args, lamname,
                     sizeof lamname, envname, sizeof envname);
        lambda_signature(g, lambda, fnty, lamname);
        fputs(";\n", g->out);
    }
    g->cur_fn = NULL;
    g->cur_tparams = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
    /* 1.3 niveau C : prototypes des trampolines de callbacks et des
     * adaptateurs d'entrée. */
    for (size_t i = 0; i < g->ncbs; i++) {
        gen_use_unit(g, (TomModule *)g->cbs[i].mod);
        cb_ffi_signature(g, g->cbs[i].fnty, g->cbs[i].tramp);
        fputs(";\n", g->out);
    }
    for (size_t i = 0; i < g->ncbins; i++) {
        char name[768];
        cbin_name(g->cbins[i], name, sizeof name);
        cbin_signature(g, g->cbins[i], name);
        fputs(";\n", g->out);
    }
    for (size_t i = 0; i < g->nfnrefs; i++) {
        char name[640];
        wrapper_signature(g, i, name, sizeof name);
        fputs(";\n", g->out);
    }
    /* ZÊTA : prototypes puis définitions des helpers « run ». */
    for (size_t i = 0; i < g->nrunsites; i++) emit_run_helper(g, i, true);
    for (size_t i = 0; i < g->nrunsites; i++) emit_run_helper(g, i, false);
    /* Définitions. */
    for (size_t u = 0; u < nunits; u++) {
        const TomModule *m = g->prog ? g->prog->modules[u] : g->module;
        gen_use_unit(g, (TomModule *)m);
        const TomNodeList *fns = &g->ast->root->list;
        for (size_t i = 0; i < fns->count; i++) {
            const TomNode *f = fns->items[i];
            if (f->kind == TOM_N_FUNC && f->list3.count == 0) {
                char name[640];
                unit_func_name(g, m, f, NULL, 0, name, sizeof name);
                emit_function(g, f, NULL, 0, name, m->path);
            }
            if (f->kind == TOM_N_ZETA_DECL) {
                char name[640];
                unit_func_name(g, m, f, NULL, 0, name, sizeof name);
                emit_zeta_function(g, f, name, m->path);
            }
            if (f->kind == TOM_N_IMPL && f->list3.count == 0) {
                for (size_t j = 0; j < f->list.count; j++) {
                    char name[640];
                    unit_func_name(g, m, f->list.items[j], NULL, 0, name, sizeof name);
                    emit_function(g, f->list.items[j], NULL, 0, name, m->path);
                }
            }
        }
    }
    for (size_t i = 0; i < g->nspecs; i++) {
        const TomNode *f = g->specs[i].fn;
        gen_use_unit(g, (TomModule *)g->specs[i].mod);
        char name[640];
        unit_func_name(g, g->specs[i].mod, f, g->specs[i].args, g->specs[i].nargs, name,
                       sizeof name);
        emit_function(g, f, g->specs[i].args, g->specs[i].nargs, name,
                      g->specs[i].mod->path);
    }
    for (size_t i = 0; i < g->nlspecs; i++) emit_lambda_function(g, i);
    for (size_t i = 0; i < g->nfnrefs; i++) emit_wrapper(g, i);
    /* 1.3 niveau C : définitions des trampolines et adaptateurs. */
    for (size_t i = 0; i < g->ncbs; i++) emit_cb_def(g, i);
    for (size_t i = 0; i < g->ncbins; i++) emit_cbin_def(g, g->cbins[i]);
    /* 1.3 niveau C (FFI-G-06) : enveloppes des « export def » du
     * module principal (seul module où le typage les admet). */
    {
        const TomNodeList *decls = &entry->ast.root->list;
        for (size_t i = 0; i < decls->count; i++) {
            const TomNode *f = decls->items[i];
            if (f->kind == TOM_N_FUNC && f->is_export)
                emit_export_wrapper(g, entry, f);
        }
    }
    /* Point d'entrée C — absent en mode --shared (FFI-G-11 : la
     * bibliothèque n'a pas de « main », même si le module principal
     * en définit un, qui reste une fonction interne). */
    if (!g->shared) {
        gen_use_unit(g, (TomModule *)entry);
        fputs("\nint main(int argc, char **argv) {\n    tom_rt_init(argc, argv, ", g->out);
        c_string(g->out, entry_source_name, strlen(entry_source_name));
        fputs(");\n", g->out);
        fprintf(g->out,
                "    int64_t r = tom_f_main();\n    return tom_rt_exit_code(r, %d, %d);\n}\n",
                POS(entry->res.main_fn));
    }
    free(g->specs);
    free(g->lspecs);
    free(g->fnrefs);
    free(g->cbs);
    free(g->cbins);
    free(g->opspecs);
    free(g->type_emitted);
    free(g->runsites);
}

void tom_codegen_program(FILE *out, const TomProgram *prog, const char *runtime_src,
                         bool zeta_trace, bool pgo, bool shared) {
    Gen g;
    gen_init(&g, out, prog);
    g.zeta_trace = zeta_trace;
    g.pgo = pgo;
    g.shared = shared;
    gen_emit_all(&g, runtime_src, prog->entry, prog->entry->path);
}

void tom_codegen_c11(FILE *out, const TomAst *ast, const TomResolution *res,
                     const TomTypes *types, const char *source_name, const char *runtime_src,
                     const unsigned char *source, size_t src_len) {
    /* Mode une unité (compatibilité) : un pseudo-programme d'une unité. */
    TomModule m;
    memset(&m, 0, sizeof m);
    m.path = (char *)source_name;
    m.src = (unsigned char *)source;
    m.len = src_len;
    m.ast = *ast;
    m.res = *res;
    m.types = (TomTypes *)types;
    Gen g;
    gen_init(&g, out, NULL);
    g.module = &m;
    g.ast = ast;
    g.res = res;
    g.ty = types;
    g.src = source;
    g.src_len = src_len;
    gen_emit_all(&g, runtime_src, &m, source_name);
}
