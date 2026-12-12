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
    const TomNode *cur_zeta; /* ZÊTA : zêta dont le corps est vérifié
                               * (NULL hors d'un corps de zêta) */
    uint32_t zeta_used;      /* ZÊTA : effets utilisés accumulés dans
                               * le corps de cur_zeta (spec/zeta.md §7) */
    int unsafe_depth;       /* 0.6 (OD-079) : profondeur d'imbrication des
                               * blocs « unsafe: » dans le corps courant */
    bool in_clause;         /* 0.4 : vérification d'une clause de contrat */
    bool in_requires;       /* 0.4 : la clause courante est un `requires` */
    const TomNodeList *tparams; /* paramètres de type de la déclaration courante
                                   (fonction ou type), ou NULL */
    /* 0.5 : programme et unité courante (NULL en mode une unité). */
    const TomProgram *prog;
    const TomModule *module;
    /* 0.5 : type de « Self » dans le contexte courant (signature de
     * trait : paramètre sentinelle ; impl : type cible ; sinon ERROR). */
    TomType self_ty;
    /* 0.5 : pile des lambdas en cours de vérification (captures). */
    const TomNode *lambda_stack[32];
    int nlambda;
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
    if (k == TOM_TYK_FUNC) {
        size_t n = tom_type_nparams(t);
        TomType buf[16];
        if (n > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < n; i++) buf[i] = subst(c, tom_type_arg(t, (int)i), args, nargs);
        return tom_type_func(buf, n, subst(c, tom_type_func_ret(t), args, nargs));
    }
    if (k == TOM_TYK_USER) {
        size_t n = tom_type_nargs(t);
        TomType buf[16];
        if (n > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < n; i++) buf[i] = subst(c, tom_type_arg(t, (int)i), args, nargs);
        size_t len = 0;
        const char *nm = tom_type_user_name(t, &len);
        size_t mlen = 0;
        const char *mod = tom_type_user_module(t, &mlen);
        return tom_type_user_mod(mod, mlen, nm, len, buf, n);
    }
    return t;
}

/* Types de l'unité propriétaire d'une déclaration (les types des nœuds
 * d'une autre unité vivent dans ses propres TomTypes). */
static const TomTypes *types_for(Checker *c, const TomModule *m) {
    if (!m || m == c->module) return c->ty;
    return m->types;
}

/* Unité importée sous un alias dans l'unité « in » (ou NULL). */
static const TomModule *alias_module_in(const TomModule *in, const char *name, uint32_t len) {
    if (!in) return NULL;
    const TomNodeList *items = &in->ast.root->list;
    size_t k = 0;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *imp = items->items[i];
        if (imp->kind != TOM_N_IMPORT) continue;
        const TomModule *target = k < in->nimports ? in->imports[k] : NULL;
        k++;
        if (!target) continue;
        const char *alias = imp->name;
        uint32_t alen = imp->name_len;
        for (uint32_t j = 0; j < imp->name_len; j++)
            if (imp->name[j] == '.') {
                alias = imp->name + j + 1;
                alen = imp->name_len - j - 1;
            }
        if (alen == len && memcmp(alias, name, len) == 0) return target;
    }
    return NULL;
}

/* Déclaration de type utilisateur d'un type USER (NULL si inconnue). */
static const TomTypeInfo *user_decl_of(Checker *c, TomType t) {
    size_t len = 0;
    const char *nm = tom_type_user_name(t, &len);
    if (!nm) return NULL;
    size_t mlen = 0;
    const char *mod = tom_type_user_module(t, &mlen);
    if (mod) return tom_type_decl_of_mod(c->prog, mod, (uint32_t)mlen, nm, (uint32_t)len);
    return tom_type_decl_of(c->res, nm, (uint32_t)len);
}


/* 1.3 (OD-097) : classification FFI des types utilisateur. */
static bool type_is_opaque(Checker *c, TomType t) {
    if (tom_type_kind(t) != TOM_TYK_USER) return false;
    const TomTypeInfo *info = user_decl_of(c, t);
    return info && info->is_opaque;
}

static bool type_is_extern_struct(Checker *c, TomType t) {
    if (tom_type_kind(t) != TOM_TYK_USER) return false;
    const TomTypeInfo *info = user_decl_of(c, t);
    return info && info->is_extern_struct;
}

/* Option[opaque] : seule forme d'Option admise en signature FFI. */
static bool type_is_option_opaque(Checker *c, TomType t) {
    return tom_type_kind(t) == TOM_TYK_OPTION && type_is_opaque(c, tom_type_arg(t, 0));
}

/* 1.3 niveau C (FFI-G-01) : type admis comme paramètre (is_ret faux)
 * ou retour (is_ret vrai) d'un callback — scalaires, Byte, types
 * opaques ; Unit admis en retour seulement (le pointeur C est alors
 * « void (*)(…) »). */
static bool ffi_cb_type_ok(Checker *c, TomType t, bool is_ret) {
    if (t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT || t == TOM_TY_BOOL ||
        t == TOM_TY_BYTE || t == TOM_TY_ERROR)
        return true;
    if (is_ret && t == TOM_TY_UNIT) return true;
    return type_is_opaque(c, t);
}

/* 1.3 niveau C (FFI-G-01, FFI-C-02) : statut d'un type de paramètre
 * dans une signature « extern » / « export ». */
enum {
    FFI_P_BAD = 0,    /* type non admis dans la signature */
    FFI_P_OK = 1,     /* type admis */
    FFI_P_CB_BAD = 2  /* callback « fn(…) » dont un type interne est non admis */
};

static int ffi_param_status(Checker *c, TomType t) {
    if (t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT || t == TOM_TY_BOOL ||
        t == TOM_TY_BYTE || t == TOM_TY_CSTRING || t == TOM_TY_STRING ||
        t == TOM_TY_ERROR || type_is_opaque(c, t) || type_is_extern_struct(c, t) ||
        type_is_option_opaque(c, t))
        return FFI_P_OK;
    if (tom_type_kind(t) == TOM_TYK_ARRAY) {
        TomType el = tom_type_arg(t, 0);
        return el == TOM_TY_INT || el == TOM_TY_UINT || el == TOM_TY_FLOAT ||
                       el == TOM_TY_BOOL || el == TOM_TY_BYTE
                   ? FFI_P_OK
                   : FFI_P_BAD;
    }
    if (tom_type_kind(t) == TOM_TYK_FUNC) {
        /* Callback (FFI-G-01) : chaque type de la signature du
         * callback doit être échangeable ; sinon TOM-TYPE-030. */
        size_t np = tom_type_nparams(t);
        for (size_t i = 0; i < np; i++)
            if (!ffi_cb_type_ok(c, tom_type_arg(t, (int)i), false)) return FFI_P_CB_BAD;
        if (!ffi_cb_type_ok(c, tom_type_func_ret(t), true)) return FFI_P_CB_BAD;
        return FFI_P_OK;
    }
    return FFI_P_BAD;
}

/* 1.3 niveau C (FFI-G-06, FFI-G-07) : conformité d'une signature
 * « export def » — mêmes ensembles que « extern def » (FFI-C-01,
 * FFI-D-06), mais tout refus de type relève de TOM-TYPE-034 (qui
 * prime sur TOM-TYPE-023 et TOM-TYPE-030 pour les exports), sauf un
 * mode incompatible, qui reste TOM-TYPE-031 (matrice FFI-F-08).
 * L'export n'est admis que dans le module principal du programme
 * (FFI-G-07) ; « main » ne peut pas être exporté (FFI-G-12). */
static void check_export_sig(Checker *c, const TomNode *d) {
    if (c->prog && c->module != c->prog->entry)
        err(c, "TOM-TYPE-034", d->span,
            "déplacer la déclaration dans le fichier d'entrée du programme "
            "(module principal), ou retirer « export »",
            "« export def » « %.*s » hors du module principal du programme",
            (int)d->name_len, d->name);
    if (d->name_len == 4 && memcmp(d->name, "main", 4) == 0)
        err(c, "TOM-TYPE-034", d->span,
            "« main » est le point d'entrée du programme, pas un export : "
            "retirer « export »",
            "« export def main » non admis (spec/ffi.md FFI-G-12)");
    for (size_t j = 0; j < d->list.count; j++) {
        const TomNode *prm = d->list.items[j];
        TomType t = c->ty->node_type[prm->id];
        int st = ffi_param_status(c, t);
        if (st != FFI_P_OK) {
            err(c, "TOM-TYPE-034", prm->a->span,
                "utiliser un type de l'ensemble admis 1.3 (spec/ffi.md "
                "§3.1) : scalaires, Byte, CString, String et Array[T] en "
                "paramètre, types opaques, « extern struct », Option[opaque], "
                "callback « fn(…) » aux types échangeables",
                "type %s non admis dans une signature « export »",
                tom_type_name(t));
            continue;
        }
        if (prm->ffi_mode != TOM_FFI_BORROW) {
            bool mok;
            bool is_scalar = t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT ||
                             t == TOM_TY_BOOL || t == TOM_TY_BYTE;
            switch (prm->ffi_mode) {
            case TOM_FFI_MUT:
                mok = tom_type_kind(t) == TOM_TYK_ARRAY || t == TOM_TY_STRING ||
                      type_is_extern_struct(c, t);
                break;
            case TOM_FFI_OWNED:
                mok = type_is_opaque(c, t) || type_is_extern_struct(c, t);
                break;
            case TOM_FFI_OUT:
                mok = is_scalar || type_is_opaque(c, t) || type_is_option_opaque(c, t) ||
                      type_is_extern_struct(c, t);
                break;
            default:
                mok = true;
                break;
            }
            if (!mok)
                err(c, "TOM-TYPE-031", prm->a->span,
                    "choisir un mode admis pour ce type par la matrice de "
                    "spec/ffi.md §6.5, ou retirer le mode (emprunt en "
                    "lecture par défaut)",
                    "mode « %s » incompatible avec le type %s d'un "
                    "paramètre « export »",
                    tom_ffi_mode_name(prm->ffi_mode), tom_type_name(t));
        }
    }
    if (d->a) {
        TomType t = c->ty->fn_ret[d->id];
        bool ok = t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT ||
                  t == TOM_TY_BOOL || t == TOM_TY_BYTE || t == TOM_TY_UNIT ||
                  t == TOM_TY_CSTRING || t == TOM_TY_ERROR || type_is_opaque(c, t) ||
                  type_is_option_opaque(c, t);
        if (!ok)
            err(c, "TOM-TYPE-034", d->a->span,
                "utiliser un type de l'ensemble admis 1.3 (spec/ffi.md "
                "§3.1) : scalaires, Byte, Unit, CString, types opaques, "
                "Option[opaque] ; ni Array, ni String, ni « extern struct » "
                "par valeur en retour",
                "type %s non admis dans une signature « export »",
                tom_type_name(t));
    }
}

/* Type d'une annotation ; TOM_TY_ERROR (avec diagnostic) si refusée. */
static TomType annotation(Checker *c, const TomNode *t) {
    /* 0.5 : type fonction « fn(P…) -> R » (OD-071). */
    if (t->name_len == 2 && memcmp(t->name, "fn", 2) == 0) {
        TomType params[16];
        if (t->list.count > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < t->list.count; i++) {
            params[i] = annotation(c, t->list.items[i]);
            if (params[i] == TOM_TY_ERROR) return TOM_TY_ERROR;
        }
        TomType ret = annotation(c, t->a);
        if (ret == TOM_TY_ERROR) return TOM_TY_ERROR;
        return tom_type_func(params, t->list.count, ret);
    }
    /* 0.5 : « Self » (OD-072) — type du contexte (trait ou impl). */
    if (t->name_len == 4 && memcmp(t->name, "Self", 4) == 0) {
        if (t->list.count) {
            err(c, "TOM-TYPE-006", t->span, NULL, "« Self » ne prend pas d'argument de type");
            return TOM_TY_ERROR;
        }
        return c->self_ty;
    }
    /* 0.5 : type qualifié « alias.Type » (OD-070). */
    if (t->mod) {
        const TomModule *m = alias_module_in(c->module, t->mod, t->mod_len);
        const TomTypeInfo *info = m ? tom_type_decl_of(&m->res, t->name, t->name_len) : NULL;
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
        return tom_type_user_mod(m->name, m->name_len, t->name, t->name_len, args,
                                 t->list.count);
    }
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
        return tom_type_user_mod(c->module ? c->module->name : NULL,
                                 c->module ? c->module->name_len : 0, t->name, t->name_len,
                                 args, t->list.count);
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

/* ------------------------------------------------------------------ */
/* ZÊTA : composition et typage structurel des chaînes                 */
/* (spec/zeta.md §3 à §6). Le type d'une chaîne se calcule à partir   */
/* des seules signatures : aucun corps n'est revérifié ici. Les       */
/* types des sous-expressions sont rangés dans les TomTypes de        */
/* l'unité propriétaire, dont le backend se sert pour l'abaissement.  */

/* Résolution d'une unité : l'unité courante du Checker si m est NULL
 * ou égale à c->module, sinon l'unité désignée. */
static const TomResolution *zeta_res_of(Checker *c, const TomModule *m) {
    if (!m || m == c->module) return c->res;
    return &m->res;
}

typedef struct {
    const TomModule *mod;
    const TomNode *decl;
} ZetaVisit;

/* Composition de deux types Zeta (spec/zeta.md §4 et §6). « quiet » :
 * aucun diagnostic — le calcul sert une unité étrangère, dont les
 * erreurs sont rapportées par son propre passage. */
static TomType compose_types(Checker *c, const TomNode *e, TomType l, TomType r,
                             bool is_q, bool quiet) {
    if (tom_type_kind(l) != TOM_TYK_ZETA || tom_type_kind(r) != TOM_TYK_ZETA) {
        if (!quiet)
            err(c, "TOM-TYPE-025", e->span,
                "composer des références « zeta nom » ou des chaînes déclarées",
                "les opérandes de « %s » doivent être des zêtas : trouvé %s et %s",
                is_q ? ">>?" : ">>", tom_type_name(l), tom_type_name(r));
        return TOM_TY_ERROR;
    }
    TomType in = tom_type_arg(l, 0), out_l = tom_type_arg(l, 1);
    TomType in_r = tom_type_arg(r, 0), out_r = tom_type_arg(r, 1);
    TomType out;
    if (is_q) {
        TomTypeKind k = tom_type_kind(out_l);
        if (k != TOM_TYK_OPTION && k != TOM_TYK_RESULT) {
            if (!quiet)
                err(c, "TOM-TYPE-025", e->span,
                    "« >>? » propage None ou Err : la sortie de l'étape de gauche "
                    "doit être un Option ou un Result",
                    "« >>? » impossible : la sortie de l'étape de gauche est %s, "
                    "ni Option ni Result",
                    tom_type_name(out_l));
            return TOM_TY_ERROR;
        }
        if (tom_type_arg(out_l, 0) != in_r) {
            if (!quiet)
                err(c, "TOM-TYPE-025", e->span,
                    "l'entrée de l'étape de droite doit être le type porté par "
                    "l'Option ou le Result de gauche",
                    "« >>? » incompatible : l'étape de gauche produit %s, celle de "
                    "droite attend %s en entrée",
                    tom_type_name(out_l), tom_type_name(in_r));
            return TOM_TY_ERROR;
        }
        /* Règle du flat_map (DR-13, spec/zeta.md §4.2) : si la sortie
         * de droite est déjà dans la même monade (même famille, même
         * erreur pour Result), elle est le résultat tel quel ; sinon
         * elle est enveloppée une fois. */
        if (tom_type_kind(out_r) == k &&
            (k == TOM_TYK_OPTION || tom_type_arg(out_r, 1) == tom_type_arg(out_l, 1)))
            out = out_r;
        else
            out = k == TOM_TYK_OPTION ? tom_type_option(out_r)
                                      : tom_type_result(out_r, tom_type_arg(out_l, 1));
    } else {
        if (out_l != in_r) {
            if (!quiet)
                err(c, "TOM-TYPE-025", e->span,
                    "aucune conversion implicite : aligner les types, ou insérer "
                    "une zêta de conversion explicite",
                    "composition incompatible : l'étape de gauche produit %s, "
                    "celle de droite attend %s en entrée",
                    tom_type_name(out_l), tom_type_name(in_r));
            return TOM_TY_ERROR;
        }
        out = out_r;
    }
    bool conflict = false;
    const char *cn = NULL;
    uint32_t cl = 0;
    TomCtxId ctx = tom_ctx_union(tom_type_zeta_ctx(l), tom_type_zeta_ctx(r), &conflict,
                                 &cn, &cl);
    if (conflict) {
        if (!quiet)
            err(c, "TOM-TYPE-026", e->span,
                "donner le même type à la ressource dans toutes les étapes, ou "
                "renommer l'une des deux ressources",
                "conflit de contexte : la ressource « %.*s » est déclarée avec des "
                "types différents par les deux étapes",
                (int)cl, cn);
        return TOM_TY_ERROR;
    }
    return tom_type_zeta(in, out, ctx,
                         tom_type_zeta_effects(l) | tom_type_zeta_effects(r));
}

static TomType chain_decl_type(Checker *c, const TomModule *m, const TomNode *decl,
                               ZetaVisit *vis, size_t nvis, bool quiet);

/* Type d'une expression de chaîne dans l'unité m, calculé
 * structurellement. Voir chain_decl_type pour la mémoïsation. */
static TomType zeta_expr_type(Checker *c, const TomModule *m, const TomNode *e,
                              ZetaVisit *vis, size_t nvis, bool quiet) {
    TomTypes *mt = (TomTypes *)types_for(c, m);
    TomType t = TOM_TY_ERROR;
    switch (e->kind) {
    case TOM_N_ZETA_REF: {
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(zeta_res_of(c, m), e, &fm);
        if (s && s->kind == TOM_SYM_ZETA) t = types_for(c, fm)->zeta_type[s->decl->id];
        break;
    }
    case TOM_N_IDENT: {
        const TomSymbol *s = tom_symbol_of(zeta_res_of(c, m), e);
        if (s && s->kind == TOM_SYM_CHAIN) {
            t = chain_decl_type(c, m, s->decl, vis, nvis, quiet);
        } else if (s && s->kind == TOM_SYM_ZETA) {
            if (!quiet)
                err(c, "TOM-TYPE-028", e->span,
                    "référencer la zêta par « zeta <nom> »",
                    "la zêta « %.*s » ne se référence pas par son nom seul",
                    (int)s->name_len, s->name);
        } else if (!quiet) {
            err(c, "TOM-TYPE-028", e->span, NULL,
                "le membre droit d'une « chain » doit être une composition de zêtas");
        }
        break;
    }
    case TOM_N_MEMBER: {
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(zeta_res_of(c, m), e, &fm);
        if (s && s->kind == TOM_SYM_CHAIN)
            t = chain_decl_type(c, fm, s->decl, vis, nvis, quiet || fm != m);
        else if (!quiet)
            err(c, "TOM-TYPE-028", e->span, NULL,
                "le membre droit d'une « chain » doit être une composition de zêtas");
        break;
    }
    case TOM_N_BINARY:
        if (e->op == TOM_TK_CHAIN || e->op == TOM_TK_CHAINQ) {
            TomType l = zeta_expr_type(c, m, e->a, vis, nvis, quiet);
            TomType r = zeta_expr_type(c, m, e->b, vis, nvis, quiet);
            if (l != TOM_TY_ERROR && r != TOM_TY_ERROR)
                t = compose_types(c, e, l, r, e->op == TOM_TK_CHAINQ, quiet);
        } else if (!quiet) {
            err(c, "TOM-TYPE-028", e->span, NULL,
                "le membre droit d'une « chain » doit être une composition de zêtas");
        }
        break;
    default:
        if (!quiet)
            err(c, "TOM-TYPE-028", e->span, NULL,
                "le membre droit d'une « chain » doit être une composition de zêtas");
        break;
    }
    mt->node_type[e->id] = t;
    return t;
}

/* Type d'une déclaration « chain », mémoïsé dans les TomTypes de son
 * unité (zeta_type / zeta_done). Les cycles sont TOM-TYPE-025. Un
 * calcul pour une unité étrangère est toujours silencieux : ses
 * erreurs appartiennent à son propre passage. */
static TomType chain_decl_type(Checker *c, const TomModule *m, const TomNode *decl,
                               ZetaVisit *vis, size_t nvis, bool quiet) {
    TomTypes *mt = (TomTypes *)types_for(c, m);
    if (mt->zeta_done[decl->id]) return mt->zeta_type[decl->id];
    for (size_t i = 0; i < nvis; i++)
        if (vis[i].mod == m && vis[i].decl == decl) {
            if (!quiet)
                err(c, "TOM-TYPE-025", decl->span,
                    "rompre le cycle : une chaîne ne peut pas se contenir elle-même",
                    "déclaration de chaîne cyclique : « chain %.*s » se référence "
                    "elle-même",
                    (int)decl->name_len, decl->name);
            return TOM_TY_ERROR;
        }
    if (nvis >= 32) return TOM_TY_ERROR; /* profondeur bornée, sans diagnostic */
    vis[nvis].mod = m;
    vis[nvis].decl = decl;
    TomType t = zeta_expr_type(c, m, decl->a, vis, nvis + 1, quiet);
    mt->zeta_type[decl->id] = t;
    mt->zeta_done[decl->id] = true;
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

/* Informations d'une déclaration de type, par son nœud (toutes unités). */
static const TomTypeInfo *decl_info(Checker *c, const TomNode *decl) {
    for (size_t i = 0; i < c->res->ntypes; i++)
        if (c->res->types[i].decl == decl) return &c->res->types[i];
    if (c->prog) {
        for (size_t u = 0; u < c->prog->nmodules; u++) {
            const TomResolution *r = &c->prog->modules[u]->res;
            for (size_t i = 0; i < r->ntypes; i++)
                if (r->types[i].decl == decl) return &r->types[i];
        }
    }
    return NULL;
}

/* Type utilisateur d'une déclaration, avec son module. */
static TomType user_type_of_decl(Checker *c, const TomNode *decl, const TomType *args,
                                 size_t nargs) {
    const TomTypeInfo *info = decl_info(c, decl);
    const TomModule *m = info ? info->module : NULL;
    return tom_type_user_mod(m ? m->name : NULL, m ? m->name_len : 0, decl->name,
                             decl->name_len, args, nargs);
}

/* Types des charges d'un constructeur utilisateur, après substitution des
 * arguments de type de la déclaration. charges[i] : type de la i-ième
 * charge (variant) ou du i-ième champ (struct). */
static size_t user_ctor_charges(Checker *c, const TomSymbol *s, const TomType *targs,
                                size_t ntargs, TomType *charges, size_t cap) {
    const TomNode *d = s->type_decl;
    const TomTypeInfo *info = decl_info(c, d);
    const TomTypes *dt = types_for(c, info ? info->module : NULL);
    size_t n = 0;
    if (d->is_enum) {
        const TomNode *v = d->list.items[s->ctor_index];
        n = v->list.count;
        for (size_t i = 0; i < n && i < cap; i++)
            charges[i] = subst(c, dt->node_type[v->list.items[i]->id], targs, ntargs);
    } else {
        n = d->list.count;
        for (size_t i = 0; i < n && i < cap; i++)
            charges[i] = subst(c, dt->node_type[d->list.items[i]->a->id], targs, ntargs);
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
    TomType result = user_type_of_decl(c, d, targs, ntargs);
    /* 1.3 (FFI-E-11) : « Nom() » sur un « extern struct » construit la
     * boîte zéro — dérogation à la construction positionnelle complète
     * des struct ordinaires, propre aux extern struct. */
    if (d->is_extern_struct && e->list.count == 0) return set(c, e, result);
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
        if (got != charges[i]) {
            if (tom_type_kind(got) == TOM_TYK_ZETA)
                /* ZÊTA (spec/zeta.md §3) : pas de valeur Zeta pour
                 * un champ, comme en paramètre. */
                err(c, "TOM-TYPE-028", arg->span,
                    "composer la valeur dans le corps, puis exécuter la "
                    "chaîne par « run »",
                    "valeur de type %s fournie pour un champ", tom_type_name(got));
            else
                mismatch(c, arg->span, charges[i], got);
        }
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
    if (ntp == 0) return set(c, e, user_type_of_decl(c, d, NULL, 0));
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


/* ------------------------------------------------------------------ */
/* 0.5 : traits, unification, appels de valeurs fonctions (OD-071/072) */

/* Type sentinelle de « Self » dans les signatures de traits. */
static TomType self_sentinel(void) { return tom_type_param(0xFFFFFFFEu, "Self", 4); }

/* Substitution de la sentinelle Self par le type cible (validation des
 * impls) ; les autres paramètres de type sont inchangés. */
static TomType subst_self(Checker *c, TomType t, TomType target) {
    TomTypeKind k = tom_type_kind(t);
    if (k == TOM_TYK_TYPE_PARAM)
        return tom_type_param_index(t) == 0xFFFFFFFEu ? target : t;
    if (k == TOM_TYK_OPTION) return tom_type_option(subst_self(c, tom_type_arg(t, 0), target));
    if (k == TOM_TYK_RESULT)
        return tom_type_result(subst_self(c, tom_type_arg(t, 0), target),
                               subst_self(c, tom_type_arg(t, 1), target));
    if (k == TOM_TYK_ARRAY) return tom_type_array(subst_self(c, tom_type_arg(t, 0), target));
    if (k == TOM_TYK_FUNC) {
        size_t n = tom_type_nparams(t);
        TomType buf[16];
        if (n > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < n; i++) buf[i] = subst_self(c, tom_type_arg(t, (int)i), target);
        return tom_type_func(buf, n, subst_self(c, tom_type_func_ret(t), target));
    }
    if (k == TOM_TYK_USER) {
        size_t n = tom_type_nargs(t);
        TomType buf[16];
        if (n > 16) return TOM_TY_ERROR;
        for (size_t i = 0; i < n; i++) buf[i] = subst_self(c, tom_type_arg(t, (int)i), target);
        size_t len = 0;
        const char *nm = tom_type_user_name(t, &len);
        size_t mlen = 0;
        const char *mod = tom_type_user_module(t, &mlen);
        return tom_type_user_mod(mod, mlen, nm, len, buf, n);
    }
    return t;
}

/* Unification d'un type cible d'impl (motif, avec les paramètres de
 * type de l'impl) avec un type concret : lie bind[i] pour chaque
 * paramètre rencontré. false si les formes ne correspondent pas. */
static bool unify(Checker *c, TomType pattern, TomType concrete, TomType *bind, bool *bound,
                  size_t nbind) {
    TomTypeKind pk = tom_type_kind(pattern);
    if (pk == TOM_TYK_TYPE_PARAM) {
        uint32_t i = tom_type_param_index(pattern);
        if (i >= nbind) return false;
        if (bound[i] && bind[i] != concrete) return false;
        bind[i] = concrete;
        bound[i] = true;
        return true;
    }
    if (tom_type_kind(concrete) == TOM_TYK_TYPE_PARAM) return false;
    if (pk != tom_type_kind(concrete)) return false;
    switch (pk) {
    case TOM_TYK_BASE: return pattern == concrete;
    case TOM_TYK_OPTION:
    case TOM_TYK_ARRAY:
        return unify(c, tom_type_arg(pattern, 0), tom_type_arg(concrete, 0), bind, bound, nbind);
    case TOM_TYK_RESULT:
        return unify(c, tom_type_arg(pattern, 0), tom_type_arg(concrete, 0), bind, bound,
                     nbind) &&
               unify(c, tom_type_arg(pattern, 1), tom_type_arg(concrete, 1), bind, bound, nbind);
    case TOM_TYK_FUNC: {
        if (tom_type_nparams(pattern) != tom_type_nparams(concrete)) return false;
        for (size_t i = 0; i < tom_type_nparams(pattern); i++)
            if (!unify(c, tom_type_arg(pattern, (int)i), tom_type_arg(concrete, (int)i), bind,
                       bound, nbind))
                return false;
        return unify(c, tom_type_func_ret(pattern), tom_type_func_ret(concrete), bind, bound,
                     nbind);
    }
    case TOM_TYK_USER: {
        const TomTypeInfo *pi = user_decl_of(c, pattern);
        const TomTypeInfo *ci = user_decl_of(c, concrete);
        if (!pi || !ci || pi->decl != ci->decl) return false;
        if (tom_type_nargs(pattern) != tom_type_nargs(concrete)) return false;
        for (size_t i = 0; i < tom_type_nargs(pattern); i++)
            if (!unify(c, tom_type_arg(pattern, (int)i), tom_type_arg(concrete, (int)i), bind,
                       bound, nbind))
                return false;
        return true;
    }
    default: return pattern == concrete;
    }
}

/* Trait désigné par la borne d'un paramètre de type, résolu dans le
 * contexte de l'unité « ctx » (celle de la déclaration générique). */
static const TomNode *trait_of_bound(const TomModule *ctx, const TomNode *tp,
                                     const TomModule **tmod_out) {
    *tmod_out = NULL;
    if (!tp->name2) return NULL;
    const TomModule *m = ctx;
    if (tp->mod) m = alias_module_in(ctx, tp->mod, tp->mod_len);
    if (!m) return NULL;
    *tmod_out = m;
    for (size_t i = 0; i < m->res.ntraits; i++)
        if (m->res.traits[i].name_len == tp->name2_len &&
            memcmp(m->res.traits[i].name, tp->name2, tp->name2_len) == 0)
            return m->res.traits[i].decl;
    return NULL;
}

/* Une implémentation du couple (trait, type concret) existe-t-elle dans
 * le programme ? (vérification des bornes à la spécialisation) */
static bool impl_exists_for(Checker *c, const TomNode *trait, TomType concrete) {
    size_t n = c->prog ? c->prog->nimpls : c->res->nimpls;
    for (size_t i = 0; i < n; i++) {
        const TomImplReg *reg = c->prog ? &c->prog->impls[i] : &c->res->impls[i];
        if (!reg->trait || reg->trait != trait) continue;
        const TomTypes *rt = reg->mod ? reg->mod->types : c->ty;
        if (!rt) continue;
        TomType pattern = rt->impl_target[reg->impl->id];
        if (pattern == TOM_TY_ERROR) continue;
        TomType bind[16];
        bool bound[16] = {false};
        if (unify(c, pattern, concrete, bind, bound, 16)) return true;
    }
    return false;
}

/* Vérifie les bornes [T: Trait] d'un appel générique : pour chaque
 * paramètre borné, une implémentation doit exister pour le type
 * concret (ou, si le type reste un paramètre abstrait, la borne doit
 * être la même que celle du paramètre correspondant du contexte). */
static void check_bounds(Checker *c, const TomNode *e, const TomNode *fndecl,
                         const TomModule *fnmod, const TomType *targs) {
    for (size_t i = 0; i < fndecl->list3.count; i++) {
        const TomNode *tp = fndecl->list3.items[i];
        if (!tp->name2) continue;
        const TomModule *tmod = NULL;
        const TomNode *trait = trait_of_bound(fnmod, tp, &tmod);
        if (!trait) continue; /* déjà signalé par le resolver */
        TomType concrete = targs[i];
        if (tom_type_kind(concrete) == TOM_TYK_TYPE_PARAM) {
            uint32_t idx = tom_type_param_index(concrete);
            bool ok = false;
            if (c->tparams && idx < c->tparams->count) {
                const TomModule *m2 = NULL;
                const TomNode *t2 = trait_of_bound(c->module, c->tparams->items[idx], &m2);
                ok = t2 == trait;
            }
            if (!ok)
                err(c, "TOM-TYPE-019", e->span, NULL,
                    "borne de trait non satisfaite : %s n'a pas la borne « %.*s »",
                    tom_type_name(concrete), (int)tp->name2_len, tp->name2);
            continue;
        }
        if (!impl_exists_for(c, trait, concrete))
            err(c, "TOM-TYPE-019", e->span, NULL,
                "borne de trait non satisfaite : aucune implémentation de « %.*s » pour %s",
                (int)tp->name2_len, tp->name2, tom_type_name(concrete));
    }
}

/* Appel d'une fonction nommée (prélude ou utilisateur, propre ou
 * étrangère) : logique historique, généralisée à l'unité du symbole. */
static TomType named_call(Checker *c, const TomNode *e, const TomSymbol *s,
                          const TomModule *smod, TomType expected) {
    (void)expected;
    const TomNode *callee = e->a;
    int np;
    TomType params[64];
    TomType ret;
    const char *fname;
    char sig[64];
    bool callee_pure = true;
    if (s->kind == TOM_SYM_CTOR) return ctor_call(c, e, s->ctor, expected);
    if (s->kind == TOM_SYM_USER_CTOR) return user_ctor_call(c, e, s, expected);
    if (s->kind == TOM_SYM_ZETA || s->kind == TOM_SYM_CHAIN) {
        /* ZÊTA (spec/zeta.md §3 et §5) : pas d'appel direct. */
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-028", callee->span,
            "exécuter par la forme « run(...) » : run(chaine, entrée, ...)",
            "%s « %.*s » ne s'appelle pas directement",
            s->kind == TOM_SYM_ZETA ? "la zêta" : "la chaîne", (int)s->name_len,
            s->name);
        return set(c, e, TOM_TY_ERROR);
    }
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
        /* 0.6 (OD-076) : la substitution reçoit tous les arguments de
         * type (jusqu'à 3 pour map_error_result) ; subst couvre les
         * types fn(...) paramétrés par des paramètres de type. */
        for (int i = 0; i < np; i++)
            params[i] = b->ntype_params > 0 ? subst(c, b->params[i], targs,
                                                    (size_t)b->ntype_params)
                                            : b->params[i];
        ret = b->ntype_params > 0 ? subst(c, b->ret, targs, (size_t)b->ntype_params) : b->ret;
        fname = b->name;
        callee_pure = b->pure;
    } else if (s->kind == TOM_SYM_FUNC) {
        const TomNode *f = s->decl;
        const TomTypes *ft = types_for(c, smod);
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
            TomType raw = ft->node_type[f->list.items[i]->id];
            params[i] = ntp > 0 ? subst(c, raw, targs, ntp) : raw;
        }
        ret = ntp > 0 ? subst(c, ft->fn_ret[f->id], targs, ntp) : ft->fn_ret[f->id];
        snprintf(sig, sizeof sig, "%.*s", (int)s->name_len, s->name);
        fname = sig;
        callee_pure = f->is_pure;
        if (ntp > 0 && generic_ok) check_bounds(c, e, f, smod, targs);
    } else {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-006", callee->span, "seules les fonctions peuvent être appelées",
            "« %.*s » n'est pas une fonction", (int)s->name_len, s->name);
        return set(c, e, TOM_TY_ERROR);
    }
    /* 0.6 (OD-079) : confinement des appels extern — même module
     * déclarant, et bloc « unsafe: » englobant (TOM-TYPE-021). Un
     * extern déclaré dans un module importé n'est donc jamais
     * appelable depuis un autre module, même non sûr : la frontière
     * s'applique dans le module qui déclare l'extern. La pureté
     * (TOM-TYPE-013) est contrôlée juste après, indépendamment. */
    if (s->kind == TOM_SYM_FUNC && s->decl->kind == TOM_N_EXTERN) {
        if (smod != c->module)
            err(c, "TOM-TYPE-021", callee->span,
                "déclarer l'extern dans ce module et l'appeler dans un bloc « unsafe: »",
                "appel de la fonction « extern » « %.*s » déclarée dans un autre module : "
                "les appels externes sont confinés au module déclarant",
                (int)s->name_len, s->name);
        else if (c->unsafe_depth == 0)
            err(c, "TOM-TYPE-021", callee->span,
                "placer l'appel dans un bloc « unsafe: » du même module, lui-même "
                "déclaré « unsafe module »",
                "appel de la fonction « extern » « %.*s » hors d'un bloc « unsafe: »",
                (int)s->name_len, s->name);
    }
    /* 1.3 (FFI-E-17) : les fonctions FFI du prélude suivent le même
     * confinement que les appels « extern » (TOM-TYPE-021). */
    if (s->kind == TOM_SYM_BUILTIN &&
        (s->builtin == TOM_B_CSTR_TO_STRING || s->builtin == TOM_B_STR_AS_CSTR) &&
        c->unsafe_depth == 0)
        err(c, "TOM-TYPE-021", callee->span,
            "placer l'appel dans un bloc « unsafe: » du même module, lui-même "
            "déclaré « unsafe module »",
            "appel de la fonction FFI « %s » hors d'un bloc « unsafe: »", fname);
    set(c, callee, TOM_TY_ERROR); /* le nom appelé n'a pas de type valeur */
    if (c->in_pure && !callee_pure && c->cur_fn)
        err(c, "TOM-TYPE-013", callee->span,
            "appeler une fonction pure, ou retirer « pure » de la déclaration",
            "la fonction pure « %.*s » appelle « %s », qui n'est pas pure",
            (int)c->cur_fn->name_len, c->cur_fn->name, fname);
    /* ZÊTA : un appel non pur dans un corps de zêta compte comme IO. */
    if (c->cur_zeta && !callee_pure) c->zeta_used |= TOM_EFF_IO;
    if ((int)e->list.count != np) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-005", e->span, NULL, "« %s » attend %d argument%s, %zu fourni%s", fname,
            np, np > 1 ? "s" : "", e->list.count, e->list.count > 1 ? "s" : "");
        return set(c, e, ret);
    }
    /* 1.3 niveau C (FFI-G-02) : l'argument d'un paramètre callback
     * d'un appel « extern » doit être le nom d'une « def » de niveau
     * fichier (non générique, non abstraite) de signature
     * correspondante, ou une lambda SANS capture — un pointeur de
     * fonction C ne porte pas d'environnement. Toute autre forme,
     * une lambda avec captures ou une signature incompatible :
     * TOM-TYPE-033 (qui prime sur le TOM-TYPE-001 ordinaire pour ces
     * arguments). */
    bool is_cb[64];
    bool cb_bad[64];
    for (int i = 0; i < 64; i++) is_cb[i] = cb_bad[i] = false;
    if (s->kind == TOM_SYM_FUNC && s->decl->kind == TOM_N_EXTERN) {
        for (int i = 0; i < np && i < 64; i++) {
            if (tom_type_kind(params[i]) != TOM_TYK_FUNC) continue;
            is_cb[i] = true;
            const TomNode *arg = e->list.items[i];
            const TomNode *prm = s->decl->list.items[i];
            if (arg->kind == TOM_N_LAMBDA) {
                if (c->res->captures[arg->id].count > 0) {
                    err(c, "TOM-TYPE-033", arg->span,
                        "retirer les captures (n'utiliser que les paramètres "
                        "de la lambda), ou passer le nom d'une « def » de "
                        "niveau fichier",
                        "lambda avec captures passée comme callback du "
                        "paramètre « %.*s » : un pointeur de fonction C ne "
                        "peut pas porter l'environnement d'une fermeture",
                        (int)prm->name_len, prm->name);
                    cb_bad[i] = true;
                }
            } else if (arg->kind == TOM_N_IDENT && arg->parens == 0) {
                const TomSymbol *as = tom_symbol_of(c->res, arg);
                if (!as || as->kind != TOM_SYM_FUNC || as->decl->kind != TOM_N_FUNC ||
                    as->decl->is_abstract || as->decl->list3.count > 0) {
                    err(c, "TOM-TYPE-033", arg->span,
                        "passer le nom d'une « def » de niveau fichier de "
                        "même signature, ou une lambda sans capture",
                        "argument du paramètre callback « %.*s » non "
                        "conforme : le nom d'une « def » de niveau fichier "
                        "est attendu",
                        (int)prm->name_len, prm->name);
                    cb_bad[i] = true;
                }
            } else {
                err(c, "TOM-TYPE-033", arg->span,
                    "passer le nom d'une « def » de niveau fichier de même "
                    "signature, ou une lambda sans capture",
                    "argument du paramètre callback « %.*s » non conforme : "
                    "le nom d'une « def » de niveau fichier ou une lambda "
                    "sans capture est attendu",
                    (int)prm->name_len, prm->name);
                cb_bad[i] = true;
            }
        }
    }
    for (int i = 0; i < np; i++) {
        const TomNode *arg = e->list.items[i];
        TomType t = expr(c, arg, params[i]);
        if (t != params[i]) {
            if (!is_cb[i] && tom_type_kind(t) == TOM_TYK_ZETA) {
                /* ZÊTA (spec/zeta.md §3) : pas de valeur Zeta en
                 * paramètre, fonction ordinaire ou builtin du
                 * prélude. La branche callback FFI (TOM-TYPE-033)
                 * prime, comme ci-dessous. */
                err(c, "TOM-TYPE-028", arg->span,
                    "composer la valeur dans le corps, puis exécuter la "
                    "chaîne par « run »",
                    "valeur de type %s passée en paramètre", tom_type_name(t));
            } else if (is_cb[i]) {
                if (!cb_bad[i])
                    err(c, "TOM-TYPE-033", arg->span,
                        "aligner la signature sur celle du paramètre "
                        "callback (types FFI de spec/ffi.md §7.1)",
                        "signature incompatible avec le callback attendu "
                        "pour le paramètre « %.*s » : attendu %s, trouvé %s",
                        (int)s->decl->list.items[i]->name_len,
                        s->decl->list.items[i]->name, tom_type_name(params[i]),
                        tom_type_name(t));
            } else {
                mismatch(c, arg->span, params[i], t);
            }
        }
    }
    /* 1.3 niveau B (FFI-F-07) : l'argument d'un paramètre « out »
     * d'un appel « extern » doit être le nom d'une variable locale
     * déclarée « let mut » — le code produit passe l'adresse de la
     * variable à C, qui y écrit la valeur. Toute autre forme
     * (littéral, expression, champ, élément de tableau, variable
     * immuable, paramètre) : TOM-TYPE-032. */
    if (s->kind == TOM_SYM_FUNC && s->decl->kind == TOM_N_EXTERN) {
        for (int i = 0; i < np; i++) {
            const TomNode *prm = s->decl->list.items[i];
            if (prm->ffi_mode != TOM_FFI_OUT) continue;
            const TomNode *arg = e->list.items[i];
            const TomSymbol *as =
                arg->kind == TOM_N_IDENT ? tom_symbol_of(c->res, arg) : NULL;
            if (!as || as->kind != TOM_SYM_LOCAL || !as->is_mut)
                err(c, "TOM-TYPE-032", arg->span,
                    "déclarer une variable locale « let mut nom: Type = … », "
                    "puis passer son seul nom en argument du paramètre « out »",
                    "argument du paramètre « out » « %.*s » non conforme : "
                    "le nom d'une variable locale « let mut » est attendu",
                    (int)prm->name_len, prm->name);
        }
    }
    return set(c, e, ret);
}

/* Appel d'une valeur de type fonction (paramètre ou variable).
 * pure_ok : l'appelé est une lambda littérale (OD-071). */
static TomType value_call(Checker *c, const TomNode *e, TomType ft, bool pure_ok) {
    const TomNode *callee = e->a;
    if (e->list3.count > 0) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-014", e->span, NULL,
            "une valeur fonction n'attend pas d'argument de type");
        return set(c, e, TOM_TY_ERROR);
    }
    if (c->in_pure && !pure_ok && c->cur_fn)
        err(c, "TOM-TYPE-013", callee->span,
            "la pureté d'une valeur fonction reçue est inconnue (OD-071)",
            "la fonction pure « %.*s » appelle une valeur fonction",
            (int)c->cur_fn->name_len, c->cur_fn->name);
    if (c->cur_zeta && !pure_ok) c->zeta_used |= TOM_EFF_IO;
    size_t np = tom_type_nparams(ft);
    if (e->list.count != np) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-TYPE-005", e->span, NULL, "la valeur fonction attend %zu argument%s, "
            "%zu fourni%s", np, np > 1 ? "s" : "", e->list.count, e->list.count > 1 ? "s" : "");
        return set(c, e, tom_type_func_ret(ft));
    }
    for (size_t i = 0; i < np; i++) {
        TomType want = tom_type_arg(ft, (int)i);
        TomType t = expr(c, e->list.items[i], want);
        if (t != want) mismatch(c, e->list.items[i]->span, want, t);
    }
    return set(c, e, tom_type_func_ret(ft));
}

/* Appel de méthode de trait : le nom n'est pas un symbole de l'unité.
 * Résolution par le type du premier argument (OD-072). */
static TomType method_call(Checker *c, const TomNode *e) {
    const TomNode *callee = e->a;
    set(c, callee, TOM_TY_ERROR);
    if (e->list.count == 0 || e->list3.count > 0) {
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        err(c, "TOM-NAME-001", callee->span, NULL, "nom inconnu « %.*s »",
            (int)callee->name_len, callee->name);
        return set(c, e, TOM_TY_ERROR);
    }
    TomType argt[64];
    size_t na = e->list.count < 64 ? e->list.count : 64;
    for (size_t i = 0; i < na; i++) argt[i] = expr(c, e->list.items[i], NONE);
    TomType t0 = argt[0];
    if (t0 == TOM_TY_ERROR) return set(c, e, TOM_TY_ERROR);
    /* Premier argument de type paramètre abstrait : la méthode vient de
     * la borne de trait de ce paramètre (appel générique borné). */
    if (tom_type_kind(t0) == TOM_TYK_TYPE_PARAM) {
        uint32_t idx = tom_type_param_index(t0);
        const TomNode *tp = NULL;
        if (c->tparams && idx < c->tparams->count) tp = c->tparams->items[idx];
        const TomModule *tmod = NULL;
        const TomNode *trait = tp ? trait_of_bound(c->module, tp, &tmod) : NULL;
        if (!trait && tp && !tp->mod && !c->module) {
            /* Mode une unité : les traits sont ceux de la résolution. */
            for (size_t i = 0; i < c->res->ntraits; i++)
                if (c->res->traits[i].name_len == tp->name2_len &&
                    memcmp(c->res->traits[i].name, tp->name2, tp->name2_len) == 0)
                    trait = c->res->traits[i].decl;
        }
        const TomNode *sig = NULL;
        if (trait) {
            for (size_t i = 0; i < trait->list.count; i++) {
                const TomNode *m = trait->list.items[i];
                if (m->name_len == callee->name_len &&
                    memcmp(m->name, callee->name, callee->name_len) == 0)
                    sig = m;
            }
        }
        if (!sig) {
            err(c, "TOM-TYPE-019", callee->span, NULL,
                "aucune borne de trait de %s ne fournit la méthode « %.*s »",
                tom_type_name(t0), (int)callee->name_len, callee->name);
            return set(c, e, TOM_TY_ERROR);
        }
        const TomTypes *tt = types_for(c, tmod);
        c->ty->call_impl[e->id] = sig;
        c->ty->call_impl_unit[e->id] = tmod;
        c->ty->call_trait[e->id] = trait;
        if (c->in_pure && !sig->is_pure && c->cur_fn)
            err(c, "TOM-TYPE-013", callee->span,
                "la signature du trait doit déclarer la méthode « pure »",
                "la fonction pure « %.*s » appelle la méthode « %.*s », qui n'est pas pure",
                (int)c->cur_fn->name_len, c->cur_fn->name, (int)callee->name_len, callee->name);
        if (c->cur_zeta && !sig->is_pure) c->zeta_used |= TOM_EFF_IO;
        if ((int)na != (int)sig->list.count) {
            err(c, "TOM-TYPE-005", e->span, NULL, "« %.*s » attend %zu argument%s, %zu fourni%s",
                (int)callee->name_len, callee->name, sig->list.count,
                sig->list.count > 1 ? "s" : "", na, na > 1 ? "s" : "");
            return set(c, e, TOM_TY_ERROR);
        }
        for (size_t i = 0; i < na; i++) {
            TomType want = subst_self(c, tt->node_type[sig->list.items[i]->id], t0);
            if (argt[i] != want) mismatch(c, e->list.items[i]->span, want, argt[i]);
        }
        return set(c, e, subst_self(c, tt->fn_ret[sig->id], t0));
    }
    /* Type concret : recherche des implémentations applicables. Si
     * aucun trait du programme ne déclare une méthode de ce nom, le
     * nom est simplement inconnu (TOM-NAME-001). */
    bool any_trait_method = false;
    if (c->prog) {
        for (size_t u = 0; u < c->prog->nmodules && !any_trait_method; u++) {
            const TomResolution *r = &c->prog->modules[u]->res;
            for (size_t i = 0; i < r->ntraits && !any_trait_method; i++)
                for (size_t j = 0; j < r->traits[i].decl->list.count; j++)
                    if (r->traits[i].decl->list.items[j]->name_len == callee->name_len &&
                        memcmp(r->traits[i].decl->list.items[j]->name, callee->name,
                               callee->name_len) == 0)
                        any_trait_method = true;
        }
    } else {
        for (size_t i = 0; i < c->res->ntraits && !any_trait_method; i++)
            for (size_t j = 0; j < c->res->traits[i].decl->list.count; j++)
                if (c->res->traits[i].decl->list.items[j]->name_len == callee->name_len &&
                    memcmp(c->res->traits[i].decl->list.items[j]->name, callee->name,
                           callee->name_len) == 0)
                    any_trait_method = true;
    }
    if (!any_trait_method) {
        err(c, "TOM-NAME-001", callee->span, NULL, "nom inconnu « %.*s »",
            (int)callee->name_len, callee->name);
        return set(c, e, TOM_TY_ERROR);
    }
    const TomImplReg *best = NULL;
    const TomNode *best_method = NULL;
    TomType best_bind[16];
    int ncand = 0;
    size_t n = c->prog ? c->prog->nimpls : c->res->nimpls;
    for (size_t i = 0; i < n; i++) {
        const TomImplReg *reg = c->prog ? &c->prog->impls[i] : &c->res->impls[i];
        if (!reg->trait) continue;
        const TomTypes *reg_types = reg->mod ? reg->mod->types : c->ty;
        if (!reg_types) continue;
        const TomNode *method = NULL;
        for (size_t j = 0; j < reg->impl->list.count; j++) {
            const TomNode *m = reg->impl->list.items[j];
            if (m->name_len == callee->name_len &&
                memcmp(m->name, callee->name, callee->name_len) == 0)
                method = m;
        }
        if (!method) continue;
        TomType pattern = reg_types->impl_target[reg->impl->id];
        if (pattern == TOM_TY_ERROR) continue;
        TomType bind[16];
        bool bound[16] = {false};
        if (!unify(c, pattern, t0, bind, bound, 16)) continue;
        ncand++;
        best = reg;
        best_method = method;
        for (size_t j = 0; j < 16; j++) best_bind[j] = bound[j] ? bind[j] : TOM_TY_ERROR;
    }
    if (ncand == 0) {
        err(c, "TOM-TYPE-019", callee->span, NULL,
            "aucune implémentation de trait ne fournit « %.*s » pour %s",
            (int)callee->name_len, callee->name, tom_type_name(t0));
        return set(c, e, TOM_TY_ERROR);
    }
    if (ncand > 1) {
        err(c, "TOM-TYPE-019", callee->span, NULL,
            "appel ambigu : plusieurs traits fournissent « %.*s » pour %s",
            (int)callee->name_len, callee->name, tom_type_name(t0));
        return set(c, e, TOM_TY_ERROR);
    }
    const TomTypes *mt = best->mod ? best->mod->types : c->ty;
    c->ty->call_impl[e->id] = best_method;
    c->ty->call_impl_unit[e->id] = best->mod;
    if (c->in_pure && !best_method->is_pure && c->cur_fn)
        err(c, "TOM-TYPE-013", callee->span,
            "appeler une méthode pure, ou retirer « pure » de la déclaration",
            "la fonction pure « %.*s » appelle la méthode « %.*s », qui n'est pas pure",
            (int)c->cur_fn->name_len, c->cur_fn->name, (int)callee->name_len, callee->name);
    if (c->cur_zeta && !best_method->is_pure) c->zeta_used |= TOM_EFF_IO;
    size_t np = best_method->list.count;
    if (na != np) {
        err(c, "TOM-TYPE-005", e->span, NULL, "« %.*s » attend %zu argument%s, %zu fourni%s",
            (int)callee->name_len, callee->name, np, np > 1 ? "s" : "", na, na > 1 ? "s" : "");
        return set(c, e, TOM_TY_ERROR);
    }
    size_t nimpl_params = best->impl->list3.count;
    for (size_t i = 0; i < na; i++) {
        TomType raw = mt->node_type[best_method->list.items[i]->id];
        TomType want = nimpl_params ? subst(c, raw, best_bind, nimpl_params) : raw;
        if (argt[i] != want) mismatch(c, e->list.items[i]->span, want, argt[i]);
    }
    TomType raw_ret = mt->fn_ret[best_method->id];
    return set(c, e, nimpl_params ? subst(c, raw_ret, best_bind, nimpl_params) : raw_ret);
}

/* ZÊTA : la forme d'exécution « run(chaine, entrée, nom = valeur…) »
 * (spec/zeta.md §5). Le contexte injecté doit couvrir exactement la
 * signature fusionnée de la chaîne ; les effets de l'exécution sont
 * comptés dans la zêta englobante, ou refusés dans un « pure def ». */
static TomType run_call(Checker *c, const TomNode *e) {
    set(c, e->a, TOM_TY_ERROR); /* le nom « run » n'a pas de type valeur */
    for (size_t i = 0; i < e->list.count; i++) {
        const TomNode *a = e->list.items[i];
        if (a->kind == TOM_N_INJECT) {
            TomType vt = expr(c, a->a, NONE);
            set(c, a, vt);
        } else {
            expr(c, a, NONE);
        }
    }
    if (e->list3.count > 0) {
        err(c, "TOM-TYPE-027", e->span, NULL, "« run » n'attend pas d'argument de type");
        return set(c, e, TOM_TY_ERROR);
    }
    if (e->list.count < 2 || e->list.items[0]->kind == TOM_N_INJECT ||
        e->list.items[1]->kind == TOM_N_INJECT) {
        err(c, "TOM-TYPE-027", e->span,
            "écrire run(chaine, entrée), puis un argument nommé par ressource "
            "de contexte",
            "« run » attend une chaîne puis une entrée : %zu argument(s) fourni(s)",
            e->list.count);
        return set(c, e, TOM_TY_ERROR);
    }
    TomType ct = c->ty->node_type[e->list.items[0]->id];
    if (ct == TOM_TY_ERROR) return set(c, e, TOM_TY_ERROR);
    if (tom_type_kind(ct) != TOM_TYK_ZETA) {
        err(c, "TOM-TYPE-027", e->list.items[0]->span,
            "le premier argument de « run » doit être une référence « zeta "
            "nom », une chaîne déclarée ou une composition",
            "« run » ne peut pas exécuter une valeur de type %s", tom_type_name(ct));
        return set(c, e, TOM_TY_ERROR);
    }
    TomType it = c->ty->node_type[e->list.items[1]->id];
    if (it != TOM_TY_ERROR && it != tom_type_arg(ct, 0))
        err(c, "TOM-TYPE-027", e->list.items[1]->span, NULL,
            "entrée de « run » incompatible : attendu %s, obtenu %s",
            tom_type_name(tom_type_arg(ct, 0)), tom_type_name(it));
    TomCtxId ctx = tom_type_zeta_ctx(ct);
    bool bad = false;
    for (size_t i = 2; i < e->list.count; i++) {
        const TomNode *a = e->list.items[i];
        if (a->kind != TOM_N_INJECT) {
            err(c, "TOM-TYPE-027", a->span, NULL,
                "argument positionnel surnuméraire pour « run » : après "
                "l'entrée, seules les injections nommées « nom = valeur » "
                "sont admises");
            bad = true;
            continue;
        }
        int idx = tom_ctx_find(ctx, a->name, a->name_len);
        if (idx < 0) {
            err(c, "TOM-TYPE-027", a->span, NULL,
                "injection « %.*s » inconnue : la chaîne ne déclare pas cette "
                "ressource de contexte",
                (int)a->name_len, a->name);
            bad = true;
            continue;
        }
        for (size_t j = 2; j < i; j++) {
            const TomNode *o = e->list.items[j];
            if (o->kind == TOM_N_INJECT && o->name_len == a->name_len &&
                memcmp(o->name, a->name, a->name_len) == 0) {
                err(c, "TOM-TYPE-027", a->span, NULL,
                    "injection « %.*s » fournie deux fois", (int)a->name_len, a->name);
                bad = true;
            }
        }
        TomType want = tom_ctx_type(ctx, (size_t)idx);
        TomType got = c->ty->node_type[a->a->id];
        if (got != TOM_TY_ERROR && got != want) {
            err(c, "TOM-TYPE-027", a->a->span, NULL,
                "injection « %.*s » incompatible : attendu %s, obtenu %s",
                (int)a->name_len, a->name, tom_type_name(want), tom_type_name(got));
            bad = true;
        }
    }
    if (!bad) {
        size_t nctx = tom_ctx_count(ctx);
        for (size_t k = 0; k < nctx; k++) {
            uint32_t nl = 0;
            const char *nm = tom_ctx_name(ctx, k, &nl);
            bool provided = false;
            for (size_t i = 2; i < e->list.count; i++) {
                const TomNode *a = e->list.items[i];
                if (a->kind == TOM_N_INJECT && a->name_len == nl &&
                    memcmp(a->name, nm, nl) == 0)
                    provided = true;
            }
            if (!provided)
                err(c, "TOM-TYPE-027", e->span, NULL,
                    "contexte incomplet pour « run » : la ressource « %.*s » "
                    "(%s) n'est pas injectée",
                    (int)nl, nm, tom_type_name(tom_ctx_type(ctx, k)));
        }
    }
    uint32_t eff = tom_type_zeta_effects(ct);
    if (c->cur_zeta) c->zeta_used |= eff;
    if (c->in_pure && eff != 0 && c->cur_fn)
        err(c, "TOM-TYPE-013", e->span,
            "la chaîne exécutée doit être d'effets Pure, ou la fonction ne doit "
            "pas être déclarée « pure »",
            "la fonction pure « %.*s » exécute une chaîne dont les effets ne "
            "sont pas Pure",
            (int)c->cur_fn->name_len, c->cur_fn->name);
    return set(c, e, tom_type_arg(ct, 1));
}

static TomType call(Checker *c, const TomNode *e, TomType expected) {
    const TomNode *callee = e->a;
    /* ZÊTA : forme d'exécution « run » (pseudo-symbole du resolver). */
    if (callee->kind == TOM_N_IDENT && callee->parens == 0) {
        const TomSymbol *cs = tom_symbol_of(c->res, callee);
        if (cs && cs->kind == TOM_SYM_ZETA_RUN) return run_call(c, e);
    }
    /* Appel qualifié « alias.nom » : fonction ou constructeur étranger. */
    if (callee->kind == TOM_N_MEMBER && callee->parens == 0) {
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(c->res, callee, &fm);
        if (s) return named_call(c, e, s, fm, expected);
    }
    if (callee->kind != TOM_N_IDENT || callee->parens) {
        /* Appel d'une expression : seule une valeur de type fonction
         * peut être appelée (0.5, OD-071) — par exemple le résultat
         * d'un accès membre ou d'une indexation n'en est pas une ici :
         * on type l'expression ; si elle est de type fn, on appelle. */
        TomType ft = expr(c, callee, NONE);
        if (tom_type_kind(ft) == TOM_TYK_FUNC) {
            set(c, e, TOM_TY_ERROR);
            return value_call(c, e, ft, callee->kind == TOM_N_LAMBDA);
        }
        for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
        unsupported(c, callee->span, "appel d'une expression autre qu'un nom de fonction",
                    "seules les fonctions nommées et les valeurs de type fonction peuvent "
                    "être appelées");
        return set(c, e, TOM_TY_ERROR);
    }
    const TomSymbol *s = tom_symbol_of(c->res, callee);
    if (!s) return method_call(c, e); /* méthode de trait ou nom inconnu */
    if (s->kind == TOM_SYM_PARAM || s->kind == TOM_SYM_LOCAL) {
        TomType ft = c->ty->node_type[s->decl->id];
        if (tom_type_kind(ft) != TOM_TYK_FUNC) {
            for (size_t i = 0; i < e->list.count; i++) expr(c, e->list.items[i], NONE);
            if (tom_type_kind(ft) == TOM_TYK_ZETA)
                err(c, "TOM-TYPE-028", callee->span,
                    "exécuter la chaîne par « run(...) » : run(chaine, entrée, ...)",
                    "une valeur de type %s ne s'appelle pas directement",
                    tom_type_name(ft));
            else
                err(c, "TOM-TYPE-006", callee->span, "seules les fonctions peuvent être appelées",
                    "« %.*s » n'est pas une fonction", (int)s->name_len, s->name);
            return set(c, e, TOM_TY_ERROR);
        }
        set(c, callee, ft);
        return value_call(c, e, ft, false);
    }
    return named_call(c, e, s, c->module, expected);
}

/* 0.5 (OD-073) : un type est-il comparable par == / != ? Récursif sur
 * les composants ; vis coupe les cycles des types récursifs (qui ne
 * passent que par Array/Option/Result). */
static bool comparable_rec(Checker *c, TomType t, TomType *vis, size_t nvis) {
    TomTypeKind k = tom_type_kind(t);
    switch (k) {
    case TOM_TYK_BASE:
        return t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT || t == TOM_TY_BOOL ||
               t == TOM_TY_STRING || t == TOM_TY_BYTE || t == TOM_TY_ERROR;
    case TOM_TYK_OPTION:
    case TOM_TYK_ARRAY:
        return comparable_rec(c, tom_type_arg(t, 0), vis, nvis);
    case TOM_TYK_RESULT:
        return comparable_rec(c, tom_type_arg(t, 0), vis, nvis) &&
               comparable_rec(c, tom_type_arg(t, 1), vis, nvis);
    case TOM_TYK_USER: {
        for (size_t i = 0; i < nvis; i++)
            if (vis[i] == t) return true; /* cycle : déjà en cours d'examen */
        if (nvis >= 64) return false;
        vis[nvis] = t;
        const TomTypeInfo *info = user_decl_of(c, t);
        if (!info) return false;
        const TomTypes *dt = types_for(c, info->module);
        const TomNode *d = info->decl;
        size_t nargs = tom_type_nargs(t);
        TomType targs[16];
        if (nargs > 16) return false;
        for (size_t i = 0; i < nargs; i++) targs[i] = tom_type_arg(t, (int)i);
        if (d->is_enum) {
            for (size_t v = 0; v < d->list.count; v++) {
                const TomNode *var = d->list.items[v];
                for (size_t i = 0; i < var->list.count; i++) {
                    TomType ct = subst(c, dt->node_type[var->list.items[i]->id], targs, nargs);
                    if (!comparable_rec(c, ct, vis, nvis + 1)) return false;
                }
            }
            return true;
        }
        for (size_t i = 0; i < d->list.count; i++) {
            TomType ct = subst(c, dt->node_type[d->list.items[i]->a->id], targs, nargs);
            if (!comparable_rec(c, ct, vis, nvis + 1)) return false;
        }
        return true;
    }
    default:
        return false; /* FUNC, TYPE_PARAM */
    }
}

static bool comparable(Checker *c, TomType t) {
    TomType vis[64];
    return comparable_rec(c, t, vis, 0);
}

static TomType binary(Checker *c, const TomNode *e, TomType expected) {
    TomTokenKind op = e->op;
    if (op == TOM_TK_CHAIN || op == TOM_TK_CHAINQ) {
        /* ZÊTA (spec/zeta.md §4) : composition de deux valeurs Zeta. */
        TomType l = expr(c, e->a, NONE);
        TomType r = expr(c, e->b, NONE);
        if (l == TOM_TY_ERROR || r == TOM_TY_ERROR) return set(c, e, TOM_TY_ERROR);
        return set(c, e, compose_types(c, e, l, r, op == TOM_TK_CHAINQ, false));
    }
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
    if (tom_type_kind(l) == TOM_TYK_ZETA) {
        /* ZÊTA (spec/zeta.md §3) : hors composition et exécution,
         * aucune opération n'est définie sur une valeur Zeta. */
        err(c, "TOM-TYPE-028", e->span,
            "une valeur Zeta ne sert qu'à composer (>>, >>?) et à exécuter (run)",
            "opération « %s » sur une valeur de type %s", tom_token_kind_text(op),
            tom_type_name(l));
        return set(c, e, TOM_TY_ERROR);
    }
    const char *sym = tom_token_kind_text(op);
    if (l != r) {
        err(c, "TOM-TYPE-001", e->span,
            numeric(l) && numeric(r) ? "aucune conversion implicite entre Int, UInt et Float" : NULL,
            "types incompatibles pour « %s » : %s et %s", sym, tom_type_name(l), tom_type_name(r));
        return set(c, e, cmp ? TOM_TY_BOOL : TOM_TY_ERROR);
    }
    TomTypeKind lk = tom_type_kind(l);
    if (cmp) {
        bool eq_op = op == TOM_TK_EQ || op == TOM_TK_NE;
        /* 0.5 (OD-073) : == et != structurels sur enum, struct, Array,
         * Option et Result à composants comparables ; les opérateurs
         * d'ordre restent refusés sur les composites ; un paramètre de
         * type abstrait n'a aucune comparaison. */
        if (lk == TOM_TYK_TYPE_PARAM)
            err(c, "TOM-TYPE-001", e->span, NULL,
                "« %s » non défini pour le paramètre de type %s", sym, tom_type_name(l));
        else if (lk == TOM_TYK_USER || lk == TOM_TYK_ARRAY || lk == TOM_TYK_OPTION ||
                 lk == TOM_TYK_RESULT || lk == TOM_TYK_FUNC) {
            if (!eq_op)
                err(c, "TOM-TYPE-001", e->span, NULL, "« %s » non défini pour %s", sym,
                    tom_type_name(l));
            else if (!comparable(c, l))
                err(c, "TOM-TYPE-001", e->span, NULL,
                    "« %s » non défini pour %s : un composant n'est pas comparable", sym,
                    tom_type_name(l));
        } else {
            bool ok = eq_op ? (numeric(l) || l == TOM_TY_BOOL || l == TOM_TY_STRING ||
                               l == TOM_TY_BYTE)
                            : (numeric(l) || l == TOM_TY_BYTE);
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
    if (l == TOM_TY_BYTE) {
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
            /* 1.3 (FFI-E-12, FFI-A-02) : l'accès (lecture ou écriture) à
             * un champ d'« extern struct » exige un bloc « unsafe: ». */
            if (info->is_extern_struct && c->unsafe_depth == 0)
                err(c, "TOM-TYPE-021", member->span,
                    "placer l'accès dans un bloc « unsafe: » du même module, "
                    "lui-même déclaré « unsafe module »",
                    "accès au champ « %.*s » d'un « extern struct » hors d'un "
                    "bloc « unsafe: »",
                    (int)member->name_len, member->name);
            const TomNode *f = find_field(info->decl, member->name, member->name_len);
            if (f) {
                TomType ft = types_for(c, info->module)->node_type[f->a->id];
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
    if (tom_type_kind(t0) == TOM_TYK_ZETA) {
        /* ZÊTA (spec/zeta.md §3) : pas de collection de valeurs Zeta. */
        err(c, "TOM-TYPE-028", e->span,
            "une valeur Zeta ne sert qu'à composer (>>, >>?) et à exécuter (run)",
            "tableau d'éléments de type %s", tom_type_name(t0));
        return set(c, e, TOM_TY_ERROR);
    }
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
        if (s->kind == TOM_SYM_FUNC) {
            /* 0.5 (OD-071) : référence à une fonction nommée = valeur
             * fonction. Une fonction générique ne peut pas être
             * référencée sans spécialisation. */
            const TomNode *f = s->decl;
            if (f->list3.count > 0) {
                err(c, "TOM-TYPE-006", e->span,
                    "passer par une lambda : « x => f[T](x) »",
                    "référence à la fonction générique « %.*s » sans spécialisation",
                    (int)s->name_len, s->name);
                return set(c, e, TOM_TY_ERROR);
            }
            TomType params[16];
            if (f->list.count > 16) return set(c, e, TOM_TY_ERROR);
            for (size_t i = 0; i < f->list.count; i++)
                params[i] = c->ty->node_type[f->list.items[i]->id];
            return set(c, e, tom_type_func(params, f->list.count, c->ty->fn_ret[f->id]));
        }
        if (s->kind == TOM_SYM_BUILTIN) {
            const TomBuiltin *b = tom_builtin(s->builtin);
            if (b->ntype_params > 0) {
                err(c, "TOM-TYPE-006", e->span,
                    "passer par une lambda : « x => f[T](x) »",
                    "référence à la fonction générique « %s » sans spécialisation", b->name);
                return set(c, e, TOM_TY_ERROR);
            }
            TomType params[2];
            for (int i = 0; i < b->nparams; i++) params[i] = b->params[i];
            return set(c, e, tom_type_func(params, (size_t)b->nparams, b->ret));
        }
        if (s->kind == TOM_SYM_ZETA) {
            /* ZÊTA (spec/zeta.md §3) : le nom seul ne référence pas. */
            err(c, "TOM-TYPE-028", e->span,
                "référencer la zêta par « zeta <nom> » pour la composer ou "
                "l'exécuter",
                "la zêta « %.*s » ne se référence pas par son nom seul",
                (int)s->name_len, s->name);
            return set(c, e, TOM_TY_ERROR);
        }
        if (s->kind == TOM_SYM_CHAIN) {
            ZetaVisit vis[32];
            return set(c, e, chain_decl_type(c, c->module, s->decl, vis, 0, false));
        }
        if (s->kind == TOM_SYM_ZETA_RUN) {
            err(c, "TOM-TYPE-028", e->span, NULL,
                "« run » est la forme d'exécution des chaînes : "
                "run(chaine, entrée, ...)");
            return set(c, e, TOM_TY_ERROR);
        }
        return set(c, e, c->ty->node_type[s->decl->id]);
    }
    case TOM_N_ZETA_REF: {
        /* ZÊTA (spec/zeta.md §3) : le type est celui de la déclaration,
         * calculé à la phase des signatures de son unité. */
        const TomModule *fm = NULL;
        const TomSymbol *s = tom_symbol_of_x(c->res, e, &fm);
        if (!s || s->kind != TOM_SYM_ZETA) return set(c, e, TOM_TY_ERROR);
        return set(c, e, types_for(c, fm)->zeta_type[s->decl->id]);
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
        /* 0.5 : référence étrangère « alias.nom » (fonction ou
         * constructeur d'une autre unité), résolue par le resolver. */
        const TomModule *fm = NULL;
        const TomSymbol *xs = tom_symbol_of_x(c->res, e, &fm);
        if (xs && xs->kind == TOM_SYM_FUNC) {
            const TomNode *f = xs->decl;
            if (f->list3.count > 0) {
                err(c, "TOM-TYPE-006", e->span,
                    "passer par une lambda : « x => f[T](x) »",
                    "référence à la fonction générique « %.*s » sans spécialisation",
                    (int)xs->name_len, xs->name);
                return set(c, e, TOM_TY_ERROR);
            }
            const TomTypes *ft2 = types_for(c, fm);
            TomType params[16];
            if (f->list.count > 16) return set(c, e, TOM_TY_ERROR);
            for (size_t i = 0; i < f->list.count; i++)
                params[i] = ft2->node_type[f->list.items[i]->id];
            return set(c, e, tom_type_func(params, f->list.count, ft2->fn_ret[f->id]));
        }
        if (xs && xs->kind == TOM_SYM_USER_CTOR) return user_ctor_bare(c, e, xs, expected);
        if (xs && xs->kind == TOM_SYM_CHAIN) {
            /* ZÊTA : référence à une chaîne d'une autre unité. */
            ZetaVisit vis[32];
            return set(c, e, chain_decl_type(c, fm, xs->decl, vis, 0, fm != c->module));
        }
        TomType base = expr(c, e->a, NONE);
        if (base == TOM_TY_ERROR) return set(c, e, TOM_TY_ERROR);
        return member_field_type(c, base, e);
    }
    case TOM_N_LAMBDA: {
        /* 0.5 (OD-071) : le type vient du contexte (type fonction
         * attendu) et des annotations ; le corps est vérifié avec les
         * règles de la fonction englobante (pureté comprise). */
        bool have_exp = tom_type_kind(expected) == TOM_TYK_FUNC;
        size_t exp_np = have_exp ? tom_type_nparams(expected) : 0;
        TomType exp_ret = have_exp ? tom_type_func_ret(expected) : NONE;
        if (have_exp && exp_np != e->list.count) {
            err(c, "TOM-TYPE-001", e->span, NULL,
                "types incompatibles : attendu %s, obtenu une lambda à %zu paramètre%s",
                tom_type_name(expected), e->list.count, e->list.count > 1 ? "s" : "");
            for (size_t i = 0; i < e->list.count; i++)
                if (e->list.items[i]->a) annotation(c, e->list.items[i]->a);
            expr(c, e->a, NONE);
            return set(c, e, TOM_TY_ERROR);
        }
        TomType ptypes[16];
        bool all_known = true;
        if (e->list.count > 16) return set(c, e, TOM_TY_ERROR);
        for (size_t i = 0; i < e->list.count; i++) {
            const TomNode *prm = e->list.items[i];
            if (prm->a) {
                ptypes[i] = annotation(c, prm->a);
                if (have_exp && ptypes[i] != tom_type_arg(expected, (int)i))
                    mismatch(c, prm->span, tom_type_arg(expected, (int)i), ptypes[i]);
            } else if (have_exp) {
                ptypes[i] = tom_type_arg(expected, (int)i);
            } else {
                ptypes[i] = TOM_TY_ERROR;
                all_known = false;
            }
            c->ty->node_type[prm->id] = ptypes[i];
        }
        if (!all_known) {
            err(c, "TOM-TYPE-020", e->span,
                "annoter les paramètres, ou placer la lambda là où un type fonction est "
                "attendu (argument, annotation de « let », type de retour)",
                "type de la lambda non inférable : aucun type attendu");
            expr(c, e->a, NONE);
            return set(c, e, TOM_TY_ERROR);
        }
        bool pushed = c->nlambda < 32;
        if (pushed) c->lambda_stack[c->nlambda++] = e;
        TomType body = expr(c, e->a, have_exp ? exp_ret : NONE);
        if (pushed) c->nlambda--;
        if (have_exp && body != TOM_TY_ERROR && body != exp_ret)
            mismatch(c, e->a->span, exp_ret, body);
        return set(c, e, tom_type_func(ptypes, e->list.count, body));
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
    const TomTypeInfo *info = user_decl_of(c, scrut);
    if (!info) return false;
    /* Le constructeur est cherché dans l'unité du type examiné (les
     * variants d'un enum étranger y vivent). */
    const TomSymbol *sym = NULL;
    if (info->module && info->module != c->module)
        sym = tom_user_ctor_of(&info->module->res, pat->name, pat->name_len);
    else
        sym = tom_user_ctor_of(c->res, pat->name, pat->name_len);
    if (!sym) return false;
    if (sym->type_decl != info->decl) return false;
    const TomTypes *dt = types_for(c, info->module);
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
            charges[i] = subst(c, dt->node_type[v->list.items[i]->id], targs, nargs);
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
        charges[i] = subst(c, dt->node_type[info->decl->list.items[i]->a->id], targs, nargs);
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
            const TomTypeInfo *scrut_info = k == TOM_TYK_USER ? user_decl_of(c, t) : NULL;
            const TomSymbol *sym = NULL;
            if (scrut_info && scrut_info->module && scrut_info->module != c->module)
                sym = tom_user_ctor_of(&scrut_info->module->res, arm->b->name,
                                       arm->b->name_len);
            else
                sym = tom_user_ctor_of(c->res, arm->b->name, arm->b->name_len);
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
        /* 0.5 (OD-071) : une capture de lambda est figée — son
         * affectation dans la lambda est TOM-MUT-001, même si la
         * variable d'origine est « let mut ». */
        bool captured = false;
        for (int li = 0; li < c->nlambda && !captured; li++) {
            const TomCaptureList *cl = &c->res->captures[c->lambda_stack[li]->id];
            for (size_t ci = 0; ci < cl->count; ci++)
                if (cl->syms[ci] == s->id) captured = true;
        }
        if (captured) {
            err(c, "TOM-MUT-001", n->span,
                "une capture fige la valeur à la création de la lambda (OD-071)",
                "réaffectation impossible : « %.*s » est une capture immuable",
                (int)s->name_len, s->name);
        } else {
            bool mutable_ok = s->kind == TOM_SYM_LOCAL && s->is_mut;
            if (!mutable_ok) {
                const char *why = s->kind == TOM_SYM_LOCAL ? "une liaison immuable"
                                  : s->kind == TOM_SYM_PARAM ? "un paramètre (immuable)"
                                                             : "une fonction";
                err(c, "TOM-MUT-001", n->span,
                    s->kind == TOM_SYM_LOCAL ? "déclarer avec « let mut » (OD-036)" : NULL,
                    "réaffectation impossible : « %.*s » est %s", (int)s->name_len, s->name,
                    why);
            }
        }
    }
    TomType target = info.type;
    if (tom_type_kind(target) == TOM_TYK_ZETA) {
        /* ZÊTA (spec/zeta.md §3) : pas d'affectation d'une valeur Zeta. */
        err(c, "TOM-TYPE-028", n->span,
            "une valeur Zeta ne sert qu'à composer (>>, >>?) et à exécuter (run)",
            "affectation d'une valeur de type %s", tom_type_name(target));
        expr(c, n->b, NONE);
        return;
    }
    TomType v = expr(c, n->b, target);
    if (target == TOM_TY_ERROR || v == TOM_TY_ERROR) return;
    if (tom_type_kind(v) == TOM_TYK_ZETA) {
        /* ZÊTA (spec/zeta.md §3) : pas d'affectation d'une valeur Zeta.
         * La branche ci-dessus ne vise que la cible de type Zeta
         * (indéclarable en fait) ; une valeur Zeta affectée à une
         * cible ordinaire tombait sur le TOM-TYPE-001 générique —
         * aligné sur TOM-TYPE-028 en 1.5.1 (EC-3). */
        err(c, "TOM-TYPE-028", n->b->span,
            "une valeur Zeta ne sert qu'à composer (>>, >>?) et à exécuter (run)",
            "affectation d'une valeur de type %s", tom_type_name(v));
        return;
    }
    if (n->op == TOM_TK_ASSIGN) {
        if (v != target) mismatch(c, n->b->span, target, v);
    } else {
        /* Affectation composée : +=, -=, *=, /= sur les numériques, %=
         * sur les entiers (la base et l'indice sont évalués une seule
         * fois — garanti côté codegen, voir le rapport de jalon). */
        bool ok = n->op == TOM_TK_PERCENT_ASSIGN ? integer(target) : numeric(target);
        if (target == TOM_TY_BYTE)
            err(c, "TOM-TYPE-001", n->span, NULL, "« %s » non défini pour %s",
                tom_token_kind_text(n->op), tom_type_name(target));
        else if (v != target) mismatch(c, n->b->span, target, v);
        else if (!ok)
            err(c, "TOM-TYPE-006", n->span, NULL, "« %s » non supporté en 0.1 pour %s",
                tom_token_kind_text(n->op), tom_type_name(target));
    }
}

static void stmt(Checker *c, const TomNode *n) {
    switch (n->kind) {
    case TOM_N_LET: {
        TomType want = n->a ? annotation(c, n->a) : NONE;
        /* 1.3 (FFI-E-16) : pas de variable de type CString — la valeur
         * est consommée immédiatement dans le bloc « unsafe: ». */
        if (want == TOM_TY_CSTRING)
            err(c, "TOM-TYPE-030", n->a->span,
                "« CString » n'est admis qu'en signature « extern » et comme "
                "opérande des conversions FFI du prélude",
                "type CString non admis comme type d'une variable");
        c->bad_annotation = n->a && want == TOM_TY_ERROR;
        TomType got = expr(c, n->b, want);
        c->bad_annotation = false;
        if (got == TOM_TY_CSTRING && want != TOM_TY_CSTRING)
            err(c, "TOM-TYPE-030", n->b->span,
                "convertir immédiatement la valeur par « cstr_to_string » dans "
                "le bloc « unsafe: »",
                "type CString non admis comme type d'une variable");
        if (n->a && want != TOM_TY_ERROR && got != want) mismatch(c, n->b->span, want, got);
        /* ZÊTA (spec/zeta.md §3) : une valeur Zeta peut être liée par
         * un « let » immuable local, jamais par « let mut ». */
        if (tom_type_kind(got) == TOM_TYK_ZETA && n->is_mut)
            err(c, "TOM-TYPE-028", n->span,
                "retirer « mut » : une chaîne liée localement est figée",
                "une valeur de type %s ne se lie pas avec « let mut »",
                tom_type_name(got));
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
            if (tom_type_kind(t) == TOM_TYK_ZETA)
                /* ZÊTA (spec/zeta.md §3) : aucune fonction ni zêta ne
                 * retourne une valeur Zeta. */
                err(c, "TOM-TYPE-028", n->a->span,
                    "composer la valeur dans le corps, puis exécuter la "
                    "chaîne par « run »",
                    "« return » d'une valeur de type %s", tom_type_name(t));
            else if (c->ret != TOM_TY_ERROR && t != c->ret) mismatch(c, n->a->span, c->ret, t);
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
    case TOM_N_UNSAFE:
        /* 0.6 (OD-079) : TOM-TYPE-022 si le module n'est pas déclaré
         * non sûr ; sinon le bloc est transparent, seule la profondeur
         * compte pour TOM-TYPE-021 (et il ne blanchit pas la pureté :
         * TOM-TYPE-013 s'applique aux appels dans le bloc). */
        if (!c->ast->root->is_unsafe_module)
            err(c, "TOM-TYPE-022", n->span,
                "ajouter la ligne « unsafe module » en première ligne du fichier, "
                "ou retirer le bloc unsafe",
                "bloc « unsafe: » dans un module non déclaré non sûr");
        /* ZÊTA : un bloc « unsafe: » dans un corps de zêta compte
         * comme l'effet Unsafe (spec/zeta.md §7). */
        if (c->cur_zeta) c->zeta_used |= TOM_EFF_UNSAFE;
        c->unsafe_depth++;
        stmts(c, &n->list);
        c->unsafe_depth--;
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
    case TOM_N_UNSAFE: return list_returns(&n->list);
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
    /* 1.3 (FFI-E-07, FFI-E-08) : « extern struct » — confinement au
     * module non sûr (TOM-TYPE-022) et types de champs admis
     * (TOM-TYPE-030). */
    if (d->is_extern_struct) {
        if (!c->ast->root->is_unsafe_module)
            err(c, "TOM-TYPE-022", d->span,
                "ajouter la ligne « unsafe module » en première ligne du "
                "fichier, ou retirer la déclaration externe",
                "déclaration « extern struct » dans un module non déclaré non sûr");
        for (size_t j = 0; j < d->list.count; j++) {
            const TomNode *f = d->list.items[j];
            TomType t = annotation(c, f->a);
            set(c, f->a, t);
            bool ok = t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT ||
                      t == TOM_TY_BOOL || t == TOM_TY_BYTE || t == TOM_TY_ERROR ||
                      type_is_opaque(c, t) || type_is_extern_struct(c, t);
            if (!ok)
                err(c, "TOM-TYPE-030", f->a->span,
                    "n'utiliser que Int, UInt, Float, Bool, Byte, un type opaque "
                    "ou un « extern struct » comme champ d'un « extern struct »",
                    "type %s non admis comme champ d'un « extern struct »",
                    tom_type_name(t));
            else if (tom_type_kind(t) == TOM_TYK_USER) {
                const TomTypeInfo *info = user_decl_of(c, t);
                if (info && info->decl == d)
                    err(c, "TOM-TYPE-001", f->a->span,
                        "utiliser un type opaque pour l'indirection",
                        "le type « %.*s » contient directement « %.*s » : taille infinie",
                        (int)d->name_len, d->name, (int)d->name_len, d->name);
            }
        }
        c->tparams = NULL;
        return;
    }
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
            /* 1.3 (FFI-E-16) : CString n'est pas un type de champ. */
            if (t == TOM_TY_CSTRING)
                err(c, "TOM-TYPE-030", f->a->span,
                    "« CString » n'est admis qu'en signature « extern » et comme "
                    "opérande des conversions FFI du prélude",
                    "type CString non admis comme champ d'un « struct »");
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


/* ------------------------------------------------------------------ */
/* Phases du typage (0.5 : par unité, signatures d'abord)              */

static void types_alloc(TomTypes *types, size_t nnodes) {
    size_t n = nnodes ? nnodes : 1;
    memset(types, 0, sizeof *types);
    types->nnodes = nnodes;
    types->node_type = calloc(n, sizeof *types->node_type);
    types->neg_literal = calloc(n, sizeof *types->neg_literal);
    types->fn_ret = calloc(n, sizeof *types->fn_ret);
    types->call_impl = calloc(n, sizeof *types->call_impl);
    types->call_impl_unit = calloc(n, sizeof *types->call_impl_unit);
    types->call_trait = calloc(n, sizeof *types->call_trait);
    types->impl_target = calloc(n, sizeof *types->impl_target);
    types->zeta_type = calloc(n, sizeof *types->zeta_type);
    types->zeta_done = calloc(n, sizeof *types->zeta_done);
    if (!types->node_type || !types->neg_literal || !types->fn_ret || !types->call_impl ||
        !types->call_impl_unit || !types->call_trait || !types->impl_target ||
        !types->zeta_type || !types->zeta_done)
        exit(70);
}

static void checker_init(Checker *c, const TomModule *m, const TomAst *ast,
                         const TomResolution *res, TomTypes *types, TomDiagList *diags) {
    memset(c, 0, sizeof *c);
    c->ast = ast;
    c->res = res;
    c->ty = types;
    c->diags = diags;
    c->prog = res->prog;
    c->module = m;
    c->self_ty = TOM_TY_ERROR;
}

/* Signatures : types de retour et de paramètres des fonctions, des
 * signatures de traits (Self = sentinelle) et des méthodes d'impls
 * (Self = type cible, calculé et rangé dans impl_target). */
static void signatures_phase(Checker *c) {
    const TomNodeList *items = &c->ast->root->list;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind == TOM_N_TRAIT) {
            c->tparams = NULL;
            c->self_ty = self_sentinel();
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *sig = d->list.items[j];
                c->ty->fn_ret[sig->id] = sig->a ? annotation(c, sig->a) : TOM_TY_UNIT;
                for (size_t k = 0; k < sig->list.count; k++)
                    c->ty->node_type[sig->list.items[k]->id] =
                        annotation(c, sig->list.items[k]->a);
            }
            c->self_ty = TOM_TY_ERROR;
        } else if (d->kind == TOM_N_IMPL) {
            c->tparams = &d->list3;
            c->self_ty = TOM_TY_ERROR;
            TomType target = annotation(c, d->a);
            c->ty->impl_target[d->id] = target;
            c->self_ty = target;
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *m = d->list.items[j];
                c->ty->fn_ret[m->id] = m->a ? annotation(c, m->a) : TOM_TY_UNIT;
                for (size_t k = 0; k < m->list.count; k++)
                    c->ty->node_type[m->list.items[k]->id] = annotation(c, m->list.items[k]->a);
            }
            c->self_ty = TOM_TY_ERROR;
            c->tparams = NULL;
        } else if (d->kind == TOM_N_FUNC) {
            c->tparams = &d->list3;
            c->ty->fn_ret[d->id] = d->a ? annotation(c, d->a) : TOM_TY_UNIT;
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *prm = d->list.items[j];
                c->ty->node_type[prm->id] = annotation(c, prm->a);
            }
            /* 1.3 (FFI-E-16) : CString n'existe qu'en signature FFI. */
            if (c->ty->fn_ret[d->id] == TOM_TY_CSTRING)
                err(c, "TOM-TYPE-030", d->a->span,
                    "« CString » n'est admis qu'en signature « extern »",
                    "type CString non admis comme retour d'une fonction ordinaire");
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *prm = d->list.items[j];
                if (c->ty->node_type[prm->id] == TOM_TY_CSTRING)
                    err(c, "TOM-TYPE-030", prm->a->span,
                        "« CString » n'est admis qu'en signature « extern »",
                        "type CString non admis comme paramètre d'une fonction "
                        "ordinaire");
            }
            /* 1.3 niveau C (FFI-G-06, FFI-G-07) : un « export def » est
             * une fonction ordinaire dont la signature suit les règles
             * FFI des « extern def ». */
            if (d->is_export) check_export_sig(c, d);
            c->tparams = NULL;
        } else if (d->kind == TOM_N_EXTERN_TYPE) {
            /* 1.3 (FFI-E-01) : type opaque — module non sûr seulement. */
            if (!c->ast->root->is_unsafe_module)
                err(c, "TOM-TYPE-022", d->span,
                    "ajouter la ligne « unsafe module » en première ligne du "
                    "fichier, ou retirer la déclaration externe",
                    "déclaration « extern type » dans un module non déclaré non sûr");
        } else if (d->kind == TOM_N_ZETA_DECL) {
            /* ZÊTA (spec/zeta.md §1 et §2) : signature comme une
             * fonction ; les clauses de tête fournissent le contexte
             * (ressources typées) et les effets, qui forment avec
             * l'entrée et la sortie le type Zeta de la déclaration. */
            c->tparams = &d->list3;
            if (d->list3.count > 0)
                err(c, "TOM-TYPE-028", d->span,
                    "retirer les paramètres de type : les zêtas génériques sont "
                    "reportées après retour d'usage (OD-091)",
                    "zêta générique non supportée en v1 : « zeta %.*s » déclare "
                    "des paramètres de type",
                    (int)d->name_len, d->name);
            c->ty->fn_ret[d->id] = d->a ? annotation(c, d->a) : TOM_TY_UNIT;
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *prm = d->list.items[j];
                c->ty->node_type[prm->id] = annotation(c, prm->a);
            }
            const char *cnames[64];
            uint32_t clens[64];
            TomType ctys[64];
            size_t nres = 0;
            uint32_t mask = 0;
            bool pure_seen = false;
            size_t ncat = 0;
            for (size_t j = 0; j < d->list2.count; j++) {
                const TomNode *cl = d->list2.items[j];
                if (cl->kind != TOM_N_ZETA_CLAUSE) continue;
                if (cl->op == TOM_TK_KW_CONTEXT) {
                    for (size_t k = 0; k < cl->list.count; k++) {
                        const TomNode *rn = cl->list.items[k];
                        TomType rt = annotation(c, rn->a);
                        c->ty->node_type[rn->id] = rt;
                        if (nres < 64) {
                            cnames[nres] = rn->name;
                            clens[nres] = rn->name_len;
                            ctys[nres] = rt;
                            nres++;
                        }
                    }
                } else {
                    for (size_t k = 0; k < cl->list.count; k++) {
                        const TomNode *en = cl->list.items[k];
                        uint32_t bit = 0;
                        bool isp = false;
                        if (!tom_effect_from_name(en->name, en->name_len, &bit, &isp)) {
                            err(c, "TOM-TYPE-029", en->span,
                                "catégories admises : Pure, IO, State, Database, "
                                "Network, Unsafe",
                                "catégorie d'effet inconnue « %.*s »",
                                (int)en->name_len, en->name);
                            continue;
                        }
                        ncat++;
                        if (isp) pure_seen = true;
                        else mask |= bit;
                    }
                }
            }
            if (pure_seen && (mask != 0 || ncat > 1))
                err(c, "TOM-TYPE-029", d->span, NULL,
                    "« Pure » signifie « aucun effet » et ne se combine à aucune "
                    "autre catégorie");
            if (d->list.count != 1)
                err(c, "TOM-TYPE-028", d->span,
                    "regrouper les entrées dans un « struct », ou n'en garder "
                    "qu'une",
                    "une zêta prend exactement un paramètre d'entrée en v1 : "
                    "« zeta %.*s » en déclare %zu",
                    (int)d->name_len, d->name, d->list.count);
            TomType input = d->list.count >= 1 ? c->ty->node_type[d->list.items[0]->id]
                                               : TOM_TY_UNIT;
            TomCtxId zctx = tom_ctx_intern(cnames, clens, ctys, nres);
            c->ty->zeta_type[d->id] = tom_type_zeta(input, c->ty->fn_ret[d->id], zctx, mask);
            c->ty->zeta_done[d->id] = true;
            c->tparams = NULL;
        } else if (d->kind == TOM_N_EXTERN) {
            /* 0.6 (OD-079) : signature FFI — TOM-TYPE-022 si le module
             * n'est pas déclaré non sûr, TOM-TYPE-023 pour tout type
             * sans représentation C directe (paramètre ou retour). */
            c->tparams = NULL;
            c->ty->fn_ret[d->id] = d->a ? annotation(c, d->a) : TOM_TY_UNIT;
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *prm = d->list.items[j];
                c->ty->node_type[prm->id] = annotation(c, prm->a);
            }
            if (!c->ast->root->is_unsafe_module)
                err(c, "TOM-TYPE-022", d->span,
                    "ajouter la ligne « unsafe module » en première ligne du "
                    "fichier, ou retirer la déclaration externe",
                    "déclaration « extern » dans un module non déclaré non sûr");
            /* 1.3 (FFI-C-01, FFI-D) : ensembles admis du niveau A.
             * Paramètre : scalaires, Byte, CString, String, Array[T]
             * (T scalaire prêtable), opaque, « extern struct » (par
             * pointeur), Option[opaque]. Retour : scalaires, Byte,
             * Unit, CString, opaque, Option[opaque] — jamais Array,
             * String ni « extern struct » par valeur. */
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *prm = d->list.items[j];
                TomType t = c->ty->node_type[prm->id];
                /* 1.3 niveau C : un paramètre « fn(…) » est un callback
                 * (FFI-G-01) — admis si sa signature interne n'emploie
                 * que des types échangeables, TOM-TYPE-030 sinon
                 * (FFI-C-02). */
                int pst = ffi_param_status(c, t);
                bool ok = pst != FFI_P_BAD;
                if (pst == FFI_P_CB_BAD)
                    err(c, "TOM-TYPE-030", prm->a->span,
                        "n'employer que des scalaires, Byte et des types "
                        "opaques dans la signature du callback (spec/ffi.md "
                        "§7.1)",
                        "type non admis dans la signature du callback %s",
                        tom_type_name(t));
                if (!ok)
                    err(c, "TOM-TYPE-023", prm->a->span,
                        "utiliser un type de l'ensemble admis 1.3 (spec/ffi.md "
                        "§3.1) : scalaires, Byte, CString, String et Array[T] en "
                        "paramètre, types opaques, « extern struct », Option[opaque]",
                        "type %s non admis dans une signature « extern »",
                        tom_type_name(t));
                /* 1.3 niveau B (FFI-F-08) : matrice mode × type. Le
                 * contrôle ne s'applique qu'aux types admis (sinon
                 * TOM-TYPE-023 ci-dessus porte déjà le refus). */
                if (ok && prm->ffi_mode != TOM_FFI_BORROW) {
                    bool mok;
                    bool is_scalar = t == TOM_TY_INT || t == TOM_TY_UINT ||
                                     t == TOM_TY_FLOAT || t == TOM_TY_BOOL ||
                                     t == TOM_TY_BYTE;
                    switch (prm->ffi_mode) {
                    case TOM_FFI_MUT:
                        mok = tom_type_kind(t) == TOM_TYK_ARRAY || t == TOM_TY_STRING ||
                              type_is_extern_struct(c, t);
                        break;
                    case TOM_FFI_OWNED:
                        mok = type_is_opaque(c, t) || type_is_extern_struct(c, t);
                        break;
                    case TOM_FFI_OUT:
                        mok = is_scalar || type_is_opaque(c, t) ||
                              type_is_option_opaque(c, t) || type_is_extern_struct(c, t);
                        break;
                    default:
                        mok = true;
                        break;
                    }
                    if (!mok)
                        err(c, "TOM-TYPE-031", prm->a->span,
                            "choisir un mode admis pour ce type par la matrice de "
                            "spec/ffi.md §6.5, ou retirer le mode (emprunt en "
                            "lecture par défaut)",
                            "mode « %s » incompatible avec le type %s d'un "
                            "paramètre « extern »",
                            tom_ffi_mode_name(prm->ffi_mode), tom_type_name(t));
                }
            }
            if (d->a) {
                TomType t = c->ty->fn_ret[d->id];
                bool ok = t == TOM_TY_INT || t == TOM_TY_UINT || t == TOM_TY_FLOAT ||
                          t == TOM_TY_BOOL || t == TOM_TY_BYTE || t == TOM_TY_UNIT ||
                          t == TOM_TY_CSTRING || t == TOM_TY_ERROR ||
                          type_is_opaque(c, t) || type_is_option_opaque(c, t);
                if (!ok)
                    err(c, "TOM-TYPE-023", d->a->span,
                        "utiliser un type de l'ensemble admis 1.3 (spec/ffi.md "
                        "§3.1) : scalaires, Byte, Unit, CString, types opaques, "
                        "Option[opaque] ; ni Array, ni String, ni « extern struct » "
                        "par valeur en retour",
                        "type %s non admis dans une signature « extern »",
                        tom_type_name(t));
            }
        }
    }
}

static void type_decls_phase(Checker *c) {
    const TomNodeList *items = &c->ast->root->list;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind == TOM_N_TYPE_DECL) check_type_decl(c, d);
    }
}

/* Validation des implémentations de l'unité (OD-072) : la méthode de
 * chaque signature doit exister, avec les mêmes types après
 * substitution de Self par le type cible ; aucune méthode en trop ;
 * une signature « pure » exige une implémentation « pure ». */
static void validate_impls(Checker *c) {
    for (size_t i = 0; i < c->res->nimpls; i++) {
        const TomImplReg *reg = &c->res->impls[i];
        const TomNode *im = reg->impl;
        if (!reg->trait) continue; /* trait inconnu : déjà signalé */
        TomType target = c->ty->impl_target[im->id];
        if (target == TOM_TY_ERROR) continue;
        const TomTypes *tt = types_for(c, reg->trait_mod);
        for (size_t j = 0; j < reg->trait->list.count; j++) {
            const TomNode *sig = reg->trait->list.items[j];
            const TomNode *m = NULL;
            for (size_t k = 0; k < im->list.count; k++)
                if (im->list.items[k]->name_len == sig->name_len &&
                    memcmp(im->list.items[k]->name, sig->name, sig->name_len) == 0)
                    m = im->list.items[k];
            if (!m) {
                err(c, "TOM-TYPE-019", im->span, NULL,
                    "l'implémentation de « %.*s » ne définit pas la méthode « %.*s »",
                    (int)reg->trait->name_len, reg->trait->name, (int)sig->name_len,
                    sig->name);
                continue;
            }
            bool bad = sig->list.count != m->list.count;
            for (size_t k = 0; k < sig->list.count && !bad; k++) {
                TomType want = subst_self(c, tt->node_type[sig->list.items[k]->id], target);
                TomType got = c->ty->node_type[m->list.items[k]->id];
                if (want != got) bad = true;
            }
            if (!bad) {
                TomType want = subst_self(c, tt->fn_ret[sig->id], target);
                if (want != c->ty->fn_ret[m->id]) bad = true;
            }
            if (bad)
                err(c, "TOM-TYPE-019", m->span, NULL,
                    "la méthode « %.*s » ne respecte pas la signature du trait « %.*s »",
                    (int)sig->name_len, sig->name, (int)reg->trait->name_len,
                    reg->trait->name);
            if (sig->is_pure && !m->is_pure)
                err(c, "TOM-TYPE-019", m->span, NULL,
                    "la méthode « %.*s » doit être « pure » : la signature du trait "
                    "« %.*s » l'exige",
                    (int)sig->name_len, sig->name, (int)reg->trait->name_len,
                    reg->trait->name);
        }
        for (size_t k = 0; k < im->list.count; k++) {
            const TomNode *m = im->list.items[k];
            bool found = false;
            for (size_t j = 0; j < reg->trait->list.count; j++)
                if (reg->trait->list.items[j]->name_len == m->name_len &&
                    memcmp(reg->trait->list.items[j]->name, m->name, m->name_len) == 0)
                    found = true;
            if (!found)
                err(c, "TOM-TYPE-019", m->span, NULL,
                    "la méthode « %.*s » n'existe pas dans le trait « %.*s »",
                    (int)m->name_len, m->name, (int)reg->trait->name_len, reg->trait->name);
        }
    }
}

/* Conflits de couples (trait, type) : TOM-NAME-010. La comparaison se
 * fait sur les types cibles calculés (paramètres de type positionnels :
 * deux motifs égaux ont le même type interné). */
static void check_impl_conflicts(Checker *c, const TomImplReg *regs, size_t nregs) {
    for (size_t i = 0; i < nregs; i++) {
        if (!regs[i].trait || !regs[i].mod || !regs[i].mod->types) continue;
        TomType ti = regs[i].mod->types->impl_target[regs[i].impl->id];
        if (ti == TOM_TY_ERROR) continue;
        for (size_t j = 0; j < i; j++) {
            if (!regs[j].trait || regs[j].trait != regs[i].trait) continue;
            if (!regs[j].mod || !regs[j].mod->types) continue;
            TomType tj = regs[j].mod->types->impl_target[regs[j].impl->id];
            if (tj == ti) {
                TomDiagList *dl = &((TomModule *)regs[i].mod)->diags;
                tom_diag_add(dl, "TOM-NAME-010", TOM_SEV_ERROR, regs[i].impl->span,
                             "une seule implémentation par couple (trait, type)",
                             "deux implémentations de « %.*s » pour %s",
                             (int)regs[i].trait->name_len, regs[i].trait->name,
                             tom_type_name(ti));
                (void)c;
                break;
            }
        }
    }
}

/* Corps des fonctions et des méthodes d'impls, puis chemins de retour. */
static void bodies_phase(Checker *c) {
    const TomNodeList *items = &c->ast->root->list;
    for (size_t i = 0; i < items->count; i++) {
        const TomNode *d = items->items[i];
        if (d->kind == TOM_N_FUNC) {
            c->ret = c->ty->fn_ret[d->id];
            c->in_pure = d->is_pure;
            c->cur_fn = d;
            c->tparams = &d->list3;
            c->self_ty = TOM_TY_ERROR;
            stmts(c, &d->list2);
            c->tparams = NULL;
            if (c->ret != TOM_TY_UNIT && c->ret != TOM_TY_ERROR && !list_returns(&d->list2))
                err(c, "TOM-TYPE-004", d->span,
                    "ajouter un « return » sur chaque chemin (OD-038)",
                    "la fonction « %.*s » peut se terminer sans rendre de valeur %s",
                    (int)d->name_len, d->name, tom_type_name(c->ret));
        } else if (d->kind == TOM_N_IMPL) {
            for (size_t j = 0; j < d->list.count; j++) {
                const TomNode *m = d->list.items[j];
                c->ret = c->ty->fn_ret[m->id];
                c->in_pure = m->is_pure;
                c->cur_fn = m;
                c->tparams = &d->list3;
                c->self_ty = c->ty->impl_target[d->id];
                stmts(c, &m->list2);
                c->tparams = NULL;
                c->self_ty = TOM_TY_ERROR;
                if (c->ret != TOM_TY_UNIT && c->ret != TOM_TY_ERROR &&
                    !list_returns(&m->list2))
                    err(c, "TOM-TYPE-004", m->span,
                        "ajouter un « return » sur chaque chemin (OD-038)",
                        "la méthode « %.*s » peut se terminer sans rendre de valeur %s",
                        (int)m->name_len, m->name, tom_type_name(c->ret));
            }
        } else if (d->kind == TOM_N_ZETA_DECL) {
            /* ZÊTA : corps vérifié comme un corps de fonction, avec
             * en plus la comptabilité des effets utilisés (accumulés
             * par les appels, les blocs unsafe et les « run » pendant
             * stmts), comparée aux effets déclarés (spec/zeta.md §7). */
            c->ret = c->ty->fn_ret[d->id];
            c->in_pure = false;
            c->cur_fn = d;
            c->cur_zeta = d;
            c->zeta_used = 0;
            c->tparams = &d->list3;
            c->self_ty = TOM_TY_ERROR;
            stmts(c, &d->list2);
            c->tparams = NULL;
            uint32_t declared = tom_type_zeta_effects(c->ty->zeta_type[d->id]);
            uint32_t missing = c->zeta_used & ~declared;
            if (missing) {
                uint32_t bit = 1;
                while (bit && !(missing & bit)) bit <<= 1;
                err(c, "TOM-TYPE-024", d->span,
                    "ajouter l'effet à la clause « effects » de la zêta, ou "
                    "retirer l'opération qui le produit",
                    "la zêta « %.*s » utilise l'effet %s sans le déclarer",
                    (int)d->name_len, d->name, tom_effect_name(bit));
            }
            c->cur_zeta = NULL;
            if (c->ret != TOM_TY_UNIT && c->ret != TOM_TY_ERROR && !list_returns(&d->list2))
                err(c, "TOM-TYPE-004", d->span,
                    "ajouter un « return » sur chaque chemin (OD-038)",
                    "la zêta « %.*s » peut se terminer sans rendre de valeur %s",
                    (int)d->name_len, d->name, tom_type_name(c->ret));
        } else if (d->kind == TOM_N_CHAIN_DECL) {
            /* ZÊTA : le type de la chaîne est calculé (et ses erreurs
             * rapportées) même si la chaîne n'est jamais utilisée. */
            ZetaVisit vis[32];
            chain_decl_type(c, c->module, d, vis, 0, false);
        }
    }
}

static void check_main(Checker *c) {
    if (c->res->main_fn) {
        const TomNode *m = c->res->main_fn;
        if (m->list.count != 0 || m->list3.count != 0 || c->ty->fn_ret[m->id] != TOM_TY_INT)
            err(c, "TOM-TYPE-008", m->span, "signature attendue : def main() -> Int (OD-040)",
                "signature de main invalide");
    }
}

bool tom_typecheck(const TomAst *ast, const TomResolution *res, TomTypes *types,
                   TomDiagList *diags) {
    types_alloc(types, ast->count);
    tom_prelude_init();
    Checker c;
    checker_init(&c, res->module, ast, res, types, diags);
    size_t errors_before = diags->error_count;
    signatures_phase(&c);
    type_decls_phase(&c);
    validate_impls(&c);
    if (!c.prog) check_impl_conflicts(&c, res->impls, res->nimpls);
    bodies_phase(&c);
    check_main(&c);
    return diags->error_count == errors_before;
}

bool tom_typecheck_program(TomProgram *prog) {
    tom_prelude_init();
    bool ok = true;
    for (size_t u = 0; u < prog->nmodules; u++) {
        TomModule *m = prog->modules[u];
        m->types = malloc(sizeof *m->types);
        if (!m->types) exit(70);
        types_alloc(m->types, m->ast.count);
    }
    for (size_t u = 0; u < prog->nmodules; u++) {
        TomModule *m = prog->modules[u];
        Checker c;
        checker_init(&c, m, &m->ast, &m->res, m->types, &m->diags);
        size_t before = m->diags.error_count;
        signatures_phase(&c);
        type_decls_phase(&c);
        if (m->diags.error_count != before) ok = false;
    }
    for (size_t u = 0; u < prog->nmodules; u++) {
        TomModule *m = prog->modules[u];
        Checker c;
        checker_init(&c, m, &m->ast, &m->res, m->types, &m->diags);
        size_t before = m->diags.error_count;
        validate_impls(&c);
        if (m->diags.error_count != before) ok = false;
    }
    {
        Checker c;
        TomModule *e = prog->entry;
        checker_init(&c, e, &e->ast, &e->res, e->types, &e->diags);
        size_t before = e->diags.error_count;
        check_impl_conflicts(&c, prog->impls, prog->nimpls);
        if (e->diags.error_count != before) ok = false;
    }
    for (size_t u = 0; u < prog->nmodules; u++) {
        TomModule *m = prog->modules[u];
        Checker c;
        checker_init(&c, m, &m->ast, &m->res, m->types, &m->diags);
        size_t before = m->diags.error_count;
        bodies_phase(&c);
        if (m == prog->entry && prog->require_main) check_main(&c);
        if (m->diags.error_count != before) ok = false;
    }
    return ok;
}

void tom_types_free(TomTypes *types) {
    free(types->node_type);
    free(types->neg_literal);
    free(types->fn_ret);
    free(types->call_impl);
    free(types->call_impl_unit);
    free(types->call_trait);
    free(types->impl_target);
    free(types->zeta_type);
    free(types->zeta_done);
    memset(types, 0, sizeof *types);
}
