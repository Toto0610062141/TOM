/* TOM — résolution des noms. Règles ratifiées :
 * - OD-044 : redéclaration dans la même portée = TOM-NAME-002 ; paramètres et
 *   corps d'une fonction = une seule portée ; masquage d'une portée englobante
 *   = avertissement TOM-NAME-003.
 * - OD-045 : fonctions de niveau fichier visibles dans tout le fichier ;
 *   liaison locale visible à partir de l'instruction suivante.
 * - OD-058 : prélude = portée la plus externe.
 * - OD-040 : main obligatoire (TOM-NAME-004).
 * - 0.3 (DR-02, OD-007) : déclarations de types (enum/struct) visibles dans
 *   tout le fichier ; noms de types uniques dans le fichier, noms de variants
 *   uniques dans tout le fichier, champs uniques dans leur struct
 *   (TOM-NAME-005) ; constructeurs de variants et de structs enregistrés
 *   comme symboles appelables ; paramètres de type portés par leur
 *   déclaration ; liaisons des motifs étendus déclarées via arm->b. */
#include "resolver.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n);
    if (!q) {
        fputs("tomc: mémoire insuffisante\n", stderr);
        exit(70);
    }
    return q;
}

/* ------------------------------------------------------------------ */
/* Table des liaisons : nom -> pile de (symbole, profondeur de portée)  */

typedef struct {
    uint32_t sym;
    uint32_t depth;
} Binding;

typedef struct {
    const char *name;   /* NULL : case vide */
    uint32_t len;
    Binding *stack;
    size_t n, cap;
} Entry;

typedef struct {
    Entry *entries;
    size_t cap;   /* puissance de 2 */
    size_t used;
} Table;

static uint64_t hash(const char *s, uint32_t n) {
    uint64_t h = 1469598103934665603u;
    for (uint32_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211u;
    return h;
}

static Entry *table_find(Table *t, const char *name, uint32_t len, bool create) {
    if (create && (t->used + 1) * 2 > t->cap) {
        size_t ncap = t->cap ? t->cap * 2 : 64;
        Entry *ne = calloc(ncap, sizeof *ne);
        if (!ne) exit(70);
        for (size_t i = 0; i < t->cap; i++) {
            Entry *e = &t->entries[i];
            if (!e->name) continue;
            size_t j = hash(e->name, e->len) & (ncap - 1);
            while (ne[j].name) j = (j + 1) & (ncap - 1);
            ne[j] = *e;
        }
        free(t->entries);
        t->entries = ne;
        t->cap = ncap;
    }
    if (!t->cap) return NULL;
    size_t j = hash(name, len) & (t->cap - 1);
    while (t->entries[j].name) {
        Entry *e = &t->entries[j];
        if (e->len == len && memcmp(e->name, name, len) == 0) return e;
        j = (j + 1) & (t->cap - 1);
    }
    if (!create) return NULL;
    t->entries[j].name = name;
    t->entries[j].len = len;
    t->used++;
    return &t->entries[j];
}

static void table_free(Table *t) {
    for (size_t i = 0; i < t->cap; i++) free(t->entries[i].stack);
    free(t->entries);
}

/* ------------------------------------------------------------------ */
/* État                                                                */

typedef struct {
    const TomAst *ast;
    TomResolution *res;
    TomDiagList *diags;
    Table table;
    uint32_t depth;
    /* 0.5 : programme et unité courante (NULL en mode une unité). */
    TomProgram *prog;
    TomModule *module;
    /* 0.5 : alias d'imports de l'unité (dernier segment du chemin) et
     * unité correspondante (NULL si le module n'a pas été chargé : le
     * pilote a déjà émis TOM-NAME-007/008). */
    const char **alias_names;
    uint32_t *alias_lens;
    TomModule **alias_mods;
    size_t nalias, capalias;
    /* 0.5 : pile des lambdas englobantes (profondeur de portée à
     * l'entrée et nœud), pour le calcul des captures (OD-071). */
    uint32_t *lambda_depths;
    const TomNode **lambda_nodes;
    size_t nlambda, caplambda;
    /* 0.5 : vrai pendant la vérification des signatures d'un trait ou
     * des définitions d'un impl, où « Self » est un type admis. */
    bool in_self_ctx;
    /* Noms déclarés par portée, pour les retirer en sortie de portée. On garde
     * l'indice du symbole (stable) et non un pointeur : la table des noms et
     * celle des symboles sont réallouées lorsqu'elles grandissent. */
    uint32_t *declared;
    size_t ndeclared, capdeclared;
    size_t *scope_marks;
    size_t nmarks, capmarks;
    /* Portée de paramètres de type courante (list3 de la fonction ou de la
     * déclaration de type en cours de traitement), ou NULL. */
    const TomNodeList *tparams;
    /* Noms de variants rencontrés (tout le fichier), avec leur marque de
     * doublon : un variant redéfini est TOM-NAME-005, pas TOM-NAME-002. */
    const TomNode **variant_nodes;
    bool *variant_dup;
    size_t nvariants, capvariants;
    /* Une entrée par déclaration de niveau fichier : vraie si le nom du type
     * est un doublon (TOM-NAME-005) — ses constructeurs ne sont alors pas
     * enregistrés, pour ne pas ajouter un TOM-NAME-002 en cascade. */
    bool *decl_dup;
    /* Symbole `result` de la fonction en cours (0.4, DR-08) : créé
     * paresseusement à la première clause, lié sans diagnostic dans la
     * portée propre à chaque clause (il masque un éventuel paramètre
     * nommé `result`, sans avertissement TOM-NAME-003). */
    uint32_t result_sym;
    bool has_result_sym;
    /* ZÊTA : pseudo-symbole de la forme « run », créé paresseusement
     * à la première utilisation non résolue de l'identifiant « run »
     * comme appelé (spec/zeta.md §5). */
    uint32_t run_sym;
    bool has_run_sym;
} Resolver;

static uint32_t new_symbol(Resolver *r, TomSymKind kind, const char *name, uint32_t len,
                           const TomNode *decl) {
    TomResolution *res = r->res;
    if (res->nsyms == res->cap) {
        res->cap = res->cap ? res->cap * 2 : 64;
        res->syms = xrealloc(res->syms, res->cap * sizeof *res->syms);
    }
    TomSymbol *s = &res->syms[res->nsyms];
    memset(s, 0, sizeof *s);
    s->kind = kind;
    s->name = name;
    s->name_len = len;
    s->decl = decl;
    s->id = (uint32_t)res->nsyms;
    res->nsyms++;
    if (decl) res->node_sym[decl->id] = s->id + 1;
    return s->id;
}

static void push_scope(Resolver *r) {
    if (r->nmarks == r->capmarks) {
        r->capmarks = r->capmarks ? r->capmarks * 2 : 16;
        r->scope_marks = xrealloc(r->scope_marks, r->capmarks * sizeof *r->scope_marks);
    }
    r->scope_marks[r->nmarks++] = r->ndeclared;
    r->depth++;
}

static void pop_scope(Resolver *r) {
    size_t mark = r->scope_marks[--r->nmarks];
    while (r->ndeclared > mark) {
        const TomSymbol *s = &r->res->syms[r->declared[--r->ndeclared]];
        Entry *e = table_find(&r->table, s->name, s->name_len, false);
        e->n--;
    }
    r->depth--;
}

static const char *kind_word(TomSymKind k) {
    switch (k) {
    case TOM_SYM_BUILTIN: return "la fonction du prélude";
    case TOM_SYM_CTOR: return "le constructeur";
    case TOM_SYM_USER_CTOR: return "le constructeur";
    case TOM_SYM_FUNC: return "la fonction";
    case TOM_SYM_ZETA: return "la zêta";
    case TOM_SYM_CHAIN: return "la chaîne";
    case TOM_SYM_ZETA_RUN: return "la forme d'exécution";
    case TOM_SYM_PARAM: return "le paramètre";
    case TOM_SYM_RESULT: return "la valeur rendue";
    case TOM_SYM_LOCAL: return "la variable";
    }
    return "le nom";
}

/* Lie sym dans la portée courante sans diagnostic (0.4 : `result` dans
 * une clause masque un paramètre de même nom par spécification, ce n'est
 * pas un masquage accidentel à signaler). */
static void bind_quiet(Resolver *r, uint32_t sym) {
    TomSymbol *s = &r->res->syms[sym];
    Entry *e = table_find(&r->table, s->name, s->name_len, true);
    if (e->n == e->cap) {
        e->cap = e->cap ? e->cap * 2 : 2;
        e->stack = xrealloc(e->stack, e->cap * sizeof *e->stack);
    }
    e->stack[e->n++] = (Binding){sym, r->depth};
    if (r->ndeclared == r->capdeclared) {
        r->capdeclared = r->capdeclared ? r->capdeclared * 2 : 64;
        r->declared = xrealloc(r->declared, r->capdeclared * sizeof *r->declared);
    }
    r->declared[r->ndeclared++] = sym;
}

/* Déclare sym dans la portée courante (règles OD-044). */
static void declare(Resolver *r, uint32_t sym, TomSpan where) {
    TomSymbol *s = &r->res->syms[sym];
    Entry *e = table_find(&r->table, s->name, s->name_len, true);
    if (e->n > 0) {
        Binding top = e->stack[e->n - 1];
        const TomSymbol *prev = &r->res->syms[top.sym];
        if (top.depth == r->depth) {
            char help[160];
            if (prev->decl)
                snprintf(help, sizeof help, "première déclaration en %u:%u",
                         (unsigned)prev->decl->span.line, (unsigned)prev->decl->span.column);
            tom_diag_add(r->diags, "TOM-NAME-002", TOM_SEV_ERROR, where,
                         prev->decl ? help : NULL, "« %.*s » est déjà déclaré dans cette portée",
                         (int)s->name_len, s->name);
            if (prev->decl) tom_diag_label(r->diags, prev->decl->span, "première déclaration");
            return; /* la première déclaration reste visible */
        }
        tom_diag_add(r->diags, "TOM-NAME-003", TOM_SEV_WARNING, where,
                     "renommer si le masquage n'est pas voulu",
                     "« %.*s » masque %s de même nom", (int)s->name_len, s->name,
                     kind_word(prev->kind));
        if (prev->decl) tom_diag_label(r->diags, prev->decl->span, "déclaration masquée");
    }
    if (e->n == e->cap) {
        e->cap = e->cap ? e->cap * 2 : 2;
        e->stack = xrealloc(e->stack, e->cap * sizeof *e->stack);
    }
    e->stack[e->n++] = (Binding){sym, r->depth};
    if (r->ndeclared == r->capdeclared) {
        r->capdeclared = r->capdeclared ? r->capdeclared * 2 : 64;
        r->declared = xrealloc(r->declared, r->capdeclared * sizeof *r->declared);
    }
    r->declared[r->ndeclared++] = sym;
}

static void use(Resolver *r, const TomNode *ident) {
    Entry *e = table_find(&r->table, ident->name, ident->name_len, false);
    if (!e || e->n == 0) {
        tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, ident->span, NULL,
                     "nom inconnu « %.*s »", (int)ident->name_len, ident->name);
        return;
    }
    Binding top = e->stack[e->n - 1];
    r->res->node_sym[ident->id] = top.sym + 1;
    /* 0.5 (OD-071) : captures — un symbole de valeur (paramètre,
     * variable, `result`) déclaré dans une portée strictement
     * englobante est figé dans l'environnement de CHAQUE lambda
     * englobante dont la portée est plus profonde que la déclaration
     * (une lambda intermédiaire doit le recevoir pour le transmettre). */
    if (r->nlambda > 0) {
        const TomSymbol *s = &r->res->syms[top.sym];
        if (s->kind == TOM_SYM_PARAM || s->kind == TOM_SYM_LOCAL ||
            s->kind == TOM_SYM_RESULT) {
            for (size_t f = 0; f < r->nlambda; f++) {
                if (top.depth >= r->lambda_depths[f]) continue;
                TomCaptureList *cl = &r->res->captures[r->lambda_nodes[f]->id];
                bool seen = false;
                for (size_t i = 0; i < cl->count; i++)
                    if (cl->syms[i] == top.sym) seen = true;
                if (!seen) {
                    if (cl->count == cl->cap) {
                        cl->cap = cl->cap ? cl->cap * 2 : 4;
                        cl->syms = xrealloc(cl->syms, cl->cap * sizeof *cl->syms);
                    }
                    cl->syms[cl->count++] = top.sym;
                }
            }
        }
    }
}

/* Noms de types pris avant toute déclaration utilisateur : primitifs,
 * opaques, Option, Result, Array (0.3) et noms seulement déclarés. */
static bool is_builtin_type_name(const char *name, uint32_t len) {
    static const char *const names[] = {"Int", "UInt", "Float", "Bool", "String", "Unit",
                                        "IoError", "ParseError", "Byte", "Option", "Result", "Array",
                                        "Map"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (strlen(names[i]) == len && memcmp(name, names[i], len) == 0) return true;
    return false;
}

/* 0.5 : unité importée sous un alias (dernier segment), ou NULL. */
static TomModule *alias_module(Resolver *r, const char *name, uint32_t len) {
    for (size_t i = 0; i < r->nalias; i++)
        if (r->alias_lens[i] == len && memcmp(r->alias_names[i], name, len) == 0)
            return r->alias_mods[i];
    return NULL;
}

static bool is_alias(Resolver *r, const char *name, uint32_t len) {
    for (size_t i = 0; i < r->nalias; i++)
        if (r->alias_lens[i] == len && memcmp(r->alias_names[i], name, len) == 0) return true;
    return false;
}

/* Symbole de niveau fichier d'une autre unité, par nom (fonctions et
 * constructeurs utilisateur), ou NULL. */
static const TomSymbol *foreign_symbol(const TomModule *m, const char *name, uint32_t len,
                                       TomSymKind kind) {
    if (!m) return NULL;
    for (size_t i = 0; i < m->res.nsyms; i++) {
        const TomSymbol *s = &m->res.syms[i];
        if (s->kind == kind && s->name_len == len && memcmp(s->name, name, len) == 0) return s;
    }
    return NULL;
}

/* Visibilité d'un symbole d'une autre unité. Pour un constructeur
 * utilisateur, « pub » se lit sur la déclaration du TYPE (champ
 * type_decl), jamais sur le nœud porté par decl : pour un variant
 * d'enum, decl est le nœud du variant, qui ne porte pas « pub » (seule
 * la déclaration de l'enum le porte) — lire decl y refusait donc tout
 * variant, même d'un enum « pub », contrairement à spec/types.toml
 * [modules] visibility (« un type « pub » expose … ses variants »).
 * Pour un struct, decl et type_decl désignent la même déclaration :
 * le comportement est inchangé. */
static bool foreign_is_pub(const TomSymbol *s) {
    if (s->kind == TOM_SYM_USER_CTOR && s->type_decl) return s->type_decl->is_pub;
    return s->decl && s->decl->is_pub;
}

/* Déclaration de trait par nom dans une unité (ou NULL). */
static const TomNode *trait_decl_of(const TomModule *m, const char *name, uint32_t len) {
    if (!m) return NULL;
    for (size_t i = 0; i < m->res.ntraits; i++)
        if (m->res.traits[i].name_len == len && memcmp(m->res.traits[i].name, name, len) == 0)
            return m->res.traits[i].decl;
    return NULL;
}

static bool name_eq(const char *a, uint32_t alen, const char *b, uint32_t blen) {
    return alen == blen && memcmp(a, b, alen) == 0;
}

const TomTypeInfo *tom_type_decl_of(const TomResolution *res, const char *name, uint32_t len) {
    for (size_t i = 0; i < res->ntypes; i++)
        if (name_eq(name, len, res->types[i].name, res->types[i].name_len)) return &res->types[i];
    return NULL;
}

const TomSymbol *tom_user_ctor_of(const TomResolution *res, const char *name, uint32_t len) {
    for (size_t i = 0; i < res->nsyms; i++) {
        const TomSymbol *s = &res->syms[i];
        if (s->kind == TOM_SYM_USER_CTOR && name_eq(name, len, s->name, s->name_len)) return s;
    }
    return NULL;
}

static void check_bound(Resolver *r, const TomNode *tp);

/* Valide la liste des paramètres de type d'une déclaration (fonction,
 * enum ou struct) : capitalisés (TOM-TYPE-015), sans doublon
 * (TOM-NAME-002), sans collision avec un type existant (TOM-NAME-005).
 * Les types utilisateur sont déjà tous enregistrés quand cette fonction
 * est appelée. */
static void check_type_params(Resolver *r, const TomNodeList *params) {
    for (size_t i = 0; i < params->count; i++) {
        const TomNode *tp = params->items[i];
        if (tp->name_len == 0 || tp->name[0] < 'A' || tp->name[0] > 'Z') {
            tom_diag_add(r->diags, "TOM-TYPE-015", TOM_SEV_ERROR, tp->span,
                         "écrire [T] ou [T, U] après le nom, avec des noms capitalisés",
                         "paramètre de type « %.*s » non capitalisé : attendu : un identifiant "
                         "capitalisé, trouvé : « %.*s »",
                         (int)tp->name_len, tp->name, (int)tp->name_len, tp->name);
            continue;
        }
        bool dup = false;
        for (size_t j = 0; j < i; j++)
            if (name_eq(tp->name, tp->name_len, params->items[j]->name,
                        params->items[j]->name_len)) {
                dup = true;
                break;
            }
        if (dup) {
            tom_diag_add(r->diags, "TOM-NAME-002", TOM_SEV_ERROR, tp->span, NULL,
                         "« %.*s » est déjà déclaré dans cette portée", (int)tp->name_len,
                         tp->name);
            tom_diag_label(r->diags, params->items[0]->span, "première déclaration");
            continue;
        }
        if (is_builtin_type_name(tp->name, tp->name_len) ||
            tom_type_decl_of(r->res, tp->name, tp->name_len))
            tom_diag_add(r->diags, "TOM-NAME-005", TOM_SEV_ERROR, tp->span,
                         "choisir un autre nom de paramètre de type",
                         "le paramètre de type « %.*s » porte le nom d'un type existant",
                         (int)tp->name_len, tp->name);
        check_bound(r, tp);
    }
}

static void check_type(Resolver *r, const TomNode *t) {
    if (!t) return;
    /* 0.5 : type fonction « fn(P…) -> R » (OD-071). */
    if (t->name_len == 2 && memcmp(t->name, "fn", 2) == 0) {
        for (size_t i = 0; i < t->list.count; i++) check_type(r, t->list.items[i]);
        check_type(r, t->a);
        return;
    }
    /* 0.5 : « Self » dans une signature de trait ou un impl (OD-072). */
    if (t->name_len == 4 && memcmp(t->name, "Self", 4) == 0) {
        if (!r->in_self_ctx)
            tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, t->span, NULL,
                         "type inconnu « Self »");
        return;
    }
    /* 0.5 : type qualifié « alias.Type » (OD-070) : le type doit exister
     * et être « pub » dans l'unité importée. */
    if (t->mod) {
        TomModule *m = alias_module(r, t->mod, t->mod_len);
        if (!m) {
            tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, t->span, NULL,
                         "module inconnu « %.*s » (aucun import sous cet alias)",
                         (int)t->mod_len, t->mod);
        } else {
            const TomTypeInfo *info = NULL;
            for (size_t i = 0; i < m->res.ntypes; i++)
                if (name_eq(t->name, t->name_len, m->res.types[i].name,
                            m->res.types[i].name_len))
                    info = &m->res.types[i];
            if (!info)
                tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, t->span, NULL,
                             "type inconnu « %.*s.%.*s »", (int)t->mod_len, t->mod,
                             (int)t->name_len, t->name);
            else if (!info->decl->is_pub)
                tom_diag_add(r->diags, "TOM-NAME-006", TOM_SEV_ERROR, t->span,
                             "déclarer le type avec « pub » dans son module",
                             "le type « %.*s.%.*s » n'est pas public", (int)t->mod_len, t->mod,
                             (int)t->name_len, t->name);
        }
        for (size_t i = 0; i < t->list.count; i++) check_type(r, t->list.items[i]);
        return;
    }
    bool known = false;
    if (r->tparams) {
        for (size_t i = 0; i < r->tparams->count; i++) {
            const TomNode *tp = r->tparams->items[i];
            if (name_eq(t->name, t->name_len, tp->name, tp->name_len)) {
                known = true;
                break;
            }
        }
    }
    if (!known) {
        TomType dummy;
        int arity = 0;
        int k = tom_type_lookup(t->name, t->name_len, &dummy, &arity);
        if (k == 0 && !tom_type_decl_of(r->res, t->name, t->name_len))
            tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, t->span,
                         "types disponibles : Int, UInt, Float, Bool, String, Unit, IoError, "
                         "ParseError, Option[T], Result[T, E], Array[T]",
                         "type inconnu « %.*s »", (int)t->name_len, t->name);
    }
    for (size_t i = 0; i < t->list.count; i++) check_type(r, t->list.items[i]);
}

/* 0.5 : valide la borne de trait d'un paramètre de type (OD-072) : le
 * trait doit exister, dans l'unité courante ou dans le module qualifié. */
static void check_bound(Resolver *r, const TomNode *tp) {
    if (!tp->name2) return;
    if (tp->mod) {
        TomModule *m = alias_module(r, tp->mod, tp->mod_len);
        if (!m || !trait_decl_of(m, tp->name2, tp->name2_len))
            tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, tp->span, NULL,
                         "trait inconnu « %.*s.%.*s »", (int)tp->mod_len, tp->mod,
                         (int)tp->name2_len, tp->name2);
        return;
    }
    bool found = false;
    for (size_t i = 0; i < r->res->ntraits; i++)
        if (name_eq(tp->name2, tp->name2_len, r->res->traits[i].name,
                    r->res->traits[i].name_len))
            found = true;
    if (!found)
        tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, tp->span, NULL,
                     "trait inconnu « %.*s »", (int)tp->name2_len, tp->name2);
}

/* ------------------------------------------------------------------ */
/* Parcours                                                            */

static void expr(Resolver *r, const TomNode *n) {
    if (!n) return;
    switch (n->kind) {
    case TOM_N_IDENT: use(r, n); break;
    case TOM_N_UNARY:
    case TOM_N_TRY: expr(r, n->a); break;
    case TOM_N_BINARY:
    case TOM_N_INDEX:
        expr(r, n->a);
        expr(r, n->b);
        break;
    case TOM_N_CALL:
        /* L'appelé identificateur : s'il est inconnu, on ne signale
         * rien ici — ce peut être une méthode de trait, que le
         * typecheck résout (ou signale TOM-NAME-001 lui-même). */
        if (n->a->kind == TOM_N_IDENT && n->a->parens == 0) {
            Entry *e = table_find(&r->table, n->a->name, n->a->name_len, false);
            if (e && e->n > 0) {
                use(r, n->a);
            } else if (n->a->name_len == 3 && memcmp(n->a->name, "run", 3) == 0) {
                /* ZÊTA (spec/zeta.md §5) : « run » non résolu par
                 * ailleurs est la forme d'exécution ; on le lie au
                 * pseudo-symbole dédié, que le typage reconnaît. Une
                 * fonction utilisateur nommée « run » le masque (elle
                 * est trouvée par la branche précédente). */
                if (!r->has_run_sym) {
                    r->run_sym = new_symbol(r, TOM_SYM_ZETA_RUN, "run", 3, NULL);
                    r->has_run_sym = true;
                }
                r->res->node_sym[n->a->id] = r->run_sym + 1;
            }
        } else {
            expr(r, n->a);
        }
        for (size_t i = 0; i < n->list3.count; i++) check_type(r, n->list3.items[i]);
        for (size_t i = 0; i < n->list.count; i++) expr(r, n->list.items[i]);
        break;
    case TOM_N_MEMBER: {
        /* 0.5 (OD-070) : « alias.nom » où alias est un import et où
         * l'identifiant de base n'est pas une variable visible : référence
         * à une fonction ou à un constructeur de l'autre unité. */
        const TomNode *base = n->a;
        bool base_is_var = false;
        if (base->kind == TOM_N_IDENT) {
            Entry *e = table_find(&r->table, base->name, base->name_len, false);
            base_is_var = e && e->n > 0;
        }
        if (base->kind == TOM_N_IDENT && !base_is_var &&
            is_alias(r, base->name, base->name_len)) {
            TomModule *m = alias_module(r, base->name, base->name_len);
            const TomSymbol *s =
                foreign_symbol(m, n->name, n->name_len, TOM_SYM_FUNC);
            if (!s) s = foreign_symbol(m, n->name, n->name_len, TOM_SYM_USER_CTOR);
            if (!s) s = foreign_symbol(m, n->name, n->name_len, TOM_SYM_CHAIN);
            if (!s) {
                tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, n->span, NULL,
                             "nom inconnu « %.*s.%.*s »", (int)base->name_len, base->name,
                             (int)n->name_len, n->name);
            } else if (!foreign_is_pub(s)) {
                tom_diag_add(r->diags, "TOM-NAME-006", TOM_SEV_ERROR, n->span,
                             "déclarer le nom avec « pub » dans son module",
                             "« %.*s.%.*s » n'est pas public", (int)base->name_len, base->name,
                             (int)n->name_len, n->name);
            } else if (m) {
                r->res->node_sym[n->id] = s->id + 1;
                r->res->node_xmod[n->id] = tom_module_index(r->prog, m) + 1;
            }
            break;
        }
        expr(r, n->a); /* le nom de membre n'est pas résolu */
        break;
    }
    case TOM_N_LAMBDA: {
        /* 0.5 (OD-071) : portée propre ; paramètres déclarés, annotations
         * vérifiées, corps résolu sous la lambda (captures par use()). */
        push_scope(r);
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *prm = n->list.items[i];
            if (prm->a) check_type(r, prm->a);
            uint32_t s = new_symbol(r, TOM_SYM_PARAM, prm->name, prm->name_len, prm);
            declare(r, s, prm->span);
        }
        if (r->nlambda == r->caplambda) {
            r->caplambda = r->caplambda ? r->caplambda * 2 : 8;
            r->lambda_depths = xrealloc(r->lambda_depths, r->caplambda * sizeof *r->lambda_depths);
            r->lambda_nodes = xrealloc(r->lambda_nodes, r->caplambda * sizeof *r->lambda_nodes);
        }
        r->lambda_depths[r->nlambda] = r->depth;
        r->lambda_nodes[r->nlambda] = n;
        r->nlambda++;
        expr(r, n->a);
        r->nlambda--;
        pop_scope(r);
        break;
    }
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < n->list.count; i++) expr(r, n->list.items[i]);
        break;
    case TOM_N_INJECT:
        /* ZÊTA : la valeur d'une injection nommée de « run ». */
        expr(r, n->a);
        break;
    case TOM_N_ZETA_REF: {
        /* ZÊTA (spec/zeta.md §3) : la référence doit désigner une
         * déclaration « zeta », locale ou qualifiée par un alias. */
        if (n->mod) {
            TomModule *m = alias_module(r, n->mod, n->mod_len);
            const TomSymbol *s =
                m ? foreign_symbol(m, n->name, n->name_len, TOM_SYM_ZETA) : NULL;
            if (!s) {
                tom_diag_add(r->diags, "TOM-NAME-012", TOM_SEV_ERROR, n->span,
                             "une référence « zeta alias.nom » exige une déclaration "
                             "« pub zeta nom » dans le module importé",
                             "« zeta %.*s.%.*s » ne désigne pas une déclaration de zêta",
                             (int)n->mod_len, n->mod, (int)n->name_len, n->name);
            } else if (!s->decl->is_pub) {
                tom_diag_add(r->diags, "TOM-NAME-006", TOM_SEV_ERROR, n->span,
                             "déclarer la zêta avec « pub » dans son module",
                             "la zêta « %.*s.%.*s » n'est pas publique", (int)n->mod_len,
                             n->mod, (int)n->name_len, n->name);
            } else if (m) {
                r->res->node_sym[n->id] = s->id + 1;
                r->res->node_xmod[n->id] = tom_module_index(r->prog, m) + 1;
            }
            break;
        }
        Entry *e = table_find(&r->table, n->name, n->name_len, false);
        const TomSymbol *s =
            (e && e->n > 0) ? &r->res->syms[e->stack[e->n - 1].sym] : NULL;
        if (!s || s->kind != TOM_SYM_ZETA) {
            tom_diag_add(r->diags, "TOM-NAME-012", TOM_SEV_ERROR, n->span,
                         "déclarer « zeta <nom>(...) » dans le fichier, ou vérifier le nom",
                         "« zeta %.*s » ne désigne pas une déclaration de zêta",
                         (int)n->name_len, n->name);
        } else {
            r->res->node_sym[n->id] = s->id + 1;
        }
        break;
    }
    default: break;
    }
}

static void stmts(Resolver *r, const TomNodeList *l);

/* Déclare toutes les liaisons d'un arbre de motifs (arm->b), y compris
 * imbriquées ; « _ » ne lie rien. */
static void declare_pattern(Resolver *r, const TomNode *pat) {
    if (!pat) return;
    switch (pat->kind) {
    case TOM_N_PAT_BIND:
        if (!(pat->name_len == 1 && pat->name[0] == '_')) {
            uint32_t s = new_symbol(r, TOM_SYM_LOCAL, pat->name, pat->name_len, pat);
            declare(r, s, pat->span);
        }
        break;
    case TOM_N_PAT_VARIANT:
        for (size_t i = 0; i < pat->list.count; i++) declare_pattern(r, pat->list.items[i]);
        break;
    default: break; /* TOM_N_PAT_LIT : rien à déclarer */
    }
}

static void block(Resolver *r, const TomNodeList *l) {
    push_scope(r);
    stmts(r, l);
    pop_scope(r);
}

static void stmt(Resolver *r, const TomNode *n) {
    switch (n->kind) {
    case TOM_N_LET: {
        check_type(r, n->a);
        expr(r, n->b); /* OD-045 : la valeur est résolue avant la déclaration */
        uint32_t s = new_symbol(r, TOM_SYM_LOCAL, n->name, n->name_len, n);
        r->res->syms[s].is_mut = n->is_mut;
        declare(r, s, n->span);
        break;
    }
    case TOM_N_ASSIGN:
        expr(r, n->a);
        expr(r, n->b);
        break;
    case TOM_N_RETURN:
    case TOM_N_EXPR_STMT: expr(r, n->a); break;
    case TOM_N_CONTRACT: {
        /* `result` est lié dans chaque clause (y compris `requires`, où
         * le typage le refusera par TOM-TYPE-017) ; la portée est propre
         * à la clause, donc un paramètre nommé `result` est masqué dans
         * les clauses mais reste visible dans le corps. Les `let` du
         * corps ne sont pas encore déclarés ici (TOM-NAME-001). */
        if (!r->has_result_sym) {
            r->result_sym = new_symbol(r, TOM_SYM_RESULT, "result", 6, NULL);
            r->has_result_sym = true;
        }
        push_scope(r);
        bind_quiet(r, r->result_sym);
        expr(r, n->a);
        pop_scope(r);
        break;
    }
    case TOM_N_IF:
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *br = n->list.items[i];
            expr(r, br->a);
            block(r, &br->list);
        }
        if (n->has_else) block(r, &n->list2);
        break;
    case TOM_N_WHILE:
        expr(r, n->a);
        block(r, &n->list);
        break;
    case TOM_N_UNSAFE:
        /* 0.6 (OD-079) : bloc transparent pour la résolution (portée
         * propre, comme tout bloc). */
        block(r, &n->list);
        break;
    case TOM_N_MATCH:
        expr(r, n->a);
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *arm = n->list.items[i];
            push_scope(r); /* chaque branche est une portée ; les noms liés y vivent */
            declare_pattern(r, arm->b);
            stmts(r, &arm->list);
            pop_scope(r);
        }
        break;
    case TOM_N_FOR: {
        expr(r, n->a);
        push_scope(r); /* la variable appartient à la portée du corps */
        uint32_t s = new_symbol(r, TOM_SYM_LOCAL, n->name, n->name_len, n);
        declare(r, s, n->span);
        stmts(r, &n->list);
        pop_scope(r);
        break;
    }
    default: break;
    }
}

static void stmts(Resolver *r, const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++) stmt(r, l->items[i]);
}

static void register_type(Resolver *r, const TomNode *d) {
    TomResolution *res = r->res;
    if (res->ntypes == res->captypes) {
        res->captypes = res->captypes ? res->captypes * 2 : 16;
        res->types = xrealloc(res->types, res->captypes * sizeof *res->types);
    }
    TomTypeInfo *info = &res->types[res->ntypes++];
    info->decl = d;
    info->name = d->name;
    info->name_len = d->name_len;
    info->is_enum = d->is_enum;
    info->is_opaque = d->kind == TOM_N_EXTERN_TYPE;
    info->is_extern_struct = d->kind == TOM_N_TYPE_DECL && d->is_extern_struct;
    info->ntype_params = (uint32_t)d->list3.count;
    info->module = r->module;
}


/* ------------------------------------------------------------------ */
/* 0.5 : résolution par phases (déclarations A, déclarations B, corps) */
/* ------------------------------------------------------------------ */

static void register_trait(Resolver *r, const TomNode *d) {
    TomResolution *res = r->res;
    if (res->ntraits == res->captraits) {
        res->captraits = res->captraits ? res->captraits * 2 : 8;
        res->traits = xrealloc(res->traits, res->captraits * sizeof *res->traits);
    }
    TomTraitInfo *info = &res->traits[res->ntraits++];
    info->decl = d;
    info->name = d->name;
    info->name_len = d->name_len;
}

/* Construit la table des alias d'imports de l'unité (dernier segment).
 * En mode une unité (pas de pilote), tout import est introuvable. */
static void build_aliases(Resolver *r) {
    const TomNodeList *items = &r->ast->root->list;
    size_t nimp = 0;
    for (size_t i = 0; i < items->count; i++)
        if (items->items[i]->kind == TOM_N_IMPORT) nimp++;
    size_t k = 0;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *imp = items->items[i];
        if (imp->kind != TOM_N_IMPORT) continue;
        TomModule *target = NULL;
        if (r->module && k < r->module->nimports) target = r->module->imports[k];
        k++;
        if (!r->module) {
            tom_diag_add(r->diags, "TOM-NAME-007", TOM_SEV_ERROR, imp->span, NULL,
                         "module introuvable « %.*s »", (int)imp->name_len, imp->name);
            continue;
        }
        if (!target) continue; /* le pilote a déjà diagnostiqué (007/008) */
        /* Alias : dernier segment du chemin pointé. */
        const char *alias = imp->name;
        uint32_t alen = imp->name_len;
        for (uint32_t j = 0; j < imp->name_len; j++)
            if (imp->name[j] == '.') {
                alias = imp->name + j + 1;
                alen = imp->name_len - j - 1;
            }
        bool dup = false;
        for (size_t j = 0; j < r->nalias; j++)
            if (r->alias_lens[j] == alen && memcmp(r->alias_names[j], alias, alen) == 0 &&
                r->alias_mods[j] != target)
                dup = true;
        if (dup) {
            tom_diag_add(r->diags, "TOM-NAME-009", TOM_SEV_ERROR, imp->span,
                         "importer l'un des deux modules sous un autre chemin",
                         "l'alias « %.*s » désigne déjà un autre module", (int)alen, alias);
            continue;
        }
        if (r->nalias == r->capalias) {
            r->capalias = r->capalias ? r->capalias * 2 : 8;
            r->alias_names = xrealloc(r->alias_names, r->capalias * sizeof *r->alias_names);
            r->alias_lens = xrealloc(r->alias_lens, r->capalias * sizeof *r->alias_lens);
            r->alias_mods = xrealloc(r->alias_mods, r->capalias * sizeof *r->alias_mods);
        }
        r->alias_names[r->nalias] = alias;
        r->alias_lens[r->nalias] = alen;
        r->alias_mods[r->nalias] = target;
        r->nalias++;
        (void)nimp;
    }
}

static void resolve_init(Resolver *r, const TomAst *ast, TomResolution *res, TomDiagList *diags,
                         TomProgram *prog, TomModule *module) {
    memset(res, 0, sizeof *res);
    res->nnodes = ast->count;
    res->node_sym = calloc(ast->count ? ast->count : 1, sizeof *res->node_sym);
    res->node_xmod = calloc(ast->count ? ast->count : 1, sizeof *res->node_xmod);
    res->captures = calloc(ast->count ? ast->count : 1, sizeof *res->captures);
    if (!res->node_sym || !res->node_xmod || !res->captures) exit(70);
    res->prog = prog;
    res->module = module;
    memset(r, 0, sizeof *r);
    r->ast = ast;
    r->res = res;
    r->diags = diags;
    r->prog = prog;
    r->module = module;
    const TomNodeList *items = &ast->root->list;
    r->decl_dup = calloc(items->count ? items->count : 1, sizeof *r->decl_dup);
    if (!r->decl_dup) exit(70);
    build_aliases(r);
}

/* Phase A : prélude, noms de variants, noms de types, noms de traits. */
static void resolve_decls_a(Resolver *r) {
    TomResolution *res = r->res;
    TomDiagList *diags = r->diags;
    const TomNodeList *items = &r->ast->root->list;
    tom_prelude_init();
    for (int b = 0; b < TOM_B__COUNT; b++) {
        const char *nm = tom_builtin((TomBuiltinId)b)->name;
        uint32_t s = new_symbol(r, TOM_SYM_BUILTIN, nm, (uint32_t)strlen(nm), NULL);
        res->syms[s].builtin = (TomBuiltinId)b;
        declare(r, s, r->ast->root->span);
    }
    for (int k = 0; k < TOM_C__COUNT; k++) {
        const char *nm = tom_ctor_names[k];
        uint32_t s = new_symbol(r, TOM_SYM_CTOR, nm, (uint32_t)strlen(nm), NULL);
        res->syms[s].ctor = (TomCtorId)k;
        declare(r, s, r->ast->root->span);
    }
    push_scope(r);
    /* Passe T0 : noms de variants (uniques dans tout le fichier). */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL || !d->is_enum) continue;
        for (size_t j = 0; j < d->list.count; j++) {
            const TomNode *v = d->list.items[j];
            bool dup = false;
            for (size_t k = 0; k < r->nvariants; k++)
                if (name_eq(v->name, v->name_len, r->variant_nodes[k]->name,
                            r->variant_nodes[k]->name_len)) {
                    dup = true;
                    break;
                }
            if (dup) {
                tom_diag_add(diags, "TOM-NAME-005", TOM_SEV_ERROR, v->span,
                             "les noms de variants sont uniques dans tout le fichier",
                             "le variant « %.*s » est déjà déclaré", (int)v->name_len, v->name);
            }
            if (r->nvariants == r->capvariants) {
                r->capvariants = r->capvariants ? r->capvariants * 2 : 16;
                r->variant_nodes =
                    xrealloc(r->variant_nodes, r->capvariants * sizeof *r->variant_nodes);
                r->variant_dup = xrealloc(r->variant_dup, r->capvariants * sizeof *r->variant_dup);
            }
            r->variant_nodes[r->nvariants] = v;
            r->variant_dup[r->nvariants] = dup;
            r->nvariants++;
        }
    }
    /* Passe T1a : noms de types (uniques dans le fichier).
     * 1.3 : les « extern type » partagent l'espace des noms de types. */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL && d->kind != TOM_N_EXTERN_TYPE) continue;
        bool dup = is_builtin_type_name(d->name, d->name_len) ||
                   tom_type_decl_of(res, d->name, d->name_len) != NULL;
        if (!dup) {
            for (size_t k = 0; k < r->nvariants; k++)
                if (name_eq(d->name, d->name_len, r->variant_nodes[k]->name,
                            r->variant_nodes[k]->name_len)) {
                    dup = true;
                    break;
                }
        }
        if (dup) {
            tom_diag_add(diags, "TOM-NAME-005", TOM_SEV_ERROR, d->span,
                         "les noms de types sont uniques dans le fichier",
                         "le type « %.*s » est déjà déclaré", (int)d->name_len, d->name);
            r->decl_dup[i] = true;
            continue;
        }
        register_type(r, d);
    }
    /* 0.5 : noms de traits (uniques dans le fichier, et distincts des
     * noms de types : les deux se référencent par le même espace). */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TRAIT) continue;
        bool dup = is_builtin_type_name(d->name, d->name_len) ||
                   tom_type_decl_of(res, d->name, d->name_len) != NULL;
        if (!dup)
            for (size_t k = 0; k < res->ntraits; k++)
                if (name_eq(d->name, d->name_len, res->traits[k].name,
                            res->traits[k].name_len))
                    dup = true;
        if (dup) {
            tom_diag_add(diags, "TOM-NAME-005", TOM_SEV_ERROR, d->span,
                         "les noms de traits sont uniques dans le fichier",
                         "le trait « %.*s » est déjà déclaré", (int)d->name_len, d->name);
            continue;
        }
        register_trait(r, d);
    }
}

/* Phase B : paramètres/champs des types, constructeurs, fonctions,
 * implémentations de traits. */
static void resolve_decls_b(Resolver *r) {
    TomResolution *res = r->res;
    TomDiagList *diags = r->diags;
    const TomNodeList *items = &r->ast->root->list;
    /* Passe T1b : paramètres de type, champs et types des charges. */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL || r->decl_dup[i]) continue;
        r->tparams = &d->list3;
        check_type_params(r, &d->list3);
        if (!d->is_enum) {
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *f = d->list.items[j];
                bool dup = false;
                for (size_t k = 0; k < j; k++)
                    if (name_eq(f->name, f->name_len, d->list.items[k]->name,
                                d->list.items[k]->name_len)) {
                        dup = true;
                        break;
                    }
                if (dup)
                    tom_diag_add(diags, "TOM-NAME-005", TOM_SEV_ERROR, f->span,
                                 "les champs sont uniques dans leur struct",
                                 "le champ « %.*s » est déjà déclaré dans ce struct",
                                 (int)f->name_len, f->name);
                check_type(r, f->a);
            }
        } else {
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *v = d->list.items[j];
                for (size_t k = 0; k < v->list.count; k++) check_type(r, v->list.items[k]);
            }
        }
        r->tparams = NULL;
    }
    /* Passe T2 : constructeurs de variants et de structs. */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL || r->decl_dup[i]) continue;
        if (d->is_enum) {
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *v = d->list.items[j];
                size_t k = 0;
                while (k < r->nvariants && r->variant_nodes[k] != v) k++;
                if (k < r->nvariants && r->variant_dup[k]) continue;
                uint32_t s = new_symbol(r, TOM_SYM_USER_CTOR, v->name, v->name_len, v);
                res->syms[s].type_decl = d;
                res->syms[s].ctor_index = (uint32_t)j;
                declare(r, s, v->span);
            }
        } else {
            uint32_t s = new_symbol(r, TOM_SYM_USER_CTOR, d->name, d->name_len, d);
            res->syms[s].type_decl = d;
            res->syms[s].ctor_index = 0;
            declare(r, s, d->span);
        }
    }
    /* Signatures des traits : paramètres de type du trait (aucun en
     * 0.5 : les traits ne sont pas génériques), « Self » admis. */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TRAIT) continue;
        r->in_self_ctx = true;
        for (size_t j = 0; j < d->list.count; j++) {
            const TomNode *sig = d->list.items[j];
            for (size_t k = 0; k < sig->list.count; k++) check_type(r, sig->list.items[k]->a);
            check_type(r, sig->a);
        }
        r->in_self_ctx = false;
    }
    /* Fonctions de niveau fichier, toutes déclarées d'abord (OD-045).
     * 0.6 (OD-079) : les déclarations « extern def » (TOM_N_EXTERN)
     * sont des symboles de fonction comme les autres (impures, sans
     * corps) ; decl pointe le nœud EXTERN, ce qui les distingue dans
     * les passes aval. Leurs types de signature sont contrôlés ici,
     * comme ceux des signatures de trait. */
    const TomNodeList *fns = &r->ast->root->list;
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind != TOM_N_FUNC && f->kind != TOM_N_EXTERN) continue;
        if (f->kind == TOM_N_EXTERN) {
            for (size_t k = 0; k < f->list.count; k++) check_type(r, f->list.items[k]->a);
            check_type(r, f->a);
        }
        uint32_t s = new_symbol(r, TOM_SYM_FUNC, f->name, f->name_len, f);
        size_t before = diags->count;
        declare(r, s, f->span);
        bool redeclared = diags->count > before &&
                          strcmp(diags->items[diags->count - 1].code, "TOM-NAME-002") == 0;
        if (!redeclared && f->kind == TOM_N_FUNC && f->name_len == 4 &&
            memcmp(f->name, "main", 4) == 0)
            res->main_fn = f;
    }
    /* ZÊTA : déclarations « zeta » et « chain » de niveau fichier,
     * déclarées comme les fonctions (visibles dans tout le fichier,
     * OD-045). Leurs signatures et leurs membres droits sont résolus
     * dans la phase des corps. */
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind != TOM_N_ZETA_DECL && f->kind != TOM_N_CHAIN_DECL) continue;
        uint32_t s = new_symbol(r, f->kind == TOM_N_ZETA_DECL ? TOM_SYM_ZETA : TOM_SYM_CHAIN,
                                f->name, f->name_len, f);
        declare(r, s, f->span);
    }
    /* 0.5 : alias en collision avec une déclaration du fichier
     * (TOM-NAME-009, résumé du registre). */
    for (size_t a = 0; a < r->nalias; a++) {
        for (size_t i = 0; i < res->nsyms; i++) {
            const TomSymbol *s = &res->syms[i];
            if ((s->kind == TOM_SYM_FUNC || s->kind == TOM_SYM_USER_CTOR) &&
                name_eq(r->alias_names[a], r->alias_lens[a], s->name, s->name_len)) {
                tom_diag_add(diags, "TOM-NAME-009", TOM_SEV_ERROR, s->decl->span,
                             "renommer la déclaration ou importer sous un autre chemin",
                             "l'alias « %.*s » est déjà pris par une déclaration du fichier",
                             (int)r->alias_lens[a], r->alias_names[a]);
                break;
            }
        }
    }
    /* 0.5 : implémentations de traits — résolution du trait, du type
     * cible, règle d'orphelin (OD-072), registre du programme. */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *im = items->items[i];
        if (im->kind != TOM_N_IMPL) continue;
        r->tparams = &im->list3;
        check_type_params(r, &im->list3);
        /* Trait : propre unité, ou qualifié par un alias. */
        const TomNode *trait = NULL;
        const TomModule *trait_mod = r->module;
        if (im->mod) {
            TomModule *m = alias_module(r, im->mod, im->mod_len);
            trait = trait_decl_of(m, im->name, im->name_len);
            trait_mod = m;
            if (trait && !trait->is_pub)
                tom_diag_add(diags, "TOM-NAME-006", TOM_SEV_ERROR, im->span,
                             "déclarer le trait avec « pub » dans son module",
                             "le trait « %.*s.%.*s » n'est pas public", (int)im->mod_len, im->mod,
                             (int)im->name_len, im->name);
        } else {
            for (size_t k = 0; k < res->ntraits; k++)
                if (name_eq(im->name, im->name_len, res->traits[k].name,
                            res->traits[k].name_len))
                    trait = res->traits[k].decl;
        }
        if (!trait)
            tom_diag_add(diags, "TOM-NAME-001", TOM_SEV_ERROR, im->span, NULL,
                         "trait inconnu « %.*s »", (int)im->name_len, im->name);
        /* Type cible. */
        r->in_self_ctx = true;
        check_type(r, im->a);
        r->in_self_ctx = false;
        /* Règle d'orphelin : module du trait ou module du type. Les
         * types primitifs, Option, Result et Array appartiennent au
         * module racine « std » : seuls les modules de la bibliothèque
         * standard (is_std) les possèdent. */
        if (trait) {
            const TomNode *target = im->a;
            bool orphan_ok = trait_mod == r->module;
            if (!orphan_ok && target && !target->mod &&
                !(target->name_len == 2 && memcmp(target->name, "fn", 2) == 0)) {
                const TomTypeInfo *info = tom_type_decl_of(res, target->name, target->name_len);
                if (info) orphan_ok = true; /* type de cette unité */
            }
            if (!orphan_ok && target && target->mod) {
                TomModule *m = alias_module(r, target->mod, target->mod_len);
                if (m == r->module) orphan_ok = true;
            }
            if (!orphan_ok && target && !target->mod && r->module && r->module->is_std) {
                TomType dummy;
                int arity = 0;
                int k = tom_type_lookup(target->name, target->name_len, &dummy, &arity);
                if (k != 0) orphan_ok = true; /* primitif/Option/Result/Array, module std */
            }
            if (!orphan_ok)
                tom_diag_add(diags, "TOM-NAME-011", TOM_SEV_ERROR, im->span,
                             "déplacer l'implémentation dans le module du trait ou du type",
                             "implémentation orpheline : ni le trait ni le type n'appartiennent "
                             "à ce module");
        }
        /* Les définitions : leurs signatures sont vérifiées par le
         * typecheck (TOM-TYPE-019) ; ici, les types des paramètres et
         * du retour sont seulement contrôlés (noms connus). */
        r->in_self_ctx = true;
        for (size_t j = 0; j < im->list.count; j++) {
            const TomNode *f = im->list.items[j];
            for (size_t k = 0; k < f->list.count; k++) check_type(r, f->list.items[k]->a);
            check_type(r, f->a);
        }
        r->in_self_ctx = false;
        r->tparams = NULL;
        if (res->nimpls == res->capimpls) {
            res->capimpls = res->capimpls ? res->capimpls * 2 : 8;
            res->impls = xrealloc(res->impls, res->capimpls * sizeof *res->impls);
        }
        res->impls[res->nimpls].mod = r->module;
        res->impls[res->nimpls].impl = im;
        res->impls[res->nimpls].trait_mod = trait_mod;
        res->impls[res->nimpls].trait = trait;
        res->nimpls++;
    }
}

/* Corps des fonctions et des implémentations. */
static void resolve_bodies(Resolver *r, bool require_main) {
    TomResolution *res = r->res;
    TomDiagList *diags = r->diags;
    const TomNodeList *fns = &r->ast->root->list;
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind == TOM_N_IMPL) {
            /* Les méthodes d'un impl se résolvent comme des fonctions,
             * avec les paramètres de type de l'impl et « Self » lié au
             * type cible par le typecheck (pas un nom résolu ici). */
            for (size_t j = 0; j < f->list.count; j++) {
                const TomNode *m = f->list.items[j];
                push_scope(r);
                r->has_result_sym = false;
                r->result_sym = 0;
                r->tparams = &f->list3;
                for (size_t k = 0; k < m->list.count; k++) {
                    const TomNode *prm = m->list.items[k];
                    uint32_t s = new_symbol(r, TOM_SYM_PARAM, prm->name, prm->name_len, prm);
                    declare(r, s, prm->span);
                }
                stmts(r, &m->list2);
                r->tparams = NULL;
                pop_scope(r);
            }
            continue;
        }
        if (f->kind == TOM_N_ZETA_DECL) {
            /* ZÊTA : corps résolu comme un corps de fonction, avec les
             * ressources de contexte déclarées en plus des paramètres,
             * avant toutes les instructions (les clauses de tête, dans
             * n'importe quel ordre, peuvent les référencer). */
            push_scope(r);
            r->has_result_sym = false;
            r->result_sym = 0;
            r->tparams = &f->list3;
            check_type_params(r, &f->list3);
            for (size_t j = 0; j < f->list.count; j++) {
                const TomNode *prm = f->list.items[j];
                check_type(r, prm->a);
                uint32_t s = new_symbol(r, TOM_SYM_PARAM, prm->name, prm->name_len, prm);
                declare(r, s, prm->span);
            }
            for (size_t j = 0; j < f->list2.count; j++) {
                const TomNode *cl = f->list2.items[j];
                if (cl->kind != TOM_N_ZETA_CLAUSE || cl->op != TOM_TK_KW_CONTEXT) continue;
                for (size_t k = 0; k < cl->list.count; k++) {
                    const TomNode *rn = cl->list.items[k];
                    check_type(r, rn->a);
                    uint32_t s = new_symbol(r, TOM_SYM_PARAM, rn->name, rn->name_len, rn);
                    declare(r, s, rn->span);
                }
            }
            check_type(r, f->a);
            stmts(r, &f->list2);
            r->tparams = NULL;
            pop_scope(r);
            continue;
        }
        if (f->kind == TOM_N_CHAIN_DECL) {
            /* ZÊTA : le membre droit se résout au niveau fichier. */
            expr(r, f->a);
            continue;
        }
        if (f->kind != TOM_N_FUNC) continue;
        push_scope(r);
        r->has_result_sym = false;
        r->result_sym = 0;
        r->tparams = &f->list3;
        check_type_params(r, &f->list3);
        for (size_t j = 0; j < f->list.count; j++) {
            const TomNode *prm = f->list.items[j];
            check_type(r, prm->a);
            uint32_t s = new_symbol(r, TOM_SYM_PARAM, prm->name, prm->name_len, prm);
            declare(r, s, prm->span);
        }
        check_type(r, f->a);
        stmts(r, &f->list2);
        r->tparams = NULL;
        pop_scope(r);
    }
    if (require_main && !res->main_fn)
        tom_diag_add(diags, "TOM-NAME-004", TOM_SEV_ERROR, r->ast->root->span,
                     "ajouter def main() -> Int (OD-040)", "point d'entrée main absent");
}

static void resolve_cleanup(Resolver *r) {
    pop_scope(r);
    table_free(&r->table);
    free(r->declared);
    free(r->scope_marks);
    free(r->variant_nodes);
    free(r->variant_dup);
    free(r->decl_dup);
    free(r->alias_names);
    free(r->alias_lens);
    free(r->alias_mods);
    free(r->lambda_depths);
    free(r->lambda_nodes);
}

bool tom_resolve(const TomAst *ast, TomResolution *res, TomDiagList *diags) {
    size_t errors_before = diags->error_count;
    Resolver r;
    resolve_init(&r, ast, res, diags, NULL, NULL);
    resolve_decls_a(&r);
    resolve_decls_b(&r);
    resolve_bodies(&r, true);
    resolve_cleanup(&r);
    return diags->error_count == errors_before;
}

bool tom_resolve_program(TomProgram *prog) {
    size_t n = prog->nmodules;
    Resolver *rs = calloc(n ? n : 1, sizeof *rs);
    if (!rs) exit(70);
    bool ok = true;
    for (size_t i = 0; i < n; i++) {
        TomModule *m = prog->modules[i];
        size_t before = m->diags.error_count;
        resolve_init(&rs[i], &m->ast, &m->res, &m->diags, prog, m);
        if (m->diags.error_count != before) ok = false;
    }
    for (size_t i = 0; i < n; i++) {
        TomModule *m = prog->modules[i];
        size_t before = m->diags.error_count;
        resolve_decls_a(&rs[i]);
        if (m->diags.error_count != before) ok = false;
    }
    for (size_t i = 0; i < n; i++) {
        TomModule *m = prog->modules[i];
        size_t before = m->diags.error_count;
        resolve_decls_b(&rs[i]);
        if (m->diags.error_count != before) ok = false;
    }
    /* Registre programme des implémentations. */
    for (size_t i = 0; i < n; i++) {
        TomModule *m = prog->modules[i];
        for (size_t j = 0; j < m->res.nimpls; j++) {
            if (prog->nimpls == prog->capimpls) {
                prog->capimpls = prog->capimpls ? prog->capimpls * 2 : 16;
                prog->impls = xrealloc(prog->impls, prog->capimpls * sizeof *prog->impls);
            }
            prog->impls[prog->nimpls++] = m->res.impls[j];
        }
    }
    for (size_t i = 0; i < n; i++) {
        TomModule *m = prog->modules[i];
        size_t before = m->diags.error_count;
        resolve_bodies(&rs[i], m == prog->entry && prog->require_main);
        if (m->diags.error_count != before) ok = false;
    }
    for (size_t i = 0; i < n; i++) resolve_cleanup(&rs[i]);
    free(rs);
    return ok;
}

uint32_t tom_module_index(const TomProgram *prog, const TomModule *m) {
    if (!prog || !m) return 0;
    for (size_t i = 0; i < prog->nmodules; i++)
        if (prog->modules[i] == m) return (uint32_t)i;
    return 0;
}

const TomTypeInfo *tom_type_decl_of_mod(const TomProgram *prog, const char *mod,
                                        uint32_t mod_len, const char *name, uint32_t len) {
    if (!prog) return NULL;
    for (size_t i = 0; i < prog->nmodules; i++) {
        const TomModule *m = prog->modules[i];
        if (m->name_len == mod_len && memcmp(m->name, mod, mod_len) == 0)
            return tom_type_decl_of(&m->res, name, len);
    }
    return NULL;
}

const TomSymbol *tom_symbol_of(const TomResolution *res, const TomNode *n) {
    if (!n || n->id >= res->nnodes || !res->node_sym[n->id]) return NULL;
    return &res->syms[res->node_sym[n->id] - 1];
}

const TomSymbol *tom_symbol_of_x(const TomResolution *res, const TomNode *n,
                                 const TomModule **mod_out) {
    if (mod_out) *mod_out = res->module;
    if (!n || n->id >= res->nnodes || !res->node_sym[n->id]) return NULL;
    if (res->node_xmod && res->node_xmod[n->id] && res->prog) {
        const TomModule *m = res->prog->modules[res->node_xmod[n->id] - 1];
        if (mod_out) *mod_out = m;
        return &m->res.syms[res->node_sym[n->id] - 1];
    }
    return &res->syms[res->node_sym[n->id] - 1];
}

void tom_resolution_free(TomResolution *res) {
    free(res->syms);
    free(res->node_sym);
    free(res->node_xmod);
    free(res->types);
    free(res->traits);
    free(res->impls);
    if (res->captures) {
        for (size_t i = 0; i < res->nnodes; i++) free(res->captures[i].syms);
        free(res->captures);
    }
    memset(res, 0, sizeof *res);
}
