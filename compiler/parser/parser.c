/* TOM — parser du sous-ensemble 0.1 (descente récursive). Voir parser.h
 * et docs/PARSER.md. Une production de grammar.ebnf = une fonction. */
#include "parser.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Allocation                                                          */

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n);
    if (!q) {
        fputs("tomc: mémoire insuffisante\n", stderr);
        exit(70);
    }
    return q;
}

static void list_push(TomNodeList *l, TomNode *n) {
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 4;
        l->items = xrealloc(l->items, l->cap * sizeof *l->items);
    }
    l->items[l->count++] = n;
}

/* ------------------------------------------------------------------ */
/* État                                                                */

typedef struct {
    const TomTokenList *toks;
    size_t pos;
    TomAst *ast;
    TomDiagList *diags;
    uint32_t prev_end;   /* fin du dernier token consommé */
    bool panic;          /* une erreur a déjà été signalée pour l'instruction courante */
    unsigned depth;
    bool depth_reported;
    unsigned loop_depth; /* boucles while/for englobantes (DR-04 : break/continue) */
} Parser;

static const TomToken *peek(const Parser *p) { return &p->toks->items[p->pos]; }

static bool at(const Parser *p, TomTokenKind k) { return peek(p)->kind == k; }

static const TomToken *advance(Parser *p) {
    const TomToken *t = peek(p);
    if (t->kind != TOM_TK_EOF) {
        p->prev_end = t->span.end;
        p->pos++;
    }
    return t;
}

static TomNode *node_new(Parser *p, TomNodeKind kind, const TomToken *first) {
    TomNode *n = calloc(1, sizeof *n);
    if (!n) {
        fputs("tomc: mémoire insuffisante\n", stderr);
        exit(70);
    }
    TomAst *ast = p->ast;
    if (ast->count == ast->cap) {
        ast->cap = ast->cap ? ast->cap * 2 : 64;
        ast->nodes = xrealloc(ast->nodes, ast->cap * sizeof *ast->nodes);
    }
    n->id = (uint32_t)ast->count;
    ast->nodes[ast->count++] = n;
    n->kind = kind;
    n->span = first->span;
    return n;
}

static TomNode *finish(Parser *p, TomNode *n) {
    if (p->prev_end > n->span.start) n->span.end = p->prev_end;
    return n;
}

static void set_name(TomNode *n, const TomToken *t) {
    n->name = t->text;
    n->name_len = t->text_len;
}

/* ------------------------------------------------------------------ */
/* Diagnostics                                                         */

static void describe(const TomToken *t, char *buf, size_t n) {
    switch (t->kind) {
    case TOM_TK_EOF: snprintf(buf, n, "la fin du fichier"); break;
    case TOM_TK_NEWLINE: snprintf(buf, n, "une fin de ligne"); break;
    case TOM_TK_INDENT: snprintf(buf, n, "une indentation"); break;
    case TOM_TK_DEDENT: snprintf(buf, n, "une fin de bloc"); break;
    case TOM_TK_IDENT: snprintf(buf, n, "l'identifiant « %.*s »", (int)t->text_len, t->text); break;
    case TOM_TK_INT:
    case TOM_TK_FLOAT: snprintf(buf, n, "le nombre « %.*s »", (int)t->text_len, t->text); break;
    case TOM_TK_STRING: snprintf(buf, n, "une chaîne"); break;
    case TOM_TK_RESERVED: snprintf(buf, n, "le mot réservé « %.*s »", (int)t->text_len, t->text); break;
    default: snprintf(buf, n, "« %s »", tom_token_kind_text(t->kind)); break;
    }
}

/* Signale une erreur sur t, sauf si une erreur est déjà en cours pour
 * l'instruction ou si t est un token ERROR (déjà signalé par le lexer). */
static void error_at(Parser *p, const TomToken *t, const char *code, const char *help,
                     const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 5, 6)))
#endif
    ;

static void error_at(Parser *p, const TomToken *t, const char *code, const char *help,
                     const char *fmt, ...) {
    if (p->panic || t->kind == TOM_TK_ERROR) {
        p->panic = true;
        return;
    }
    p->panic = true;
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    tom_diag_add(p->diags, code, TOM_SEV_ERROR, t->span, help, "%s", msg);
}

static void error_expected(Parser *p, const char *what) {
    char found[160];
    describe(peek(p), found, sizeof found);
    error_at(p, peek(p), "TOM-PARSE-001", NULL, "attendu : %s, trouvé : %s", what, found);
}

static void error_reserved(Parser *p, const TomToken *t) {
    const char *help = "mot réservé pour une version future (spec/keywords.txt)";
    if ((t->text_len == 2 && memcmp(t->text, "fn", 2) == 0) ||
        (t->text_len == 8 && memcmp(t->text, "function", 8) == 0))
        help = "les fonctions se déclarent avec « def » (OD-016)";
    error_at(p, t, "TOM-PARSE-004", help, "« %.*s » n'est pas supporté en 0.1",
             (int)t->text_len, t->text);
}

static bool expect(Parser *p, TomTokenKind k, const char *what) {
    if (at(p, k)) {
        advance(p);
        return true;
    }
    if (at(p, TOM_TK_RESERVED) && k == TOM_TK_IDENT) error_reserved(p, peek(p));
    else error_expected(p, what);
    return false;
}

static bool enter(Parser *p) {
    if (p->depth >= TOM_PARSE_MAX_DEPTH) {
        if (!p->depth_reported) {
            tom_diag_add(p->diags, "TOM-PARSE-006", TOM_SEV_ERROR, peek(p)->span,
                         "simplifier ou découper le code",
                         "imbrication trop profonde (limite d'implémentation : %d niveaux)",
                         TOM_PARSE_MAX_DEPTH);
            p->depth_reported = true;
        }
        p->panic = true;
        return false;
    }
    p->depth++;
    return true;
}

static void leave(Parser *p) { p->depth--; }

/* ------------------------------------------------------------------ */
/* Reprise après erreur                                                */

/* Saute un bloc complet : INDENT ... DEDENT équilibrés. */
static void skip_block(Parser *p) {
    if (!at(p, TOM_TK_INDENT)) return;
    advance(p);
    size_t depth = 1;
    while (depth > 0 && !at(p, TOM_TK_EOF)) {
        if (at(p, TOM_TK_INDENT)) depth++;
        else if (at(p, TOM_TK_DEDENT)) depth--;
        advance(p);
    }
}

/* Saute jusqu'à la fin de la ligne logique (NEWLINE consommé), puis le
 * bloc qu'elle ouvrait éventuellement. INDENT et DEDENT n'apparaissent
 * qu'en début de ligne : ils ne sont jamais consommés ici. */
static void sync_line(Parser *p) {
    while (!at(p, TOM_TK_NEWLINE) && !at(p, TOM_TK_EOF) && !at(p, TOM_TK_INDENT) &&
           !at(p, TOM_TK_DEDENT))
        advance(p);
    if (at(p, TOM_TK_NEWLINE)) advance(p);
    skip_block(p);
}

/* ------------------------------------------------------------------ */
/* Types                                                               */

static TomNode *parse_type(Parser *p) {
    if (!enter(p)) return NULL;
    TomNode *n = NULL;
    const TomToken *t = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de type")) goto out;
    n = node_new(p, TOM_N_TYPE, t);
    set_name(n, t);
    if (at(p, TOM_TK_LBRACKET)) {
        advance(p);
        do {
            TomNode *arg = parse_type(p);
            if (!arg) { n = NULL; goto out; }
            list_push(&n->list, arg);
        } while (at(p, TOM_TK_COMMA) && advance(p));
        if (!expect(p, TOM_TK_RBRACKET, "« ] »")) { n = NULL; goto out; }
    }
    finish(p, n);
out:
    leave(p);
    return n;
}

/* ------------------------------------------------------------------ */
/* Expressions (operators.toml)                                        */

static TomNode *parse_expr(Parser *p);

static TomNode *parse_primary(Parser *p) {
    const TomToken *t = peek(p);
    TomNode *n;
    switch (t->kind) {
    case TOM_TK_IDENT:
        advance(p);
        n = node_new(p, TOM_N_IDENT, t);
        set_name(n, t);
        return finish(p, n);
    case TOM_TK_INT:
    case TOM_TK_FLOAT:
    case TOM_TK_STRING:
        advance(p);
        n = node_new(p, t->kind == TOM_TK_INT ? TOM_N_INT
                        : t->kind == TOM_TK_FLOAT ? TOM_N_FLOAT : TOM_N_STRING, t);
        n->token = t;
        return finish(p, n);
    case TOM_TK_KW_TRUE:
    case TOM_TK_KW_FALSE:
        advance(p);
        n = node_new(p, TOM_N_BOOL, t);
        n->bool_value = t->kind == TOM_TK_KW_TRUE;
        return finish(p, n);
    case TOM_TK_LPAREN: {
        advance(p);
        TomNode *inner = parse_expr(p);
        if (!inner) return NULL;
        if (!expect(p, TOM_TK_RPAREN, "« ) »")) return NULL;
        inner->parens++;
        inner->span.start = t->span.start;
        inner->span.line = t->span.line;
        inner->span.column = t->span.column;
        return finish(p, inner);
    }
    case TOM_TK_LBRACKET:
        error_at(p, t, "TOM-PARSE-004", "littéraux de liste exclus du sous-ensemble 0.1 (OD-034)",
                 "littéral de liste non supporté en 0.1");
        return NULL;
    case TOM_TK_RESERVED:
        error_reserved(p, t);
        return NULL;
    default:
        error_expected(p, "une expression");
        return NULL;
    }
}

static TomNode *parse_postfix(Parser *p) {
    TomNode *e = parse_primary(p);
    while (e) {
        const TomToken *t = peek(p);
        if (t->kind == TOM_TK_LPAREN) {
            advance(p);
            TomNode *call = node_new(p, TOM_N_CALL, t);
            call->span = e->span;
            call->a = e;
            if (!at(p, TOM_TK_RPAREN)) {
                do {
                    TomNode *arg = parse_expr(p);
                    if (!arg) return NULL;
                    list_push(&call->list, arg);
                } while (at(p, TOM_TK_COMMA) && advance(p));
            }
            if (!expect(p, TOM_TK_RPAREN, "« , » ou « ) »")) return NULL;
            e = finish(p, call);
        } else if (t->kind == TOM_TK_DOT) {
            advance(p);
            const TomToken *name = peek(p);
            if (!expect(p, TOM_TK_IDENT, "un nom de membre")) return NULL;
            TomNode *m = node_new(p, TOM_N_MEMBER, t);
            m->span = e->span;
            m->a = e;
            set_name(m, name);
            e = finish(p, m);
        } else if (t->kind == TOM_TK_LBRACKET) {
            advance(p);
            TomNode *ix = node_new(p, TOM_N_INDEX, t);
            ix->span = e->span;
            ix->a = e;
            ix->b = parse_expr(p);
            if (!ix->b) return NULL;
            if (!expect(p, TOM_TK_RBRACKET, "« ] »")) return NULL;
            e = finish(p, ix);
        } else if (t->kind == TOM_TK_QUESTION) {
            advance(p);
            TomNode *q = node_new(p, TOM_N_TRY, t);
            q->span = e->span;
            q->a = e;
            e = finish(p, q);
        } else {
            break;
        }
    }
    return e;
}

static TomNode *parse_unary(Parser *p) {
    const TomToken *t = peek(p);
    if (t->kind == TOM_TK_KW_NOT || t->kind == TOM_TK_MINUS || t->kind == TOM_TK_PLUS) {
        if (!enter(p)) return NULL;
        advance(p);
        TomNode *operand = parse_unary(p);
        leave(p);
        if (!operand) return NULL;
        TomNode *n = node_new(p, TOM_N_UNARY, t);
        n->op = t->kind;
        n->a = operand;
        return finish(p, n);
    }
    return parse_postfix(p);
}

static TomNode *binary(Parser *p, const TomToken *op, TomNode *l, TomNode *r) {
    TomNode *n = node_new(p, TOM_N_BINARY, op);
    n->span = l->span;
    n->op = op->kind;
    n->a = l;
    n->b = r;
    return finish(p, n);
}

static TomNode *parse_mul(Parser *p) {
    TomNode *l = parse_unary(p);
    while (l && (at(p, TOM_TK_STAR) || at(p, TOM_TK_SLASH) || at(p, TOM_TK_PERCENT))) {
        const TomToken *op = advance(p);
        TomNode *r = parse_unary(p);
        if (!r) return NULL;
        l = binary(p, op, l, r);
    }
    return l;
}

static TomNode *parse_add(Parser *p) {
    TomNode *l = parse_mul(p);
    while (l && (at(p, TOM_TK_PLUS) || at(p, TOM_TK_MINUS))) {
        const TomToken *op = advance(p);
        TomNode *r = parse_mul(p);
        if (!r) return NULL;
        l = binary(p, op, l, r);
    }
    return l;
}

static bool is_compare(TomTokenKind k) {
    return k == TOM_TK_EQ || k == TOM_TK_NE || k == TOM_TK_LT || k == TOM_TK_LE ||
           k == TOM_TK_GT || k == TOM_TK_GE;
}

static TomNode *parse_compare(Parser *p) {
    TomNode *l = parse_add(p);
    if (!l || !is_compare(peek(p)->kind)) return l;
    const TomToken *op = advance(p);
    TomNode *r = parse_add(p);
    if (!r) return NULL;
    l = binary(p, op, l, r);
    if (is_compare(peek(p)->kind)) {
        error_at(p, peek(p), "TOM-PARSE-003", "écrire a < b and b < c",
                 "comparaisons chaînées interdites (opérateurs non associatifs)");
        return NULL;
    }
    return l;
}

static TomNode *parse_and(Parser *p) {
    TomNode *l = parse_compare(p);
    while (l && at(p, TOM_TK_KW_AND)) {
        const TomToken *op = advance(p);
        TomNode *r = parse_compare(p);
        if (!r) return NULL;
        l = binary(p, op, l, r);
    }
    return l;
}

static TomNode *parse_or(Parser *p) {
    TomNode *l = parse_and(p);
    while (l && at(p, TOM_TK_KW_OR)) {
        const TomToken *op = advance(p);
        TomNode *r = parse_and(p);
        if (!r) return NULL;
        l = binary(p, op, l, r);
    }
    return l;
}

static TomNode *parse_expr(Parser *p) {
    if (!enter(p)) return NULL;
    TomNode *e = parse_or(p);
    leave(p);
    return e;
}

/* ------------------------------------------------------------------ */
/* Instructions                                                        */

static TomNode *parse_statement(Parser *p);

/* block = NEWLINE INDENT statement { statement } DEDENT
 * En cas d'erreur avant INDENT, renvoie false après une reprise locale. */
static bool parse_block(Parser *p, TomNodeList *out) {
    if (!at(p, TOM_TK_NEWLINE)) {
        error_at(p, peek(p), "TOM-PARSE-005",
                 "placer le bloc à la ligne suivante, indenté de quatre espaces",
                 "bloc indenté attendu après « : »");
        sync_line(p);
        return false;
    }
    advance(p);
    if (!at(p, TOM_TK_INDENT)) {
        error_at(p, peek(p), "TOM-PARSE-005",
                 "indenter le bloc de quatre espaces ; un bloc ne peut pas être vide (OD-028)",
                 "bloc indenté attendu après « : »");
        return false;
    }
    if (!enter(p)) {
        skip_block(p);
        return false;
    }
    advance(p);
    while (!at(p, TOM_TK_DEDENT) && !at(p, TOM_TK_EOF)) {
        TomNode *s = parse_statement(p);
        if (s) list_push(out, s);
    }
    if (at(p, TOM_TK_DEDENT)) advance(p);
    leave(p);
    return true;
}

static bool end_statement(Parser *p) {
    if (at(p, TOM_TK_NEWLINE)) {
        advance(p);
        return true;
    }
    error_expected(p, "une fin de ligne après l'instruction");
    sync_line(p);
    return false;
}

static TomNode *parse_let(Parser *p) {
    const TomToken *kw = advance(p); /* let */
    TomNode *n = node_new(p, TOM_N_LET, kw);
    if (at(p, TOM_TK_KW_MUT)) {
        advance(p);
        n->is_mut = true;
    }
    const TomToken *name = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de variable")) return NULL;
    set_name(n, name);
    if (at(p, TOM_TK_COLON)) {
        advance(p);
        n->a = parse_type(p);
        if (!n->a) return NULL;
    }
    if (!expect(p, TOM_TK_ASSIGN, "« = »")) return NULL;
    n->b = parse_expr(p);
    if (!n->b) return NULL;
    return finish(p, n);
}

static bool is_assign_op(TomTokenKind k) {
    return k == TOM_TK_ASSIGN || k == TOM_TK_PLUS_ASSIGN || k == TOM_TK_MINUS_ASSIGN ||
           k == TOM_TK_STAR_ASSIGN || k == TOM_TK_SLASH_ASSIGN;
}

/* Expression seule ou affectation (cible = identifiant, OD-029). */
static TomNode *parse_expr_or_assign(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *e = parse_expr(p);
    if (!e) return NULL;
    if (!is_assign_op(peek(p)->kind)) {
        TomNode *s = node_new(p, TOM_N_EXPR_STMT, first);
        s->a = e;
        s->span = e->span;
        return finish(p, s);
    }
    const TomToken *op = peek(p);
    if (e->kind != TOM_N_IDENT || e->parens > 0) {
        error_at(p, op, "TOM-PARSE-002",
                 "seul un nom de variable peut être affecté en 0.1 (OD-029)",
                 "cible d'affectation invalide");
        return NULL;
    }
    advance(p);
    TomNode *n = node_new(p, TOM_N_ASSIGN, first);
    n->op = op->kind;
    n->a = e;
    n->b = parse_expr(p);
    if (!n->b) return NULL;
    return finish(p, n);
}

static TomNode *parse_if(Parser *p) {
    const TomToken *kw = peek(p);
    TomNode *n = node_new(p, TOM_N_IF, kw);
    bool first = true;
    while (first || at(p, TOM_TK_KW_ELIF)) {
        p->panic = false; /* une erreur dans le bloc précédent ne masque pas celle-ci */
        const TomToken *bk = advance(p); /* if / elif */
        first = false;
        TomNode *br = node_new(p, TOM_N_IF_BRANCH, bk);
        br->a = parse_expr(p);
        if (!br->a || !expect(p, TOM_TK_COLON, "« : »")) { sync_line(p); return NULL; }
        finish(p, br);
        if (!parse_block(p, &br->list)) return NULL;
        list_push(&n->list, br);
    }
    if (at(p, TOM_TK_KW_ELSE)) {
        p->panic = false;
        advance(p);
        if (!expect(p, TOM_TK_COLON, "« : »")) { sync_line(p); return NULL; }
        n->has_else = true;
        if (!parse_block(p, &n->list2)) return NULL;
    }
    return finish(p, n);
}

static TomNode *parse_while(Parser *p) {
    const TomToken *kw = advance(p);
    TomNode *n = node_new(p, TOM_N_WHILE, kw);
    n->a = parse_expr(p);
    if (!n->a || !expect(p, TOM_TK_COLON, "« : »")) { sync_line(p); return NULL; }
    p->loop_depth++;
    bool ok = parse_block(p, &n->list);
    p->loop_depth--;
    if (!ok) return NULL;
    return finish(p, n);
}

static TomNode *parse_for(Parser *p) {
    const TomToken *kw = advance(p);
    TomNode *n = node_new(p, TOM_N_FOR, kw);
    const TomToken *var = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de variable")) {
        sync_line(p);
        return NULL;
    }
    set_name(n, var);
    if (!expect(p, TOM_TK_KW_IN, "« in »")) {
        sync_line(p);
        return NULL;
    }
    n->a = parse_expr(p);
    if (!n->a || !expect(p, TOM_TK_COLON, "« : »")) { sync_line(p); return NULL; }
    /* Un break/continue dans un for cible le for (l'erreur pertinente reste
     * le rejet du for au typage, TOM-TYPE-006) : le compteur est incrémenté
     * aussi ici, pour ne pas produire un faux TOM-PARSE-007. */
    p->loop_depth++;
    bool ok = parse_block(p, &n->list);
    p->loop_depth--;
    if (!ok) return NULL;
    return finish(p, n);
}

/* match_stmt = "match" expression ":" NEWLINE INDENT match_arm { match_arm } DEDENT
 * match_arm  = pattern ":" block ;  pattern = identifier [ "(" identifier ")" ] */
static TomNode *parse_match(Parser *p) {
    const TomToken *kw = advance(p);
    TomNode *n = node_new(p, TOM_N_MATCH, kw);
    n->a = parse_expr(p);
    if (!n->a || !expect(p, TOM_TK_COLON, "« : »")) { sync_line(p); return NULL; }
    if (!at(p, TOM_TK_NEWLINE)) {
        error_at(p, peek(p), "TOM-PARSE-005", "placer les branches à la ligne suivante, indentées",
                 "branches de match attendues après « : »");
        sync_line(p);
        return NULL;
    }
    advance(p);
    if (!at(p, TOM_TK_INDENT)) {
        error_at(p, peek(p), "TOM-PARSE-005", "un match contient au moins une branche (OD-064)",
                 "branches de match indentées attendues");
        return NULL;
    }
    if (!enter(p)) { skip_block(p); return NULL; }
    advance(p);
    while (!at(p, TOM_TK_DEDENT) && !at(p, TOM_TK_EOF)) {
        p->panic = false;
        const TomToken *pt = peek(p);
        if (!at(p, TOM_TK_IDENT)) {
            if (at(p, TOM_TK_RESERVED)) error_reserved(p, pt);
            else error_at(p, pt, "TOM-PARSE-001", "motifs admis : Some(x), None, Ok(x), Err(e), _",
                          "motif de match attendu");
            sync_line(p);
            continue;
        }
        advance(p);
        TomNode *arm = node_new(p, TOM_N_ARM, pt);
        set_name(arm, pt);
        bool ok = true;
        if (at(p, TOM_TK_LPAREN)) {
            advance(p);
            arm->has_args = true;
            const TomToken *bt = peek(p);
            if (expect(p, TOM_TK_IDENT, "un nom à lier")) {
                TomNode *b = node_new(p, TOM_N_BIND, bt);
                set_name(b, bt);
                arm->a = finish(p, b);
                ok = expect(p, TOM_TK_RPAREN, "« ) »");
            } else {
                ok = false;
            }
        }
        if (!ok || !expect(p, TOM_TK_COLON, "« : »")) {
            sync_line(p);
            continue;
        }
        finish(p, arm);
        if (parse_block(p, &arm->list)) list_push(&n->list, arm);
    }
    if (at(p, TOM_TK_DEDENT)) advance(p);
    leave(p);
    return finish(p, n);
}

static TomNode *parse_statement(Parser *p) {
    p->panic = false;
    const TomToken *t = peek(p);
    TomNode *n = NULL;
    switch (t->kind) {
    case TOM_TK_KW_IF: return parse_if(p);
    case TOM_TK_KW_WHILE: return parse_while(p);
    case TOM_TK_KW_FOR: return parse_for(p);
    case TOM_TK_KW_MATCH: return parse_match(p);
    case TOM_TK_KW_LET:
        n = parse_let(p);
        break;
    case TOM_TK_KW_RETURN: {
        advance(p);
        n = node_new(p, TOM_N_RETURN, t);
        if (!at(p, TOM_TK_NEWLINE)) {
            n->a = parse_expr(p);
            if (!n->a) n = NULL;
        }
        if (n) finish(p, n);
        break;
    }
    case TOM_TK_KW_BREAK:
        advance(p);
        if (p->loop_depth == 0) {
            error_at(p, t, "TOM-PARSE-007", "« break » doit se trouver dans un « while »",
                     "« break » hors boucle");
            sync_line(p);
            return NULL;
        }
        n = node_new(p, TOM_N_BREAK, t);
        finish(p, n);
        break;
    case TOM_TK_KW_CONTINUE:
        advance(p);
        if (p->loop_depth == 0) {
            error_at(p, t, "TOM-PARSE-007", "« continue » doit se trouver dans un « while »",
                     "« continue » hors boucle");
            sync_line(p);
            return NULL;
        }
        n = node_new(p, TOM_N_CONTINUE, t);
        finish(p, n);
        break;
    case TOM_TK_KW_DEF:
    case TOM_TK_KW_PUB:
        error_at(p, t, "TOM-PARSE-004", "déclarer la fonction au niveau fichier (OD-027)",
                 "fonction imbriquée non supportée en 0.1");
        sync_line(p);
        return NULL;
    case TOM_TK_KW_MUT:
        error_at(p, t, "TOM-PARSE-001", "écrire « let mut x = … » (OD-036)",
                 "« mut » doit suivre « let »");
        sync_line(p);
        return NULL;
    case TOM_TK_KW_ELIF:
    case TOM_TK_KW_ELSE:
        error_at(p, t, "TOM-PARSE-001", NULL, "« %s » sans « if » correspondant",
                 tom_token_kind_text(t->kind));
        sync_line(p);
        return NULL;
    case TOM_TK_INDENT:
        error_at(p, t, "TOM-PARSE-001", "seule une ligne terminée par « : » ouvre un bloc",
                 "indentation inattendue");
        skip_block(p);
        return NULL;
    default:
        n = parse_expr_or_assign(p);
        break;
    }
    if (!n) {
        sync_line(p);
        return NULL;
    }
    return end_statement(p) ? n : NULL;
}

/* ------------------------------------------------------------------ */
/* Déclarations                                                        */

static TomNode *parse_function(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *f = node_new(p, TOM_N_FUNC, first);
    if (at(p, TOM_TK_KW_PUB)) {
        advance(p);
        f->is_pub = true;
    }
    if (at(p, TOM_TK_KW_PURE)) {
        advance(p);
        f->is_pure = true;
    }
    const TomToken *name;
    if (!expect(p, TOM_TK_KW_DEF, "« def »")) goto fail;
    name = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de fonction")) goto fail;
    set_name(f, name);
    if (!expect(p, TOM_TK_LPAREN, "« ( »")) goto fail;
    if (!at(p, TOM_TK_RPAREN)) {
        do {
            const TomToken *pn = peek(p);
            if (!expect(p, TOM_TK_IDENT, "un nom de paramètre")) goto fail;
            TomNode *param = node_new(p, TOM_N_PARAM, pn);
            set_name(param, pn);
            if (!expect(p, TOM_TK_COLON, "« : » et le type du paramètre")) goto fail;
            param->a = parse_type(p);
            if (!param->a) goto fail;
            list_push(&f->list, finish(p, param));
        } while (at(p, TOM_TK_COMMA) && advance(p));
    }
    if (!expect(p, TOM_TK_RPAREN, "« , » ou « ) »")) goto fail;
    if (at(p, TOM_TK_ARROW)) {
        advance(p);
        f->a = parse_type(p);
        if (!f->a) goto fail;
    }
    if (!expect(p, TOM_TK_COLON, "« : »")) goto fail;
    if (!parse_block(p, &f->list2)) return NULL;
    return finish(p, f);
fail:
    sync_line(p);
    return NULL;
}

bool tom_parse(const TomTokenList *toks, TomAst *ast, TomDiagList *diags) {
    Parser p;
    memset(&p, 0, sizeof p);
    p.toks = toks;
    p.ast = ast;
    p.diags = diags;
    size_t errors_before = diags->error_count;
    memset(ast, 0, sizeof *ast);

    ast->root = node_new(&p, TOM_N_PROGRAM, peek(&p));
    while (!at(&p, TOM_TK_EOF)) {
        p.panic = false;
        const TomToken *t = peek(&p);
        switch (t->kind) {
        case TOM_TK_NEWLINE:
        case TOM_TK_DEDENT: /* défensif : le lexer équilibre les DEDENT */
            advance(&p);
            break;
        case TOM_TK_KW_DEF:
        case TOM_TK_KW_PUB:
        case TOM_TK_KW_PURE: {
            TomNode *f = parse_function(&p);
            if (f) list_push(&ast->root->list, f);
            break;
        }
        case TOM_TK_INDENT:
            error_at(&p, t, "TOM-PARSE-001", "le niveau fichier n'est pas indenté",
                     "indentation inattendue au niveau fichier");
            skip_block(&p);
            break;
        case TOM_TK_KW_BREAK:
            error_at(&p, t, "TOM-PARSE-007", "« break » doit se trouver dans un « while »",
                     "« break » hors boucle");
            sync_line(&p);
            break;
        case TOM_TK_KW_CONTINUE:
            error_at(&p, t, "TOM-PARSE-007", "« continue » doit se trouver dans un « while »",
                     "« continue » hors boucle");
            sync_line(&p);
            break;
        case TOM_TK_RESERVED:
            error_reserved(&p, t);
            sync_line(&p);
            break;
        default:
            error_at(&p, t, "TOM-PARSE-001",
                     "placer le code dans une fonction, par exemple main (OD-026)",
                     "seules des déclarations de fonction sont admises au niveau fichier");
            sync_line(&p);
            break;
        }
    }
    finish(&p, ast->root);
    return diags->error_count == errors_before;
}

void tom_ast_free(TomAst *ast) {
    for (size_t i = 0; i < ast->count; i++) {
        free(ast->nodes[i]->list.items);
        free(ast->nodes[i]->list2.items);
        free(ast->nodes[i]);
    }
    free(ast->nodes);
    memset(ast, 0, sizeof *ast);
}

/* ------------------------------------------------------------------ */
/* Affichage                                                           */

static void indent(FILE *out, int level) {
    for (int i = 0; i < level; i++) fputs("  ", out);
}

static void dump_string(FILE *out, const char *s, size_t n) {
    fputc('"', out);
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') fputs("\\\"", out);
        else if (c == '\\') fputs("\\\\", out);
        else if (c == '\n') fputs("\\n", out);
        else if (c == '\r') fputs("\\r", out);
        else if (c == '\t') fputs("\\t", out);
        else fputc(c, out);
    }
    fputc('"', out);
}

static void dump_expr(FILE *out, const TomNode *n);

static void dump_pos(FILE *out, const TomNode *n) {
    fprintf(out, "@%u:%u", (unsigned)n->span.line, (unsigned)n->span.column);
}

static void dump_type(FILE *out, const TomNode *n) {
    if (!n->list.count) {
        fprintf(out, "%.*s", (int)n->name_len, n->name);
        return;
    }
    fprintf(out, "%.*s[", (int)n->name_len, n->name);
    for (size_t i = 0; i < n->list.count; i++) {
        if (i) fputs(", ", out);
        dump_type(out, n->list.items[i]);
    }
    fputc(']', out);
}

static void dump_expr(FILE *out, const TomNode *n) {
    fputc('(', out);
    switch (n->kind) {
    case TOM_N_IDENT: fprintf(out, "ident %.*s", (int)n->name_len, n->name); break;
    case TOM_N_INT:
        fprintf(out, "int %.*s", (int)n->token->text_len, n->token->text);
        break;
    case TOM_N_FLOAT:
        fprintf(out, "float %.*s", (int)n->token->text_len, n->token->text);
        break;
    case TOM_N_STRING:
        fputs("string ", out);
        dump_string(out, n->token->str_value, n->token->str_len);
        break;
    case TOM_N_BOOL: fputs(n->bool_value ? "bool true" : "bool false", out); break;
    case TOM_N_UNARY:
        fprintf(out, "unary %s ", tom_token_kind_text(n->op));
        dump_expr(out, n->a);
        break;
    case TOM_N_BINARY:
        fprintf(out, "%s ", tom_token_kind_text(n->op));
        dump_expr(out, n->a);
        fputc(' ', out);
        dump_expr(out, n->b);
        break;
    case TOM_N_CALL:
        fputs("call ", out);
        dump_expr(out, n->a);
        for (size_t i = 0; i < n->list.count; i++) {
            fputc(' ', out);
            dump_expr(out, n->list.items[i]);
        }
        break;
    case TOM_N_MEMBER:
        fputs("member ", out);
        dump_expr(out, n->a);
        fprintf(out, " %.*s", (int)n->name_len, n->name);
        break;
    case TOM_N_INDEX:
        fputs("index ", out);
        dump_expr(out, n->a);
        fputc(' ', out);
        dump_expr(out, n->b);
        break;
    case TOM_N_TRY:
        fputs("try ", out);
        dump_expr(out, n->a);
        break;
    default: fputs("?", out); break;
    }
    if (n->parens) fprintf(out, " parens=%u", (unsigned)n->parens);
    fputc(' ', out);
    dump_pos(out, n);
    fputc(')', out);
}

static void dump_stmts(FILE *out, const TomNodeList *l, int level);

static void dump_stmt(FILE *out, const TomNode *n, int level) {
    indent(out, level);
    switch (n->kind) {
    case TOM_N_LET:
        fprintf(out, "(let%s %.*s", n->is_mut ? " mut" : "", (int)n->name_len, n->name);
        if (n->a) { fputs(" : ", out); dump_type(out, n->a); }
        fputs(" = ", out);
        dump_expr(out, n->b);
        break;
    case TOM_N_ASSIGN:
        fprintf(out, "(assign %s ", tom_token_kind_text(n->op));
        dump_expr(out, n->a);
        fputc(' ', out);
        dump_expr(out, n->b);
        break;
    case TOM_N_RETURN:
        fputs("(return", out);
        if (n->a) { fputc(' ', out); dump_expr(out, n->a); }
        break;
    case TOM_N_BREAK:
        fputs("(break", out);
        break;
    case TOM_N_CONTINUE:
        fputs("(continue", out);
        break;
    case TOM_N_EXPR_STMT:
        fputs("(expr ", out);
        dump_expr(out, n->a);
        break;
    case TOM_N_IF:
        fputs("(if ", out);
        dump_pos(out, n);
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *br = n->list.items[i];
            fputc('\n', out);
            indent(out, level + 1);
            fputs(i == 0 ? "(branch " : "(elif ", out);
            dump_expr(out, br->a);
            dump_stmts(out, &br->list, level + 2);
            fputc(')', out);
        }
        if (n->has_else) {
            fputc('\n', out);
            indent(out, level + 1);
            fputs("(else", out);
            dump_stmts(out, &n->list2, level + 2);
            fputc(')', out);
        }
        fputs(")\n", out);
        return;
    case TOM_N_MATCH:
        fputs("(match ", out);
        dump_expr(out, n->a);
        fputc(' ', out);
        dump_pos(out, n);
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *arm = n->list.items[i];
            fputc('\n', out);
            indent(out, level + 1);
            fprintf(out, "(arm %.*s", (int)arm->name_len, arm->name);
            if (arm->has_args) {
                if (arm->a) fprintf(out, "(%.*s)", (int)arm->a->name_len, arm->a->name);
                else fputs("()", out);
            }
            fputc(' ', out);
            dump_pos(out, arm);
            dump_stmts(out, &arm->list, level + 2);
            fputc(')', out);
        }
        fputs(")\n", out);
        return;
    case TOM_N_WHILE:
    case TOM_N_FOR:
        if (n->kind == TOM_N_WHILE) fputs("(while ", out);
        else fprintf(out, "(for %.*s in ", (int)n->name_len, n->name);
        dump_expr(out, n->a);
        fputc(' ', out);
        dump_pos(out, n);
        dump_stmts(out, &n->list, level + 1);
        fputs(")\n", out);
        return;
    default:
        fputs("(?", out);
        break;
    }
    fputc(' ', out);
    dump_pos(out, n);
    fputs(")\n", out);
}

static void dump_stmts(FILE *out, const TomNodeList *l, int level) {
    fputc('\n', out);
    for (size_t i = 0; i < l->count; i++) dump_stmt(out, l->items[i], level);
    indent(out, level - 1);
}

void tom_ast_dump(FILE *out, const TomNode *root) {
    fputs("(program\n", out);
    for (size_t i = 0; i < root->list.count; i++) {
        const TomNode *f = root->list.items[i];
        fprintf(out, "  (def%s%s %.*s ", f->is_pub ? " pub" : "", f->is_pure ? " pure" : "",
                (int)f->name_len, f->name);
        dump_pos(out, f);
        fputs("\n    (params", out);
        for (size_t j = 0; j < f->list.count; j++) {
            const TomNode *prm = f->list.items[j];
            fprintf(out, " (%.*s : ", (int)prm->name_len, prm->name);
            dump_type(out, prm->a);
            fputc(' ', out);
            dump_pos(out, prm);
            fputc(')', out);
        }
        fputs(")\n    (returns ", out);
        if (f->a) dump_type(out, f->a);
        else fputs("-", out);
        fputs(")\n    (body", out);
        dump_stmts(out, &f->list2, 3);
        fputs("))\n", out);
    }
    fputs(")\n", out);
}
