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
    if (k == TOM_TYK_USER) {
        size_t n = tom_type_nargs(t);
        TomType buf[16];
        if (n > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < n; i++) buf[i] = subst_type(tom_type_arg(t, (int)i), args, nargs);
        size_t len = 0;
        const char *nm = tom_type_user_name(t, &len);
        return tom_type_user(nm, len, buf, n);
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
    if (k == TOM_TYK_USER) {
        for (size_t i = 0; i < tom_type_nargs(t); i++)
            if (type_has_param(tom_type_arg(t, (int)i))) return true;
    }
    return false;
}

struct Gen {
    FILE *out;
    const TomAst *ast;
    const TomResolution *res;
    const TomTypes *ty;
    int ind;
    unsigned tmp;
    TomType ret; /* type de retour (substitué) de la spécialisation courante */
    const TomNode *cur_fn; /* fonction en cours d'émission ou de collecte */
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
    /* File de travail des spécialisations (monomorphisation). */
    struct {
        const TomNode *fn;
        TomType args[16];
        size_t nargs;
    } *specs;
    size_t nspecs, capspecs;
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

/* Interprète un nœud TOM_N_TYPE dans le contexte de la spécialisation
 * courante (paramètres de type de cur_fn remplacés par spec_args). */
static TomType eval_type(Gen *g, const TomNode *t) {
    if (g->cur_fn) {
        const TomNodeList *tps = &g->cur_fn->list3;
        for (size_t i = 0; i < tps->count; i++) {
            const TomNode *tp = tps->items[i];
            if (t->name_len == tp->name_len && memcmp(t->name, tp->name, t->name_len) == 0)
                return i < g->nspec_args ? g->spec_args[i] : TOM_TY_ERROR;
        }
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
    return tom_type_user(t->name, t->name_len, args, t->list.count);
}

/* Déclaration de type utilisateur d'un type USER (NULL si inconnue). */
static const TomTypeInfo *user_decl_of(const Gen *g, TomType t) {
    size_t len = 0;
    const char *nm = tom_type_user_name(t, &len);
    if (!nm) return NULL;
    return tom_type_decl_of(g->res, nm, (uint32_t)len);
}

/* Types des charges d'un variant d'enum (variant >= 0) ou des champs d'un
 * struct (variant == -1), après substitution des arguments de type du
 * type utilisateur t. Renvoie le nombre de charges/champs. */
static size_t user_charges(const Gen *g, TomType t, const TomNode *decl, int variant,
                           TomType *out, size_t cap) {
    size_t nargs = tom_type_nargs(t);
    TomType targs[16];
    if (nargs > 16) return 0;
    for (size_t i = 0; i < nargs; i++) targs[i] = tom_type_arg(t, (int)i);
    if (decl->is_enum) {
        const TomNode *v = decl->list.items[(size_t)variant];
        size_t n = v->list.count;
        for (size_t i = 0; i < n && i < cap; i++)
            out[i] = subst_type(g->ty->node_type[v->list.items[i]->id], targs, nargs);
        return n;
    }
    size_t n = decl->list.count;
    for (size_t i = 0; i < n && i < cap; i++)
        out[i] = subst_type(g->ty->node_type[decl->list.items[i]->a->id], targs, nargs);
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
    case TOM_TY_ERROR: return "int /* type invalide */";
    default: break;
    }
    if (tom_type_kind(t) == TOM_TYK_ARRAY) return "tom_arr";
    if (tom_type_kind(t) == TOM_TYK_TYPE_PARAM) return "int /* paramètre de type */";
    char *b = buf[k++ % 8];
    snprintf(b, sizeof buf[0], "tom_%s", tom_type_mangle(t));
    return b;
}

/* Nom C d'une fonction (spécialisation) : tom_f_<nom> ou
 * tom_f_<nom>__<mangle(arg0)>__... pour une fonction générique. */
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

/* Nom C d'une fonction appelée (list3 du site d'appel évaluée sous la
 * spécialisation courante). */
static void call_c_name(Gen *g, const TomNode *fn, const TomNode *call, char *buf, size_t cap) {
    if (fn->list3.count == 0) {
        snprintf(buf, cap, "tom_f_%.*s", (int)fn->name_len, fn->name);
        return;
    }
    TomType args[16];
    size_t n = call->list3.count < 16 ? call->list3.count : 16;
    for (size_t i = 0; i < n; i++) args[i] = eval_type(g, call->list3.items[i]);
    func_c_name(fn->name, fn->name_len, args, n, buf, cap);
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
           !strcmp(m, "opt__str");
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
    if (!d->is_enum) {
        TomType fields[64];
        size_t n = user_charges(g, t, d, -1, fields, 64);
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
    if (k == TOM_TYK_USER) {
        if (type_has_param(t)) return; /* type abstrait : jamais émis */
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

/* Libère toutes les variables nommées vivantes (au retour de fonction),
 * sans dépiler les portées (la fonction se termine). */
static void release_all_live(Gen *g) {
    for (int i = g->nscopes - 1; i >= 0; i--) scope_release(g, i);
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

static void enqueue_spec(Gen *g, const TomNode *fn, const TomType *args, size_t nargs) {
    if (g->nspecs >= 1024) {
        fprintf(stderr, "tomc : trop de spécialisations génériques "
                        "(récursion générique sans fin ?)\n");
        exit(70);
    }
    for (size_t i = 0; i < g->nspecs; i++) {
        if (g->specs[i].fn != fn || g->specs[i].nargs != nargs) continue;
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
    g->specs[g->nspecs].nargs = nargs;
    for (size_t j = 0; j < nargs && j < 16; j++) g->specs[g->nspecs].args[j] = args[j];
    g->nspecs++;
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
    case TOM_N_MEMBER:
        walk_expr(g, e->a);
        break;
    case TOM_N_BINARY:
    case TOM_N_INDEX:
        walk_expr(g, e->a);
        walk_expr(g, e->b);
        break;
    case TOM_N_CALL: {
        const TomNode *callee = e->a;
        const TomSymbol *s = callee->kind == TOM_N_IDENT && callee->parens == 0
                                 ? tom_symbol_of(g->res, callee) : NULL;
        if (s && s->kind == TOM_SYM_FUNC && s->decl->list3.count > 0) {
            TomType targs[16];
            size_t n = e->list3.count < 16 ? e->list3.count : 16;
            for (size_t i = 0; i < n; i++) targs[i] = eval_type(g, e->list3.items[i]);
            enqueue_spec(g, s->decl, targs, n);
        } else {
            for (size_t i = 0; i < e->list3.count; i++) (void)eval_type(g, e->list3.items[i]);
        }
        walk_expr(g, e->a);
        for (size_t i = 0; i < e->list.count; i++) walk_expr(g, e->list.items[i]);
        break;
    }
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < e->list.count; i++) walk_expr(g, e->list.items[i]);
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
static void walk_body(Gen *g, const TomNode *fn, const TomType *args, size_t nargs) {
    g->cur_fn = fn;
    g->spec_args = args;
    g->nspec_args = nargs;
    (void)subst_type(g->ty->fn_ret[fn->id], args, nargs);
    for (size_t i = 0; i < fn->list.count; i++) (void)type_of(g, fn->list.items[i]);
    walk_stmts(g, &fn->list2);
    g->cur_fn = NULL;
    g->spec_args = NULL;
    g->nspec_args = 0;
}

static void collect(Gen *g) {
    const TomNodeList *fns = &g->ast->root->list;
    /* Fonctions ordinaires : toutes parcourues (comme en 0.2). */
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind != TOM_N_FUNC || f->list3.count > 0) continue;
        walk_body(g, f, NULL, 0);
    }
    /* Spécialisations génériques, par file de travail (les appels
     * découverts pendant le parcours en ajoutent de nouveaux). */
    for (size_t i = 0; i < g->nspecs; i++)
        walk_body(g, g->specs[i].fn, g->specs[i].args, g->specs[i].nargs);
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
        if (predefined(t) || type_has_param(t) || !has_refcount(g, t)) continue;
        fprintf(out, "static void tom_retain_%s(%s *v);\n", tom_type_mangle(t), ctype(t));
        fprintf(out, "static void tom_release_%s(%s *v);\n", tom_type_mangle(t), ctype(t));
    }
    for (TomType t = TOM_TY__BASE_COUNT; t < tom_type_count(); t++) {
        if (tom_type_kind(t) != TOM_TYK_ARRAY) continue;
        TomType elem = tom_type_arg(t, 0);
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
        if (predefined(t) || type_has_param(t) || !has_refcount(g, t)) continue;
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
                if (info && !info->is_enum) {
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

static unsigned expr(Gen *g, const TomNode *e);

static const char *arith_fn(TomTokenKind op) {
    switch (op) {
    case TOM_TK_PLUS: case TOM_TK_PLUS_ASSIGN: return "add";
    case TOM_TK_MINUS: case TOM_TK_MINUS_ASSIGN: return "sub";
    case TOM_TK_STAR: case TOM_TK_STAR_ASSIGN: return "mul";
    case TOM_TK_SLASH: case TOM_TK_SLASH_ASSIGN: return "div";
    case TOM_TK_PERCENT: return "mod";
    default: return "?";
    }
}

static char arith_c(TomTokenKind op) {
    switch (op) {
    case TOM_TK_PLUS: case TOM_TK_PLUS_ASSIGN: return '+';
    case TOM_TK_MINUS: case TOM_TK_MINUS_ASSIGN: return '-';
    case TOM_TK_STAR: case TOM_TK_STAR_ASSIGN: return '*';
    default: return '/';
    }
}

/* Écrit « a OP b » pour une opération arithmétique de type t. */
static void arith(Gen *g, TomType t, TomTokenKind op, const char *a, const char *b, const TomNode *at) {
    if (t == TOM_TY_FLOAT)
        fprintf(g->out, "%s %c %s", a, arith_c(op), b);
    else
        fprintf(g->out, "tom_%s_%s(%s, %s, %d, %d)", arith_fn(op), t == TOM_TY_INT ? "i64" : "u64",
                a, b, POS(at));
}

static unsigned call(Gen *g, const TomNode *e) {
    unsigned args[64];
    size_t n = e->list.count < 64 ? e->list.count : 64;
    for (size_t i = 0; i < n; i++) args[i] = expr(g, e->list.items[i]);
    const TomSymbol *s = tom_symbol_of(g->res, e->a);
    TomType rt = type_of(g, e);
    unsigned k = new_tmp(g, rt);
    if (!s) {
        fputs("0; /* appel inconnu */\n", g->out);
        return k;
    }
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
        return k;
    }
    if (s->kind == TOM_SYM_USER_CTOR) {
        const TomNode *d = s->type_decl;
        const char *ct = ctype(rt);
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
            fprintf(g->out, "tom_arr_push(t%u, &t%u);\n", args[0], args[1]);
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
        case TOM_B__COUNT: break;
        }
        return k;
    }
    char fname[640];
    call_c_name(g, s->decl, e, fname, sizeof fname);
    fprintf(g->out, "%s(", fname);
    for (size_t i = 0; i < n; i++) fprintf(g->out, "%st%u", i ? ", " : "", args[i]);
    fputs(");\n", g->out);
    return k;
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
        unsigned a = expr(g, e->a);
        k = new_tmp(g, t);
        fprintf(g->out, "t%u.%.*s;\n", a, (int)e->name_len, e->name);
        char tb[16];
        snprintf(tb, sizeof tb, "t%u", k);
        emit_retain_lv(g, t, tb);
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
        else fprintf(g->out, "tom_neg_i64(t%u, %d, %d);\n", a, POS(e));
        return k;
    }
    case TOM_N_BINARY: {
        TomTokenKind op = e->op;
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
            else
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
    unsigned idx;   /* temporaire de l'indice (étapes INDEX) */
    TomType elem;   /* type de l'élément (étapes INDEX) */
    int line, col;  /* position du nœud INDEX */
    char field[64]; /* nom du champ (étapes MEMBER) */
} PathStep;

typedef struct {
    PathStep items[32];
    size_t count;
} Path;

static void target_path(Gen *g, const TomNode *n, Str *root, Path *path) {
    switch (n->kind) {
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(g->res, n);
        str_addf(root, "v_%.*s_%u", (int)s->name_len, s->name, (unsigned)s->id);
        return;
    }
    case TOM_N_MEMBER:
        target_path(g, n->a, root, path);
        if (path->count >= 32) exit(70);
        path->items[path->count].is_index = false;
        snprintf(path->items[path->count].field, 64, "%.*s", (int)n->name_len, n->name);
        path->count++;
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
            str_addf(&lv, ".%s", st->field);
        }
    }
    if (n->op == TOM_TK_ASSIGN) {
        unsigned v = expr(g, n->b);
        emit_release_lv(g, tt, lv.buf);
        line(g);
        fprintf(g->out, "%s = t%u;\n", lv.buf, v);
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
        }
        stmts(g, &arm->list);
        scope_pop(g);
        close_block(g);
        str_free(&cond);
        patbinds_free(&binds);
    }
    fputc('\n', g->out);
}

static void stmt(Gen *g, const TomNode *n) {
    line(g);
    fprintf(g->out, "/* %u:%u */\n", (unsigned)n->span.line, (unsigned)n->span.column);
    switch (n->kind) {
    case TOM_N_LET: {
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
    case TOM_N_RETURN:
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
            release_all_live(g);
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
            release_all_live(g);
            line(g);
            fputs("return TOM_UNIT;\n", g->out);
        }
        break;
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
    g->spec_args = args;
    g->nspec_args = nargs;
    g->tmp = 0;
    g->ret = subst_type(g->ty->fn_ret[f->id], args, nargs);
    g->nscopes = 0;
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
    g->spec_args = NULL;
    g->nspec_args = 0;
}

void tom_codegen_c11(FILE *out, const TomAst *ast, const TomResolution *res,
                     const TomTypes *types, const char *source_name, const char *runtime_src,
                     const unsigned char *source, size_t src_len) {
    Gen g;
    memset(&g, 0, sizeof g);
    g.out = out;
    g.ast = ast;
    g.res = res;
    g.ty = types;
    g.src = source;
    g.src_len = src_len;
    collect(&g);
    fputs("/* Produit par tomc 0.3 (backend C11). Ne pas modifier : régénérer depuis ", out);
    fputs("le source TOM. */\n", out);
    fputs(runtime_src, out);
    fputs("\n/* ---- types du programme ---- */\n", out);
    emit_types(&g);
    fputs("\n/* ---- retain/release ---- */\n", out);
    emit_helpers(&g);
    fputs("\n/* ---- programme ---- */\n\n", out);
    const TomNodeList *fns = &ast->root->list;
    /* Prototypes : fonctions ordinaires puis spécialisations. */
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind != TOM_N_FUNC || f->list3.count > 0) continue;
        g.cur_fn = f;
        g.spec_args = NULL;
        g.nspec_args = 0;
        g.ret = types->fn_ret[f->id];
        char name[640];
        snprintf(name, sizeof name, "tom_f_%.*s", (int)f->name_len, f->name);
        signature(&g, f, name);
        fputs(";\n", out);
    }
    for (size_t i = 0; i < g.nspecs; i++) {
        const TomNode *f = g.specs[i].fn;
        g.cur_fn = f;
        g.spec_args = g.specs[i].args;
        g.nspec_args = g.specs[i].nargs;
        g.ret = subst_type(types->fn_ret[f->id], g.specs[i].args, g.specs[i].nargs);
        char name[640];
        func_c_name(f->name, f->name_len, g.specs[i].args, g.specs[i].nargs, name, sizeof name);
        signature(&g, f, name);
        fputs(";\n", out);
    }
    g.cur_fn = NULL;
    g.spec_args = NULL;
    g.nspec_args = 0;
    /* Définitions : fonctions ordinaires puis spécialisations. */
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind != TOM_N_FUNC || f->list3.count > 0) continue;
        char name[640];
        snprintf(name, sizeof name, "tom_f_%.*s", (int)f->name_len, f->name);
        emit_function(&g, f, NULL, 0, name, source_name);
    }
    for (size_t i = 0; i < g.nspecs; i++) {
        const TomNode *f = g.specs[i].fn;
        char name[640];
        func_c_name(f->name, f->name_len, g.specs[i].args, g.specs[i].nargs, name, sizeof name);
        emit_function(&g, f, g.specs[i].args, g.specs[i].nargs, name, source_name);
    }
    fputs("\nint main(int argc, char **argv) {\n    tom_rt_init(argc, argv, ", out);
    c_string(out, source_name, strlen(source_name));
    fputs(");\n", out);
    fprintf(out, "    int64_t r = tom_f_main();\n    return tom_rt_exit_code(r, %d, %d);\n}\n",
            POS(res->main_fn));
    free(g.specs);
    free(g.type_emitted);
}
