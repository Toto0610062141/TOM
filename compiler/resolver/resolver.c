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
    r->res->node_sym[ident->id] = e->stack[e->n - 1].sym + 1;
}

/* Noms de types pris avant toute déclaration utilisateur : primitifs,
 * opaques, Option, Result, Array (0.3) et noms seulement déclarés. */
static bool is_builtin_type_name(const char *name, uint32_t len) {
    static const char *const names[] = {"Int", "UInt", "Float", "Bool", "String", "Unit",
                                        "IoError", "ParseError", "Option", "Result", "Array",
                                        "Map", "Instant", "Duration"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
        if (strlen(names[i]) == len && memcmp(name, names[i], len) == 0) return true;
    return false;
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
    }
}

static void check_type(Resolver *r, const TomNode *t) {
    if (!t) return;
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
        expr(r, n->a);
        for (size_t i = 0; i < n->list3.count; i++) check_type(r, n->list3.items[i]);
        for (size_t i = 0; i < n->list.count; i++) expr(r, n->list.items[i]);
        break;
    case TOM_N_MEMBER: expr(r, n->a); break; /* le nom de membre n'est pas résolu */
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < n->list.count; i++) expr(r, n->list.items[i]);
        break;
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
    info->ntype_params = (uint32_t)d->list3.count;
}

bool tom_resolve(const TomAst *ast, TomResolution *res, TomDiagList *diags) {
    memset(res, 0, sizeof *res);
    res->nnodes = ast->count;
    res->node_sym = calloc(ast->count ? ast->count : 1, sizeof *res->node_sym);
    if (!res->node_sym) exit(70);
    Resolver r;
    memset(&r, 0, sizeof r);
    r.ast = ast;
    r.res = res;
    r.diags = diags;
    size_t errors_before = diags->error_count;
    const TomNodeList *items = &ast->root->list;
    r.decl_dup = calloc(items->count ? items->count : 1, sizeof *r.decl_dup);
    if (!r.decl_dup) exit(70);

    /* Portée 0 : prélude (fonctions et constructeurs). */
    tom_prelude_init();
    for (int b = 0; b < TOM_B__COUNT; b++) {
        const char *nm = tom_builtin((TomBuiltinId)b)->name;
        uint32_t s = new_symbol(&r, TOM_SYM_BUILTIN, nm, (uint32_t)strlen(nm), NULL);
        res->syms[s].builtin = (TomBuiltinId)b;
        declare(&r, s, ast->root->span);
    }
    for (int k = 0; k < TOM_C__COUNT; k++) {
        const char *nm = tom_ctor_names[k];
        uint32_t s = new_symbol(&r, TOM_SYM_CTOR, nm, (uint32_t)strlen(nm), NULL);
        res->syms[s].ctor = (TomCtorId)k;
        declare(&r, s, ast->root->span);
    }
    /* Portée 1 : déclarations de niveau fichier, toutes visibles dans tout
     * le fichier (OD-045). Les déclarations de types sont traitées avant
     * les fonctions : leurs noms doivent être connus quand on vérifie les
     * annotations, y compris pour une référence à un type déclaré plus bas.
     * Seuls les TOM_N_FUNC sont des fonctions ; les TOM_N_TYPE_DECL ne
     * sont jamais traités comme tels (correctif segfault 0.3). */
    push_scope(&r);
    /* Passe T0 : noms de variants (uniques dans tout le fichier). */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL || !d->is_enum) continue;
        for (size_t j = 0; j < d->list.count; j++) {
            const TomNode *v = d->list.items[j];
            bool dup = false;
            for (size_t k = 0; k < r.nvariants; k++)
                if (name_eq(v->name, v->name_len, r.variant_nodes[k]->name,
                            r.variant_nodes[k]->name_len)) {
                    dup = true;
                    break;
                }
            if (dup) {
                tom_diag_add(diags, "TOM-NAME-005", TOM_SEV_ERROR, v->span,
                             "les noms de variants sont uniques dans tout le fichier",
                             "le variant « %.*s » est déjà déclaré", (int)v->name_len, v->name);
            }
            if (r.nvariants == r.capvariants) {
                r.capvariants = r.capvariants ? r.capvariants * 2 : 16;
                r.variant_nodes =
                    xrealloc(r.variant_nodes, r.capvariants * sizeof *r.variant_nodes);
                r.variant_dup = xrealloc(r.variant_dup, r.capvariants * sizeof *r.variant_dup);
            }
            r.variant_nodes[r.nvariants] = v;
            r.variant_dup[r.nvariants] = dup;
            r.nvariants++;
        }
    }
    /* Passe T1a : noms de types (uniques dans le fichier). */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL) continue;
        bool dup = is_builtin_type_name(d->name, d->name_len) ||
                   tom_type_decl_of(res, d->name, d->name_len) != NULL;
        if (!dup) {
            for (size_t k = 0; k < r.nvariants; k++)
                if (name_eq(d->name, d->name_len, r.variant_nodes[k]->name,
                            r.variant_nodes[k]->name_len)) {
                    dup = true;
                    break;
                }
        }
        if (dup) {
            tom_diag_add(diags, "TOM-NAME-005", TOM_SEV_ERROR, d->span,
                         "les noms de types sont uniques dans le fichier",
                         "le type « %.*s » est déjà déclaré", (int)d->name_len, d->name);
            r.decl_dup[i] = true;
            continue;
        }
        register_type(&r, d);
    }
    /* Passe T1b : paramètres de type, champs (uniques par struct) et types
     * des charges/champs de chaque déclaration. */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL || r.decl_dup[i]) continue;
        r.tparams = &d->list3;
        check_type_params(&r, &d->list3);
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
                check_type(&r, f->a);
            }
        } else {
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *v = d->list.items[j];
                for (size_t k = 0; k < v->list.count; k++) check_type(&r, v->list.items[k]);
            }
        }
        r.tparams = NULL;
    }
    /* Passe T2 : constructeurs de variants et de structs, symboles
     * appelables de la portée de niveau fichier (comme Some/Ok/Err). */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL || r.decl_dup[i]) continue;
        if (d->is_enum) {
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *v = d->list.items[j];
                /* Un variant redéfini (TOM-NAME-005, passe T0) n'est pas
                 * redéclaré ici, pour ne pas ajouter un TOM-NAME-002. */
                size_t k = 0;
                while (k < r.nvariants && r.variant_nodes[k] != v) k++;
                if (k < r.nvariants && r.variant_dup[k]) continue;
                uint32_t s = new_symbol(&r, TOM_SYM_USER_CTOR, v->name, v->name_len, v);
                res->syms[s].type_decl = d;
                res->syms[s].ctor_index = (uint32_t)j;
                declare(&r, s, v->span);
            }
        } else {
            uint32_t s = new_symbol(&r, TOM_SYM_USER_CTOR, d->name, d->name_len, d);
            res->syms[s].type_decl = d;
            res->syms[s].ctor_index = 0;
            declare(&r, s, d->span);
        }
    }
    /* Portée 1 (suite) : fonctions de niveau fichier, toutes déclarées
     * d'abord (OD-045). */
    const TomNodeList *fns = &ast->root->list;
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind != TOM_N_FUNC) continue;
        uint32_t s = new_symbol(&r, TOM_SYM_FUNC, f->name, f->name_len, f);
        size_t before = diags->count;
        declare(&r, s, f->span);
        bool redeclared = diags->count > before &&
                          strcmp(diags->items[diags->count - 1].code, "TOM-NAME-002") == 0;
        if (!redeclared && f->name_len == 4 && memcmp(f->name, "main", 4) == 0) res->main_fn = f;
    }
    /* Portée 2 : paramètres et corps d'une même fonction (OD-044). Les
     * paramètres de type de la fonction sont visibles dans ses signatures. */
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        if (f->kind != TOM_N_FUNC) continue;
        push_scope(&r);
        r.has_result_sym = false;
        r.result_sym = 0;
        r.tparams = &f->list3;
        check_type_params(&r, &f->list3);
        for (size_t j = 0; j < f->list.count; j++) {
            const TomNode *prm = f->list.items[j];
            check_type(&r, prm->a);
            uint32_t s = new_symbol(&r, TOM_SYM_PARAM, prm->name, prm->name_len, prm);
            declare(&r, s, prm->span);
        }
        check_type(&r, f->a);
        /* Les paramètres de type restent visibles dans le corps : un appel
         * générique récursif f[T](...) ou une annotation « x: T » s'y
         * réfèrent (correctif 0.3 codegen : r.tparams était remis à NULL
         * avant stmts, ce qui rejetait ces usages en TOM-NAME-001). */
        stmts(&r, &f->list2);
        r.tparams = NULL;
        pop_scope(&r);
    }
    pop_scope(&r);

    if (!res->main_fn)
        tom_diag_add(diags, "TOM-NAME-004", TOM_SEV_ERROR, ast->root->span,
                     "ajouter def main() -> Int (OD-040)", "point d'entrée main absent");

    table_free(&r.table);
    free(r.declared);
    free(r.scope_marks);
    free(r.variant_nodes);
    free(r.variant_dup);
    free(r.decl_dup);
    return diags->error_count == errors_before;
}

const TomSymbol *tom_symbol_of(const TomResolution *res, const TomNode *n) {
    if (!n || n->id >= res->nnodes || !res->node_sym[n->id]) return NULL;
    return &res->syms[res->node_sym[n->id] - 1];
}

void tom_resolution_free(TomResolution *res) {
    free(res->syms);
    free(res->node_sym);
    free(res->types);
    memset(res, 0, sizeof *res);
}
