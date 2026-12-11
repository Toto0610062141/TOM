/* TOM — tomfmt (commande « tomc fmt », DR-10, jalon 0.2).
 * Voir fmt.h pour la forme canonique. Le formatage part de l'AST : chaque
 * ligne de code est reconstruite depuis les nœuds, puis les commentaires
 * (conservés par le lexer, dans l'ordre du source) sont replacés.
 *
 * Placement des commentaires (déterministe, donc idempotent) :
 *  - un commentaire est « en fin de ligne » s'il existe un token autre que
 *    NEWLINE, INDENT, DEDENT ou EOF sur la même ligne avant lui, sinon il
 *    est « seul sur sa ligne » ;
 *  - en fin de ligne : ajouté après la ligne de code correspondante,
 *    précédé de deux espaces (un seul par ligne ; les suivants, s'il y en
 *    a sur une instruction multiligne, deviennent des lignes propres) ;
 *  - seul sur sa ligne : sa propre ligne, à l'indentation de
 *    l'instruction ou de la fonction suivante ; les commentaires après la
 *    dernière fonction sont émis à la fin, à l'indentation 0.
 * Une ligne n'est jamais coupée : une longue expression reste sur une
 * seule ligne (le formatage ne connaît pas de limite de longueur).
 * Les parenthèses explicites du source (champ parens) sont conservées :
 * le nombre de paires émises est le maximum entre les parenthèses
 * explicites et celles qu'exige la précédence, pour que l'AST reparsée
 * soit identique (même parens=N). */
#include "fmt.h"

#include <stdlib.h>
#include <string.h>

#include "../lexer/lexer.h"
#include "../parser/parser.h"

/* ------------------------------------------------------------------ */
/* Tampon de chaîne                                                    */

typedef struct {
    char *buf;
    size_t len;
    size_t cap;
    bool oom;
} Str;

static void sb_putn(Str *s, const char *p, size_t n) {
    if (s->oom) return;
    if (n > (size_t)-1 - s->len - 1) { s->oom = true; return; }
    if (s->len + n + 1 > s->cap) {
        size_t cap = s->cap ? s->cap : 64;
        while (cap < s->len + n + 1) {
            if (cap > (size_t)-1 / 2) { s->oom = true; return; }
            cap *= 2;
        }
        char *nb = realloc(s->buf, cap);
        if (!nb) { s->oom = true; return; }
        s->buf = nb;
        s->cap = cap;
    }
    if (n > 0) memcpy(s->buf + s->len, p, n);
    s->len += n;
    s->buf[s->len] = '\0';
}

static void sb_puts(Str *s, const char *p) { sb_putn(s, p, strlen(p)); }

static void sb_putc(Str *s, char c) { sb_putn(s, &c, 1); }

/* ------------------------------------------------------------------ */
/* État du formateur                                                    */

typedef struct {
    const unsigned char *src;
    size_t len;
    const TomTokenList *toks;
    const TomCommentList *comments;
    bool *trailing;   /* par commentaire : en fin de ligne ou seul */
    size_t next;      /* prochain commentaire non encore émis */
    Str out;          /* texte formaté */
    Str line;         /* ligne de code en cours de construction */
} Fmt;

/* Ligne (1-based) de l'octet src[off] ; off est ramené dans [0, len]. */
static uint32_t line_of(const Fmt *f, uint32_t off) {
    size_t n = (size_t)off;
    uint32_t line = 1;
    if (n > f->len) n = f->len;
    for (size_t i = 0; i < n; i++)
        if (f->src[i] == '\n') line++;
    return line;
}

/* Un commentaire est « en fin de ligne » s'il existe un token de code sur
 * la même ligne avant lui (NEWLINE, INDENT, DEDENT et EOF exclus : un
 * DEDENT ou un NEWLINE peut partager la ligne sans être du code). */
static bool comment_is_trailing(const Fmt *f, const TomComment *c) {
    for (size_t i = 0; i < f->toks->count; i++) {
        const TomToken *t = &f->toks->items[i];
        if (t->kind == TOM_TK_NEWLINE || t->kind == TOM_TK_INDENT ||
            t->kind == TOM_TK_DEDENT || t->kind == TOM_TK_EOF)
            continue;
        if (t->span.line == c->span.line && t->span.start < c->span.start) return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Émission des lignes                                                 */

static void emit_indent(Str *out, int level) {
    for (int i = 0; i < level * 4; i++) sb_putc(out, ' ');
}

/* Émet un commentaire seul, sur sa propre ligne. */
static void emit_comment_line(Fmt *f, int level, const TomComment *c) {
    emit_indent(&f->out, level);
    sb_putn(&f->out, c->text, (size_t)c->text_len);
    sb_putc(&f->out, '\n');
}

/* Émet les commentaires seuls (et, défensivement, les commentaires en
 * fin de ligne orphelins) dont la ligne est strictement avant « line »,
 * à l'indentation « level ». */
static void flush_standalone_before(Fmt *f, uint32_t line, int level) {
    while (f->next < f->comments->count && f->comments->items[f->next].span.line < line) {
        emit_comment_line(f, level, &f->comments->items[f->next]);
        f->next++;
    }
}

/* Termine la ligne de code en cours (contenu dans f->line) : indentation,
 * texte, éventuel commentaire en fin de ligne dont la ligne est dans
 * [start_line, end_line], puis « \n ». Les autres commentaires dont la
 * ligne est dans l'étendue (commentaires seuls à l'intérieur d'une
 * expression multiligne, commentaires en fin de ligne supplémentaires)
 * sont ensuite émis chacun sur sa propre ligne, à la même indentation. */
static void flush_line(Fmt *f, int level, uint32_t start_line, uint32_t end_line) {
    emit_indent(&f->out, level);
    sb_putn(&f->out, f->line.buf ? f->line.buf : "", f->line.len);
    if (f->next < f->comments->count) {
        const TomComment *c = &f->comments->items[f->next];
        if (f->trailing[f->next] && c->span.line >= start_line && c->span.line <= end_line) {
            sb_puts(&f->out, "  ");
            sb_putn(&f->out, c->text, (size_t)c->text_len);
            f->next++;
        }
    }
    sb_putc(&f->out, '\n');
    while (f->next < f->comments->count && f->comments->items[f->next].span.line <= end_line) {
        emit_comment_line(f, level, &f->comments->items[f->next]);
        f->next++;
    }
    f->line.len = 0;
    if (f->line.buf) f->line.buf[0] = '\0';
}

/* ------------------------------------------------------------------ */
/* Expressions (précédences : operators.toml, OD-003 et OD-032)        */
/* or(1) < and(2) < comparaisons(3) < additifs(4) < multiplicatifs(5)   */
/* < unaires(6) < appel/membre/indice/?(7) < atomes(8). « not » est un  */
/* unaire : il est plus prioritaire que les comparaisons, donc          */
/* « not a == b » se relit « (not a) == b » sans parenthèses.           */

static int expr_prec(const TomNode *n) {
    switch (n->kind) {
    case TOM_N_BINARY:
        switch (n->op) {
        case TOM_TK_KW_OR: return 1;
        case TOM_TK_KW_AND: return 2;
        case TOM_TK_EQ:
        case TOM_TK_NE:
        case TOM_TK_LT:
        case TOM_TK_LE:
        case TOM_TK_GT:
        case TOM_TK_GE: return 3;
        case TOM_TK_PLUS:
        case TOM_TK_MINUS: return 4;
        case TOM_TK_STAR:
        case TOM_TK_SLASH:
        case TOM_TK_PERCENT: return 5;
        /* ZÊTA : la composition (niveau 25 de la spec) se place entre
         * « and » (2) et les comparaisons (3) dans l'échelle du fmt ;
         * les parenthèses du source sont conservées par print_expr. */
        case TOM_TK_CHAIN:
        case TOM_TK_CHAINQ: return 2;
        default: return 1;
        }
    case TOM_N_UNARY: return 6;
    case TOM_N_CALL:
    case TOM_N_MEMBER:
    case TOM_N_INDEX:
    case TOM_N_TRY: return 7;
    case TOM_N_LAMBDA: return 0;
    default: return 8; /* atomes : identifiant, littéraux, booléens */
    }
}

static void print_expr(Fmt *f, const TomNode *n, int ctx);

static void print_name(Fmt *f, const TomNode *n) {
    sb_putn(&f->line, n->name, (size_t)n->name_len);
}

static void print_type(Fmt *f, const TomNode *n) {
    /* 0.5 : type fonction « fn(P…) -> R » (list = paramètres, a = retour). */
    if (n->name_len == 2 && memcmp(n->name, "fn", 2) == 0 && n->a) {
        sb_puts(&f->line, "fn(");
        for (size_t i = 0; i < n->list.count; i++) {
            if (i > 0) sb_puts(&f->line, ", ");
            print_type(f, n->list.items[i]);
        }
        sb_puts(&f->line, ") -> ");
        print_type(f, n->a);
        return;
    }
    /* 0.5 : type qualifié « module.Nom ». */
    if (n->mod) {
        sb_putn(&f->line, n->mod, (size_t)n->mod_len);
        sb_putc(&f->line, '.');
    }
    sb_putn(&f->line, n->name, (size_t)n->name_len);
    if (n->list.count > 0) {
        sb_putc(&f->line, '[');
        for (size_t i = 0; i < n->list.count; i++) {
            if (i > 0) sb_puts(&f->line, ", ");
            print_type(f, n->list.items[i]);
        }
        sb_putc(&f->line, ']');
    }
}

/* Paramètre de type, avec sa borne de trait éventuelle (0.5, OD-072) :
 * « T » ou « T: Trait » ou « T: module.Trait ». */
static void print_tparam(Fmt *f, const TomNode *tp) {
    sb_putn(&f->line, tp->name, (size_t)tp->name_len);
    if (tp->name2) {
        sb_puts(&f->line, ": ");
        if (tp->mod) {
            sb_putn(&f->line, tp->mod, (size_t)tp->mod_len);
            sb_putc(&f->line, '.');
        }
        sb_putn(&f->line, tp->name2, (size_t)tp->name2_len);
    }
}

/* Imprime n en exigeant une précédence d'au moins ctx (sans parenthèses
 * si la précédence propre suffit) ; les parenthèses explicites sont
 * conservées (max avec celles qu'exige ctx). */
static void print_expr(Fmt *f, const TomNode *n, int ctx) {
    int p = expr_prec(n);
    uint32_t total = n->parens;
    if (p < ctx && total < 1) total = 1;
    for (uint32_t i = 0; i < total; i++) sb_putc(&f->line, '(');
    switch (n->kind) {
    case TOM_N_IDENT:
        print_name(f, n);
        break;
    case TOM_N_INT:
    case TOM_N_FLOAT:
    case TOM_N_STRING:
        /* Texte source du littéral : 0xFF reste 0xFF, les échappements
         * d'une chaîne sont repris tels quels. */
        sb_putn(&f->line, n->token->text, (size_t)n->token->text_len);
        break;
    case TOM_N_BOOL:
        sb_puts(&f->line, n->bool_value ? "true" : "false");
        break;
    case TOM_N_UNARY:
        if (n->op == TOM_TK_KW_NOT) sb_puts(&f->line, "not ");
        else if (n->op == TOM_TK_MINUS) sb_putc(&f->line, '-');
        else sb_putc(&f->line, '+');
        print_expr(f, n->a, 6);
        break;
    case TOM_N_BINARY:
        print_expr(f, n->a, p);
        sb_putc(&f->line, ' ');
        sb_puts(&f->line, tom_token_kind_text(n->op));
        sb_putc(&f->line, ' ');
        /* Fils droit : précédence strictement supérieure, pour préserver
         * l'associativité à gauche (a - (b - c) garde ses parenthèses). */
        print_expr(f, n->b, p + 1);
        break;
    case TOM_N_ZETA_REF:
        /* ZÊTA : « zeta nom » ou « zeta alias.nom ». */
        sb_puts(&f->line, "zeta ");
        if (n->a) {
            print_expr(f, n->a, 7);
            sb_putc(&f->line, '.');
        }
        print_name(f, n);
        break;
    case TOM_N_INJECT:
        /* ZÊTA : argument nommé de « run » : « nom = valeur ». */
        print_name(f, n);
        sb_puts(&f->line, " = ");
        print_expr(f, n->a, 0);
        break;
    case TOM_N_CALL:
        print_expr(f, n->a, 7);
        if (n->list3.count) {
            sb_putc(&f->line, '[');
            for (size_t i = 0; i < n->list3.count; i++) {
                if (i > 0) sb_puts(&f->line, ", ");
                print_type(f, n->list3.items[i]);
            }
            sb_putc(&f->line, ']');
        }
        sb_putc(&f->line, '(');
        for (size_t i = 0; i < n->list.count; i++) {
            if (i > 0) sb_puts(&f->line, ", ");
            print_expr(f, n->list.items[i], 0);
        }
        sb_putc(&f->line, ')');
        break;
    case TOM_N_ARRAY_LIT:
        sb_putc(&f->line, '[');
        for (size_t i = 0; i < n->list.count; i++) {
            if (i > 0) sb_puts(&f->line, ", ");
            print_expr(f, n->list.items[i], 0);
        }
        sb_putc(&f->line, ']');
        break;
    case TOM_N_MEMBER:
        print_expr(f, n->a, 7);
        sb_putc(&f->line, '.');
        print_name(f, n);
        break;
    case TOM_N_INDEX:
        print_expr(f, n->a, 7);
        sb_putc(&f->line, '[');
        print_expr(f, n->b, 0);
        sb_putc(&f->line, ']');
        break;
    case TOM_N_TRY:
        print_expr(f, n->a, 7);
        sb_putc(&f->line, '?');
        break;
    case TOM_N_LAMBDA: {
        /* 0.5 (OD-071) : « x => e », « (x, y) => e », « () => e » ;
         * la forme simple (un paramètre sans annotation) n'a pas de
         * parenthèses, toutes les autres les ont. */
        bool simple = n->list.count == 1 && !n->list.items[0]->a;
        if (!simple) sb_putc(&f->line, '(');
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *prm = n->list.items[i];
            if (i > 0) sb_puts(&f->line, ", ");
            print_name(f, prm);
            if (prm->a) {
                sb_puts(&f->line, ": ");
                print_type(f, prm->a);
            }
        }
        if (!simple) sb_putc(&f->line, ')');
        sb_puts(&f->line, " => ");
        print_expr(f, n->a, 0);
        break;
    }
    default:
        break;
    }
    for (uint32_t i = 0; i < total; i++) sb_putc(&f->line, ')');
}

/* ------------------------------------------------------------------ */
/* Instructions                                                        */

static void emit_stmts(Fmt *f, const TomNodeList *list, int level);

static uint32_t stmt_end_line(const Fmt *f, const TomNode *n) {
    return line_of(f, n->span.end);
}

/* Ligne du « else » d'un if : premier token KW_ELSE après la fin du
 * corps de la dernière branche et avant la première instruction du else
 * (les else d'éventuels if imbriqués sont à l'intérieur du corps, donc
 * avant cette borne). */
static uint32_t else_line(const Fmt *f, const TomNode *n) {
    if (n->list.count == 0 || n->list2.count == 0) return n->span.line;
    const TomNode *last_br = n->list.items[n->list.count - 1];
    if (last_br->list.count == 0) return n->list2.items[0]->span.line;
    uint32_t lo = last_br->list.items[last_br->list.count - 1]->span.end;
    uint32_t hi = n->list2.items[0]->span.start;
    for (size_t i = 0; i < f->toks->count; i++) {
        const TomToken *t = &f->toks->items[i];
        if (t->kind == TOM_TK_KW_ELSE && t->span.start > lo && t->span.start < hi)
            return t->span.line;
    }
    return n->list2.items[0]->span.line;
}

static void emit_if(Fmt *f, const TomNode *n, int level) {
    for (size_t i = 0; i < n->list.count; i++) {
        const TomNode *br = n->list.items[i];
        if (i > 0) flush_standalone_before(f, br->span.line, level);
        sb_puts(&f->line, i == 0 ? "if " : "elif ");
        print_expr(f, br->a, 0);
        sb_putc(&f->line, ':');
        flush_line(f, level, br->span.line, br->span.line);
        emit_stmts(f, &br->list, level + 1);
    }
    if (n->has_else) {
        uint32_t line = else_line(f, n);
        flush_standalone_before(f, line, level);
        sb_puts(&f->line, "else:");
        flush_line(f, level, line, line);
        emit_stmts(f, &n->list2, level + 1);
    }
}

/* Motif de match (0.3) : pour les motifs simples 0.1, la sortie est
 * identique à l'ancienne (Some(x), None, _) ; les motifs étendus sont
 * imprimés depuis l'arbre de motifs (arm->b). */
static void print_pattern(Fmt *f, const TomNode *n) {
    switch (n->kind) {
    case TOM_N_PAT_BIND:
        print_name(f, n);
        break;
    case TOM_N_PAT_VARIANT:
        print_name(f, n);
        if (n->has_args) {
            sb_putc(&f->line, '(');
            for (size_t i = 0; i < n->list.count; i++) {
                if (i > 0) sb_puts(&f->line, ", ");
                print_pattern(f, n->list.items[i]);
            }
            sb_putc(&f->line, ')');
        }
        break;
    case TOM_N_PAT_LIT:
        if (n->token) sb_putn(&f->line, n->token->text, (size_t)n->token->text_len);
        else sb_puts(&f->line, n->bool_value ? "true" : "false");
        break;
    default:
        break;
    }
}

static void emit_stmt(Fmt *f, const TomNode *n, int level) {
    uint32_t line = n->span.line;
    switch (n->kind) {
    case TOM_N_CONTRACT:
        sb_puts(&f->line, n->is_requires ? "requires " : "ensures ");
        print_expr(f, n->a, 0);
        flush_line(f, level, line, stmt_end_line(f, n));
        break;
    case TOM_N_ZETA_CLAUSE:
        /* ZÊTA : clauses de tête « context nom: Type, … » et
         * « effects A, B » (listes à virgules, comme au source). */
        if (n->op == TOM_TK_KW_CONTEXT) {
            sb_puts(&f->line, "context ");
            for (size_t i = 0; i < n->list.count; i++) {
                const TomNode *rn = n->list.items[i];
                if (i > 0) sb_puts(&f->line, ", ");
                print_name(f, rn);
                sb_puts(&f->line, ": ");
                print_type(f, rn->a);
            }
        } else {
            sb_puts(&f->line, "effects ");
            for (size_t i = 0; i < n->list.count; i++) {
                if (i > 0) sb_puts(&f->line, ", ");
                print_name(f, n->list.items[i]);
            }
        }
        flush_line(f, level, line, stmt_end_line(f, n));
        break;
    case TOM_N_LET:
        sb_puts(&f->line, "let ");
        if (n->is_mut) sb_puts(&f->line, "mut ");
        print_name(f, n);
        if (n->a) {
            sb_puts(&f->line, ": ");
            print_type(f, n->a);
        }
        sb_puts(&f->line, " = ");
        print_expr(f, n->b, 0);
        flush_line(f, level, line, stmt_end_line(f, n));
        break;
    case TOM_N_ASSIGN:
        print_expr(f, n->a, 0);
        sb_putc(&f->line, ' ');
        sb_puts(&f->line, tom_token_kind_text(n->op));
        sb_putc(&f->line, ' ');
        print_expr(f, n->b, 0);
        flush_line(f, level, line, stmt_end_line(f, n));
        break;
    case TOM_N_RETURN:
        sb_puts(&f->line, "return");
        if (n->a) {
            sb_putc(&f->line, ' ');
            print_expr(f, n->a, 0);
        }
        flush_line(f, level, line, stmt_end_line(f, n));
        break;
    case TOM_N_BREAK:
        sb_puts(&f->line, "break");
        flush_line(f, level, line, line);
        break;
    case TOM_N_CONTINUE:
        sb_puts(&f->line, "continue");
        flush_line(f, level, line, line);
        break;
    case TOM_N_EXPR_STMT:
        print_expr(f, n->a, 0);
        flush_line(f, level, line, stmt_end_line(f, n));
        break;
    case TOM_N_IF:
        emit_if(f, n, level);
        break;
    case TOM_N_WHILE:
        sb_puts(&f->line, "while ");
        print_expr(f, n->a, 0);
        sb_putc(&f->line, ':');
        flush_line(f, level, line, line);
        emit_stmts(f, &n->list, level + 1);
        break;
    case TOM_N_FOR:
        sb_puts(&f->line, "for ");
        print_name(f, n);
        sb_puts(&f->line, " in ");
        print_expr(f, n->a, 0);
        sb_putc(&f->line, ':');
        flush_line(f, level, line, line);
        emit_stmts(f, &n->list, level + 1);
        break;
    case TOM_N_UNSAFE:
        /* 0.6 (OD-079) : bloc « unsafe: », corps indenté. */
        sb_puts(&f->line, "unsafe:");
        flush_line(f, level, line, line);
        emit_stmts(f, &n->list, level + 1);
        break;
    case TOM_N_MATCH:
        sb_puts(&f->line, "match ");
        print_expr(f, n->a, 0);
        sb_putc(&f->line, ':');
        flush_line(f, level, line, line);
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *arm = n->list.items[i];
            flush_standalone_before(f, arm->span.line, level + 1);
            print_pattern(f, arm->b);
            sb_putc(&f->line, ':');
            flush_line(f, level + 1, arm->span.line, arm->span.line);
            emit_stmts(f, &arm->list, level + 2);
        }
        break;
    default:
        break;
    }
}

static void emit_stmts(Fmt *f, const TomNodeList *list, int level) {
    for (size_t i = 0; i < list->count; i++) {
        flush_standalone_before(f, list->items[i]->span.line, level);
        emit_stmt(f, list->items[i], level);
    }
}

/* ------------------------------------------------------------------ */
/* Déclarations de types                                               */

static void emit_type_decl(Fmt *f, const TomNode *d, bool first) {
    if (!first) sb_putc(&f->out, '\n'); /* une ligne vide entre déclarations */
    flush_standalone_before(f, d->span.line, 0);
    if (d->is_pub) sb_puts(&f->line, "pub ");
    sb_puts(&f->line, d->is_extern_struct ? "extern struct " : d->is_enum ? "enum " : "struct ");
    print_name(f, d);
    if (d->list3.count) {
        sb_putc(&f->line, '[');
        for (size_t i = 0; i < d->list3.count; i++) {
            if (i > 0) sb_puts(&f->line, ", ");
            print_tparam(f, d->list3.items[i]);
        }
        sb_putc(&f->line, ']');
    }
    sb_putc(&f->line, ':');
    flush_line(f, 0, d->span.line, d->span.line);
    for (size_t i = 0; i < d->list.count; i++) {
        const TomNode *item = d->list.items[i];
        flush_standalone_before(f, item->span.line, 1);
        if (d->is_enum) {
            print_name(f, item);
            if (item->has_args) {
                sb_putc(&f->line, '(');
                for (size_t j = 0; j < item->list.count; j++) {
                    if (j > 0) sb_puts(&f->line, ", ");
                    print_type(f, item->list.items[j]);
                }
                sb_putc(&f->line, ')');
            }
        } else {
            print_name(f, item);
            sb_puts(&f->line, ": ");
            print_type(f, item->a);
        }
        flush_line(f, 1, item->span.line, stmt_end_line(f, item));
    }
}

/* ------------------------------------------------------------------ */
/* Fonctions                                                           */

static void print_func_head(Fmt *f, const TomNode *fn) {
    if (fn->is_pub) sb_puts(&f->line, "pub ");
    if (fn->is_pure) sb_puts(&f->line, "pure ");
    sb_puts(&f->line, "def ");
    print_name(f, fn);
    if (fn->list3.count) {
        sb_putc(&f->line, '[');
        for (size_t i = 0; i < fn->list3.count; i++) {
            if (i > 0) sb_puts(&f->line, ", ");
            print_tparam(f, fn->list3.items[i]);
        }
        sb_putc(&f->line, ']');
    }
    sb_putc(&f->line, '(');
    for (size_t i = 0; i < fn->list.count; i++) {
        const TomNode *prm = fn->list.items[i];
        if (i > 0) sb_puts(&f->line, ", ");
        print_name(f, prm);
        sb_puts(&f->line, ": ");
        print_type(f, prm->a);
    }
    sb_putc(&f->line, ')');
    if (fn->a) {
        sb_puts(&f->line, " -> ");
        print_type(f, fn->a);
    }
}

static void emit_function_at(Fmt *f, const TomNode *fn, bool first, int level) {
    if (!first) sb_putc(&f->out, '\n'); /* une ligne vide entre déclarations */
    flush_standalone_before(f, fn->span.line, level);
    print_func_head(f, fn);
    sb_putc(&f->line, ':');
    flush_line(f, level, fn->span.line, fn->span.line);
    emit_stmts(f, &fn->list2, level + 1);
}

/* ZÊTA : en-tête « [pub] zeta nom(p: T, ...) [-> R] » — comme un
 * « def » sans « pure », avec le mot-clé « zeta ». */
static void print_zeta_head(Fmt *f, const TomNode *fn) {
    if (fn->is_pub) sb_puts(&f->line, "pub ");
    sb_puts(&f->line, "zeta ");
    print_name(f, fn);
    if (fn->list3.count) {
        sb_putc(&f->line, '[');
        for (size_t i = 0; i < fn->list3.count; i++) {
            if (i > 0) sb_puts(&f->line, ", ");
            print_tparam(f, fn->list3.items[i]);
        }
        sb_putc(&f->line, ']');
    }
    sb_putc(&f->line, '(');
    for (size_t i = 0; i < fn->list.count; i++) {
        const TomNode *prm = fn->list.items[i];
        if (i > 0) sb_puts(&f->line, ", ");
        print_name(f, prm);
        sb_puts(&f->line, ": ");
        print_type(f, prm->a);
    }
    sb_putc(&f->line, ')');
    if (fn->a) {
        sb_puts(&f->line, " -> ");
        print_type(f, fn->a);
    }
}

static void emit_zeta(Fmt *f, const TomNode *fn, bool first) {
    if (!first) sb_putc(&f->out, '\n');
    flush_standalone_before(f, fn->span.line, 0);
    print_zeta_head(f, fn);
    sb_putc(&f->line, ':');
    flush_line(f, 0, fn->span.line, fn->span.line);
    emit_stmts(f, &fn->list2, 1);
}

/* ZÊTA : déclaration « chain nom = <composition> » sur une ligne. */
static void emit_chain_decl(Fmt *f, const TomNode *d, bool first) {
    if (!first) sb_putc(&f->out, '\n');
    flush_standalone_before(f, d->span.line, 0);
    if (d->is_pub) sb_puts(&f->line, "pub ");
    sb_puts(&f->line, "chain ");
    print_name(f, d);
    sb_puts(&f->line, " = ");
    print_expr(f, d->a, 0);
    flush_line(f, 0, d->span.line, d->span.line);
}

static void emit_function(Fmt *f, const TomNode *fn, bool first) {
    emit_function_at(f, fn, first, 0);
}

/* ------------------------------------------------------------------ */
/* Modules, traits, implémentations (0.5)                              */

/* Déclaration externe (0.6, OD-079) : forme signature, sans « : »
 * ni corps — « [pub] extern def nom(p: T, ...) [-> R] ». */
static void emit_extern(Fmt *f, const TomNode *d, bool first) {
    if (!first) sb_putc(&f->out, '\n');
    flush_standalone_before(f, d->span.line, 0);
    if (d->is_pub) sb_puts(&f->line, "pub ");
    sb_puts(&f->line, "extern def ");
    print_name(f, d);
    sb_putc(&f->line, '(');
    for (size_t i = 0; i < d->list.count; i++) {
        const TomNode *prm = d->list.items[i];
        if (i > 0) sb_puts(&f->line, ", ");
        if (prm->ffi_mode != TOM_FFI_BORROW) {
            sb_puts(&f->line, tom_ffi_mode_name(prm->ffi_mode));
            sb_putc(&f->line, ' ');
        }
        print_name(f, prm);
        sb_puts(&f->line, ": ");
        print_type(f, prm->a);
    }
    sb_putc(&f->line, ')');
    if (d->a) {
        sb_puts(&f->line, " -> ");
        print_type(f, d->a);
    }
    flush_line(f, 0, d->span.line, d->span.line);
}

/* Type opaque (1.3, FFI-E-01) : « [pub] extern type Nom ». */
static void emit_extern_type(Fmt *f, const TomNode *d, bool first) {
    if (!first) sb_putc(&f->out, '\n');
    flush_standalone_before(f, d->span.line, 0);
    if (d->is_pub) sb_puts(&f->line, "pub ");
    sb_puts(&f->line, "extern type ");
    print_name(f, d);
    flush_line(f, 0, d->span.line, d->span.line);
}

static void emit_import(Fmt *f, const TomNode *d, bool first) {
    if (!first) sb_putc(&f->out, '\n');
    flush_standalone_before(f, d->span.line, 0);
    sb_puts(&f->line, "import ");
    sb_putn(&f->line, d->name, (size_t)d->name_len);
    flush_line(f, 0, d->span.line, d->span.line);
}

static void emit_trait(Fmt *f, const TomNode *d, bool first) {
    if (!first) sb_putc(&f->out, '\n');
    flush_standalone_before(f, d->span.line, 0);
    if (d->is_pub) sb_puts(&f->line, "pub ");
    sb_puts(&f->line, "trait ");
    print_name(f, d);
    sb_putc(&f->line, ':');
    flush_line(f, 0, d->span.line, d->span.line);
    for (size_t i = 0; i < d->list.count; i++) {
        const TomNode *sig = d->list.items[i];
        flush_standalone_before(f, sig->span.line, 1);
        print_func_head(f, sig);
        flush_line(f, 1, sig->span.line, sig->span.line);
    }
}

static void emit_impl(Fmt *f, const TomNode *d, bool first) {
    if (!first) sb_putc(&f->out, '\n');
    flush_standalone_before(f, d->span.line, 0);
    sb_puts(&f->line, "impl");
    if (d->list3.count) {
        sb_putc(&f->line, '[');
        for (size_t i = 0; i < d->list3.count; i++) {
            if (i > 0) sb_puts(&f->line, ", ");
            print_tparam(f, d->list3.items[i]);
        }
        sb_putc(&f->line, ']');
    }
    sb_putc(&f->line, ' ');
    if (d->mod) {
        sb_putn(&f->line, d->mod, (size_t)d->mod_len);
        sb_putc(&f->line, '.');
    }
    print_name(f, d);
    sb_puts(&f->line, " for ");
    print_type(f, d->a);
    sb_putc(&f->line, ':');
    flush_line(f, 0, d->span.line, d->span.line);
    for (size_t i = 0; i < d->list.count; i++)
        emit_function_at(f, d->list.items[i], true, 1);
}

/* ------------------------------------------------------------------ */
/* Point d'entrée                                                      */

bool tom_fmt(const unsigned char *src, size_t len, char **out, TomDiagList *diags) {
    TomTokenList toks;
    TomCommentList comments;
    TomAst ast;
    memset(&toks, 0, sizeof toks);
    memset(&comments, 0, sizeof comments);
    memset(&ast, 0, sizeof ast);
    bool ok = tom_lex_with_comments(src, len, &toks, &comments, diags);
    if (ok) ok = tom_parse(&toks, &ast, diags);
    if (!ok) {
        tom_ast_free(&ast);
        tom_comment_list_free(&comments);
        tom_token_list_free(&toks);
        return false;
    }

    Fmt f;
    memset(&f, 0, sizeof f);
    f.src = src;
    f.len = len;
    f.toks = &toks;
    f.comments = &comments;
    if (comments.count > 0) {
        f.trailing = malloc(comments.count * sizeof *f.trailing);
        if (!f.trailing) {
            tom_ast_free(&ast);
            tom_comment_list_free(&comments);
            tom_token_list_free(&toks);
            return false;
        }
        for (size_t i = 0; i < comments.count; i++)
            f.trailing[i] = comment_is_trailing(&f, &comments.items[i]);
    }
    const TomNode *root = ast.root;
    /* 0.6 (OD-079) : la ligne « unsafe module » ouvre le fichier,
     * suivie d'une ligne vide avant la première déclaration. */
    bool has_header = root->is_unsafe_module;
    if (has_header) {
        sb_puts(&f.line, "unsafe module");
        flush_line(&f, 0, 1, 1);
    }
    for (size_t i = 0; i < root->list.count; i++) {
        const TomNode *d = root->list.items[i];
        /* Séparateur (ligne vide) entre déclarations, sauf entre deux
         * imports consécutifs : le bloc d'en-tête reste groupé. */
        bool first = (i == 0 && !has_header) || (d->kind == TOM_N_IMPORT &&
                                 i > 0 && root->list.items[i - 1]->kind == TOM_N_IMPORT);
        if (d->kind == TOM_N_TYPE_DECL) emit_type_decl(&f, d, first);
        else if (d->kind == TOM_N_IMPORT) emit_import(&f, d, first);
        else if (d->kind == TOM_N_TRAIT) emit_trait(&f, d, first);
        else if (d->kind == TOM_N_IMPL) emit_impl(&f, d, first);
        else if (d->kind == TOM_N_EXTERN) emit_extern(&f, d, first);
        else if (d->kind == TOM_N_EXTERN_TYPE) emit_extern_type(&f, d, first);
        else if (d->kind == TOM_N_ZETA_DECL) emit_zeta(&f, d, first);
        else if (d->kind == TOM_N_CHAIN_DECL) emit_chain_decl(&f, d, first);
        else emit_function(&f, d, first);
    }
    /* Commentaires après la dernière fonction (ou fichier sans fonction). */
    while (f.next < comments.count) {
        emit_comment_line(&f, 0, &comments.items[f.next]);
        f.next++;
    }
    free(f.trailing);
    tom_ast_free(&ast);
    tom_comment_list_free(&comments);
    tom_token_list_free(&toks);
    if (f.out.oom || f.line.oom) {
        free(f.out.buf);
        free(f.line.buf);
        return false;
    }
    if (!f.out.buf) {
        /* Programme vide : sortie vide (pas même un « \n »). */
        f.out.buf = malloc(1);
        if (!f.out.buf) {
            free(f.line.buf);
            return false;
        }
        f.out.buf[0] = '\0';
    }
    free(f.line.buf);
    *out = f.out.buf;
    return true;
}
