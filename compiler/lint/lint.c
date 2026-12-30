#include "lint.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    const TomResolution *res;
    TomDiagList *diags;
    uint32_t *reads;  /* par symbole */
    uint32_t *writes; /* par symbole */
    size_t count;
} Linter;

static uint32_t sym_index(const Linter *l, const TomNode *n) {
    if (!n || n->id >= l->res->nnodes) return 0;
    return l->res->node_sym[n->id]; /* indice + 1, 0 : aucun */
}

static bool is_comparison(TomTokenKind op) {
    return op == TOM_TK_EQ || op == TOM_TK_NE || op == TOM_TK_LT || op == TOM_TK_LE ||
           op == TOM_TK_GT || op == TOM_TK_GE;
}

static void walk(Linter *l, const TomNode *n);

static void walk_list(Linter *l, const TomNodeList *list) {
    for (size_t i = 0; i < list->count; i++) walk(l, list->items[i]);
}

/* Même règle que la passe 4 (stmt_returns) : l'instruction ne rend jamais
 * la main à la suivante. Copie volontaire : le lint ne dépend pas des
 * détails internes du type checker. */
static bool list_exits(const TomNodeList *list);

/* Un break qui cible cette boucle (DR-04) : on descend dans if et match,
 * mais pas dans un while/for imbriqué (ses break ciblent la boucle interne). */
static bool list_contains_break(const TomNodeList *l);

static bool stmt_contains_break(const TomNode *n) {
    switch (n->kind) {
    case TOM_N_BREAK: return true;
    case TOM_N_WHILE:
    case TOM_N_FOR: return false;
    case TOM_N_UNSAFE: return list_contains_break(&n->list);
    case TOM_N_IF:
        for (size_t i = 0; i < n->list.count; i++)
            if (list_contains_break(&n->list.items[i]->list)) return true;
        return list_contains_break(&n->list2);
    case TOM_N_MATCH:
        for (size_t i = 0; i < n->list.count; i++)
            if (list_contains_break(&n->list.items[i]->list)) return true;
        return false;
    default: return false;
    }
}

static bool list_contains_break(const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++)
        if (stmt_contains_break(l->items[i])) return true;
    return false;
}

static bool stmt_exits(const TomNode *n) {
    switch (n->kind) {
    case TOM_N_RETURN: return true;
    case TOM_N_IF:
        if (!n->has_else) return false;
        for (size_t i = 0; i < n->list.count; i++)
            if (!list_exits(&n->list.items[i]->list)) return false;
        return list_exits(&n->list2);
    case TOM_N_WHILE:
        /* while true sans break qui le cible : ne se termine pas (DR-04). */
        return n->a->kind == TOM_N_BOOL && n->a->bool_value && !list_contains_break(&n->list);
    case TOM_N_MATCH:
        if (n->list.count == 0) return false;
        for (size_t i = 0; i < n->list.count; i++)
            if (!list_exits(&n->list.items[i]->list)) return false;
        return true;
    case TOM_N_UNSAFE: return list_exits(&n->list);
    default: return false;
    }
}

static bool list_exits(const TomNodeList *list) {
    for (size_t i = 0; i < list->count; i++)
        if (stmt_exits(list->items[i])) return true;
    return false;
}

static void check_block(Linter *l, const TomNodeList *body) {
    for (size_t i = 0; i + 1 < body->count; i++) {
        if (stmt_exits(body->items[i])) {
            const TomNode *dead = body->items[i + 1];
            tom_diag_add(l->diags, "TOM-LINT-003", TOM_SEV_WARNING, dead->span,
                         "supprimer ce code ou revoir la condition qui le précède",
                         "instruction inaccessible");
            tom_diag_label(l->diags, body->items[i]->span, "le flot de contrôle s'arrête ici");
            l->count++;
            return; /* un seul avertissement par bloc */
        }
    }
}

static void walk(Linter *l, const TomNode *n) {
    if (!n) return;
    switch (n->kind) {
    case TOM_N_FUNC:
        check_block(l, &n->list2);
        walk_list(l, &n->list2);
        return;
    case TOM_N_ZETA_DECL:
        /* ZÊTA : même contrôle de code mort que les fonctions. */
        check_block(l, &n->list2);
        walk_list(l, &n->list2);
        return;
    case TOM_N_ZETA_REF: {
        /* ZÊTA : une référence « zeta nom » compte comme une lecture
         * du symbole de la zêta (base du TOM-LINT-006). */
        uint32_t s = sym_index(l, n);
        if (s) l->reads[s - 1]++;
        return;
    }
    case TOM_N_IF_BRANCH:
        walk(l, n->a);
        check_block(l, &n->list);
        walk_list(l, &n->list);
        return;
    case TOM_N_IF:
        walk_list(l, &n->list);
        check_block(l, &n->list2);
        walk_list(l, &n->list2);
        return;
    case TOM_N_WHILE:
    case TOM_N_FOR:
        walk(l, n->a);
        check_block(l, &n->list);
        walk_list(l, &n->list);
        return;
    case TOM_N_ARM:
        check_block(l, &n->list);
        walk_list(l, &n->list);
        return;
    case TOM_N_CONTRACT:
        walk(l, n->a);
        return;
    case TOM_N_ASSIGN: {
        /* La cible d'une affectation n'est pas une lecture mais une
         * ÉCRITURE. Écrire un champ ou un élément (e.champ = v,
         * a[i] = v) exige une liaison « let mut » (TOM-MUT-001) : c'est
         * donc une réaffectation au sens de TOM-LINT-002, faute de quoi
         * le lint demande de retirer un « mut » que le vérificateur de
         * types exige. La base d'une cible composée, elle, est lue
         * (l'objet ou le tableau), et l'indice aussi. */
        const TomNode *cible = n->a;
        bool composee = false;
        while (cible && (cible->kind == TOM_N_MEMBER || cible->kind == TOM_N_INDEX)) {
            composee = true;
            if (cible->kind == TOM_N_INDEX) walk(l, cible->b);
            cible = cible->a;
        }
        if (cible) {
            uint32_t s = sym_index(l, cible);
            if (s) {
                l->writes[s - 1]++;
                if (composee) l->reads[s - 1]++;
            }
        }
        walk(l, n->b);
        return;
    }
    case TOM_N_IDENT: {
        uint32_t s = sym_index(l, n);
        if (s) l->reads[s - 1]++;
        return;
    }
    case TOM_N_BINARY:
        if (is_comparison(n->op) && n->a && n->a->kind == TOM_N_UNARY &&
            n->a->op == TOM_TK_KW_NOT && n->a->parens == 0) {
            tom_diag_add(l->diags, "TOM-LINT-004", TOM_SEV_WARNING, n->span,
                         "écrire « (not a) == b » ou « not (a == b) » selon l'intention",
                         "« not » s'applique au seul opérande gauche de la comparaison "
                         "(OD-032)");
            l->count++;
        }
        walk(l, n->a);
        walk(l, n->b);
        return;
    default:
        walk(l, n->a);
        walk(l, n->b);
        walk_list(l, &n->list);
        walk_list(l, &n->list2);
        return;
    }
}

size_t tom_lint(const TomAst *ast, const TomResolution *res, TomDiagList *diags) {
    Linter l;
    memset(&l, 0, sizeof l);
    l.res = res;
    l.diags = diags;
    size_t ns = res->nsyms ? res->nsyms : 1;
    l.reads = calloc(ns, sizeof *l.reads);
    l.writes = calloc(ns, sizeof *l.writes);
    if (!l.reads || !l.writes) exit(70);
    walk(&l, ast->root);
    for (size_t i = 0; i < res->nsyms; i++) {
        const TomSymbol *s = &res->syms[i];
        /* ZÊTA (TOM-LINT-006) : zêta privée jamais référencée dans son
         * unité — un usage depuis une autre unité exige « pub ». */
        if (s->kind == TOM_SYM_ZETA && s->decl && !s->decl->is_pub &&
            s->name_len > 0 && s->name[0] != '_' && l.reads[i] == 0) {
            tom_diag_add(diags, "TOM-LINT-006", TOM_SEV_WARNING, s->decl->span,
                         "supprimer la zêta, la rendre « pub » si elle sert "
                         "ailleurs, ou préfixer son nom par « _ »",
                         "la zêta « %.*s » n'est jamais utilisée", (int)s->name_len,
                         s->name);
            l.count++;
            continue;
        }
        /* ZÊTA (TOM-LINT-007) : ressource de contexte déclarée mais
         * jamais lue dans le corps de la zêta. */
        if (s->kind == TOM_SYM_PARAM && s->decl && s->decl->kind == TOM_N_CTX_RES &&
            s->name_len > 0 && s->name[0] != '_' && l.reads[i] == 0) {
            tom_diag_add(diags, "TOM-LINT-007", TOM_SEV_WARNING, s->decl->span,
                         "retirer la ressource de la clause « context », ou "
                         "préfixer son nom par « _ »",
                         "la ressource de contexte « %.*s » n'est jamais lue",
                         (int)s->name_len, s->name);
            l.count++;
            continue;
        }
        if (s->kind != TOM_SYM_LOCAL || !s->decl || s->name_len == 0 || s->name[0] == '_')
            continue;
        if (l.reads[i] == 0) {
            tom_diag_add(diags, "TOM-LINT-001", TOM_SEV_WARNING, s->decl->span,
                         "supprimer la variable ou préfixer son nom par « _ »",
                         "la variable « %.*s » n'est jamais lue", (int)s->name_len, s->name);
            l.count++;
        } else if (s->is_mut && l.writes[i] == 0) {
            tom_diag_add(diags, "TOM-LINT-002", TOM_SEV_WARNING, s->decl->span,
                         "retirer « mut »",
                         "« %.*s » est déclarée avec let mut mais jamais réaffectée",
                         (int)s->name_len, s->name);
            l.count++;
        }
    }
    free(l.reads);
    free(l.writes);
    return l.count;
}
