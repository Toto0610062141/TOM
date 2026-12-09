/* TOM — résolution des noms. Règles ratifiées :
 * - OD-044 : redéclaration dans la même portée = TOM-NAME-002 ; paramètres et
 *   corps d'une fonction = une seule portée ; masquage d'une portée englobante
 *   = avertissement TOM-NAME-003.
 * - OD-045 : fonctions de niveau fichier visibles dans tout le fichier ;
 *   liaison locale visible à partir de l'instruction suivante.
 * - OD-058 : prélude = portée la plus externe.
 * - OD-040 : main obligatoire (TOM-NAME-004). */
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
    case TOM_SYM_FUNC: return "la fonction";
    case TOM_SYM_PARAM: return "le paramètre";
    case TOM_SYM_LOCAL: return "la variable";
    }
    return "le nom";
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

static void check_type(Resolver *r, const TomNode *t) {
    if (!t) return;
    TomType dummy;
    int arity = 0;
    if (tom_type_lookup(t->name, t->name_len, &dummy, &arity) == 0)
        tom_diag_add(r->diags, "TOM-NAME-001", TOM_SEV_ERROR, t->span,
                     "types disponibles : Int, UInt, Float, Bool, String, Unit, IoError, "
                     "ParseError, Option[T], Result[T, E]",
                     "type inconnu « %.*s »", (int)t->name_len, t->name);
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
        for (size_t i = 0; i < n->list.count; i++) expr(r, n->list.items[i]);
        break;
    case TOM_N_MEMBER: expr(r, n->a); break; /* le nom de membre n'est pas résolu */
    default: break;
    }
}

static void stmts(Resolver *r, const TomNodeList *l);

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
            push_scope(r); /* chaque branche est une portée ; le nom lié y vit */
            const TomNode *b = arm->a;
            if (b && !(b->name_len == 1 && b->name[0] == '_')) {
                uint32_t s = new_symbol(r, TOM_SYM_LOCAL, b->name, b->name_len, b);
                declare(r, s, b->span);
            }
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
    /* Portée 1 : fonctions de niveau fichier, toutes déclarées d'abord (OD-045). */
    push_scope(&r);
    const TomNodeList *fns = &ast->root->list;
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        uint32_t s = new_symbol(&r, TOM_SYM_FUNC, f->name, f->name_len, f);
        size_t before = diags->count;
        declare(&r, s, f->span);
        bool redeclared = diags->count > before &&
                          strcmp(diags->items[diags->count - 1].code, "TOM-NAME-002") == 0;
        if (!redeclared && f->name_len == 4 && memcmp(f->name, "main", 4) == 0) res->main_fn = f;
    }
    /* Portée 2 : paramètres et corps d'une même fonction (OD-044). */
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        push_scope(&r);
        for (size_t j = 0; j < f->list.count; j++) {
            const TomNode *prm = f->list.items[j];
            check_type(&r, prm->a);
            uint32_t s = new_symbol(&r, TOM_SYM_PARAM, prm->name, prm->name_len, prm);
            declare(&r, s, prm->span);
        }
        check_type(&r, f->a);
        stmts(&r, &f->list2);
        pop_scope(&r);
    }
    pop_scope(&r);

    if (!res->main_fn)
        tom_diag_add(diags, "TOM-NAME-004", TOM_SEV_ERROR, ast->root->span,
                     "ajouter def main() -> Int (OD-040)", "point d'entrée main absent");

    table_free(&r.table);
    free(r.declared);
    free(r.scope_marks);
    return diags->error_count == errors_before;
}

const TomSymbol *tom_symbol_of(const TomResolution *res, const TomNode *n) {
    if (!n || n->id >= res->nnodes || !res->node_sym[n->id]) return NULL;
    return &res->syms[res->node_sym[n->id] - 1];
}

void tom_resolution_free(TomResolution *res) {
    free(res->syms);
    free(res->node_sym);
    memset(res, 0, sizeof *res);
}
