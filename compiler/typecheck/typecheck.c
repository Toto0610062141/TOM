/* TOM — vérification des types du sous-ensemble 0.1, étendue en 0.3
 * (enum/struct, Array[T], génériques, match étendu, for sur tableau). */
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
    bool in_clause;         /* 0.4 : vérification d'une clause de contrat */
    bool in_requires;       /* 0.4 : la clause courante est un `requires` */
    const TomNodeList *tparams; /* paramètres de type de la déclaration courante
                                   (fonction ou type), ou NULL */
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

static void warn(Checker *c, const char *code, TomSpan s, const char *help, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 5, 6)))
#endif
    ;

static void warn(Checker *c, const char *code, TomSpan s, const char *help, const char *fmt, ...) {
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    tom_diag_add(c->diags, code, TOM_SEV_WARNING, s, help, "%s", msg);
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

/* Substitution des paramètres de type : remplace chaque TYPE_PARAM(i) par
 * args[i]. Les types sans paramètre sont rendus tels quels. */
static TomType subst(Checker *c, TomType t, const TomType *args, size_t nargs) {
    (void)c;
    TomTypeKind k = tom_type_kind(t);
    if (k == TOM_TYK_TYPE_PARAM) {
        uint32_t i = tom_type_param_index(t);
        return i < nargs ? args[i] : TOM_TY_ERROR;
    }
    if (k == TOM_TYK_OPTION) return tom_type_option(subst(c, tom_type_arg(t, 0), args, nargs));
    if (k == TOM_TYK_RESULT)
        return tom_type_result(subst(c, tom_type_arg(t, 0), args, nargs),
                               subst(c, tom_type_arg(t, 1), args, nargs));
    if (k == TOM_TYK_ARRAY) return tom_type_array(subst(c, tom_type_arg(t, 0), args, nargs));
    if (k == TOM_TYK_USER) {
        size_t n = tom_type_nargs(t);
        TomType buf[16];
        if (n > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < n; i++) buf[i] = subst(c, tom_type_arg(t, (int)i), args, nargs);
        size_t len = 0;
        const char *nm = tom_type_user_name(t, &len);
        return tom_type_user(nm, len, buf, n);
    }
    return t;
}

/* Déclaration de type utilisateur d'un type USER (NULL si inconnue). */
static const TomTypeInfo *user_decl_of(Checker *c, TomType t) {
    size_t len = 0;
    const char *nm = tom_type_user_name(t, &len);
    if (!nm) return NULL;
    return tom_type_decl_of(c->res, nm, (uint32_t)len);
}

/* Type d'une annotation ; TOM_TY_ERROR (avec diagnostic) si refusée. */
static TomType annotation(Checker *c, const TomNode *t) {
    /* Paramètre de type de la déclaration courante. */
    if (c->tparams) {
        for (size_t i = 0; i < c->tparams->count; i++) {
            const TomNode *tp = c->tparams->items[i];
            if (t->name_len == tp->name_len && memcmp(t->name, tp->name, t->name_len) == 0) {
                if (t->list.count) {
                    err(c, "TOM-TYPE-006", t->span, NULL,
                        "« %.*s » ne prend pas d'argument de type", (int)t->name_len, t->name);
                    return TOM_TY_ERROR;
                }
                return tom_type_param((uint32_t)i, tp->name, tp->name_len);
            }
        }
    }
    TomType out = TOM_TY_ERROR;
    int arity = 0;
    int k = tom_type_lookup(t->name, t->name_len, &out, &arity);
    if (k == 0) {
        /* Type utilisateur déclaré dans le fichier (résolu par le resolver). */
        const TomTypeInfo *info = tom_type_decl_of(c->res, t->name, t->name_len);
        if (!info) return TOM_TY_ERROR; /* déjà signalé par le resolver */
        if ((int)t->list.count != (int)info->ntype_params) {
            err(c, "TOM-TYPE-006", t->span, NULL, "« %.*s » attend %u argument%s de type",
                (int)t->name_len, t->name, info->ntype_params, info->ntype_params > 1 ? "s" : "");
            return TOM_TY_ERROR;
        }
        TomType args[16];
        if (t->list.count > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < t->list.count; i++) {
            args[i] = annotation(c, t->list.items[i]);
            if (args[i] == TOM_TY_ERROR) return TOM_TY_ERROR;
        }
        return tom_type_user(t->name, t->name_len, args, t->list.count);
    }
    if (k == 2) {
        err(c, "TOM-TYPE-006", t->span, "types disponibles : Int, UInt, Float, Bool, String, Unit, "
            "IoError, ParseError, Option[T], Result[T, E], Array[T]",
            "type « %.*s » non supporté en 0.3", (int)t->name_len, t->name);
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
        err(c, "TOM-TYPE-006", t->span,
            arity == 1 ? "écrire Option[T] ou Array[T]" : "écrire Result[T, E]",
            "« %.*s » attend %d argument%s de type", (int)t->name_len, t->name, arity,
            arity > 1 ? "s" : "");
        return TOM_TY_ERROR;
    }
    TomType a0 = annotation(c, t->list.items[0]);
    TomType a1 = arity == 2 ? annotation(c, t->list.items[1]) : TOM_TY_ERROR;
    if (a0 == TOM_TY_ERROR || (arity == 2 && a1 == TOM_TY_ERROR)) return TOM_TY_ERROR;
    if (arity == 1) {
        /* Option ou Array : on distingue par le nom. */
        if (t->name_len == 5 && memcmp(t->name, "Array", 5) == 0) return tom_type_array(a0);
        return tom_type_option(a0);
    }
    return tom_type_result(a0, a1);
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

/* Types des charges d'un constructeur utilisateur, après substitution des
 * arguments de type de la déclaration. charges[i] : type de la i-ième
 * charge (variant) ou du i-ième champ (struct). */
static size_t user_ctor_charges(Checker *c, const TomSymbol *s, const TomType *targs,
                                size_t ntargs, TomType *charges, size_t cap) {
    const TomNode *d = s->type_decl;
    size_t n = 0;
    if (d->is_enum) {
        const TomNode *v = d->list.items[s->ctor_index];
        n = v->list.count;
        for (size_t i = 0; i < n && i < cap; i++)
            charges[i] = subst(c, c->ty->node_type[v->list.items[i]->id], targs, ntargs);
    } else {
        n = d->list.count;
        for (size_t i = 0; i < n && i < cap; i++)
            charges[i] = subst(c, c->ty->node_type[d->list.items[i]->a->id], targs, ntargs);
    }
    return n;
}

/* Nombre de charges d'un constructeur utilisateur (variant ou struct). */
static size_t user_ctor_ncharges(const TomSymbol *s) {
    const TomNode *d = s->type_decl;
    if (d->is_enum) return d->list.items[s->ctor_index]->list.count;
    return d->list.count;
}

/* Appel d'un constructeur utilisateur : variant d'enum ou struct.
 * Règles (types.toml [generics], amendement 2026-12-09, OD-007) :
 * crochets explicites exigés partout sur un type générique ; sans
 * crochets : TOM-TYPE-014, même quand le type attendu est connu.
 * (Les variants nus relèvent de user_ctor_bare, qui déduit du type
 * attendu : aucune syntaxe d'appel, donc aucun emplacement pour les
 * crochets.) */
static TomType user_ctor_call(Checker *c, const TomNode *e, const TomSymbol *s, TomType expected) {
    const TomNode *d = s->type_decl;
    size_t ntp = d->list3.count;
    TomType targs[16];
    size_t ntargs = 0;
    bool have_args = true;
    (void)expected; /* le type attendu ne déduit plus rien (amendement 2026-12-09) */
    set(c, e->a, TOM_TY_ERROR);
    if (e->list3.count > 0) {
        if (e->list3.count != ntp) {
            for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
            err(c, "TOM-TYPE-014", e->span,
                "écrire un argument de type par paramètre de type déclaré",
                "« %.*s » attend %zu argument%s de type, %zu fourni%s", (int)s->name_len, s->name,
                ntp, ntp > 1 ? "s" : "", e->list3.count, e->list3.count > 1 ? "s" : "");
            return set(c, e, TOM_TY_ERROR);
        }
        if (ntp > 16) return set(c, e, TOM_TY_ERROR);
        for (size_t i = 0; i < ntp; i++) {
            targs[i] = annotation(c, e->list3.items[i]);
            if (targs[i] == TOM_TY_ERROR) have_args = false;
        }
        ntargs = ntp;
    } else if (ntp > 0) {
        /* Crochets exigés partout (amendement 2026-12-09, OD-007) :
         * aucune déduction du type attendu pour un constructeur
         * générique appelé, même quand il est connu. Même diagnostic
         * que pour un appel de fonction générique sans crochets. */
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-014", e->span,
            "écrire un argument de type par paramètre de type déclaré",
            "« %.*s » attend %zu argument%s de type, 0 fourni", (int)s->name_len, s->name,
            ntp, ntp > 1 ? "s" : "");
        return set(c, e, TOM_TY_ERROR);
    }
    TomType result = tom_type_user(d->name, d->name_len, targs, ntargs);
    size_t ncharges = user_ctor_ncharges(s);
    if (ncharges == 0) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-005", e->span, "écrire le variant nu, sans parenthèses",
            "« %.*s » attend 0 argument, %zu fourni%s", (int)s->name_len, s->name, e->list.count,
            e->list.count > 1 ? "s" : "");
        return set(c, e, TOM_TY_ERROR);
    }
    if (e->list.count != ncharges) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-005", e->span, NULL, "« %.*s » attend %zu argument%s, %zu fourni%s",
            (int)s->name_len, s->name, ncharges, ncharges > 1 ? "s" : "", e->list.count,
            e->list.count > 1 ? "s" : "");
        return set(c, e, TOM_TY_ERROR);
    }
    if (!have_args) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        return set(c, e, TOM_TY_ERROR);
    }
    if (ncharges > 64) { /* limite d'implémentation, comme les appels (64) */
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        return set(c, e, TOM_TY_ERROR);
    }
    TomType charges[64];
    user_ctor_charges(c, s, targs, ntargs, charges, 64);
    for (size_t i = 0; i < ncharges; i++) {
        const TomNode *arg = e->list.items[i];
        TomType got = expr(c, arg, charges[i]);
        if (got != charges[i]) mismatch(c, arg->span, charges[i], got);
    }
    return set(c, e, result);
}

/* Type d'un constructeur utilisateur nu (variant sans charge, comme None).
 * Les variants avec charge et les structs ne s'utilisent pas nus. */
static TomType user_ctor_bare(Checker *c, const TomNode *e, const TomSymbol *s, TomType expected) {
    const TomNode *d = s->type_decl;
    size_t ntp = d->list3.count;
    size_t ncharges = user_ctor_ncharges(s);
    if (ncharges > 0) {
        unsupported(c, e->span, "constructeur sans argument",
                    "écrire Nom(…) avec ses arguments");
        return set(c, e, TOM_TY_ERROR);
    }
    if (ntp == 0) return set(c, e, tom_type_user(d->name, d->name_len, NULL, 0));
    const TomTypeInfo *exp_info = NULL;
    if (tom_type_kind(expected) == TOM_TYK_USER) exp_info = user_decl_of(c, expected);
    if (exp_info && exp_info->decl == d) return set(c, e, expected);
    if (!c->bad_annotation)
        err(c, "TOM-TYPE-009", e->span,
            "annoter la variable ou le type de retour, ou écrire les crochets",
            "type de « %.*s » indéterminé", (int)s->name_len, s->name);
    return set(c, e, TOM_TY_ERROR);
}

/* Résout les arguments de type d'un appel (list3) : false si le nombre
 * est incorrect (TOM-TYPE-014) ou si un argument est refusé. */
static bool call_type_args(Checker *c, const TomNode *e, size_t want, TomType *out) {
    if (e->list3.count != want) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        const TomNode *callee = e->a;
        err(c, "TOM-TYPE-014", e->span,
            "écrire les crochets avec un argument de type par paramètre de type déclaré",
            "appel générique : %zu argument%s de type attendu%s, %zu fourni%s", want,
            want > 1 ? "s" : "", want > 1 ? "s" : "", e->list3.count,
            e->list3.count > 1 ? "s" : "");
        (void)callee;
        return false;
    }
    if (want > 16) return false;
    bool ok = true;
    for (size_t i = 0; i < want; i++) {
        out[i] = annotation(c, e->list3.items[i]);
        if (out[i] == TOM_TY_ERROR) ok = false;
    }
    return ok;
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
    if (s->kind == TOM_SYM_USER_CTOR) return user_ctor_call(c, e, s, expected);
    TomType targs[16];
    bool generic_ok = true;
    if (s->kind == TOM_SYM_BUILTIN) {
        const TomBuiltin *b = tom_builtin(s->builtin);
        if (b->ntype_params > 0) {
            generic_ok = call_type_args(c, e, (size_t)b->ntype_params, targs);
            if (!generic_ok) return set(c, e, TOM_TY_ERROR);
        } else if (e->list3.count > 0) {
            generic_ok = call_type_args(c, e, 0, targs);
            if (!generic_ok) return set(c, e, TOM_TY_ERROR);
        }
        np = b->nparams;
        for (int i = 0; i < np; i++)
            params[i] = b->ntype_params > 0 ? subst(c, b->params[i], targs, 1) : b->params[i];
        ret = b->ntype_params > 0 ? subst(c, b->ret, targs, 1) : b->ret;
        fname = b->name;
        callee_pure = b->pure;
    } else if (s->kind == TOM_SYM_FUNC) {
        const TomNode *f = s->decl;
        size_t ntp = f->list3.count;
        if (ntp > 0) {
            generic_ok = call_type_args(c, e, ntp, targs);
            if (!generic_ok) return set(c, e, TOM_TY_ERROR);
        } else if (e->list3.count > 0) {
            generic_ok = call_type_args(c, e, 0, targs);
            if (!generic_ok) return set(c, e, TOM_TY_ERROR);
        }
        np = (int)f->list.count;
        if (np > 64) np = 64;
        for (int i = 0; i < np; i++) {
            TomType raw = c->ty->node_type[f->list.items[i]->id];
            params[i] = ntp > 0 ? subst(c, raw, targs, ntp) : raw;
        }
        ret = ntp > 0 ? subst(c, c->ty->fn_ret[f->id], targs, ntp) : c->ty->fn_ret[f->id];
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
    TomTypeKind lk = tom_type_kind(l);
    if (cmp) {
        /* 0.3 : == et != restent refusés sur enum, struct, Array et sur les
         * paramètres de type abstraits (TOM-TYPE-001). */
        if (lk == TOM_TYK_TYPE_PARAM)
            err(c, "TOM-TYPE-001", e->span, NULL,
                "« %s » non défini pour le paramètre de type %s", sym, tom_type_name(l));
        else if (lk == TOM_TYK_USER || lk == TOM_TYK_ARRAY)
            err(c, "TOM-TYPE-001", e->span, NULL, "« %s » non défini pour %s", sym,
                tom_type_name(l));
        else {
            bool ok = (op == TOM_TK_EQ || op == TOM_TK_NE)
                          ? (numeric(l) || l == TOM_TY_BOOL || l == TOM_TY_STRING)
                          : numeric(l);
            if (!ok)
                err(c, "TOM-TYPE-006", e->span, "voir OD-049",
                    "« %s » non supporté en 0.1 pour %s", sym, tom_type_name(l));
        }
        return set(c, e, TOM_TY_BOOL);
    }
    /* Arithmétique : aucune opération sur un paramètre de type abstrait ni
     * sur un enum, un struct ou un Array (TOM-TYPE-001). */
    if (lk == TOM_TYK_TYPE_PARAM) {
        err(c, "TOM-TYPE-001", e->span, NULL, "« %s » non défini pour le paramètre de type %s",
            sym, tom_type_name(l));
        return set(c, e, TOM_TY_ERROR);
    }
    if (lk == TOM_TYK_USER || lk == TOM_TYK_ARRAY) {
        err(c, "TOM-TYPE-001", e->span, NULL, "« %s » non défini pour %s", sym, tom_type_name(l));
        return set(c, e, TOM_TY_ERROR);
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

/* Champ d'un struct utilisateur : NULL si absent. */
static const TomNode *find_field(const TomNode *decl, const char *name, uint32_t len) {
    for (size_t i = 0; i < decl->list.count; i++) {
        const TomNode *f = decl->list.items[i];
        if (f->name_len == len && memcmp(f->name, name, len) == 0) return f;
    }
    return NULL;
}

/* Type du champ accédé (membre lu ou cible d'affectation) ; émet les
 * diagnostics (champ inconnu TOM-TYPE-001, accès sur non-struct
 * TOM-TYPE-006) et renseigne le type du nœud membre. */
static TomType member_field_type(Checker *c, TomType base, const TomNode *member) {
    TomTypeKind bk = tom_type_kind(base);
    if (bk == TOM_TYK_TYPE_PARAM) {
        err(c, "TOM-TYPE-001", member->span, NULL,
            "accès membre sur un paramètre de type %s", tom_type_name(base));
        return set(c, member, TOM_TY_ERROR);
    }
    if (bk == TOM_TYK_USER) {
        const TomTypeInfo *info = user_decl_of(c, base);
        if (info && !info->is_enum) {
            const TomNode *f = find_field(info->decl, member->name, member->name_len);
            if (f) {
                TomType ft = c->ty->node_type[f->a->id];
                size_t n = tom_type_nargs(base);
                TomType args[16];
                if (n > 16) return set(c, member, TOM_TY_ERROR);
                for (size_t i = 0; i < n; i++) args[i] = tom_type_arg(base, (int)i);
                return set(c, member, subst(c, ft, args, n));
            }
            err(c, "TOM-TYPE-001", member->span, NULL,
                "champ « %.*s » inconnu pour le struct « %.*s » : attendu : un champ de %s, "
                "trouvé : « %.*s »",
                (int)member->name_len, member->name, (int)info->name_len, info->name,
                tom_type_name(base), (int)member->name_len, member->name);
            return set(c, member, TOM_TY_ERROR);
        }
    }
    err(c, "TOM-TYPE-006", member->span, "seul un struct a des champs",
        "accès membre sur %s : attendu : un struct, trouvé : %s", tom_type_name(base),
        tom_type_name(base));
    return set(c, member, TOM_TY_ERROR);
}

/* Type de l'élément indexé ; émet les diagnostics (indice non Int
 * TOM-TYPE-001, indexation sur non-Array TOM-TYPE-006) et renseigne le
 * type du nœud d'indexation. */
static TomType index_elem_type(Checker *c, TomType base, const TomNode *index) {
    TomType idx = expr(c, index->b, TOM_TY_INT);
    if (idx != TOM_TY_INT && idx != TOM_TY_ERROR) mismatch(c, index->b->span, TOM_TY_INT, idx);
    if (base == TOM_TY_ERROR) return set(c, index, TOM_TY_ERROR);
    TomTypeKind bk = tom_type_kind(base);
    if (bk == TOM_TYK_ARRAY) return set(c, index, tom_type_arg(base, 0));
    if (bk == TOM_TYK_TYPE_PARAM) {
        err(c, "TOM-TYPE-001", index->span, NULL, "indexation d'un paramètre de type %s",
            tom_type_name(base));
        return set(c, index, TOM_TY_ERROR);
    }
    err(c, "TOM-TYPE-006", index->span, "seul un Array peut être indexé",
        "indexation de %s : attendu : un Array, trouvé : %s", tom_type_name(base),
        tom_type_name(base));
    return set(c, index, TOM_TY_ERROR);
}

/* Littéral de tableau [e1, …] : éléments de même type (TOM-TYPE-001
 * sinon) ; [] exige un type attendu Array (TOM-TYPE-009 sinon). */
static TomType array_literal(Checker *c, const TomNode *e, TomType expected) {
    if (e->list.count == 0) {
        if (tom_type_kind(expected) == TOM_TYK_ARRAY) return set(c, e, expected);
        if (!c->bad_annotation)
            err(c, "TOM-TYPE-009", e->span, "annoter la variable ou le type de retour : Array[T]",
                "type du tableau vide indéterminé");
        return set(c, e, TOM_TY_ERROR);
    }
    TomType hint = tom_type_kind(expected) == TOM_TYK_ARRAY ? tom_type_arg(expected, 0) : NONE;
    TomType t0 = expr(c, e->list.items[0], hint);
    for (size_t i = 1; i < e->list.count; i++) {
        TomType ti = expr(c, e->list.items[i], t0);
        if (ti != t0) mismatch(c, e->list.items[i]->span, t0, ti);
    }
    if (t0 == TOM_TY_ERROR) return set(c, e, TOM_TY_ERROR);
    return set(c, e, tom_type_array(t0));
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
        if (s->kind == TOM_SYM_USER_CTOR) return user_ctor_bare(c, e, s, expected);
        if (s->kind == TOM_SYM_RESULT) {
            /* 0.4 (DR-08) : `result` n'existe que dans les clauses ; le
             * resolver ne le lie que là, donc ce cas ne se produit que
             * dans une clause. Dans `requires`, il est refusé. */
            if (c->in_requires)
                err(c, "TOM-TYPE-017", e->span,
                    "utiliser « result » seulement dans une clause « ensures » ; dans "
                    "« requires », ne parler que des paramètres",
                    "« result » n'est disponible que dans une clause « ensures »");
            return set(c, e, c->in_requires ? TOM_TY_ERROR : c->ret);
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
        if (tom_type_kind(t) == TOM_TYK_TYPE_PARAM) {
            err(c, "TOM-TYPE-001", e->span, NULL, "moins unaire non défini pour le paramètre de "
                "type %s", tom_type_name(t));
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
    case TOM_N_MEMBER: {
        TomType base = expr(c, e->a, NONE);
        if (base == TOM_TY_ERROR) return set(c, e, TOM_TY_ERROR);
        return member_field_type(c, base, e);
    }
    case TOM_N_INDEX: {
        TomType base = expr(c, e->a, NONE);
        return index_elem_type(c, base, e);
    }
    case TOM_N_ARRAY_LIT: return array_literal(c, e, expected);
    case TOM_N_TRY: {
        TomType t = expr(c, e->a, NONE);
        if (c->in_clause) {
            err(c, "TOM-TYPE-018", e->span,
                "retirer « ? » de la clause ; « ? » reste utilisable dans le corps, où il "
                "déclenche la vérification des clauses « ensures »",
                "opérateur « ? » interdit dans une clause de contrat");
            return set(c, e, TOM_TY_ERROR);
        }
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

/* ------------------------------------------------------------------ */
/* Match étendu (0.3)                                                  */

typedef struct {
    bool valid;         /* motif bien formé pour le type examiné */
    bool covering;      /* couvre entièrement le type examiné */
    int variant_index;  /* indice du variant couvert, -1 sinon */
    bool is_struct_pat; /* motif struct (couvre le struct s'il est covering) */
} PatRes;

/* Charges attendues d'un motif variant/struct : types des charges du
 * variant ou des champs du struct, après substitution. Renvoie false si
 * le motif ne correspond pas au type examiné (TOM-TYPE-012). */
static bool pattern_charges(Checker *c, const TomNode *pat, TomType scrut, TomType *charges,
                            size_t cap, size_t *ncharges, int *variant_index, bool *is_struct) {
    *ncharges = 0;
    *variant_index = -1;
    *is_struct = false;
    TomTypeKind sk = tom_type_kind(scrut);
    const char *names2[2];
    TomType args2[2];
    size_t n2 = 0;
    if (sk == TOM_TYK_OPTION) {
        names2[0] = "Some";
        names2[1] = "None";
        args2[0] = tom_type_arg(scrut, 0);
        n2 = 2;
    } else if (sk == TOM_TYK_RESULT) {
        names2[0] = "Ok";
        names2[1] = "Err";
        args2[0] = tom_type_arg(scrut, 0);
        args2[1] = tom_type_arg(scrut, 1);
        n2 = 2;
    }
    if (n2) {
        for (size_t i = 0; i < n2; i++) {
            if (!name_is(pat, names2[i])) continue;
            *variant_index = (int)i;
            /* Some, Ok et Err portent une charge ; None n'en porte pas. */
            bool takes_charge = sk == TOM_TYK_RESULT || i == 0;
            if (takes_charge) {
                if (!pat->has_args || pat->list.count != 1) return false;
                if (cap) charges[0] = args2[i];
                *ncharges = 1;
            } else {
                if (pat->has_args) return false;
                *ncharges = 0;
            }
            return true;
        }
        return false;
    }
    if (sk != TOM_TYK_USER) return false;
    const TomSymbol *sym = tom_user_ctor_of(c->res, pat->name, pat->name_len);
    if (!sym) return false;
    const TomTypeInfo *info = user_decl_of(c, scrut);
    if (!info || sym->type_decl != info->decl) return false;
    if (info->is_enum) {
        const TomNode *v = info->decl->list.items[sym->ctor_index];
        *variant_index = (int)sym->ctor_index;
        if (v->list.count == 0) {
            if (pat->has_args) return false;
            *ncharges = 0;
            return true;
        }
        if (!pat->has_args) return false;
        size_t n = v->list.count;
        *ncharges = n;
        size_t nargs = tom_type_nargs(scrut);
        TomType targs[16];
        if (nargs > 16) return false;
        for (size_t i = 0; i < nargs; i++) targs[i] = tom_type_arg(scrut, (int)i);
        for (size_t i = 0; i < n && i < cap; i++)
            charges[i] = subst(c, c->ty->node_type[v->list.items[i]->id], targs, nargs);
        return true;
    }
    /* Motif struct : une sous-motif par champ, dans l'ordre. */
    *is_struct = true;
    if (!pat->has_args) return false;
    size_t n = info->decl->list.count;
    *ncharges = n;
    size_t nargs = tom_type_nargs(scrut);
    TomType targs[16];
    if (nargs > 16) return false;
    for (size_t i = 0; i < nargs; i++) targs[i] = tom_type_arg(scrut, (int)i);
    for (size_t i = 0; i < n && i < cap; i++)
        charges[i] = subst(c, c->ty->node_type[info->decl->list.items[i]->a->id], targs, nargs);
    return true;
}

static PatRes check_pattern(Checker *c, const TomNode *pat, TomType scrut) {
    PatRes r;
    memset(&r, 0, sizeof r);
    r.variant_index = -1;
    if (scrut == TOM_TY_ERROR) {
        /* Type examiné inconnu : on déclare quand même les liaisons. */
        if (pat->kind == TOM_N_PAT_BIND) set(c, pat, TOM_TY_ERROR);
        if (pat->kind == TOM_N_PAT_VARIANT)
            for (size_t i = 0; i < pat->list.count; i++) check_pattern(c, pat->list.items[i], scrut);
        r.valid = true;
        return r;
    }
    switch (pat->kind) {
    case TOM_N_PAT_BIND:
        set(c, pat, scrut);
        r.valid = true;
        r.covering = true;
        return r;
    case TOM_N_PAT_LIT: {
        /* token NULL : littéral booléen ; sinon entier, flottant ou chaîne. */
        const TomToken *tok = pat->token;
        TomTypeKind sk = tom_type_kind(scrut);
        bool ok = false;
        if (!tok) {
            ok = scrut == TOM_TY_BOOL;
        } else if (tok->kind == TOM_TK_INT) {
            if (scrut == TOM_TY_INT || scrut == TOM_TY_UINT) {
                ok = true;
                if (scrut == TOM_TY_INT && (tok->int_overflow || tok->int_value > (uint64_t)INT64_MAX))
                    err(c, "TOM-TYPE-003", pat->span,
                        "plage de Int : -9223372036854775808 à 9223372036854775807",
                        "littéral « %.*s » hors de la plage de Int", (int)tok->text_len, tok->text);
                else if (scrut == TOM_TY_UINT && tok->int_overflow)
                    err(c, "TOM-TYPE-003", pat->span, "plage de UInt : 0 à 18446744073709551615",
                        "littéral « %.*s » hors de la plage de UInt", (int)tok->text_len, tok->text);
            }
        } else if (tok->kind == TOM_TK_FLOAT) {
            ok = scrut == TOM_TY_FLOAT;
        } else if (tok->kind == TOM_TK_STRING) {
            ok = scrut == TOM_TY_STRING;
        }
        (void)sk;
        if (!ok) {
            char lit[64];
            if (!tok) snprintf(lit, sizeof lit, "%s", pat->bool_value ? "true" : "false");
            else snprintf(lit, sizeof lit, "%.*s", (int)tok->text_len, tok->text);
            err(c, "TOM-TYPE-012", pat->span, NULL,
                "motif littéral « %s » invalide pour %s", lit, tom_type_name(scrut));
            return r;
        }
        r.valid = true;
        return r; /* un littéral ne couvre jamais à lui seul son type */
    }
    case TOM_N_PAT_VARIANT: {
        TomType charges[64];
        size_t ncharges = 0;
        int vindex = -1;
        bool is_struct = false;
        if (!pattern_charges(c, pat, scrut, charges, 64, &ncharges, &vindex, &is_struct)) {
            TomTypeKind sk2 = tom_type_kind(scrut);
            err(c, "TOM-TYPE-012", pat->span,
                sk2 == TOM_TYK_RESULT ? "motifs admis pour un Result : Ok(x), Err(e), _"
                : sk2 == TOM_TYK_OPTION ? "motifs admis pour un Option : Some(x), None, _"
                                        : NULL,
                "motif « %.*s%s » invalide pour %s", (int)pat->name_len, pat->name,
                pat->has_args ? "(…)" : "", tom_type_name(scrut));
            return r;
        }
        if (pat->list.count != ncharges) {
            err(c, "TOM-TYPE-012", pat->span, NULL,
                "motif « %.*s » : attendu : %zu sous-motif%s, trouvé : %zu", (int)pat->name_len,
                pat->name, ncharges, ncharges > 1 ? "s" : "", pat->list.count);
            return r;
        }
        r.valid = true;
        r.variant_index = vindex;
        r.is_struct_pat = is_struct;
        r.covering = true;
        for (size_t i = 0; i < ncharges; i++) {
            PatRes sub = check_pattern(c, pat->list.items[i], charges[i]);
            if (!sub.valid) r.valid = false;
            if (!sub.covering) r.covering = false;
        }
        return r;
    }
    default:
        return r;
    }
}

/* Un littéral de motif est-il le même qu'un littéral déjà vu ? */
static bool same_literal(const TomNode *a, const TomNode *b) {
    if (!a->token && !b->token) return a->bool_value == b->bool_value;
    if (!a->token || !b->token) return false;
    if (a->token->kind != b->token->kind) return false;
    return a->token->text_len == b->token->text_len &&
           memcmp(a->token->text, b->token->text, a->token->text_len) == 0;
}

static void check_match(Checker *c, const TomNode *n) {
    TomType t = expr(c, n->a, NONE);
    if (t != TOM_TY_ERROR && tom_type_kind(t) == TOM_TYK_TYPE_PARAM) {
        err(c, "TOM-TYPE-001", n->a->span, NULL,
            "match sur un paramètre de type %s : aucun motif ne peut être vérifié",
            tom_type_name(t));
        t = TOM_TY_ERROR;
    }
    /* Univers des variants pour l'exhaustivité. Les noms sont des tranches
     * du source (non terminées) : on conserve aussi leurs longueurs. */
    const char *variant_names[64];
    size_t variant_name_lens[64];
    size_t variant_ncharges[64];
    size_t nvariants = 0;
    bool is_struct_scrut = false;
    TomTypeKind k = tom_type_kind(t);
    if (t != TOM_TY_ERROR && k == TOM_TYK_OPTION) {
        variant_names[0] = "Some";
        variant_names[1] = "None";
        variant_name_lens[0] = 4;
        variant_name_lens[1] = 4;
        variant_ncharges[0] = 1;
        variant_ncharges[1] = 0;
        nvariants = 2;
    } else if (t != TOM_TY_ERROR && k == TOM_TYK_RESULT) {
        variant_names[0] = "Ok";
        variant_names[1] = "Err";
        variant_name_lens[0] = 2;
        variant_name_lens[1] = 3;
        variant_ncharges[0] = 1;
        variant_ncharges[1] = 1;
        nvariants = 2;
    } else if (t != TOM_TY_ERROR && k == TOM_TYK_USER) {
        const TomTypeInfo *info = user_decl_of(c, t);
        if (info) {
            if (info->is_enum) {
                nvariants = info->decl->list.count;
                if (nvariants > 64) nvariants = 64;
                for (size_t i = 0; i < nvariants; i++) {
                    variant_names[i] = info->decl->list.items[i]->name;
                    variant_name_lens[i] = info->decl->list.items[i]->name_len;
                    variant_ncharges[i] = info->decl->list.items[i]->list.count;
                }
            } else {
                is_struct_scrut = true;
            }
        }
    }
    bool covered[64];
    memset(covered, 0, sizeof covered);
    bool wild = false, struct_covered = false;
    const TomNode *seen_lits[64];
    size_t nseen_lits = 0;
    for (size_t i = 0; i < n->list.count; i++) {
        const TomNode *arm = n->list.items[i];
        /* Redondance (avertissement TOM-LINT-005, non bloquant — migration
         * 0.3 : le cas « branche inaccessible » sort de TOM-TYPE-012).
         * Émis depuis le typecheck : seul lui connaît les types et la
         * couverture des variants (le lint n'a pas accès aux types). */
        bool redundant = false;
        if (wild) {
            redundant = true;
        } else if (arm->b->kind == TOM_N_PAT_VARIANT) {
            const TomSymbol *sym =
                tom_user_ctor_of(c->res, arm->b->name, arm->b->name_len);
            int vi = -1;
            if (sym && sym->type_decl && k == TOM_TYK_USER) {
                const TomTypeInfo *info = user_decl_of(c, t);
                if (info && sym->type_decl == info->decl && info->is_enum)
                    vi = (int)sym->ctor_index;
            } else if (k == TOM_TYK_OPTION) {
                if (name_is(arm->b, "Some")) vi = 0;
                else if (name_is(arm->b, "None")) vi = 1;
            } else if (k == TOM_TYK_RESULT) {
                if (name_is(arm->b, "Ok")) vi = 0;
                else if (name_is(arm->b, "Err")) vi = 1;
            }
            if (vi >= 0 && covered[vi]) redundant = true;
            if (is_struct_scrut && struct_covered) redundant = true;
        } else if (arm->b->kind == TOM_N_PAT_LIT) {
            for (size_t j = 0; j < nseen_lits; j++)
                if (same_literal(arm->b, seen_lits[j])) {
                    redundant = true;
                    break;
                }
        }
        if (!redundant && nvariants > 0) {
            bool all = true;
            for (size_t j = 0; j < nvariants; j++)
                if (!covered[j]) {
                    all = false;
                    break;
                }
            if (all) redundant = true;
        }
        if (!redundant && is_struct_scrut && struct_covered) redundant = true;
        PatRes pr = check_pattern(c, arm->b, t);
        if (redundant)
            warn(c, "TOM-LINT-005", arm->span,
                 "retirer le bras, ou le déplacer avant le bras qui le couvre",
                 "bras de match redondant : motif déjà couvert par un bras précédent");
        if (arm->b->kind == TOM_N_PAT_BIND) {
            wild = true;
        } else if (pr.covering) {
            if (pr.variant_index >= 0) covered[pr.variant_index] = true;
            if (pr.is_struct_pat) struct_covered = true;
        }
        if (arm->b->kind == TOM_N_PAT_LIT && nseen_lits < 64) seen_lits[nseen_lits++] = arm->b;
        stmts(c, &arm->list);
    }
    if (t == TOM_TY_ERROR || wild) return;
    if (nvariants > 0) {
        bool all = true;
        for (size_t i = 0; i < nvariants; i++)
            if (!covered[i]) {
                all = false;
                break;
            }
        if (!all) {
            char missing[256];
            size_t m = 0;
            missing[0] = '\0';
            for (size_t i = 0; i < nvariants; i++) {
                if (covered[i]) continue;
                int w = snprintf(missing + m, sizeof missing - m, "%s%.*s%s", m ? ", " : "",
                                 (int)variant_name_lens[i], variant_names[i],
                                 variant_ncharges[i] ? "(…)" : "");
                if (w > 0) m += (size_t)w;
            }
            err(c, "TOM-TYPE-011", n->span, "ajouter les branches manquantes ou une branche _",
                "match non exhaustif : manque %s", missing);
        }
        return;
    }
    if (is_struct_scrut) {
        if (!struct_covered) {
            const TomTypeInfo *info = user_decl_of(c, t);
            err(c, "TOM-TYPE-011", n->span, "ajouter un motif struct ou une branche _",
                "match non exhaustif : manque %.*s(…)", (int)info->name_len, info->name);
        }
        return;
    }
    err(c, "TOM-TYPE-011", n->span, "ajouter une branche _",
        "match non exhaustif : les motifs littéraux ne couvrent jamais %s", tom_type_name(t));
}

/* ------------------------------------------------------------------ */
/* Cibles d'affectation                                                */

typedef struct {
    TomType type;
    const TomNode *root;      /* IDENT racine de la cible, ou NULL */
    const TomSymbol *root_sym; /* symbole de la racine, ou NULL */
} TargetInfo;

static TargetInfo target_info(Checker *c, const TomNode *t) {
    TargetInfo info;
    memset(&info, 0, sizeof info);
    info.type = TOM_TY_ERROR;
    switch (t->kind) {
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(c->res, t);
        info.root = t;
        info.root_sym = s;
        if (!s) return info;
        if (s->kind == TOM_SYM_LOCAL || s->kind == TOM_SYM_PARAM)
            info.type = c->ty->node_type[s->decl->id];
        set(c, t, info.type);
        return info;
    }
    case TOM_N_MEMBER: {
        TargetInfo base = target_info(c, t->a);
        info.root = base.root;
        info.root_sym = base.root_sym;
        if (base.type == TOM_TY_ERROR) return info;
        info.type = member_field_type(c, base.type, t);
        return info;
    }
    case TOM_N_INDEX: {
        TargetInfo base = target_info(c, t->a);
        info.root = base.root;
        info.root_sym = base.root_sym;
        if (base.type == TOM_TY_ERROR) {
            /* On type quand même l'indice, pour ses propres erreurs. */
            expr(c, t->b, TOM_TY_INT);
            return info;
        }
        info.type = index_elem_type(c, base.type, t);
        return info;
    }
    default:
        return info;
    }
}

static void stmt(Checker *c, const TomNode *n);

static void stmt_assign(Checker *c, const TomNode *n) {
    TargetInfo info = target_info(c, n->a);
    if (info.root_sym) {
        const TomSymbol *s = info.root_sym;
        bool mutable_ok = s->kind == TOM_SYM_LOCAL && s->is_mut;
        if (!mutable_ok) {
            const char *why = s->kind == TOM_SYM_LOCAL ? "une liaison immuable"
                              : s->kind == TOM_SYM_PARAM ? "un paramètre (immuable)"
                                                         : "une fonction";
            err(c, "TOM-MUT-001", n->span,
                s->kind == TOM_SYM_LOCAL ? "déclarer avec « let mut » (OD-036)" : NULL,
                "réaffectation impossible : « %.*s » est %s", (int)s->name_len, s->name, why);
        }
    }
    TomType target = info.type;
    TomType v = expr(c, n->b, target);
    if (target == TOM_TY_ERROR || v == TOM_TY_ERROR) return;
    if (n->op == TOM_TK_ASSIGN) {
        if (v != target) mismatch(c, n->b->span, target, v);
    } else {
        /* Affectation composée : +=, -=, *=, /= sur les numériques, %=
         * sur les entiers (la base et l'indice sont évalués une seule
         * fois — garanti côté codegen, voir le rapport de jalon). */
        bool ok = n->op == TOM_TK_PERCENT_ASSIGN ? integer(target) : numeric(target);
        if (v != target) mismatch(c, n->b->span, target, v);
        else if (!ok)
            err(c, "TOM-TYPE-006", n->span, NULL, "« %s » non supporté en 0.1 pour %s",
                tom_token_kind_text(n->op), tom_type_name(target));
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
    case TOM_N_ASSIGN:
        stmt_assign(c, n);
        break;
    case TOM_N_CONTRACT: {
        /* 0.4 (DR-08) : la clause est une expression Bool ; `result`
         * (ensures) et `?` y sont contrôlés par expr() via les
         * drapeaux ; la pureté (TOM-TYPE-013) est contrôlée par call()
         * comme dans le corps. */
        c->in_clause = true;
        c->in_requires = n->is_requires;
        TomType t = expr(c, n->a, TOM_TY_BOOL);
        c->in_clause = false;
        c->in_requires = false;
        if (t != TOM_TY_BOOL && t != TOM_TY_ERROR)
            err(c, "TOM-TYPE-016", n->a->span,
                "écrire une condition de type Bool (comparaison, and, or, not, appel "
                "rendant Bool)",
                "attendu : Bool, trouvé : %s", tom_type_name(t));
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
    case TOM_N_FOR: {
        TomType it = expr(c, n->a, NONE);
        if (it == TOM_TY_ERROR) {
            c->ty->node_type[n->id] = TOM_TY_ERROR;
        } else if (tom_type_kind(it) != TOM_TYK_ARRAY) {
            err(c, "TOM-TYPE-001", n->a->span, NULL,
                "« for » exige un Array : attendu : Array[T], trouvé : %s", tom_type_name(it));
            c->ty->node_type[n->id] = TOM_TY_ERROR;
        } else {
            /* La variable de boucle est une liaison immuable du type
             * élément (son symbole a pour déclaration ce nœud FOR). */
            c->ty->node_type[n->id] = tom_type_arg(it, 0);
        }
        stmts(c, &n->list);
        break;
    }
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

/* Vérifie une déclaration de type : types des charges des variants et des
 * champs des structs, et refus de la récursion directe par valeur
 * (taille infinie) : un champ ou une charge de type X dans X lui-même est
 * TOM-TYPE-001 ; l'indirection par Array/Option/Result est autorisée. */
static void check_type_decl(Checker *c, const TomNode *d) {
    c->tparams = &d->list3;
    if (d->is_enum) {
        for (size_t j = 0; j < d->list.count; j++) {
            const TomNode *v = d->list.items[j];
            for (size_t k = 0; k < v->list.count; k++) {
                const TomNode *ct = v->list.items[k];
                TomType t = annotation(c, ct);
                set(c, ct, t);
                if (tom_type_kind(t) == TOM_TYK_USER) {
                    const TomTypeInfo *info = user_decl_of(c, t);
                    if (info && info->decl == d)
                        err(c, "TOM-TYPE-001", ct->span,
                            "utiliser Array ou Option pour l'indirection",
                            "le type « %.*s » contient directement « %.*s » : taille infinie",
                            (int)d->name_len, d->name, (int)d->name_len, d->name);
                }
            }
        }
    } else {
        for (size_t j = 0; j < d->list.count; j++) {
            const TomNode *f = d->list.items[j];
            TomType t = annotation(c, f->a);
            set(c, f->a, t);
            if (tom_type_kind(t) == TOM_TYK_USER) {
                const TomTypeInfo *info = user_decl_of(c, t);
                if (info && info->decl == d)
                    err(c, "TOM-TYPE-001", f->a->span,
                        "utiliser Array ou Option pour l'indirection",
                        "le type « %.*s » contient directement « %.*s » : taille infinie",
                        (int)d->name_len, d->name, (int)d->name_len, d->name);
            }
        }
    }
    c->tparams = NULL;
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

    const TomNodeList *items = &ast->root->list;
    /* Signatures d'abord : les appels peuvent viser une fonction plus bas (OD-045).
     * Seuls les TOM_N_FUNC sont des fonctions (correctif segfault 0.3 : les
     * TOM_N_TYPE_DECL ont des « paramètres » — variants/champs — dont a == NULL). */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *f = items->items[i];
        if (f->kind != TOM_N_FUNC) continue;
        c.tparams = &f->list3;
        types->fn_ret[f->id] = f->a ? annotation(&c, f->a) : TOM_TY_UNIT;
        for (size_t j = 0; j < f->list.count; j++) {
            const TomNode *prm = f->list.items[j];
            types->node_type[prm->id] = annotation(&c, prm->a);
        }
        c.tparams = NULL;
    }
    /* Déclarations de types : charges et champs, avant les corps (les
     * constructeurs et les accès membres s'y réfèrent). */
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind != TOM_N_TYPE_DECL) continue;
        check_type_decl(&c, d);
    }
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *f = items->items[i];
        if (f->kind != TOM_N_FUNC) continue;
        c.ret = types->fn_ret[f->id];
        c.in_pure = f->is_pure;
        c.cur_fn = f;
        c.tparams = &f->list3;
        stmts(&c, &f->list2);
        c.tparams = NULL;
        if (c.ret != TOM_TY_UNIT && c.ret != TOM_TY_ERROR && !list_returns(&f->list2))
            err(&c, "TOM-TYPE-004", f->span, "ajouter un « return » sur chaque chemin (OD-038)",
                "la fonction « %.*s » peut se terminer sans rendre de valeur %s",
                (int)f->name_len, f->name, tom_type_name(c.ret));
    }
    if (res->main_fn) {
        const TomNode *m = res->main_fn;
        if (m->list.count != 0 || m->list3.count != 0 || types->fn_ret[m->id] != TOM_TY_INT)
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
