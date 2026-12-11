/* TOM — parser du sous-ensemble 0.3 (descente récursive). Voir parser.h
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
    bool contract_head;  /* vrai tant qu'on est en tête d'un corps de fonction,
                            * avant la première instruction non-clause (0.4) */
    bool zeta_head;      /* vrai tant qu'on est en tête d'un corps de zêta
                            * (clauses context/effects admises, ZÊTA) */
    bool next_block_zeta; /* le prochain parse_block est un corps de zêta */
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

static const TomToken *peek_at(const Parser *p, size_t off) {
    size_t i = p->pos + off;
    if (i >= p->toks->count) i = p->toks->count - 1;
    return &p->toks->items[i];
}

/* 1.3 (OD-097, spec/ffi.md §6, FFI-F-01 et FFI-I-02) : un mode de
 * propriété (« mut », « owned », « out ») n'est reconnu comme préfixe
 * que devant le nom d'un paramètre d'une déclaration FFI. « mut » est
 * un mot-clé : il ne peut jamais être un nom de paramètre. « owned »
 * et « out » sont des identifiants ordinaires : ils ne forment un
 * préfixe de mode que s'ils sont immédiatement suivis d'un autre
 * identifiant (le vrai nom du paramètre) ; sinon, ce sont des noms
 * ordinaires (« def f(owned: Int) » déclare un paramètre « owned »).
 * Renvoie le TomFfiMode détecté au point courant, sans consommer. */
static int ffi_mode_peek(const Parser *p) {
    const TomToken *t = peek(p);
    if (t->kind == TOM_TK_KW_MUT) return TOM_FFI_MUT;
    if (t->kind == TOM_TK_IDENT &&
        ((t->text_len == 5 && memcmp(t->text, "owned", 5) == 0) ||
         (t->text_len == 3 && memcmp(t->text, "out", 3) == 0)) &&
        peek_at(p, 1)->kind == TOM_TK_IDENT)
        return t->text_len == 5 ? TOM_FFI_OWNED : TOM_FFI_OUT;
    return TOM_FFI_BORROW;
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

/* 1.3 (FFI-F-01, FFI-F-09, FFI-I-02) : un mode de propriété écrit
 * ailleurs qu'en préfixe d'un paramètre de déclaration « extern » /
 * « export » (paramètre de « def » ordinaire, de trait, de zêta ou de
 * lambda, champ, type de retour) est une forme fautive :
 * TOM-PARSE-013. Renvoie vrai (et signale) si un préfixe de mode est
 * présent au point courant. */
static bool reject_mode_prefix(Parser *p, const char *place) {
    int m = ffi_mode_peek(p);
    if (m == TOM_FFI_BORROW) return false;
    error_at(p, peek(p), "TOM-PARSE-013",
             "les modes « mut », « owned » et « out » ne s'écrivent qu'en préfixe "
             "d'un paramètre d'une déclaration « extern def » ou « export def »",
             "mode de propriété « %s » écrit %s", tom_ffi_mode_name(m), place);
    return true;
}

/* Mode écrit sur un type de retour (après « -> ») : même refus. Le
 * jeton courant doit être le premier du type de retour. « owned » /
 * « out » ne sont jamais des noms de type, « mut » est un mot-clé :
 * leur présence ici est donc toujours un mode mal placé. */
static bool reject_mode_return(Parser *p) {
    const TomToken *t = peek(p);
    int m = TOM_FFI_BORROW;
    if (t->kind == TOM_TK_KW_MUT) m = TOM_FFI_MUT;
    else if (t->kind == TOM_TK_IDENT && t->text_len == 5 &&
             memcmp(t->text, "owned", 5) == 0)
        m = TOM_FFI_OWNED;
    else if (t->kind == TOM_TK_IDENT && t->text_len == 3 &&
             memcmp(t->text, "out", 3) == 0)
        m = TOM_FFI_OUT;
    if (m == TOM_FFI_BORROW) return false;
    error_at(p, t, "TOM-PARSE-013",
             "les modes « mut », « owned » et « out » ne s'appliquent qu'aux "
             "paramètres d'une déclaration « extern def » ou « export def », "
             "jamais au type de retour",
             "mode de propriété « %s » écrit sur le type de retour",
             tom_ffi_mode_name(m));
    return true;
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
    error_at(p, t, "TOM-PARSE-004", help, "« %.*s » n'est pas supporté en 0.3",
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
/* Paramètres de type                                                  */

/* type_params = "[" identifier { "," identifier } "]" — remplit out
 * (nœuds TOM_N_TYPE_PARAM). Absent : renvoie true sans rien ajouter.
 * En cas d'erreur, émet le diagnostic `code` (TOM-PARSE-008 pour une
 * déclaration de type, TOM-PARSE-001 pour une fonction) et renvoie false. */
static void type_params_error(Parser *p, const char *code) {
    char found[160];
    describe(peek(p), found, sizeof found);
    error_at(p, peek(p), code, "écrire [T] ou [T, U] après le nom",
             "attendu : un paramètre de type, trouvé : %s", found);
}

static bool parse_type_params(Parser *p, TomNodeList *out, const char *code) {
    if (!at(p, TOM_TK_LBRACKET)) return true;
    advance(p);
    for (;;) {
        const TomToken *t = peek(p);
        if (!at(p, TOM_TK_IDENT)) {
            type_params_error(p, code);
            return false;
        }
        advance(p);
        TomNode *tp = node_new(p, TOM_N_TYPE_PARAM, t);
        set_name(tp, t);
        /* Borne de trait facultative (0.5, OD-072) : « [T: Trait] » ou
         * « [T: module.Trait] » ; le nom du trait va dans name2, le
         * qualifiant éventuel dans mod. */
        if (at(p, TOM_TK_COLON)) {
            advance(p);
            const TomToken *b1 = peek(p);
            if (!at(p, TOM_TK_IDENT)) {
                type_params_error(p, code);
                return false;
            }
            advance(p);
            if (at(p, TOM_TK_DOT)) {
                advance(p);
                const TomToken *b2 = peek(p);
                if (!at(p, TOM_TK_IDENT)) {
                    type_params_error(p, code);
                    return false;
                }
                advance(p);
                tp->mod = b1->text;
                tp->mod_len = b1->text_len;
                tp->name2 = b2->text;
                tp->name2_len = b2->text_len;
            } else {
                tp->name2 = b1->text;
                tp->name2_len = b1->text_len;
            }
        }
        list_push(out, finish(p, tp));
        if (at(p, TOM_TK_COMMA)) {
            advance(p);
            continue;
        }
        if (at(p, TOM_TK_RBRACKET)) {
            advance(p);
            return true;
        }
        type_params_error(p, code);
        return false;
    }
}

/* ------------------------------------------------------------------ */
/* Types                                                               */

/* Définie plus bas (variante silencieuse pour les champs de types) ;
 * les déclarations FFI 1.3, placées avant elle, l'utilisent aussi. */
static TomNode *parse_type_quiet(Parser *p);

static TomNode *parse_type(Parser *p) {
    if (!enter(p)) return NULL;
    TomNode *n = NULL;
    const TomToken *t = peek(p);
    if (at(p, TOM_TK_KW_FN)) {
        /* Type fonction (0.5, OD-071) : « fn(P, ...) -> R » ; nœud TYPE
         * de nom « fn », list = types des paramètres, a = retour. */
        advance(p);
        n = node_new(p, TOM_N_TYPE, t);
        set_name(n, t);
        if (!expect(p, TOM_TK_LPAREN, "« ( »")) { n = NULL; goto out; }
        if (!at(p, TOM_TK_RPAREN)) {
            do {
                TomNode *arg = parse_type(p);
                if (!arg) { n = NULL; goto out; }
                list_push(&n->list, arg);
            } while (at(p, TOM_TK_COMMA) && advance(p));
        }
        if (!expect(p, TOM_TK_RPAREN, "« , » ou « ) »")) { n = NULL; goto out; }
        if (!expect(p, TOM_TK_ARROW, "« -> » et le type de retour")) { n = NULL; goto out; }
        n->a = parse_type(p);
        if (!n->a) { n = NULL; goto out; }
        finish(p, n);
        goto out;
    }
    if (at(p, TOM_TK_KW_SELF)) {
        /* « Self » (0.5, OD-072) : type du receveur, signatures de trait
         * et implémentations ; sa validation contextuelle est au typage. */
        advance(p);
        n = node_new(p, TOM_N_TYPE, t);
        set_name(n, t);
        finish(p, n);
        goto out;
    }
    if (!expect(p, TOM_TK_IDENT, "un nom de type")) goto out;
    n = node_new(p, TOM_N_TYPE, t);
    set_name(n, t);
    if (at(p, TOM_TK_DOT)) {
        /* Type qualifié (0.5, DR-07) : « module.Type » ; le qualifiant
         * va dans mod, le nom du type reste dans name. */
        advance(p);
        const TomToken *tn = peek(p);
        if (!expect(p, TOM_TK_IDENT, "un nom de type après « . »")) { n = NULL; goto out; }
        n->mod = t->text;
        n->mod_len = t->text_len;
        set_name(n, tn);
    }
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

/* ------------------------------------------------------------------ */
/* Lambdas (0.5, DR-13, OD-071)                                        */

/* Anticipation pure : le parser est sur « ( » ; vrai si le jeton qui
 * suit la parenthèse fermante assortie est FATARROW — le groupe est
 * alors la liste des paramètres d'une lambda. Aucune consommation. */
static bool scan_lambda_paren(const Parser *p) {
    size_t i = p->pos;
    unsigned depth = 0;
    for (; i < p->toks->count; i++) {
        TomTokenKind k = p->toks->items[i].kind;
        if (k == TOM_TK_EOF) return false;
        if (k == TOM_TK_LPAREN || k == TOM_TK_LBRACKET) depth++;
        else if (k == TOM_TK_RPAREN) {
            if (depth == 0) return false;
            depth--;
            if (depth == 0) {
                i++;
                break;
            }
        } else if (k == TOM_TK_RBRACKET) {
            if (depth == 0) return false;
            depth--;
        }
    }
    return i < p->toks->count && p->toks->items[i].kind == TOM_TK_FATARROW;
}

/* Lambda parenthésée : « ( [param { "," param }] ) => expression » —
 * le parser est sur « ( » et scan_lambda_paren a répondu vrai. Les
 * paramètres sont des identifiants éventuellement annotés ; tout autre
 * contenu est TOM-PARSE-001. */
static TomNode *parse_lambda_paren(Parser *p) {
    const TomToken *first = advance(p); /* ( */
    TomNode *n = node_new(p, TOM_N_LAMBDA, first);
    if (!at(p, TOM_TK_RPAREN)) {
        for (;;) {
            const TomToken *pn = peek(p);
            if (reject_mode_prefix(p, "sur un paramètre de lambda")) return NULL;
            if (!at(p, TOM_TK_IDENT)) {
                error_at(p, pn, "TOM-PARSE-001",
                         "écrire des paramètres de lambda : identifiants, "
                         "éventuellement annotés « (x: Int) => … »",
                         "paramètre de lambda invalide avant « => »");
                return NULL;
            }
            advance(p);
            TomNode *param = node_new(p, TOM_N_PARAM, pn);
            set_name(param, pn);
            if (at(p, TOM_TK_COLON)) {
                advance(p);
                param->a = parse_type(p);
                if (!param->a) return NULL;
            }
            list_push(&n->list, finish(p, param));
            if (at(p, TOM_TK_COMMA)) {
                advance(p);
                continue;
            }
            break;
        }
    }
    if (!expect(p, TOM_TK_RPAREN, "« ) »")) return NULL;
    if (!expect(p, TOM_TK_FATARROW, "« => »")) return NULL;
    n->a = parse_expr(p);
    if (!n->a) return NULL;
    return finish(p, n);
}

/* Lambda à un paramètre sans parenthèses : « ident => expression » —
 * le parser est sur l'identifiant, suivi de FATARROW. */
static TomNode *parse_lambda_bare(Parser *p) {
    const TomToken *t = advance(p); /* identifiant */
    TomNode *n = node_new(p, TOM_N_LAMBDA, t);
    TomNode *param = node_new(p, TOM_N_PARAM, t);
    set_name(param, t);
    list_push(&n->list, finish(p, param));
    advance(p); /* => */
    n->a = parse_expr(p);
    if (!n->a) return NULL;
    return finish(p, n);
}

static TomNode *parse_primary(Parser *p) {
    const TomToken *t = peek(p);
    TomNode *n;
    switch (t->kind) {
    case TOM_TK_IDENT:
        if (p->pos + 1 < p->toks->count &&
            p->toks->items[p->pos + 1].kind == TOM_TK_FATARROW)
            return parse_lambda_bare(p);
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
        if (scan_lambda_paren(p)) return parse_lambda_paren(p);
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
    case TOM_TK_LBRACKET: {
        /* Littéral de tableau (OD-034, DR-06) : [e1, e2, ...] ou []. */
        advance(p);
        n = node_new(p, TOM_N_ARRAY_LIT, t);
        if (!at(p, TOM_TK_RBRACKET)) {
            do {
                TomNode *el = parse_expr(p);
                if (!el) return NULL;
                list_push(&n->list, el);
            } while (at(p, TOM_TK_COMMA) && advance(p));
        }
        if (!expect(p, TOM_TK_RBRACKET, "« , » ou « ] »")) return NULL;
        return finish(p, n);
    }
    case TOM_TK_KW_ZETA: {
        /* Référence de zêta (spec/zeta.md §3) : « zeta nom » ou
         * « zeta alias.nom », sans exécution. */
        advance(p);
        const TomToken *first = peek(p);
        if (!expect(p, TOM_TK_IDENT, "un nom de zêta après « zeta »")) return NULL;
        n = node_new(p, TOM_N_ZETA_REF, t);
        if (at(p, TOM_TK_DOT)) {
            advance(p);
            const TomToken *second = peek(p);
            if (!expect(p, TOM_TK_IDENT, "un nom de zêta après « . »")) return NULL;
            n->mod = first->text;
            n->mod_len = first->text_len;
            set_name(n, second);
        } else {
            set_name(n, first);
        }
        return finish(p, n);
    }
    case TOM_TK_RESERVED:
        error_reserved(p, t);
        return NULL;
    default:
        error_expected(p, "une expression");
        return NULL;
    }
}

/* Arguments d'un appel : "(" [ expression { "," expression } ] ")" —
 * la parenthèse ouvrante a déjà été consommée.
 * Forme d'exécution ZÊTA (spec/zeta.md §5) : quand l'appelé est
 * l'identifiant « run », un argument peut être une injection nommée
 * « nom = expression » (nœud INJECT) ; la validation (position,
 * noms, types) est au typage (TOM-TYPE-027). */
static bool parse_call_args(Parser *p, TomNode *call) {
    bool is_run = call->a && call->a->kind == TOM_N_IDENT &&
                  call->a->name_len == 3 && memcmp(call->a->name, "run", 3) == 0;
    if (!at(p, TOM_TK_RPAREN)) {
        do {
            if (is_run && at(p, TOM_TK_IDENT) && p->pos + 1 < p->toks->count &&
                p->toks->items[p->pos + 1].kind == TOM_TK_ASSIGN) {
                const TomToken *nm = advance(p); /* nom */
                advance(p);                      /* = */
                TomNode *inj = node_new(p, TOM_N_INJECT, nm);
                set_name(inj, nm);
                inj->a = parse_expr(p);
                if (!inj->a) return false;
                list_push(&call->list, finish(p, inj));
                continue;
            }
            TomNode *arg = parse_expr(p);
            if (!arg) return false;
            list_push(&call->list, arg);
        } while (at(p, TOM_TK_COMMA) && advance(p));
    }
    return expect(p, TOM_TK_RPAREN, "« , » ou « ) »");
}

/* Anticipation pure (lookahead) : le segment de tokens à partir de `i`
 * s'analyse-t-il comme un type_expr ? Aucun diagnostic, aucune
 * consommation. La profondeur est bornée (les crochets imbriqués
 * au-delà retombent sur l'indexation, qui les refusera proprement). */
static bool scan_type_expr(const TomTokenList *toks, size_t *pos, unsigned depth) {
    size_t i = *pos;
    if (depth > 32 || i >= toks->count) return false;
    if (toks->items[i].kind == TOM_TK_KW_FN) {
        /* Type fonction : fn "(" [ type { "," type } ] ")" "->" type. */
        i++;
        if (i >= toks->count || toks->items[i].kind != TOM_TK_LPAREN) return false;
        i++;
        if (i < toks->count && toks->items[i].kind != TOM_TK_RPAREN) {
            for (;;) {
                if (!scan_type_expr(toks, &i, depth + 1)) return false;
                if (i < toks->count && toks->items[i].kind == TOM_TK_COMMA) {
                    i++;
                    continue;
                }
                break;
            }
        }
        if (i >= toks->count || toks->items[i].kind != TOM_TK_RPAREN) return false;
        i++;
        if (i >= toks->count || toks->items[i].kind != TOM_TK_ARROW) return false;
        i++;
        if (!scan_type_expr(toks, &i, depth + 1)) return false;
        *pos = i;
        return true;
    }
    if (toks->items[i].kind == TOM_TK_KW_SELF) {
        *pos = i + 1;
        return true;
    }
    if (toks->items[i].kind != TOM_TK_IDENT) return false;
    i++;
    /* Type qualifié éventuel : module.Type. */
    if (i + 1 < toks->count && toks->items[i].kind == TOM_TK_DOT &&
        toks->items[i + 1].kind == TOM_TK_IDENT)
        i += 2;
    if (i < toks->count && toks->items[i].kind == TOM_TK_LBRACKET) {
        i++;
        for (;;) {
            if (!scan_type_expr(toks, &i, depth + 1)) return false;
            if (i < toks->count && toks->items[i].kind == TOM_TK_COMMA) {
                i++;
                continue;
            }
            break;
        }
        if (i >= toks->count || toks->items[i].kind != TOM_TK_RBRACKET) return false;
        i++;
    }
    *pos = i;
    return true;
}

/* Vrai si le parser est sur "[" et que le segment "[" type_expr
 * { "," type_expr } "]" est immédiatement suivi de "(" : c'est alors
 * un appel générique f[T](...), pas une indexation. Sinon (par exemple
 * f[Int] sans parenthèse), c'est une indexation. */
static bool scan_generic_call(const Parser *p) {
    size_t i = p->pos;
    if (i >= p->toks->count || p->toks->items[i].kind != TOM_TK_LBRACKET) return false;
    i++;
    for (;;) {
        if (!scan_type_expr(p->toks, &i, 0)) return false;
        if (i < p->toks->count && p->toks->items[i].kind == TOM_TK_COMMA) {
            i++;
            continue;
        }
        break;
    }
    if (i >= p->toks->count || p->toks->items[i].kind != TOM_TK_RBRACKET) return false;
    i++;
    return i < p->toks->count && p->toks->items[i].kind == TOM_TK_LPAREN;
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
            if (!parse_call_args(p, call)) return NULL;
            e = finish(p, call);
        } else if (t->kind == TOM_TK_LBRACKET && scan_generic_call(p)) {
            /* Appel générique (OD-033, OD-007) : les crochets ne sont
             * admis que directement après un identifiant simple ou un
             * nom qualifié « alias.nom » (0.5, DR-07 : MEMBER dont la
             * base est un identifiant simple). Toute autre expression
             * (parenthésée, indexée, résultat d'appel…) est refusée. */
            bool callee_ok = (e->kind == TOM_N_IDENT && e->parens == 0) ||
                             (e->kind == TOM_N_MEMBER && e->parens == 0 &&
                              e->a->kind == TOM_N_IDENT && e->a->parens == 0);
            if (!callee_ok) {
                error_at(p, t, "TOM-PARSE-001",
                         "seul un identifiant simple ou un nom qualifié admet des "
                         "arguments de type : écrire f[T](...) ou alias.f[T](...)",
                         "appel générique sur une expression qui n'est ni un identifiant "
                         "simple ni un nom qualifié");
                return NULL;
            }
            advance(p); /* [ */
            TomNode *call = node_new(p, TOM_N_CALL, t);
            call->span = e->span;
            call->a = e;
            do {
                TomNode *arg = parse_type(p);
                if (!arg) return NULL;
                list_push(&call->list3, arg);
            } while (at(p, TOM_TK_COMMA) && advance(p));
            if (!expect(p, TOM_TK_RBRACKET, "« ] »")) return NULL;
            if (!expect(p, TOM_TK_LPAREN, "« ( »")) return NULL;
            if (!parse_call_args(p, call)) return NULL;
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

/* Composition ZÊTA (OD-085) : niveau 25, associativité gauche,
 * entre « and » (20) et les comparaisons (30). */
static TomNode *parse_chain_ops(Parser *p) {
    TomNode *l = parse_compare(p);
    while (l && (at(p, TOM_TK_CHAIN) || at(p, TOM_TK_CHAINQ))) {
        const TomToken *op = advance(p);
        TomNode *r = parse_compare(p);
        if (!r) return NULL;
        l = binary(p, op, l, r);
    }
    return l;
}

static TomNode *parse_and(Parser *p) {
    TomNode *l = parse_chain_ops(p);
    while (l && at(p, TOM_TK_KW_AND)) {
        const TomToken *op = advance(p);
        TomNode *r = parse_chain_ops(p);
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
 * func_head : vrai pour le corps d'une fonction (les clauses de contrat
 * y sont admises en tête) ; faux pour tout autre bloc.
 * En cas d'erreur avant INDENT, renvoie false après une reprise locale. */
static bool parse_block(Parser *p, TomNodeList *out, bool func_head) {
    bool saved_head = p->contract_head;
    bool saved_zeta = p->zeta_head;
    p->contract_head = func_head;
    p->zeta_head = p->next_block_zeta;
    p->next_block_zeta = false;
    if (!at(p, TOM_TK_NEWLINE)) {
        error_at(p, peek(p), "TOM-PARSE-005",
                 "placer le bloc à la ligne suivante, indenté de quatre espaces",
                 "bloc indenté attendu après « : »");
        sync_line(p);
        p->contract_head = saved_head;
        p->zeta_head = saved_zeta;
        return false;
    }
    advance(p);
    if (!at(p, TOM_TK_INDENT)) {
        error_at(p, peek(p), "TOM-PARSE-005",
                 "indenter le bloc de quatre espaces ; un bloc ne peut pas être vide (OD-028)",
                 "bloc indenté attendu après « : »");
        p->contract_head = saved_head;
        p->zeta_head = saved_zeta;
        return false;
    }
    if (!enter(p)) {
        skip_block(p);
        p->contract_head = saved_head;
        p->zeta_head = saved_zeta;
        return false;
    }
    advance(p);
    while (!at(p, TOM_TK_DEDENT) && !at(p, TOM_TK_EOF)) {
        TomNode *s = parse_statement(p);
        if (s) list_push(out, s);
    }
    if (at(p, TOM_TK_DEDENT)) advance(p);
    leave(p);
    p->contract_head = saved_head;
    p->zeta_head = saved_zeta;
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
           k == TOM_TK_STAR_ASSIGN || k == TOM_TK_SLASH_ASSIGN || k == TOM_TK_PERCENT_ASSIGN;
}

/* Cible d'affectation (0.3, OD-029 étendu) : identifiant, accès membre ou
 * indexation, éventuellement chaînés (a[i].x, p.x[0]) ; jamais un appel,
 * jamais « ? », jamais une expression parenthésée. */
static bool valid_assign_target(const TomNode *e) {
    if (!e || e->parens > 0) return false;
    switch (e->kind) {
    case TOM_N_IDENT: return true;
    case TOM_N_MEMBER:
    case TOM_N_INDEX: return valid_assign_target(e->a);
    default: return false;
    }
}

/* Expression seule ou affectation. */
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
    if (!valid_assign_target(e)) {
        error_at(p, op, "TOM-PARSE-002",
                 "cibles admises : identifiant, accès membre, indexation, chaînés ; "
                 "jamais un appel ni « ? »",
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
        if (!parse_block(p, &br->list, false)) return NULL;
        list_push(&n->list, br);
    }
    if (at(p, TOM_TK_KW_ELSE)) {
        p->panic = false;
        advance(p);
        if (!expect(p, TOM_TK_COLON, "« : »")) { sync_line(p); return NULL; }
        n->has_else = true;
        if (!parse_block(p, &n->list2, false)) return NULL;
    }
    return finish(p, n);
}

static TomNode *parse_while(Parser *p) {
    const TomToken *kw = advance(p);
    TomNode *n = node_new(p, TOM_N_WHILE, kw);
    n->a = parse_expr(p);
    if (!n->a || !expect(p, TOM_TK_COLON, "« : »")) { sync_line(p); return NULL; }
    p->loop_depth++;
    bool ok = parse_block(p, &n->list, false);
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
    bool ok = parse_block(p, &n->list, false);
    p->loop_depth--;
    if (!ok) return NULL;
    return finish(p, n);
}

/* Motif de match (DR-02, OD-064 étendu) : arbre de motifs.
 *  - identifiant capitalisé nu : variant sans charge (PAT_VARIANT) ;
 *  - identifiant minuscule ou commençant par _ : liaison (PAT_BIND),
 *    _ étant le joker ;
 *  - identifiant capitalisé suivi de parenthèses : variant ou struct
 *    avec sous-motifs (PAT_VARIANT) ;
 *  - littéral entier, flottant, chaîne ou booléen (PAT_LIT) ;
 *  - identifiant minuscule suivi de parenthèses : motif invalide
 *    (TOM-TYPE-012, types.toml [match_0_3]). */
static TomNode *parse_pattern(Parser *p) {
    if (!enter(p)) return NULL;
    const TomToken *t = peek(p);
    TomNode *n = NULL;
    switch (t->kind) {
    case TOM_TK_IDENT: {
        advance(p);
        bool is_ctor = t->text_len > 0 && t->text[0] >= 'A' && t->text[0] <= 'Z';
        if (at(p, TOM_TK_LPAREN)) {
            if (!is_ctor) {
                error_at(p, t, "TOM-TYPE-012",
                         "un identifiant minuscule en position de motif lie une valeur, "
                         "il ne peut pas porter de parenthèses",
                         "motif invalide « %.*s(…) » : attendu : un variant (identifiant "
                         "capitalisé), trouvé : « %.*s »",
                         (int)t->text_len, t->text, (int)t->text_len, t->text);
                leave(p);
                return NULL;
            }
            advance(p);
            n = node_new(p, TOM_N_PAT_VARIANT, t);
            set_name(n, t);
            n->has_args = true;
            if (!at(p, TOM_TK_RPAREN)) {
                do {
                    TomNode *sub = parse_pattern(p);
                    if (!sub) {
                        leave(p);
                        return NULL;
                    }
                    list_push(&n->list, sub);
                } while (at(p, TOM_TK_COMMA) && advance(p));
            }
            if (!expect(p, TOM_TK_RPAREN, "« , » ou « ) »")) {
                leave(p);
                return NULL;
            }
            n = finish(p, n);
        } else if (is_ctor) {
            n = node_new(p, TOM_N_PAT_VARIANT, t);
            set_name(n, t);
            n = finish(p, n);
        } else {
            n = node_new(p, TOM_N_PAT_BIND, t);
            set_name(n, t);
            n = finish(p, n);
        }
        break;
    }
    case TOM_TK_INT:
    case TOM_TK_FLOAT:
    case TOM_TK_STRING:
        advance(p);
        n = node_new(p, TOM_N_PAT_LIT, t);
        n->token = t;
        n = finish(p, n);
        break;
    case TOM_TK_KW_TRUE:
    case TOM_TK_KW_FALSE:
        advance(p);
        n = node_new(p, TOM_N_PAT_LIT, t);
        n->bool_value = t->kind == TOM_TK_KW_TRUE;
        n = finish(p, n);
        break;
    case TOM_TK_RESERVED:
        error_reserved(p, t);
        leave(p);
        return NULL;
    default:
        error_expected(p, "un motif");
        leave(p);
        return NULL;
    }
    leave(p);
    return n;
}

/* match_stmt = "match" expression ":" NEWLINE INDENT match_arm { match_arm } DEDENT
 * match_arm  = pattern ":" block */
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
        TomNode *pat = parse_pattern(p);
        if (!pat) {
            sync_line(p);
            continue;
        }
        TomNode *arm = node_new(p, TOM_N_ARM, pt);
        set_name(arm, pt);
        arm->b = pat;
        /* Compatibilité 0.1 pour les passes aval (resolver, typecheck,
         * codegen) : name, has_args et la liaison unique quand le motif
         * n'en a qu'une ; sinon a reste NULL (les liaisons multiples ou
         * imbriquées seront déclarées par le resolver 0.3, via arm->b). */
        if (pat->kind == TOM_N_PAT_BIND) {
            arm->a = pat;
        } else if (pat->kind == TOM_N_PAT_VARIANT) {
            arm->has_args = pat->has_args;
            if (pat->list.count == 1 && pat->list.items[0]->kind == TOM_N_PAT_BIND)
                arm->a = pat->list.items[0];
        }
        if (!expect(p, TOM_TK_COLON, "« : »")) {
            sync_line(p);
            continue;
        }
        finish(p, arm);
        if (parse_block(p, &arm->list, false)) list_push(&n->list, arm);
    }
    if (at(p, TOM_TK_DEDENT)) advance(p);
    leave(p);
    return finish(p, n);
}

/* Clause de contrat (0.4, DR-08) : « requires » / « ensures » suivi
 * d'une expression, en tête du corps de la fonction. Appelée seulement
 * quand p->contract_head est vrai ; sinon TOM-PARSE-009. */
static TomNode *parse_contract(Parser *p) {
    const TomToken *kw = advance(p); /* requires / ensures */
    TomNode *n = node_new(p, TOM_N_CONTRACT, kw);
    n->is_requires = kw->kind == TOM_TK_KW_REQUIRES;
    n->token = kw;
    n->a = parse_expr(p);
    if (!n->a) return NULL;
    return finish(p, n);
}

/* Clause ZÊTA de tête de corps (spec/zeta.md §2) :
 * « context nom: Type {, nom: Type} » ou « effects Nom {, Nom} ».
 * La validation des catégories d'effets est au typage (TOM-TYPE-029). */
static TomNode *parse_zeta_clause(Parser *p) {
    const TomToken *kw = advance(p); /* context / effects */
    TomNode *n = node_new(p, TOM_N_ZETA_CLAUSE, kw);
    n->op = kw->kind;
    n->token = kw;
    if (kw->kind == TOM_TK_KW_CONTEXT) {
        do {
            const TomToken *rn = peek(p);
            if (!expect(p, TOM_TK_IDENT, "un nom de ressource")) return NULL;
            TomNode *res = node_new(p, TOM_N_CTX_RES, rn);
            set_name(res, rn);
            if (!expect(p, TOM_TK_COLON, "« : » et le type de la ressource")) return NULL;
            res->a = parse_type(p);
            if (!res->a) return NULL;
            list_push(&n->list, finish(p, res));
        } while (at(p, TOM_TK_COMMA) && advance(p));
    } else {
        do {
            const TomToken *en = peek(p);
            if (!expect(p, TOM_TK_IDENT, "un nom de catégorie d'effet")) return NULL;
            TomNode *e = node_new(p, TOM_N_IDENT, en);
            set_name(e, en);
            list_push(&n->list, finish(p, e));
        } while (at(p, TOM_TK_COMMA) && advance(p));
    }
    return finish(p, n);
}

/* Bloc non sûr (0.6, OD-079) : « unsafe: » suivi d'un bloc indenté.
 * Le contrôle du module déclarant et des appels est au typage
 * (TOM-TYPE-021/022) ; ici, seule la forme est analysée. */
static TomNode *parse_unsafe(Parser *p) {
    const TomToken *kw = advance(p); /* unsafe */
    TomNode *n = node_new(p, TOM_N_UNSAFE, kw);
    if (!expect(p, TOM_TK_COLON, "« : »")) {
        sync_line(p);
        return NULL;
    }
    if (!parse_block(p, &n->list, false)) return NULL;
    return finish(p, n);
}

static TomNode *parse_statement(Parser *p) {
    p->panic = false;
    const TomToken *t = peek(p);
    if (t->kind == TOM_TK_KW_REQUIRES || t->kind == TOM_TK_KW_ENSURES) {
        if (!p->contract_head) {
            error_at(p, t, "TOM-PARSE-009",
                     "placer les clauses « requires » / « ensures » juste après la ligne "
                     "« def …: », avant la première instruction du corps",
                     "clause de contrat mal placée");
            sync_line(p);
            return NULL;
        }
        TomNode *n = parse_contract(p);
        if (!n) {
            sync_line(p);
            return NULL;
        }
        return end_statement(p) ? n : NULL;
    }
    if (t->kind == TOM_TK_KW_CONTEXT || t->kind == TOM_TK_KW_EFFECTS) {
        if (!p->zeta_head) {
            error_at(p, t, "TOM-PARSE-012",
                     "placer les clauses « context » / « effects » juste après la "
                     "ligne « zeta …: », avant la première instruction du corps",
                     "clause « %s » mal placée : elle n'est admise qu'en tête d'un "
                     "corps de zêta",
                     tom_token_kind_text(t->kind));
            sync_line(p);
            return NULL;
        }
        TomNode *n = parse_zeta_clause(p);
        if (!n) {
            sync_line(p);
            return NULL;
        }
        return end_statement(p) ? n : NULL;
    }
    p->contract_head = false;
    p->zeta_head = false;
    TomNode *n = NULL;
    switch (t->kind) {
    case TOM_TK_KW_IF: return parse_if(p);
    case TOM_TK_KW_WHILE: return parse_while(p);
    case TOM_TK_KW_FOR: return parse_for(p);
    case TOM_TK_KW_MATCH: return parse_match(p);
    case TOM_TK_KW_UNSAFE: return parse_unsafe(p);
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
    if (!parse_type_params(p, &f->list3, "TOM-PARSE-001")) goto fail;
    if (!expect(p, TOM_TK_LPAREN, "« ( »")) goto fail;
    if (!at(p, TOM_TK_RPAREN)) {
        do {
            if (reject_mode_prefix(p, "sur un paramètre d'une fonction ordinaire"))
                goto fail;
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
        if (reject_mode_return(p)) goto fail;
        f->a = parse_type(p);
        if (!f->a) goto fail;
    }
    if (!expect(p, TOM_TK_COLON, "« : »")) goto fail;
    if (!parse_block(p, &f->list2, true)) return NULL;
    return finish(p, f);
fail:
    sync_line(p);
    return NULL;
}

/* Déclaration de zêta (ZÊTA, spec/zeta.md §1) : [ "pub" ] "zeta"
 * identifier [ type_params ] "(" [ parameters ] ")" [ "->" type ]
 * ":" block. Même forme qu'une fonction, sans « pure » ; les
 * paramètres de type sont analysés puis rejetés au typage
 * (TOM-TYPE-028, OD-091). Le corps est analysé avec zeta_head. */
static TomNode *parse_zeta_decl(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *f = node_new(p, TOM_N_ZETA_DECL, first);
    if (at(p, TOM_TK_KW_PUB)) {
        advance(p);
        f->is_pub = true;
    }
    if (!expect(p, TOM_TK_KW_ZETA, "« zeta »")) goto fail;
    const TomToken *name = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de zêta")) goto fail;
    set_name(f, name);
    if (at(p, TOM_TK_LBRACKET)) {
        if (!parse_type_params(p, &f->list3, "TOM-PARSE-001")) goto fail;
    }
    if (!expect(p, TOM_TK_LPAREN, "« ( »")) goto fail;
    if (!at(p, TOM_TK_RPAREN)) {
        do {
            if (reject_mode_prefix(p, "sur un paramètre d'une zêta")) goto fail;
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
        if (reject_mode_return(p)) goto fail;
        f->a = parse_type(p);
        if (!f->a) goto fail;
    }
    if (!expect(p, TOM_TK_COLON, "« : »")) goto fail;
    p->next_block_zeta = true;
    if (!parse_block(p, &f->list2, true)) return NULL;
    return finish(p, f);
fail:
    sync_line(p);
    return NULL;
}

/* Déclaration de chaîne (ZÊTA, OD-089) : [ "pub" ] "chain"
 * identifier "=" expression NEWLINE. */
static TomNode *parse_chain_decl(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *n = node_new(p, TOM_N_CHAIN_DECL, first);
    if (at(p, TOM_TK_KW_PUB)) {
        advance(p);
        n->is_pub = true;
    }
    if (!expect(p, TOM_TK_KW_CHAIN, "« chain »")) goto fail;
    const TomToken *name = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de chaîne")) goto fail;
    set_name(n, name);
    if (!expect(p, TOM_TK_ASSIGN, "« = »")) goto fail;
    n->a = parse_expr(p);
    if (!n->a) goto fail;
    if (!end_statement(p)) return NULL;
    return finish(p, n);
fail:
    sync_line(p);
    return NULL;
}

/* Type opaque (1.3, OD-097, FFI-E-01) : "extern" "type" identifier
 * NEWLINE — « type » est un mot RÉSERVÉ du lexer, reconnu dans cette
 * seule séquence. Aucun corps : toute suite autre qu'une fin de ligne
 * est TOM-PARSE-013. Le mot-clé « extern » est déjà consommé. */
static TomNode *parse_extern_type(Parser *p, const TomToken *first, bool is_pub) {
    TomNode *d = node_new(p, TOM_N_EXTERN_TYPE, first);
    d->is_pub = is_pub;
    advance(p); /* type (réservé) */
    const TomToken *name = peek(p);
    if (!at(p, TOM_TK_IDENT)) {
        error_at(p, name, "TOM-PARSE-013",
                 "écrire « extern type Nom » : un nom de type, puis une fin de ligne",
                 "déclaration « extern type » sans nom");
        sync_line(p);
        return NULL;
    }
    advance(p);
    set_name(d, name);
    if (!at(p, TOM_TK_NEWLINE)) {
        error_at(p, peek(p), "TOM-PARSE-013",
                 "un type opaque n'a ni corps ni champs : terminer la ligne après le nom",
                 "déclaration « extern type » avec un corps ou une suite inattendue");
        sync_line(p);
        return NULL;
    }
    advance(p);
    return finish(p, d);
}

/* Structure extern (1.3, OD-097, FFI-E-07) : "extern" "struct"
 * identifier ":" NEWLINE INDENT { identifier ":" type NEWLINE } DEDENT.
 * Nœud TOM_N_TYPE_DECL (is_extern_struct) : le resolver l'enregistre
 * comme un struct (constructeur positionnel compris) ; les contrôles
 * de champs (TOM-TYPE-030) et de confinement (TOM-TYPE-022) sont au
 * typage. Formes fautives : TOM-PARSE-013. « extern » déjà consommé. */
static TomNode *parse_extern_struct(Parser *p, const TomToken *first, bool is_pub) {
    TomNode *d = node_new(p, TOM_N_TYPE_DECL, first);
    d->is_pub = is_pub;
    d->is_extern_struct = true;
    advance(p); /* struct */
    const TomToken *name = peek(p);
    if (!at(p, TOM_TK_IDENT)) {
        error_at(p, name, "TOM-PARSE-013",
                 "écrire « extern struct Nom: » suivi de champs indentés « nom: Type »",
                 "déclaration « extern struct » sans nom");
        sync_line(p);
        return NULL;
    }
    advance(p);
    set_name(d, name);
    if (!at(p, TOM_TK_COLON)) {
        error_at(p, peek(p), "TOM-PARSE-013",
                 "écrire « extern struct Nom: » suivi de champs indentés « nom: Type »",
                 "déclaration « extern struct » sans « : »");
        sync_line(p);
        return NULL;
    }
    advance(p);
    if (!at(p, TOM_TK_NEWLINE)) {
        error_at(p, peek(p), "TOM-PARSE-013",
                 "placer les champs à la ligne suivante, indentés",
                 "déclaration « extern struct » : une fin de ligne est attendue après « : »");
        sync_line(p);
        return NULL;
    }
    advance(p);
    if (!at(p, TOM_TK_INDENT)) {
        error_at(p, peek(p), "TOM-PARSE-013",
                 "un « extern struct » déclare au moins un champ, indenté",
                 "déclaration « extern struct » sans champ");
        return NULL;
    }
    advance(p);
    if (at(p, TOM_TK_DEDENT)) {
        error_at(p, peek(p), "TOM-PARSE-013",
                 "un « extern struct » déclare au moins un champ, indenté",
                 "déclaration « extern struct » sans champ");
        advance(p);
        return NULL;
    }
    while (!at(p, TOM_TK_DEDENT) && !at(p, TOM_TK_EOF)) {
        p->panic = false;
        const TomToken *ft = peek(p);
        if (reject_mode_prefix(p, "sur un champ d'« extern struct »")) {
            sync_line(p);
            return NULL;
        }
        if (!at(p, TOM_TK_IDENT)) {
            error_at(p, ft, "TOM-PARSE-013",
                     "écrire nom: Type, un champ par ligne",
                     "champ d'« extern struct » mal formé : un nom de champ est attendu");
            sync_line(p);
            return NULL;
        }
        advance(p);
        TomNode *fld = node_new(p, TOM_N_FIELD, ft);
        set_name(fld, ft);
        if (!at(p, TOM_TK_COLON)) {
            error_at(p, peek(p), "TOM-PARSE-013", "écrire nom: Type",
                     "champ d'« extern struct » mal formé : « : » et le type du champ "
                     "sont attendus");
            sync_line(p);
            return NULL;
        }
        advance(p);
        TomNode *ty = parse_type_quiet(p);
        if (!ty) {
            error_at(p, peek(p), "TOM-PARSE-013", "écrire nom: Type",
                     "champ d'« extern struct » mal formé : un type de champ est attendu");
            sync_line(p);
            return NULL;
        }
        fld->a = ty;
        if (!at(p, TOM_TK_NEWLINE)) {
            error_at(p, peek(p), "TOM-PARSE-013", "écrire un champ par ligne",
                     "champ d'« extern struct » mal formé : une fin de ligne est attendue");
            sync_line(p);
            return NULL;
        }
        advance(p);
        list_push(&d->list, finish(p, fld));
    }
    if (at(p, TOM_TK_DEDENT)) advance(p);
    return finish(p, d);
}

/* Déclaration externe (0.6, OD-079) : [ "pub" ] "extern" "def"
 * identifier "(" [ parameters ] ")" [ "->" type_expr ] NEWLINE —
 * forme signature, sans corps ni « : » final, comme les signatures
 * de trait. Nœud TOM_N_EXTERN (is_abstract), résolu comme une
 * fonction par le resolver ; les contrôles FFI sont au typage.
 * 1.3 (OD-097) : « extern type » (type opaque) et « extern struct »
 * sont dispatchés avant la forme « def ». */
static TomNode *parse_extern_decl(Parser *p) {
    const TomToken *first = peek(p);
    bool is_pub = false;
    if (at(p, TOM_TK_KW_PUB)) {
        advance(p);
        is_pub = true;
    }
    if (!expect(p, TOM_TK_KW_EXTERN, "« extern »")) {
        sync_line(p);
        return NULL;
    }
    {
        const TomToken *nx = peek(p);
        if (nx->kind == TOM_TK_RESERVED && nx->text_len == 4 &&
            memcmp(nx->text, "type", 4) == 0)
            return parse_extern_type(p, first, is_pub);
        if (nx->kind == TOM_TK_KW_STRUCT) return parse_extern_struct(p, first, is_pub);
    }
    TomNode *f = node_new(p, TOM_N_EXTERN, first);
    f->is_abstract = true;
    f->is_pub = is_pub;
    if (!expect(p, TOM_TK_KW_DEF, "« def »")) goto fail;
    {
        const TomToken *name = peek(p);
        if (!expect(p, TOM_TK_IDENT, "un nom de fonction")) goto fail;
        set_name(f, name);
    }
    if (!expect(p, TOM_TK_LPAREN, "« ( »")) goto fail;
    if (!at(p, TOM_TK_RPAREN)) {
        do {
            /* 1.3 (FFI-F-01) : préfixe de mode éventuel (« mut »,
             * « owned », « out »), propre aux paramètres FFI. */
            int mode = ffi_mode_peek(p);
            if (mode != TOM_FFI_BORROW) advance(p);
            const TomToken *pn = peek(p);
            if (!expect(p, TOM_TK_IDENT, "un nom de paramètre")) goto fail;
            TomNode *param = node_new(p, TOM_N_PARAM, pn);
            param->ffi_mode = (uint8_t)mode;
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
        if (reject_mode_return(p)) goto fail;
        f->a = parse_type(p);
        if (!f->a) goto fail;
    }
    if (!expect(p, TOM_TK_NEWLINE, "une fin de ligne après la signature (pas de corps)"))
        goto fail;
    return finish(p, f);
fail:
    sync_line(p);
    return NULL;
}

/* Export (1.3 niveau C, OD-097, spec/ffi.md §7.2, FFI-G-06) :
 * « export » « def » identifier « ( » [ ffi_parameters ] « ) »
 * [ « -> » type ] « : » block. Nœud TOM_N_FUNC ordinaire avec
 * is_export : le resolver l'enregistre comme une fonction, le corps
 * suit les règles ordinaires ; la conformité de la signature (types
 * FFI, modes, module principal seul) est vérifiée au typage
 * (TOM-TYPE-034 / TOM-TYPE-031). « export » non suivi de « def » :
 * TOM-PARSE-013 (FFI-I-02). */
static TomNode *parse_export_decl(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *f = node_new(p, TOM_N_FUNC, first);
    f->is_export = true;
    advance(p); /* export */
    if (!at(p, TOM_TK_KW_DEF)) {
        error_at(p, peek(p), "TOM-PARSE-013",
                 "écrire « export def nom(paramètres) -> Type: » suivi du corps",
                 "« export » non suivi de « def »");
        sync_line(p);
        return NULL;
    }
    advance(p); /* def */
    {
        const TomToken *name = peek(p);
        if (!expect(p, TOM_TK_IDENT, "un nom de fonction")) goto fail;
        set_name(f, name);
    }
    if (!expect(p, TOM_TK_LPAREN, "« ( »")) goto fail;
    if (!at(p, TOM_TK_RPAREN)) {
        do {
            /* Modes de propriété admis, comme pour « extern def »
             * (FFI-F-01, FFI-G-06). */
            int mode = ffi_mode_peek(p);
            if (mode != TOM_FFI_BORROW) advance(p);
            const TomToken *pn = peek(p);
            if (!expect(p, TOM_TK_IDENT, "un nom de paramètre")) goto fail;
            TomNode *param = node_new(p, TOM_N_PARAM, pn);
            param->ffi_mode = (uint8_t)mode;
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
        if (reject_mode_return(p)) goto fail;
        f->a = parse_type(p);
        if (!f->a) goto fail;
    }
    if (!expect(p, TOM_TK_COLON, "« : »")) goto fail;
    if (!parse_block(p, &f->list2, true)) return NULL;
    return finish(p, f);
fail:
    sync_line(p);
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Imports, traits, implémentations (0.5, DR-07, DR-02 partie 2)       */

/* import_decl = "import" identifier { "." identifier } NEWLINE
 * name = chemin pointé complet : tranche du source du premier segment
 * au dernier (« std.text »). */
static TomNode *parse_import(Parser *p) {
    const TomToken *kw = advance(p); /* import */
    TomNode *n = node_new(p, TOM_N_IMPORT, kw);
    const TomToken *first = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un chemin de module")) {
        sync_line(p);
        return NULL;
    }
    const TomToken *last = first;
    while (at(p, TOM_TK_DOT)) {
        advance(p);
        last = peek(p);
        if (!expect(p, TOM_TK_IDENT, "un segment de chemin après « . »")) {
            sync_line(p);
            return NULL;
        }
    }
    n->name = first->text;
    n->name_len = last->span.end - first->span.start;
    if (!expect(p, TOM_TK_NEWLINE, "une fin de ligne après l'import")) {
        sync_line(p);
        return NULL;
    }
    return finish(p, n);
}

/* trait_method = [ "pure" ] "def" identifier [ type_params ]
 * "(" [ parameters ] ")" [ "->" type_expr ] NEWLINE
 * Signature sans corps : nœud FUNC avec is_abstract, list2 vide. */
static TomNode *parse_trait_method(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *f = node_new(p, TOM_N_FUNC, first);
    f->is_abstract = true;
    if (at(p, TOM_TK_KW_PURE)) {
        advance(p);
        f->is_pure = true;
    }
    if (!expect(p, TOM_TK_KW_DEF, "« def »")) return NULL;
    const TomToken *name = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de méthode")) return NULL;
    set_name(f, name);
    if (!parse_type_params(p, &f->list3, "TOM-PARSE-001")) return NULL;
    if (!expect(p, TOM_TK_LPAREN, "« ( »")) return NULL;
    if (!at(p, TOM_TK_RPAREN)) {
        do {
            if (reject_mode_prefix(p, "sur un paramètre d'une signature de trait"))
                return NULL;
            const TomToken *pn = peek(p);
            if (!expect(p, TOM_TK_IDENT, "un nom de paramètre")) return NULL;
            TomNode *param = node_new(p, TOM_N_PARAM, pn);
            set_name(param, pn);
            if (!expect(p, TOM_TK_COLON, "« : » et le type du paramètre")) return NULL;
            param->a = parse_type(p);
            if (!param->a) return NULL;
            list_push(&f->list, finish(p, param));
        } while (at(p, TOM_TK_COMMA) && advance(p));
    }
    if (!expect(p, TOM_TK_RPAREN, "« , » ou « ) »")) return NULL;
    if (at(p, TOM_TK_ARROW)) {
        advance(p);
        if (reject_mode_return(p)) return NULL;
        f->a = parse_type(p);
        if (!f->a) return NULL;
    }
    if (!expect(p, TOM_TK_NEWLINE, "une fin de ligne après la signature (pas de corps)"))
        return NULL;
    return finish(p, f);
}

/* trait_decl = [ "pub" ] "trait" identifier ":" NEWLINE INDENT
 * trait_method { trait_method } DEDENT — au moins une signature,
 * sinon TOM-PARSE-008. */
static TomNode *parse_trait_decl(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *d = node_new(p, TOM_N_TRAIT, first);
    if (at(p, TOM_TK_KW_PUB)) {
        advance(p);
        d->is_pub = true;
    }
    if (!expect(p, TOM_TK_KW_TRAIT, "« trait »")) {
        sync_line(p);
        return NULL;
    }
    const TomToken *name = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de trait")) {
        sync_line(p);
        return NULL;
    }
    set_name(d, name);
    if (!expect(p, TOM_TK_COLON, "« : »")) {
        sync_line(p);
        return NULL;
    }
    if (!expect(p, TOM_TK_NEWLINE, "une fin de ligne après « : »")) {
        sync_line(p);
        return NULL;
    }
    if (!at(p, TOM_TK_INDENT)) {
        error_at(p, peek(p), "TOM-PARSE-008",
                 "un trait déclare au moins une signature indentée",
                 "trait sans signature");
        return NULL;
    }
    advance(p);
    if (at(p, TOM_TK_DEDENT)) {
        error_at(p, peek(p), "TOM-PARSE-008",
                 "un trait déclare au moins une signature indentée",
                 "trait sans signature");
        advance(p);
        return NULL;
    }
    while (!at(p, TOM_TK_DEDENT) && !at(p, TOM_TK_EOF)) {
        p->panic = false;
        TomNode *m = parse_trait_method(p);
        if (m) list_push(&d->list, m);
        else sync_line(p);
    }
    if (at(p, TOM_TK_DEDENT)) advance(p);
    return finish(p, d);
}

/* impl_decl = [ "pub" ] "impl" [ type_params ] [ identifier "." ]
 * identifier "for" type_expr ":" NEWLINE INDENT
 * function_decl { function_decl } DEDENT */
static TomNode *parse_impl_decl(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *d = node_new(p, TOM_N_IMPL, first);
    if (at(p, TOM_TK_KW_PUB)) {
        advance(p);
        d->is_pub = true;
    }
    if (!expect(p, TOM_TK_KW_IMPL, "« impl »")) {
        sync_line(p);
        return NULL;
    }
    if (!parse_type_params(p, &d->list3, "TOM-PARSE-001")) {
        sync_line(p);
        return NULL;
    }
    const TomToken *t1 = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de trait")) {
        sync_line(p);
        return NULL;
    }
    if (at(p, TOM_TK_DOT)) {
        advance(p);
        const TomToken *t2 = peek(p);
        if (!expect(p, TOM_TK_IDENT, "un nom de trait après « . »")) {
            sync_line(p);
            return NULL;
        }
        d->mod = t1->text;
        d->mod_len = t1->text_len;
        set_name(d, t2);
    } else {
        set_name(d, t1);
    }
    if (!expect(p, TOM_TK_KW_FOR, "« for »")) {
        sync_line(p);
        return NULL;
    }
    d->a = parse_type(p);
    if (!d->a) {
        sync_line(p);
        return NULL;
    }
    if (!expect(p, TOM_TK_COLON, "« : »")) {
        sync_line(p);
        return NULL;
    }
    if (!expect(p, TOM_TK_NEWLINE, "une fin de ligne après « : »")) {
        sync_line(p);
        return NULL;
    }
    if (!at(p, TOM_TK_INDENT)) {
        error_at(p, peek(p), "TOM-PARSE-005",
                 "indenter les définitions de quatre espaces ; une implémentation "
                 "contient au moins une définition",
                 "bloc indenté attendu après « : »");
        return NULL;
    }
    advance(p);
    while (!at(p, TOM_TK_DEDENT) && !at(p, TOM_TK_EOF)) {
        p->panic = false;
        TomNode *f = parse_function(p);
        if (f) list_push(&d->list, f);
    }
    if (at(p, TOM_TK_DEDENT)) advance(p);
    if (d->list.count == 0) {
        error_at(p, peek(p), "TOM-PARSE-001",
                 "une implémentation définit au moins une méthode du trait",
                 "implémentation sans définition");
        return NULL;
    }
    return finish(p, d);
}

/* ------------------------------------------------------------------ */
/* Déclarations de types (DR-02, 0.3)                                  */

/* Émet TOM-PARSE-008 sur le token courant, au format
 * « attendu : X, trouvé : Y ». */
static void error_008_expected(Parser *p, const char *what, const char *help) {
    char found[160];
    describe(peek(p), found, sizeof found);
    error_at(p, peek(p), "TOM-PARSE-008", help, "attendu : %s, trouvé : %s", what, found);
}

/* Reprise après une erreur dans une déclaration de type : si le bloc a
 * été ouvert, saute jusqu'à son DEDENT (consommé) ; sinon, saute la
 * ligne courante (et le bloc qu'elle ouvrait éventuellement). */
static void sync_type_decl(Parser *p, bool in_block) {
    if (!in_block) {
        sync_line(p);
        return;
    }
    while (!at(p, TOM_TK_DEDENT) && !at(p, TOM_TK_EOF)) advance(p);
    if (at(p, TOM_TK_DEDENT)) advance(p);
}

/* Analyse un type en supprimant ses diagnostics : l'erreur est
 * TOM-PARSE-008, émise par l'appelant (parse_type émet TOM-PARSE-001
 * via expect ; p->panic = true le fait taire). */
static TomNode *parse_type_quiet(Parser *p) {
    bool saved = p->panic;
    p->panic = true;
    TomNode *ty = parse_type(p);
    p->panic = saved;
    return ty;
}

static TomNode *parse_type_decl(Parser *p) {
    const TomToken *first = peek(p);
    TomNode *d = node_new(p, TOM_N_TYPE_DECL, first);
    if (at(p, TOM_TK_KW_PUB)) {
        advance(p);
        d->is_pub = true;
    }
    const TomToken *kw = peek(p);
    bool is_enum = at(p, TOM_TK_KW_ENUM);
    advance(p); /* enum / struct */
    d->is_enum = is_enum;
    (void)kw;
    const TomToken *name = peek(p);
    if (!expect(p, TOM_TK_IDENT, "un nom de type")) {
        sync_line(p);
        return NULL;
    }
    set_name(d, name);
    if (!parse_type_params(p, &d->list3, "TOM-PARSE-008")) {
        sync_line(p);
        return NULL;
    }
    if (!at(p, TOM_TK_COLON)) {
        error_008_expected(p, "« : »", "écrire enum Nom: ou struct Nom:");
        sync_line(p);
        return NULL;
    }
    advance(p);
    if (!at(p, TOM_TK_NEWLINE)) {
        error_008_expected(p, "une fin de ligne après « : »",
                           "placer les variants ou les champs à la ligne suivante, indentés");
        sync_line(p);
        return NULL;
    }
    advance(p);
    if (!at(p, TOM_TK_INDENT)) {
        error_008_expected(p, "un bloc indenté de variants ou de champs",
                           "un enum déclare au moins un variant, un struct au moins un champ");
        return NULL;
    }
    advance(p);
    if (at(p, TOM_TK_DEDENT)) {
        error_at(p, peek(p), "TOM-PARSE-008",
                 is_enum ? "un enum déclare au moins un variant"
                         : "un struct déclare au moins un champ",
                 is_enum ? "enum sans variant" : "struct sans champ");
        advance(p);
        return NULL;
    }
    while (!at(p, TOM_TK_DEDENT) && !at(p, TOM_TK_EOF)) {
        p->panic = false;
        if (is_enum) {
            const TomToken *vt = peek(p);
            if (!at(p, TOM_TK_IDENT)) {
                error_008_expected(p, "un nom de variant",
                                   "écrire Variant ou Variant(T1, T2), un par ligne");
                sync_type_decl(p, true);
                return NULL;
            }
            advance(p);
            TomNode *v = node_new(p, TOM_N_VARIANT, vt);
            set_name(v, vt);
            if (at(p, TOM_TK_LPAREN)) {
                advance(p);
                v->has_args = true;
                if (!at(p, TOM_TK_RPAREN)) {
                    for (;;) {
                        TomNode *ty = parse_type_quiet(p);
                        if (!ty) {
                            error_008_expected(p, "un type de charge",
                                               "écrire Variant(T1, T2) avec un type par charge");
                            sync_type_decl(p, true);
                            return NULL;
                        }
                        list_push(&v->list, ty);
                        if (at(p, TOM_TK_COMMA)) {
                            advance(p);
                            continue;
                        }
                        break;
                    }
                }
                if (!at(p, TOM_TK_RPAREN)) {
                    error_008_expected(p, "« , » ou « ) »", "fermer la liste des charges");
                    sync_type_decl(p, true);
                    return NULL;
                }
                advance(p);
            }
            if (!at(p, TOM_TK_NEWLINE)) {
                error_008_expected(p, "une fin de ligne",
                                   "écrire un variant par ligne");
                sync_type_decl(p, true);
                return NULL;
            }
            advance(p);
            list_push(&d->list, finish(p, v));
        } else {
            const TomToken *ft = peek(p);
            if (reject_mode_prefix(p, "sur un champ")) {
                sync_type_decl(p, true);
                return NULL;
            }
            if (!at(p, TOM_TK_IDENT)) {
                error_008_expected(p, "un nom de champ",
                                   "écrire nom: Type, un champ par ligne");
                sync_type_decl(p, true);
                return NULL;
            }
            advance(p);
            TomNode *fld = node_new(p, TOM_N_FIELD, ft);
            set_name(fld, ft);
            if (!at(p, TOM_TK_COLON)) {
                error_008_expected(p, "« : » et le type du champ",
                                   "écrire nom: Type");
                sync_type_decl(p, true);
                return NULL;
            }
            advance(p);
            TomNode *ty = parse_type_quiet(p);
            if (!ty) {
                error_008_expected(p, "un type de champ", "écrire nom: Type");
                sync_type_decl(p, true);
                return NULL;
            }
            fld->a = ty;
            if (!at(p, TOM_TK_NEWLINE)) {
                error_008_expected(p, "une fin de ligne",
                                   "écrire un champ par ligne");
                sync_type_decl(p, true);
                return NULL;
            }
            advance(p);
            list_push(&d->list, finish(p, fld));
        }
    }
    if (at(p, TOM_TK_DEDENT)) advance(p);
    return finish(p, d);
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
    bool seen_decl = false; /* 0.5 : toute déclaration non-import (OD-070) */
    bool at_start = true;  /* 0.6 (OD-079) : aucun jeton significatif lu
                              * (les NEWLINE initiaux ne comptent pas) */
    while (!at(&p, TOM_TK_EOF)) {
        p.panic = false;
        const TomToken *t = peek(&p);
        bool is_first = at_start;
        if (t->kind != TOM_TK_NEWLINE && t->kind != TOM_TK_DEDENT) at_start = false;
        switch (t->kind) {
        case TOM_TK_NEWLINE:
        case TOM_TK_DEDENT: /* défensif : le lexer équilibre les DEDENT */
            advance(&p);
            break;
        case TOM_TK_KW_UNSAFE: {
            /* « unsafe module » (0.6, OD-079) : « module » reste un mot
             * RÉSERVÉ du lexer (TOM_TK_RESERVED, TOM-PARSE-004 partout
             * ailleurs) ; le parser ne le reconnaît que dans cette
             * séquence initiale exacte, en toute première ligne. */
            const TomToken *nx =
                p.pos + 1 < p.toks->count ? &p.toks->items[p.pos + 1] : NULL;
            bool is_module = nx && nx->kind == TOM_TK_RESERVED && nx->text_len == 6 &&
                             memcmp(nx->text, "module", 6) == 0;
            if (is_module && is_first) {
                advance(&p); /* unsafe */
                advance(&p); /* module (réservé) */
                ast->root->is_unsafe_module = true;
                if (!expect(&p, TOM_TK_NEWLINE,
                            "une fin de ligne après « unsafe module »"))
                    sync_line(&p);
            } else if (is_module) {
                error_at(&p, t, "TOM-PARSE-011",
                         "déplacer la ligne « unsafe module » en première ligne du "
                         "fichier, ou la retirer",
                         "déclaration « unsafe module » mal placée : elle n'est admise "
                         "qu'en toute première ligne du fichier, avant les imports, "
                         "et au plus une fois");
                sync_line(&p);
            } else {
                error_at(&p, t, "TOM-PARSE-001",
                         "« unsafe » ne s'emploie qu'en première ligne (« unsafe "
                         "module ») ou comme bloc « unsafe: » dans un corps",
                         "« unsafe » ne commence pas une déclaration");
                sync_line(&p);
            }
            break;
        }
        case TOM_TK_KW_EXTERN: {
            TomNode *d = parse_extern_decl(&p);
            seen_decl = true;
            if (d) list_push(&ast->root->list, d);
            break;
        }
        case TOM_TK_KW_EXPORT: {
            TomNode *d = parse_export_decl(&p);
            seen_decl = true;
            if (d) list_push(&ast->root->list, d);
            break;
        }
        case TOM_TK_KW_IMPORT: {
            if (seen_decl) {
                error_at(&p, t, "TOM-PARSE-010",
                         "déplacer l'import en tête du fichier, avant la première "
                         "déclaration",
                         "déclaration « import » mal placée : les imports se placent en "
                         "tête de fichier");
                sync_line(&p);
                break;
            }
            TomNode *im = parse_import(&p);
            if (im) list_push(&ast->root->list, im);
            break;
        }
        case TOM_TK_KW_TRAIT: {
            TomNode *d = parse_trait_decl(&p);
            seen_decl = true;
            if (d) list_push(&ast->root->list, d);
            break;
        }
        case TOM_TK_KW_IMPL: {
            TomNode *d = parse_impl_decl(&p);
            seen_decl = true;
            if (d) list_push(&ast->root->list, d);
            break;
        }
        case TOM_TK_KW_ENUM:
        case TOM_TK_KW_STRUCT: {
            TomNode *d = parse_type_decl(&p);
            seen_decl = true;
            if (d) list_push(&ast->root->list, d);
            break;
        }
        case TOM_TK_KW_DEF:
        case TOM_TK_KW_PURE: {
            TomNode *f = parse_function(&p);
            seen_decl = true;
            if (f) list_push(&ast->root->list, f);
            break;
        }
        case TOM_TK_KW_ZETA: {
            TomNode *d = parse_zeta_decl(&p);
            seen_decl = true;
            if (d) list_push(&ast->root->list, d);
            break;
        }
        case TOM_TK_KW_CHAIN: {
            TomNode *d = parse_chain_decl(&p);
            seen_decl = true;
            if (d) list_push(&ast->root->list, d);
            break;
        }
        case TOM_TK_KW_PUB: {
            /* pub enum / pub struct / pub trait / pub impl, sinon
             * pub [pure] def. */
            seen_decl = true;
            const TomToken *nx = p.pos + 1 < p.toks->count ? &p.toks->items[p.pos + 1] : NULL;
            if (nx && (nx->kind == TOM_TK_KW_ENUM || nx->kind == TOM_TK_KW_STRUCT)) {
                TomNode *d = parse_type_decl(&p);
                if (d) list_push(&ast->root->list, d);
            } else if (nx && nx->kind == TOM_TK_KW_TRAIT) {
                TomNode *d = parse_trait_decl(&p);
                if (d) list_push(&ast->root->list, d);
            } else if (nx && nx->kind == TOM_TK_KW_IMPL) {
                TomNode *d = parse_impl_decl(&p);
                if (d) list_push(&ast->root->list, d);
            } else if (nx && nx->kind == TOM_TK_KW_EXTERN) {
                TomNode *d = parse_extern_decl(&p);
                if (d) list_push(&ast->root->list, d);
            } else if (nx && nx->kind == TOM_TK_KW_ZETA) {
                TomNode *d = parse_zeta_decl(&p);
                if (d) list_push(&ast->root->list, d);
            } else if (nx && nx->kind == TOM_TK_KW_CHAIN) {
                TomNode *d = parse_chain_decl(&p);
                if (d) list_push(&ast->root->list, d);
            } else {
                TomNode *f = parse_function(&p);
                if (f) list_push(&ast->root->list, f);
            }
            break;
        }
        case TOM_TK_KW_FN:
        case TOM_TK_KW_SELF:
            error_at(&p, t, "TOM-PARSE-001",
                     "« fn » ne s'emploie qu'en position de type et « Self » que dans "
                     "les signatures de trait et les implémentations",
                     "« %.*s » ne commence pas une déclaration",
                     (int)t->text_len, t->text);
            sync_line(&p);
            break;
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
        case TOM_TK_KW_REQUIRES:
        case TOM_TK_KW_ENSURES:
            error_at(&p, t, "TOM-PARSE-009",
                     "placer les clauses « requires » / « ensures » juste après la ligne "
                     "« def …: », avant la première instruction du corps",
                     "clause de contrat mal placée : une clause ne se place que dans un corps "
                     "de fonction");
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
        free(ast->nodes[i]->list3.items);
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
    if (n->name_len == 2 && memcmp(n->name, "fn", 2) == 0) {
        /* Type fonction : fn(P, ...) -> R (list = paramètres, a = retour). */
        fputs("fn(", out);
        for (size_t i = 0; i < n->list.count; i++) {
            if (i) fputs(", ", out);
            dump_type(out, n->list.items[i]);
        }
        fputs(") -> ", out);
        dump_type(out, n->a);
        return;
    }
    if (n->mod) fprintf(out, "%.*s.", (int)n->mod_len, n->mod);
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
        if (n->list3.count) {
            fputc(' ', out);
            fputc('[', out);
            for (size_t i = 0; i < n->list3.count; i++) {
                if (i) fputs(", ", out);
                dump_type(out, n->list3.items[i]);
            }
            fputc(']', out);
        }
        for (size_t i = 0; i < n->list.count; i++) {
            fputc(' ', out);
            dump_expr(out, n->list.items[i]);
        }
        break;
    case TOM_N_ARRAY_LIT:
        fputs("array", out);
        for (size_t i = 0; i < n->list.count; i++) {
            fputc(' ', out);
            dump_expr(out, n->list.items[i]);
        }
        break;
    case TOM_N_LAMBDA:
        fputs("lambda", out);
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *prm = n->list.items[i];
            fprintf(out, " (%.*s", (int)prm->name_len, prm->name);
            if (prm->a) {
                fputs(" : ", out);
                dump_type(out, prm->a);
            }
            fputc(')', out);
        }
        fputc(' ', out);
        dump_expr(out, n->a);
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
    case TOM_N_ZETA_REF:
        fputs("zeta-ref ", out);
        if (n->mod) fprintf(out, "%.*s.", (int)n->mod_len, n->mod);
        fprintf(out, "%.*s", (int)n->name_len, n->name);
        break;
    case TOM_N_INJECT:
        fprintf(out, "inject %.*s ", (int)n->name_len, n->name);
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

/* Motif de match (0.3) : (pat-bind x @..), (pat-variant V (pat-...) @..),
 * (pat-lit 0 @..). */
static void dump_pattern(FILE *out, const TomNode *n) {
    switch (n->kind) {
    case TOM_N_PAT_BIND:
        fprintf(out, "(pat-bind %.*s ", (int)n->name_len, n->name);
        dump_pos(out, n);
        fputc(')', out);
        break;
    case TOM_N_PAT_VARIANT:
        fprintf(out, "(pat-variant %.*s", (int)n->name_len, n->name);
        if (n->has_args && n->list.count == 0) fputs("()", out);
        for (size_t i = 0; i < n->list.count; i++) {
            fputc(' ', out);
            dump_pattern(out, n->list.items[i]);
        }
        fputc(' ', out);
        dump_pos(out, n);
        fputc(')', out);
        break;
    case TOM_N_PAT_LIT:
        fputs("(pat-lit ", out);
        if (n->token) {
            if (n->token->kind == TOM_TK_STRING)
                dump_string(out, n->token->str_value, n->token->str_len);
            else
                fprintf(out, "%.*s", (int)n->token->text_len, n->token->text);
        } else {
            fputs(n->bool_value ? "true" : "false", out);
        }
        fputc(' ', out);
        dump_pos(out, n);
        fputc(')', out);
        break;
    default:
        fputs("(pat-?)", out);
        break;
    }
}

/* Vrai si le motif a la forme simple 0.1 (liaison, variant nu, variant
 * à une seule liaison) : le dump garde alors la forme historique
 * (arm Nom(liaison) @..). */
static bool pattern_is_simple(const TomNode *pat) {
    if (!pat) return false;
    if (pat->kind == TOM_N_PAT_BIND) return true;
    if (pat->kind != TOM_N_PAT_VARIANT) return false;
    return !pat->has_args || pat->list.count == 0 ||
           (pat->list.count == 1 && pat->list.items[0]->kind == TOM_N_PAT_BIND);
}

static void dump_stmt(FILE *out, const TomNode *n, int level) {
    indent(out, level);
    switch (n->kind) {
    case TOM_N_CONTRACT:
        fputs(n->is_requires ? "(requires " : "(ensures ", out);
        if (n->a) dump_expr(out, n->a);
        break;
    case TOM_N_ZETA_CLAUSE:
        if (n->op == TOM_TK_KW_CONTEXT) {
            fputs("(context", out);
            for (size_t i = 0; i < n->list.count; i++) {
                const TomNode *r = n->list.items[i];
                fprintf(out, " (%.*s : ", (int)r->name_len, r->name);
                dump_type(out, r->a);
                fputc(')', out);
            }
        } else {
            fputs("(effects", out);
            for (size_t i = 0; i < n->list.count; i++) {
                const TomNode *e = n->list.items[i];
                fprintf(out, " %.*s", (int)e->name_len, e->name);
            }
        }
        break;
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
            if (pattern_is_simple(arm->b)) {
                fprintf(out, "(arm %.*s", (int)arm->name_len, arm->name);
                if (arm->has_args) {
                    if (arm->a) fprintf(out, "(%.*s)", (int)arm->a->name_len, arm->a->name);
                    else fputs("()", out);
                }
            } else {
                fputs("(arm ", out);
                dump_pattern(out, arm->b);
            }
            fputc(' ', out);
            dump_pos(out, arm);
            dump_stmts(out, &arm->list, level + 2);
            fputc(')', out);
        }
        fputs(")\n", out);
        return;
    case TOM_N_UNSAFE:
        fputs("(unsafe ", out);
        dump_pos(out, n);
        dump_stmts(out, &n->list, level + 1);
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

static void dump_type_params(FILE *out, const TomNode *n) {
    if (!n->list3.count) return;
    fputc('[', out);
    for (size_t i = 0; i < n->list3.count; i++) {
        const TomNode *tp = n->list3.items[i];
        if (i) fputs(", ", out);
        fprintf(out, "%.*s", (int)tp->name_len, tp->name);
        if (tp->name2) {
            fputs(": ", out);
            if (tp->mod) fprintf(out, "%.*s.", (int)tp->mod_len, tp->mod);
            fprintf(out, "%.*s", (int)tp->name2_len, tp->name2);
        }
    }
    fputc(']', out);
}

static void dump_type_decl(FILE *out, const TomNode *d) {
    fprintf(out, "  (%s%s %.*s", d->is_extern_struct ? "extern-struct" : d->is_enum ? "enum" : "struct", d->is_pub ? " pub" : "",
            (int)d->name_len, d->name);
    if (d->list3.count) {
        fputc(' ', out);
        dump_type_params(out, d);
    }
    fputc(' ', out);
    dump_pos(out, d);
    for (size_t i = 0; i < d->list.count; i++) {
        const TomNode *item = d->list.items[i];
        fputc('\n', out);
        indent(out, 2);
        if (d->is_enum) {
            fprintf(out, "(variant %.*s", (int)item->name_len, item->name);
            if (item->has_args) {
                fputc('(', out);
                for (size_t j = 0; j < item->list.count; j++) {
                    if (j) fputs(", ", out);
                    dump_type(out, item->list.items[j]);
                }
                fputc(')', out);
            }
        } else {
            fprintf(out, "(field %.*s : ", (int)item->name_len, item->name);
            dump_type(out, item->a);
        }
        fputc(' ', out);
        dump_pos(out, item);
        fputc(')', out);
    }
    fputs(")\n", out);
}

/* Dump d'une fonction ou d'une signature de trait (is_abstract : pas
 * de corps), au niveau d'indentation `level` (unité : deux espaces).
 * Ne termine pas la ligne : l'appelant ajoute le « \n » ou la
 * parenthèse fermante de la déclaration englobante. */
static void dump_func_decl(FILE *out, const TomNode *f, int level) {
    indent(out, level);
    fprintf(out, "(def%s%s%s %.*s", f->is_pub ? " pub" : "", f->is_pure ? " pure" : "",
            f->is_export ? " export" : "", (int)f->name_len, f->name);
    if (f->list3.count) dump_type_params(out, f);
    fputc(' ', out);
    dump_pos(out, f);
    fputc('\n', out);
    indent(out, level + 1);
    fputs("(params", out);
    for (size_t j = 0; j < f->list.count; j++) {
        const TomNode *prm = f->list.items[j];
        fprintf(out, " (");
        /* 1.3 niveau C : les modes des paramètres d'un « export def »
         * figurent au dump, comme pour « extern def ». */
        if (f->is_export && prm->ffi_mode != TOM_FFI_BORROW)
            fprintf(out, "%s ", tom_ffi_mode_name(prm->ffi_mode));
        fprintf(out, "%.*s : ", (int)prm->name_len, prm->name);
        dump_type(out, prm->a);
        fputc(' ', out);
        dump_pos(out, prm);
        fputc(')', out);
    }
    fputs(")\n", out);
    indent(out, level + 1);
    fputs("(returns ", out);
    if (f->a) dump_type(out, f->a);
    else fputs("-", out);
    fputc(')', out);
    if (!f->is_abstract) {
        fputc('\n', out);
        indent(out, level + 1);
        fputs("(body", out);
        dump_stmts(out, &f->list2, level + 2);
        fputc(')', out);
    }
    fputc(')', out);
}

static void dump_trait_decl(FILE *out, const TomNode *d) {
    fprintf(out, "  (trait%s %.*s", d->is_pub ? " pub" : "", (int)d->name_len, d->name);
    fputc(' ', out);
    dump_pos(out, d);
    for (size_t i = 0; i < d->list.count; i++) {
        fputc('\n', out);
        dump_func_decl(out, d->list.items[i], 2);
    }
    fputs(")\n", out);
}

static void dump_impl_decl(FILE *out, const TomNode *d) {
    fputs("  (impl", out);
    if (d->list3.count) dump_type_params(out, d);
    fputc(' ', out);
    if (d->mod) fprintf(out, "%.*s.", (int)d->mod_len, d->mod);
    fprintf(out, "%.*s for ", (int)d->name_len, d->name);
    dump_type(out, d->a);
    fputc(' ', out);
    dump_pos(out, d);
    for (size_t i = 0; i < d->list.count; i++) {
        fputc('\n', out);
        dump_func_decl(out, d->list.items[i], 2);
    }
    fputs(")\n", out);
}

static void dump_extern_decl(FILE *out, const TomNode *d) {
    fprintf(out, "  (extern%s %.*s", d->is_pub ? " pub" : "", (int)d->name_len, d->name);
    fputc(' ', out);
    dump_pos(out, d);
    fputc('\n', out);
    indent(out, 2);
    fputs("(params", out);
    for (size_t j = 0; j < d->list.count; j++) {
        const TomNode *prm = d->list.items[j];
        fprintf(out, " (");
        if (prm->ffi_mode != TOM_FFI_BORROW)
            fprintf(out, "%s ", tom_ffi_mode_name(prm->ffi_mode));
        fprintf(out, "%.*s : ", (int)prm->name_len, prm->name);
        dump_type(out, prm->a);
        fputc(' ', out);
        dump_pos(out, prm);
        fputc(')', out);
    }
    fputs(")\n", out);
    indent(out, 2);
    fputs("(returns ", out);
    if (d->a) dump_type(out, d->a);
    else fputs("-", out);
    fputs("))\n", out);
}

static void dump_zeta_decl(FILE *out, const TomNode *f) {
    fprintf(out, "  (zeta%s %.*s", f->is_pub ? " pub" : "", (int)f->name_len, f->name);
    if (f->list3.count) dump_type_params(out, f);
    fputc(' ', out);
    dump_pos(out, f);
    fputc('\n', out);
    indent(out, 2);
    fputs("(params", out);
    for (size_t j = 0; j < f->list.count; j++) {
        const TomNode *prm = f->list.items[j];
        fprintf(out, " (%.*s : ", (int)prm->name_len, prm->name);
        dump_type(out, prm->a);
        fputc(' ', out);
        dump_pos(out, prm);
        fputc(')', out);
    }
    fputs(")\n", out);
    indent(out, 2);
    fputs("(returns ", out);
    if (f->a) dump_type(out, f->a);
    else fputs("-", out);
    fputc(')', out);
    fputc('\n', out);
    indent(out, 2);
    fputs("(body", out);
    dump_stmts(out, &f->list2, 3);
    fputs("))\n", out);
}

static void dump_chain_decl(FILE *out, const TomNode *d) {
    fprintf(out, "  (chain%s %.*s ", d->is_pub ? " pub" : "", (int)d->name_len, d->name);
    dump_pos(out, d);
    fputs("\n    = ", out);
    dump_expr(out, d->a);
    fputs(")\n", out);
}

void tom_ast_dump(FILE *out, const TomNode *root) {
    fputs("(program\n", out);
    if (root->is_unsafe_module) fputs("  (unsafe-module)\n", out);
    for (size_t i = 0; i < root->list.count; i++) {
        const TomNode *f = root->list.items[i];
        if (f->kind == TOM_N_TYPE_DECL) {
            dump_type_decl(out, f);
            continue;
        }
        if (f->kind == TOM_N_IMPORT) {
            fprintf(out, "  (import %.*s ", (int)f->name_len, f->name);
            dump_pos(out, f);
            fputs(")\n", out);
            continue;
        }
        if (f->kind == TOM_N_EXTERN) {
            dump_extern_decl(out, f);
            continue;
        }
        if (f->kind == TOM_N_EXTERN_TYPE) {
            fprintf(out, "  (extern-type%s %.*s ", f->is_pub ? " pub" : "",
                    (int)f->name_len, f->name);
            dump_pos(out, f);
            fputs(")\n", out);
            continue;
        }
        if (f->kind == TOM_N_TRAIT) {
            dump_trait_decl(out, f);
            continue;
        }
        if (f->kind == TOM_N_IMPL) {
            dump_impl_decl(out, f);
            continue;
        }
        if (f->kind == TOM_N_ZETA_DECL) {
            dump_zeta_decl(out, f);
            continue;
        }
        if (f->kind == TOM_N_CHAIN_DECL) {
            dump_chain_decl(out, f);
            continue;
        }
        dump_func_decl(out, f, 1);
        fputc('\n', out);
    }
    fputs(")\n", out);
}
