/* TOM — vérification des types du sous-ensemble 0.1. */
#include "typecheck.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const TomAst *ast;
    const TomResolution *res;
    TomTypes *ty;
    TomDiagList *diags;
    TomType ret;            /* type de retour de la fonction courante */
    bool bad_annotation;    /* annotation refusée : pas de TOM-TYPE-009 en cascade */
    bool in_pure;           /* la fonction courante est déclarée pure (DR-01) */
    const TomNode *cur_fn;  /* fonction courante, pour les messages */
} Checker;

#define NONE TOM_TY_ERROR /* « aucun type attendu » */

static void err(Checker *c, const char *code, TomSpan s, const char *help, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 5, 6)))
#endif
    ;

static void err(Checker *c, const char *code, TomSpan s, const char *help, const char *fmt, ...) {
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    tom_diag_add(c->diags, code, TOM_SEV_ERROR, s, help, "%s", msg);
}

static bool numeric(TomType t) { return t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT; }
static bool integer(TomType t) { return t == TOM_TY_INT || t == TOM_TY_UINT; }

static void mismatch(Checker *c, TomSpan s, TomType want, TomType got) {
    if (want == TOM_TY_ERROR || got == TOM_TY_ERROR) return;
    err(c, "TOM-TYPE-001", s,
        numeric(want) && numeric(got) ? "aucune conversion implicite entre Int, UInt et Float" : NULL,
        "types incompatibles : attendu %s, obtenu %s", tom_type_name(want), tom_type_name(got));
}

static void unsupported(Checker *c, TomSpan s, const char *what, const char *od) {
    err(c, "TOM-TYPE-006", s, od, "non supporté en 0.1 : %s", what);
}

/* Type d'une annotation ; TOM_TY_ERROR (avec diagnostic) si refusée. */
static TomType annotation(Checker *c, const TomNode *t) {
    TomType out = TOM_TY_ERROR;
    int arity = 0;
    int k = tom_type_lookup(t->name, t->name_len, &out, &arity);
    if (k == 0) return TOM_TY_ERROR; /* déjà signalé par le resolver */
    if (k == 2) {
        err(c, "TOM-TYPE-006", t->span, "types disponibles : Int, UInt, Float, Bool, String, Unit, "
            "IoError, ParseError, Option[T], Result[T, E]",
            "type « %.*s » non supporté en 0.1", (int)t->name_len, t->name);
        return TOM_TY_ERROR;
    }
    if (k == 1) {
        if (t->list.count) {
            err(c, "TOM-TYPE-006", t->span, NULL, "« %.*s » ne prend pas d'argument de type",
                (int)t->name_len, t->name);
            return TOM_TY_ERROR;
        }
        return out;
    }
    if ((int)t->list.count != arity) {
        err(c, "TOM-TYPE-006", t->span, arity == 1 ? "écrire Option[T]" : "écrire Result[T, E]",
            "« %.*s » attend %d argument%s de type", (int)t->name_len, t->name, arity,
            arity > 1 ? "s" : "");
        return TOM_TY_ERROR;
    }
    TomType a0 = annotation(c, t->list.items[0]);
    TomType a1 = arity == 2 ? annotation(c, t->list.items[1]) : TOM_TY_ERROR;
    if (a0 == TOM_TY_ERROR || (arity == 2 && a1 == TOM_TY_ERROR)) return TOM_TY_ERROR;
    return arity == 1 ? tom_type_option(a0) : tom_type_result(a0, a1);
}

/* Expression formée uniquement de littéraux entiers, de « - » unaire et
 * d'opérateurs arithmétiques : elle prend le type de l'autre opérande
 * (OD-043 : le littéral prend le type attendu). */
static bool is_int_literal(const TomNode *e) {
    if (e->kind == TOM_N_INT) return true;
    if (e->kind == TOM_N_UNARY) return e->op == TOM_TK_MINUS && is_int_literal(e->a);
    if (e->kind == TOM_N_BINARY)
        return (e->op == TOM_TK_PLUS || e->op == TOM_TK_MINUS || e->op == TOM_TK_STAR ||
                e->op == TOM_TK_SLASH || e->op == TOM_TK_PERCENT) &&
               is_int_literal(e->a) && is_int_literal(e->b);
    return false;
}

static TomType set(Checker *c, const TomNode *n, TomType t) {
    c->ty->node_type[n->id] = t;
    return t;
}

static TomType expr(Checker *c, const TomNode *e, TomType expected);

static TomType int_literal(Checker *c, const TomNode *e, TomType expected, bool negated) {
    TomType t = expected == TOM_TY_UINT ? TOM_TY_UINT : TOM_TY_INT;
    const TomToken *tok = e->token;
    if (t == TOM_TY_UINT) {
        if (tok->int_overflow)
            err(c, "TOM-TYPE-003", e->span, "plage de UInt : 0 à 18446744073709551615",
                "littéral « %.*s » hors de la plage de UInt", (int)tok->text_len, tok->text);
    } else {
        uint64_t limit = negated ? (uint64_t)INT64_MAX + 1u : (uint64_t)INT64_MAX;
        if (tok->int_overflow || tok->int_value > limit)
            err(c, "TOM-TYPE-003", e->span,
                "plage de Int : -9223372036854775808 à 9223372036854775807",
                "littéral « %s%.*s » hors de la plage de Int", negated ? "-" : "",
                (int)tok->text_len, tok->text);
    }
    return set(c, e, t);
}

/* Some(x), Ok(x), Err(e) (OD-065). None ne s'appelle pas. */
static TomType ctor_call(Checker *c, const TomNode *e, TomCtorId k, TomType expected) {
    const char *nm = tom_ctor_names[k];
    set(c, e->a, TOM_TY_ERROR);
    if (k == TOM_C_NONE || e->list.count != 1) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-005", e->span, k == TOM_C_NONE ? "écrire None, sans parenthèses" : NULL,
            "« %s » attend %d argument, %zu fourni%s", nm, k == TOM_C_NONE ? 0 : 1, e->list.count,
            e->list.count > 1 ? "s" : "");
        return set(c, e, TOM_TY_ERROR);
    }
    const TomNode *arg = e->list.items[0];
    if (k == TOM_C_SOME) {
        if (tom_type_kind(expected) == TOM_TYK_OPTION) {
            TomType want = tom_type_arg(expected, 0);
            TomType got = expr(c, arg, want);
            if (got != want) mismatch(c, arg->span, want, got);
            return set(c, e, expected);
        }
        TomType got = expr(c, arg, NONE);
        return set(c, e, got == TOM_TY_ERROR ? TOM_TY_ERROR : tom_type_option(got));
    }
    if (tom_type_kind(expected) != TOM_TYK_RESULT) {
        expr(c, arg, NONE);
        if (!c->bad_annotation)
            err(c, "TOM-TYPE-009", e->span, "annoter la variable ou le type de retour : Result[T, E]",
                "type de « %s » indéterminé", nm);
        return set(c, e, TOM_TY_ERROR);
    }
    TomType want = tom_type_arg(expected, k == TOM_C_OK ? 0 : 1);
    TomType got = expr(c, arg, want);
    if (got != want) mismatch(c, arg->span, want, got);
    return set(c, e, expected);
}

static TomType call(Checker *c, const TomNode *e, TomType expected) {
    const TomNode *callee = e->a;
    const TomSymbol *s = callee->kind == TOM_N_IDENT && callee->parens == 0
                             ? tom_symbol_of(c->res, callee) : NULL;
    if (callee->kind != TOM_N_IDENT || callee->parens) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        unsupported(c, callee->span, "appel d'une expression autre qu'un nom de fonction",
                    "seules les fonctions nommées peuvent être appelées");
        return set(c, e, TOM_TY_ERROR);
    }
    if (!s) { /* nom inconnu, déjà signalé */
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        return set(c, e, TOM_TY_ERROR);
    }
    int np;
    TomType params[64];
    TomType ret;
    const char *fname;
    char sig[64];
    bool callee_pure = true; /* pureté déclarée de l'appelé (DR-01) */
    if (s->kind == TOM_SYM_CTOR) return ctor_call(c, e, s->ctor, expected);
    if (s->kind == TOM_SYM_BUILTIN) {
        const TomBuiltin *b = tom_builtin(s->builtin);
        np = b->nparams;
        for (int i = 0; i < np; i++) params[i] = b->params[i];
        ret = b->ret;
        fname = b->name;
        callee_pure = b->pure;
    } else if (s->kind == TOM_SYM_FUNC) {
        const TomNode *f = s->decl;
        np = (int)f->list.count;
        if (np > 64) np = 64;
        for (int i = 0; i < np; i++) params[i] = c->ty->node_type[f->list.items[i]->id];
        ret = c->ty->fn_ret[f->id];
        snprintf(sig, sizeof sig, "%.*s", (int)s->name_len, s->name);
        fname = sig;
        callee_pure = f->is_pure;
    } else {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-006", callee->span, "seules les fonctions peuvent être appelées",
            "« %.*s » n'est pas une fonction", (int)s->name_len, s->name);
        return set(c, e, TOM_TY_ERROR);
    }
    set(c, callee, TOM_TY_ERROR); /* le nom appelé n'a pas de type valeur */
    /* Pureté (DR-01) : vérification nominale, transitive par site d'appel.
     * Une fonction pure qui appelle une fonction non pure est rejetée, même
     * si celle-ci ne fait que du calcul. */
    if (c->in_pure && !callee_pure && c->cur_fn)
        err(c, "TOM-TYPE-013", callee->span,
            "appeler une fonction pure, ou retirer « pure » de la déclaration",
            "la fonction pure « %.*s » appelle « %s », qui n'est pas pure",
            (int)c->cur_fn->name_len, c->cur_fn->name, fname);
    if ((int)e->list.count != np) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-005", e->span, NULL, "« %s » attend %d argument%s, %zu fourni%s", fname,
            np, np > 1 ? "s" : "", e->list.count, e->list.count > 1 ? "s" : "");
        return set(c, e, ret);
    }
    for (int i = 0; i < np; i++) {
        const TomNode *arg = e->list.items[i];
        TomType t = expr(c, arg, params[i]);
        if (t != params[i]) mismatch(c, arg->span, params[i], t);
    }
    return set(c, e, ret);
}

static TomType binary(Checker *c, const TomNode *e, TomType expected) {
    TomTokenKind op = e->op;
    if (op == TOM_TK_KW_AND || op == TOM_TK_KW_OR) {
        TomType l = expr(c, e->a, TOM_TY_BOOL), r = expr(c, e->b, TOM_TY_BOOL);
        if (l != TOM_TY_BOOL) mismatch(c, e->a->span, TOM_TY_BOOL, l);
        if (r != TOM_TY_BOOL) mismatch(c, e->b->span, TOM_TY_BOOL, r);
        return set(c, e, TOM_TY_BOOL);
    }
    bool cmp = op == TOM_TK_EQ || op == TOM_TK_NE || op == TOM_TK_LT || op == TOM_TK_LE ||
               op == TOM_TK_GT || op == TOM_TK_GE;
    TomType operand_hint = cmp ? NONE : (integer(expected) || expected == TOM_TY_FLOAT ? expected : NONE);
    TomType l, r;
    /* Littéral entier d'un seul côté : il prend le type de l'autre (OD-043). */
    if (is_int_literal(e->a) && !is_int_literal(e->b)) {
        r = expr(c, e->b, operand_hint);
        l = expr(c, e->a, r);
    } else {
        l = expr(c, e->a, operand_hint);
        r = expr(c, e->b, l);
    }
    if (l == TOM_TY_ERROR || r == TOM_TY_ERROR) return set(c, e, cmp ? TOM_TY_BOOL : TOM_TY_ERROR);
    const char *sym = tom_token_kind_text(op);
    if (l != r) {
        err(c, "TOM-TYPE-001", e->span,
            numeric(l) && numeric(r) ? "aucune conversion implicite entre Int, UInt et Float" : NULL,
            "types incompatibles pour « %s » : %s et %s", sym, tom_type_name(l), tom_type_name(r));
        return set(c, e, cmp ? TOM_TY_BOOL : TOM_TY_ERROR);
    }
    if (cmp) {
        bool ok = (op == TOM_TK_EQ || op == TOM_TK_NE)
                      ? (numeric(l) || l == TOM_TY_BOOL || l == TOM_TY_STRING)
                      : numeric(l);
        if (!ok)
            err(c, "TOM-TYPE-006", e->span, "voir OD-049",
                "« %s » non supporté en 0.1 pour %s", sym, tom_type_name(l));
        return set(c, e, TOM_TY_BOOL);
    }
    bool ok = op == TOM_TK_PERCENT ? integer(l) : numeric(l);
    if (!ok) {
        err(c, "TOM-TYPE-006", e->span,
            op == TOM_TK_PLUS && l == TOM_TY_STRING ? "pas de concaténation par + en 0.1 (OD-050)"
            : op == TOM_TK_PERCENT && l == TOM_TY_FLOAT ? "% est défini sur les entiers seulement"
                                                       : NULL,
            "« %s » non supporté en 0.1 pour %s", sym, tom_type_name(l));
        return set(c, e, TOM_TY_ERROR);
    }
    return set(c, e, l);
}

static TomType expr(Checker *c, const TomNode *e, TomType expected) {
    switch (e->kind) {
    case TOM_N_INT: return int_literal(c, e, expected, false);
    case TOM_N_FLOAT:
        if (isinf(e->token->float_value))
            err(c, "TOM-TYPE-003", e->span, NULL, "littéral « %.*s » hors de la plage de Float",
                (int)e->token->text_len, e->token->text);
        return set(c, e, TOM_TY_FLOAT);
    case TOM_N_STRING: return set(c, e, TOM_TY_STRING);
    case TOM_N_BOOL: return set(c, e, TOM_TY_BOOL);
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(c->res, e);
        if (!s) return set(c, e, TOM_TY_ERROR);
        if (s->kind == TOM_SYM_CTOR) {
            if (s->ctor != TOM_C_NONE) {
                unsupported(c, e->span, "constructeur sans argument", "écrire Some(x), Ok(x) ou Err(e)");
                return set(c, e, TOM_TY_ERROR);
            }
            if (tom_type_kind(expected) != TOM_TYK_OPTION) {
                if (!c->bad_annotation)
                    err(c, "TOM-TYPE-009", e->span,
                        "annoter la variable ou le type de retour : Option[T]",
                        "type de « None » indéterminé");
                return set(c, e, TOM_TY_ERROR);
            }
            return set(c, e, expected);
        }
        if (s->kind == TOM_SYM_FUNC || s->kind == TOM_SYM_BUILTIN) {
            unsupported(c, e->span, "fonction utilisée comme valeur",
                        "appeler la fonction avec ses arguments");
            return set(c, e, TOM_TY_ERROR);
        }
        return set(c, e, c->ty->node_type[s->decl->id]);
    }
    case TOM_N_UNARY: {
        if (e->op == TOM_TK_KW_NOT) {
            TomType t = expr(c, e->a, TOM_TY_BOOL);
            if (t != TOM_TY_BOOL) mismatch(c, e->a->span, TOM_TY_BOOL, t);
            return set(c, e, TOM_TY_BOOL);
        }
        if (e->op == TOM_TK_PLUS) {
            expr(c, e->a, NONE);
            unsupported(c, e->span, "« + » unaire", "OD-031");
            return set(c, e, TOM_TY_ERROR);
        }
        /* moins unaire */
        TomType t;
        if (e->a->kind == TOM_N_INT && e->a->parens == 0 && expected != TOM_TY_UINT) {
            t = int_literal(c, e->a, TOM_TY_INT, true);
            c->ty->neg_literal[e->id] = true;
        } else {
            t = expr(c, e->a, expected == TOM_TY_FLOAT || expected == TOM_TY_INT ? expected : NONE);
        }
        if (t == TOM_TY_UINT) {
            unsupported(c, e->span, "moins unaire sur UInt", "OD-031");
            return set(c, e, TOM_TY_ERROR);
        }
        if (t != TOM_TY_INT && t != TOM_TY_FLOAT && t != TOM_TY_ERROR) {
            err(c, "TOM-TYPE-001", e->span, NULL, "moins unaire non défini pour %s", tom_type_name(t));
            return set(c, e, TOM_TY_ERROR);
        }
        return set(c, e, t);
    }
    case TOM_N_BINARY: return binary(c, e, expected);
    case TOM_N_CALL: return call(c, e, expected);
    case TOM_N_MEMBER:
        expr(c, e->a, NONE);
        unsupported(c, e->span, "accès membre « . »", "OD-047");
        return set(c, e, TOM_TY_ERROR);
    case TOM_N_INDEX:
        expr(c, e->a, NONE);
        expr(c, e->b, NONE);
        unsupported(c, e->span, "indexation « [] »", "OD-047");
        return set(c, e, TOM_TY_ERROR);
    case TOM_N_TRY: {
        TomType t = expr(c, e->a, NONE);
        if (t == TOM_TY_ERROR) return set(c, e, TOM_TY_ERROR);
        TomTypeKind k = tom_type_kind(t), rk = tom_type_kind(c->ret);
        bool ok = (k == TOM_TYK_OPTION && rk == TOM_TYK_OPTION) ||
                  (k == TOM_TYK_RESULT && rk == TOM_TYK_RESULT &&
                   tom_type_arg(t, 1) == tom_type_arg(c->ret, 1));
        if (!ok) {
            err(c, "TOM-TYPE-010", e->span,
                k == TOM_TYK_BASE ? "? s'applique à un Option ou à un Result"
                                  : "la fonction doit rendre un Option (pour un Option) ou un Result "
                                    "de même type d'erreur (OD-065)",
                "« ? » sur %s impossible dans une fonction qui rend %s", tom_type_name(t),
                tom_type_name(c->ret));
            return set(c, e, TOM_TY_ERROR);
        }
        return set(c, e, tom_type_arg(t, 0));
    }
    default: return TOM_TY_ERROR;
    }
}

static void condition(Checker *c, const TomNode *e) {
    TomType t = expr(c, e, TOM_TY_BOOL);
    if (t != TOM_TY_BOOL && t != TOM_TY_ERROR)
        err(c, "TOM-TYPE-002", e->span, "aucune conversion implicite vers Bool (D01 §4)",
            "condition de type %s, Bool attendu", tom_type_name(t));
}

static void stmts(Checker *c, const TomNodeList *l);

static bool name_is(const TomNode *n, const char *s) {
    return n->name_len == strlen(s) && memcmp(n->name, s, n->name_len) == 0;
}

/* match exhaustif sur Option ou Result (OD-064, OD-065). */
static void check_match(Checker *c, const TomNode *n) {
    TomType t = expr(c, n->a, NONE);
    TomTypeKind k = tom_type_kind(t);
    if (t != TOM_TY_ERROR && k == TOM_TYK_BASE) {
        err(c, "TOM-TYPE-006", n->a->span, "match s'applique à un Option ou à un Result en 0.1",
            "match sur %s non supporté en 0.1", tom_type_name(t));
        t = TOM_TY_ERROR;
    }
    const char *c1 = k == TOM_TYK_RESULT ? "Ok" : "Some";
    const char *c2 = k == TOM_TYK_RESULT ? "Err" : "None";
    bool cov1 = false, cov2 = false, wild = false;
    for (size_t i = 0; i < n->list.count; i++) {
        const TomNode *arm = n->list.items[i];
        TomType bind = TOM_TY_ERROR;
        bool valid = true, is1 = false, is2 = false;
        if (t != TOM_TY_ERROR) {
            if (name_is(arm, "_") && !arm->has_args) {
                if (wild || (cov1 && cov2))
                    err(c, "TOM-TYPE-012", arm->span, NULL, "branche inaccessible");
                wild = true;
            } else if (name_is(arm, c1) && arm->has_args && arm->a) {
                is1 = true;
                bind = tom_type_arg(t, 0);
            } else if (name_is(arm, c2) && k == TOM_TYK_RESULT && arm->has_args && arm->a) {
                is2 = true;
                bind = tom_type_arg(t, 1);
            } else if (name_is(arm, c2) && k == TOM_TYK_OPTION && !arm->has_args) {
                is2 = true;
            } else {
                valid = false;
                err(c, "TOM-TYPE-012", arm->span,
                    k == TOM_TYK_RESULT ? "motifs admis pour un Result : Ok(x), Err(e), _"
                                        : "motifs admis pour un Option : Some(x), None, _",
                    "motif « %.*s%s » invalide pour %s", (int)arm->name_len, arm->name,
                    arm->has_args ? "(…)" : "", tom_type_name(t));
            }
            if (valid && ((is1 && (cov1 || wild)) || (is2 && (cov2 || wild))))
                err(c, "TOM-TYPE-012", arm->span, NULL, "branche inaccessible");
            cov1 = cov1 || is1;
            cov2 = cov2 || is2;
        }
        if (arm->a) set(c, arm->a, bind); /* type du nom lié (déclaration BIND) */
        stmts(c, &arm->list);
    }
    if (t != TOM_TY_ERROR && !wild && !(cov1 && cov2)) {
        char missing[64];
        snprintf(missing, sizeof missing, "%s%s%s", cov1 ? "" : (k == TOM_TYK_RESULT ? "Ok(…)" : "Some(…)"),
                 !cov1 && !cov2 ? ", " : "", cov2 ? "" : (k == TOM_TYK_RESULT ? "Err(…)" : "None"));
        err(c, "TOM-TYPE-011", n->span, "ajouter les branches manquantes ou une branche _",
            "match non exhaustif : manque %s", missing);
    }
}

static void stmt(Checker *c, const TomNode *n) {
    switch (n->kind) {
    case TOM_N_LET: {
        TomType want = n->a ? annotation(c, n->a) : NONE;
        c->bad_annotation = n->a && want == TOM_TY_ERROR;
        TomType got = expr(c, n->b, want);
        c->bad_annotation = false;
        if (n->a && want != TOM_TY_ERROR && got != want) mismatch(c, n->b->span, want, got);
        c->ty->node_type[n->id] = n->a ? want : got;
        break;
    }
    case TOM_N_ASSIGN: {
        const TomSymbol *s = tom_symbol_of(c->res, n->a);
        TomType target = TOM_TY_ERROR;
        if (s) {
            if (s->kind == TOM_SYM_LOCAL && s->is_mut) {
                target = c->ty->node_type[s->decl->id];
            } else {
                const char *why = s->kind == TOM_SYM_LOCAL ? "une liaison immuable"
                                  : s->kind == TOM_SYM_PARAM ? "un paramètre (immuable)"
                                                             : "une fonction";
                err(c, "TOM-MUT-001", n->span,
                    s->kind == TOM_SYM_LOCAL ? "déclarer avec « let mut » (OD-036)" : NULL,
                    "réaffectation impossible : « %.*s » est %s", (int)s->name_len, s->name, why);
            }
        }
        set(c, n->a, target);
        TomType v = expr(c, n->b, target);
        if (target == TOM_TY_ERROR || v == TOM_TY_ERROR) break;
        if (n->op == TOM_TK_ASSIGN) {
            if (v != target) mismatch(c, n->b->span, target, v);
        } else {
            bool ok = n->op == TOM_TK_PLUS_ASSIGN || n->op == TOM_TK_MINUS_ASSIGN ||
                              n->op == TOM_TK_STAR_ASSIGN || n->op == TOM_TK_SLASH_ASSIGN
                          ? numeric(target)
                          : false;
            if (v != target) mismatch(c, n->b->span, target, v);
            else if (!ok)
                err(c, "TOM-TYPE-006", n->span, NULL, "« %s » non supporté en 0.1 pour %s",
                    tom_token_kind_text(n->op), tom_type_name(target));
        }
        break;
    }
    case TOM_N_RETURN:
        if (!n->a) {
            if (c->ret != TOM_TY_UNIT && c->ret != TOM_TY_ERROR)
                err(c, "TOM-TYPE-001", n->span, NULL, "« return » sans valeur dans une fonction %s",
                    tom_type_name(c->ret));
        } else {
            TomType t = expr(c, n->a, c->ret);
            if (c->ret != TOM_TY_ERROR && t != c->ret) mismatch(c, n->a->span, c->ret, t);
        }
        break;
    case TOM_N_EXPR_STMT: {
        TomType t = expr(c, n->a, NONE);
        if (tom_type_kind(t) == TOM_TYK_RESULT)
            tom_diag_add(c->diags, "TOM-TYPE-007", TOM_SEV_WARNING, n->a->span,
                         "examiner le Result avec match ou le propager avec ? (OD-065)",
                         "valeur Result ignorée");
        break;
    }
    case TOM_N_IF:
        for (size_t i = 0; i < n->list.count; i++) {
            condition(c, n->list.items[i]->a);
            stmts(c, &n->list.items[i]->list);
        }
        if (n->has_else) stmts(c, &n->list2);
        break;
    case TOM_N_WHILE:
        condition(c, n->a);
        stmts(c, &n->list);
        break;
    case TOM_N_MATCH: check_match(c, n); break;
    case TOM_N_FOR:
        expr(c, n->a, NONE);
        unsupported(c, n->span, "boucle « for »", "utiliser while (OD-046)");
        c->ty->node_type[n->id] = TOM_TY_ERROR;
        stmts(c, &n->list);
        break;
    default: break;
    }
}

static void stmts(Checker *c, const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++) stmt(c, l->items[i]);
}

/* ------------------------------------------------------------------ */
/* Chemins de retour (D01 §4, OD-038)                                  */

static bool always_true(const TomNode *e) { return e->kind == TOM_N_BOOL && e->bool_value; }

/* Un break qui cible cette boucle (DR-04) : on descend dans if et match,
 * mais pas dans un while/for imbriqué (ses break ciblent la boucle interne). */
static bool list_contains_break(const TomNodeList *l);

static bool stmt_contains_break(const TomNode *n) {
    switch (n->kind) {
    case TOM_N_BREAK: return true;
    case TOM_N_WHILE:
    case TOM_N_FOR: return false;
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

static bool list_returns(const TomNodeList *l);

static bool stmt_returns(const TomNode *n) {
    switch (n->kind) {
    case TOM_N_RETURN: return true;
    case TOM_N_IF:
        if (!n->has_else) return false;
        for (size_t i = 0; i < n->list.count; i++)
            if (!list_returns(&n->list.items[i]->list)) return false;
        return list_returns(&n->list2);
    case TOM_N_WHILE:
        /* while true sans break qui le cible : ne se termine pas (DR-04). */
        return always_true(n->a) && !list_contains_break(&n->list);
    case TOM_N_MATCH:
        if (n->list.count == 0) return false;
        for (size_t i = 0; i < n->list.count; i++)
            if (!list_returns(&n->list.items[i]->list)) return false;
        return true;
    default: return false;
    }
}

static bool list_returns(const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++)
        if (stmt_returns(l->items[i])) return true;
    return false;
}

bool tom_typecheck(const TomAst *ast, const TomResolution *res, TomTypes *types,
                   TomDiagList *diags) {
    size_t n = ast->count ? ast->count : 1;
    memset(types, 0, sizeof *types);
    types->nnodes = ast->count;
    types->node_type = calloc(n, sizeof *types->node_type);
    types->neg_literal = calloc(n, sizeof *types->neg_literal);
    types->fn_ret = calloc(n, sizeof *types->fn_ret);
    tom_prelude_init();
    Checker c;
    memset(&c, 0, sizeof c);
    c.ast = ast;
    c.res = res;
    c.ty = types;
    c.diags = diags;
    if (!types->node_type || !types->neg_literal || !types->fn_ret) exit(70);
    size_t errors_before = diags->error_count;

    const TomNodeList *fns = &ast->root->list;
    /* Signatures d'abord : les appels peuvent viser une fonction plus bas (OD-045). */
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        types->fn_ret[f->id] = f->a ? annotation(&c, f->a) : TOM_TY_UNIT;
        for (size_t j = 0; j < f->list.count; j++) {
            const TomNode *prm = f->list.items[j];
            types->node_type[prm->id] = annotation(&c, prm->a);
        }
    }
    for (size_t i = 0; i < fns->count; i++) {
        const TomNode *f = fns->items[i];
        c.ret = types->fn_ret[f->id];
        c.in_pure = f->is_pure;
        c.cur_fn = f;
        stmts(&c, &f->list2);
        if (c.ret != TOM_TY_UNIT && c.ret != TOM_TY_ERROR && !list_returns(&f->list2))
            err(&c, "TOM-TYPE-004", f->span, "ajouter un « return » sur chaque chemin (OD-038)",
                "la fonction « %.*s » peut se terminer sans rendre de valeur %s",
                (int)f->name_len, f->name, tom_type_name(c.ret));
    }
    if (res->main_fn) {
        const TomNode *m = res->main_fn;
        if (m->list.count != 0 || types->fn_ret[m->id] != TOM_TY_INT)
            err(&c, "TOM-TYPE-008", m->span, "signature attendue : def main() -> Int (OD-040)",
                "signature de main invalide");
    }
    return diags->error_count == errors_before;
}

void tom_types_free(TomTypes *types) {
    free(types->node_type);
    free(types->neg_literal);
    free(types->fn_ret);
    memset(types, 0, sizeof *types);
}
