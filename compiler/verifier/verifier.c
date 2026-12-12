/* TOM — passe 5 : vérificateur de contrats (DR-08, 0.4).
 * Voir verifier.h et spec/contracts.toml §5-§6. Le prouveur raisonne
 * sur l'AST : R1 (constantes), R2 (intervalles sur Int), R3 (conditions
 * d'un `if` englobant, par sortie). Toute décision douteuse rend
 * RUNTIME_CHECKED ; UNKNOWN n'est jamais PROVED (et n'est produit
 * par aucune règle en 0.4). */
#include "verifier.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* Entiers exacts de 128 bits pour les bornes d'intervalles (les sommes
 * de formes linéaires dépassent la plage Int) : __int128 est une
 * extension GCC/Clang, déclarée ici avec __extension__ pour rester
 * conforme à -Wpedantic. */
#if defined(__GNUC__) || defined(__clang__)
__extension__ typedef __int128 tom_i128;
#else
#error "le prouveur exige __int128 (GCC ou Clang)"
#endif

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n);
    if (!q) {
        fputs("tomc: mémoire insuffisante\n", stderr);
        exit(70);
    }
    return q;
}

/* ------------------------------------------------------------------ */
/* Texte source d'une clause                                           */

/* Extrait src[a..b) en remplaçant chaque suite de blancs contenant une
 * fin de ligne par une seule espace (spec/contracts.toml §7). */
static char *clause_text(const unsigned char *src, size_t len, uint32_t a, uint32_t b) {
    if (a > len) a = (uint32_t)len;
    if (b > len) b = (uint32_t)len;
    if (b < a) b = a;
    char *out = malloc((size_t)(b - a) + 1);
    if (!out) exit(70);
    size_t k = 0;
    for (uint32_t i = a; i < b; i++) {
        unsigned char c = src[i];
        if (c == '\n' || c == '\r') {
            out[k++] = ' ';
            while (i + 1 < b && (src[i + 1] == ' ' || src[i + 1] == '\t' || src[i + 1] == '\n' ||
                                 src[i + 1] == '\r'))
                i++;
        } else {
            out[k++] = (char)c;
        }
    }
    out[k] = '\0';
    return out;
}

/* ------------------------------------------------------------------ */
/* Variables et formes linéaires                                       */

typedef struct {
    bool is_result; /* `result` : identifié par la fonction, pas par un symbole */
    uint32_t id;    /* indice de symbole, ou id du nœud FUNC pour `result` */
} VarKey;

static bool key_eq(VarKey a, VarKey b) { return a.is_result == b.is_result && a.id == b.id; }

static VarKey ident_key(const TomResolution *res, const TomNode *ident, const TomNode *fn) {
    VarKey k = {false, 0};
    const TomSymbol *s = tom_symbol_of(res, ident);
    if (!s) return k;
    if (s->kind == TOM_SYM_RESULT) {
        k.is_result = true;
        k.id = fn->id;
    } else {
        k.id = s->id;
    }
    return k;
}

/* Forme linéaire : somme coeff*var + cst (coeffs -1/0/+1 en pratique,
 * mais l'addition de deux formes peut les faire grandir). */
typedef struct {
    VarKey vars[16];
    int32_t coeff[16];
    size_t n;
    tom_i128 cst;
    bool ok;
} Lin;

static void lin_add_var(Lin *f, VarKey k, int32_t c) {
    if (c == 0) return;
    for (size_t i = 0; i < f->n; i++) {
        if (key_eq(f->vars[i], k)) {
            f->coeff[i] += c;
            if (f->coeff[i] == 0) {
                f->vars[i] = f->vars[--f->n];
                f->coeff[i] = f->coeff[f->n];
            }
            return;
        }
    }
    if (f->n >= 16) {
        f->ok = false;
        return;
    }
    f->vars[f->n] = k;
    f->coeff[f->n] = c;
    f->n++;
}

static void lin_add(Lin *dst, const Lin *src, int32_t sign) {
    if (!dst->ok || !src->ok) {
        dst->ok = false;
        return;
    }
    for (size_t i = 0; i < src->n; i++) lin_add_var(dst, src->vars[i], sign * src->coeff[i]);
    /* Constantes exactes en tom_i128 : une somme de constantes
     * géantes (produits de littéraux) peut dépasser tom_i128 —
     * abandonner la forme plutôt qu'un débordement signé (UB,
     * détecté par le fuzzing différentiel sanitizé de la 1.2). */
    tom_i128 nc;
    bool ovf = sign > 0 ? __builtin_add_overflow(dst->cst, src->cst, &nc)
                        : __builtin_sub_overflow(dst->cst, src->cst, &nc);
    if (ovf) {
        dst->ok = false;
        return;
    }
    dst->cst = nc;
}

static bool lin_from_expr(const TomNode *e, const TomResolution *res, const TomTypes *ty,
                          const TomNode *fn, Lin *out) {
    memset(out, 0, sizeof *out);
    out->ok = true;
    switch (e->kind) {
    case TOM_N_INT:
        if (ty->node_type[e->id] != TOM_TY_INT) {
            out->ok = false;
            return false;
        }
        out->cst = (tom_i128)e->token->int_value;
        return true;
    case TOM_N_IDENT: {
        if (ty->node_type[e->id] != TOM_TY_INT) {
            out->ok = false;
            return false;
        }
        lin_add_var(out, ident_key(res, e, fn), 1);
        return out->ok;
    }
    case TOM_N_UNARY: {
        if (e->op != TOM_TK_MINUS) {
            out->ok = false;
            return false;
        }
        Lin sub;
        if (!lin_from_expr(e->a, res, ty, fn, &sub)) {
            out->ok = false;
            return false;
        }
        for (size_t i = 0; i < sub.n; i++) lin_add_var(out, sub.vars[i], -sub.coeff[i]);
        out->cst = -sub.cst;
        return out->ok;
    }
    case TOM_N_BINARY: {
        if (e->op == TOM_TK_STAR) {
            /* 1.2 (OD-096, spec/contracts.toml §6.3 amendé) : la
             * multiplication par une constante est admise — un membre
             * de forme constante (n == 0, constante quelconque) et
             * l'autre de forme linéaire donnent une forme linéaire
             * (coefficients et constante multipliés par la constante,
             * en entiers exacts ; un coefficient qui sort d'int32 fait
             * abandonner la forme). Constante × constante = constante. */
            Lin a, b;
            if (!lin_from_expr(e->a, res, ty, fn, &a) || !lin_from_expr(e->b, res, ty, fn, &b)) {
                out->ok = false;
                return false;
            }
            const Lin *cstf = NULL, *linf = NULL;
            if (a.n == 0) {
                cstf = &a;
                linf = &b;
            } else if (b.n == 0) {
                cstf = &b;
                linf = &a;
            } else {
                out->ok = false;
                return false;
            }
            memset(out, 0, sizeof *out);
            out->ok = true;
            /* Produits exacts gardés : la constante d'une forme peut
             * être géante (produits de littéraux en tom_i128) ; tout
             * dépassement de tom_i128 abandonne la forme au lieu
             * d'un débordement signé (UB — fuzzing 1.2). */
            if (__builtin_mul_overflow(cstf->cst, linf->cst, &out->cst)) {
                out->ok = false;
                return false;
            }
            for (size_t i = 0; i < linf->n; i++) {
                tom_i128 c;
                if (__builtin_mul_overflow((tom_i128)linf->coeff[i], cstf->cst, &c) ||
                    c < (tom_i128)INT32_MIN || c > (tom_i128)INT32_MAX) {
                    out->ok = false;
                    return false;
                }
                lin_add_var(out, linf->vars[i], (int32_t)c);
            }
            return out->ok;
        }
        if (e->op != TOM_TK_PLUS && e->op != TOM_TK_MINUS) {
            out->ok = false;
            return false;
        }
        Lin a, b;
        if (!lin_from_expr(e->a, res, ty, fn, &a) || !lin_from_expr(e->b, res, ty, fn, &b)) {
            out->ok = false;
            return false;
        }
        *out = a;
        lin_add(out, &b, e->op == TOM_TK_PLUS ? 1 : -1);
        return out->ok;
    }
    default:
        out->ok = false;
        return false;
    }
}

static bool lin_equal(const Lin *a, const Lin *b) {
    if (a->n != b->n || a->cst != b->cst) return false;
    for (size_t i = 0; i < a->n; i++) {
        bool found = false;
        for (size_t j = 0; j < b->n; j++)
            if (key_eq(a->vars[i], b->vars[j]) && a->coeff[i] == b->coeff[j]) found = true;
        if (!found) return false;
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* Intervalles sur Int                                                 */

typedef struct {
    VarKey key;
    bool has_lo, has_hi;
    int64_t lo, hi;
    bool overflow; /* une borne a été ramenée à la plage Int */
    bool empty;
} VarInterval;

typedef struct {
    VarInterval items[32];
    size_t n;
} VarIntervals;

static VarInterval *vi_find(VarIntervals *v, VarKey k) {
    for (size_t i = 0; i < v->n; i++)
        if (key_eq(v->items[i].key, k)) return &v->items[i];
    if (v->n >= 32) return NULL;
    VarInterval *vi = &v->items[v->n++];
    memset(vi, 0, sizeof *vi);
    vi->key = k;
    return vi;
}

static const VarInterval *vi_get(const VarIntervals *v, VarKey k) {
    for (size_t i = 0; i < v->n; i++)
        if (key_eq(v->items[i].key, k)) return &v->items[i];
    return NULL;
}

typedef struct {
    bool has_lo, has_hi;
    tom_i128 lo, hi;
    bool overflow;
} I128;

/* Intervalle d'une forme linéaire à partir des intervalles des variables. */
static I128 lin_interval(const Lin *f, const VarIntervals *vis) {
    I128 r;
    memset(&r, 0, sizeof r);
    r.has_lo = true;
    r.has_hi = true;
    r.lo = f->cst;
    r.hi = f->cst;
    for (size_t i = 0; i < f->n; i++) {
        const VarInterval *vi = vi_get(vis, f->vars[i]);
        if (!vi) {
            r.has_lo = false;
            r.has_hi = false;
            continue;
        }
        if (vi->overflow) r.overflow = true;
        if (vi->empty) {
            r.has_lo = true;
            r.has_hi = true;
            r.lo = 1;
            r.hi = 0; /* intervalle vide : lo > hi */
            return r;
        }
        int32_t c = f->coeff[i];
        if (c > 0) {
            if (vi->has_lo) r.lo += (tom_i128)c * vi->lo;
            else r.has_lo = false;
            if (vi->has_hi) r.hi += (tom_i128)c * vi->hi;
            else r.has_hi = false;
        } else {
            if (vi->has_hi) r.lo += (tom_i128)c * vi->hi;
            else r.has_lo = false;
            if (vi->has_lo) r.hi += (tom_i128)c * vi->lo;
            else r.has_hi = false;
        }
    }
    return r;
}

/* Applique une borne basse (v >= bound) à un intervalle, avec les règles
 * de la spec §6.3 : borne au-delà de INT64_MAX = intervalle vide ;
 * borne sous INT64_MIN = ramenée à INT64_MIN avec marque de débordement. */
static void apply_lo(VarInterval *vi, tom_i128 bound) {
    if (bound > (tom_i128)INT64_MAX) {
        vi->empty = true;
        return;
    }
    if (bound < (tom_i128)INT64_MIN) {
        vi->overflow = true;
        bound = (tom_i128)INT64_MIN;
    }
    int64_t b = (int64_t)bound;
    if (!vi->has_lo || b > vi->lo) {
        vi->has_lo = true;
        vi->lo = b;
    }
    if (vi->has_lo && vi->has_hi && vi->lo > vi->hi) vi->empty = true;
}

static void apply_hi(VarInterval *vi, tom_i128 bound) {
    if (bound < (tom_i128)INT64_MIN) {
        vi->empty = true;
        return;
    }
    if (bound > (tom_i128)INT64_MAX) {
        vi->overflow = true;
        bound = (tom_i128)INT64_MAX;
    }
    int64_t b = (int64_t)bound;
    if (!vi->has_hi || b < vi->hi) {
        vi->has_hi = true;
        vi->hi = b;
    }
    if (vi->has_lo && vi->has_hi && vi->lo > vi->hi) vi->empty = true;
}

/* ------------------------------------------------------------------ */
/* Faits linéaires (comparaisons) et propagation d'intervalles        */

typedef struct {
    Lin d; /* e1 - e2 */
    TomTokenKind op;
    int origin; /* 0 = requires, 1 = if englobant, 2 = liaison result */
} LinFact;

#define FACT_REQ 0
#define FACT_IF 1
#define FACT_BIND 2

static TomTokenKind flip_op(TomTokenKind op) {
    switch (op) {
    case TOM_TK_LT: return TOM_TK_GE;
    case TOM_TK_LE: return TOM_TK_GT;
    case TOM_TK_GT: return TOM_TK_LE;
    case TOM_TK_GE: return TOM_TK_LT;
    case TOM_TK_EQ: return TOM_TK_NE;
    case TOM_TK_NE: return TOM_TK_EQ;
    default: return op;
    }
}

static bool is_compare_op(TomTokenKind op) {
    return op == TOM_TK_EQ || op == TOM_TK_NE || op == TOM_TK_LT || op == TOM_TK_LE ||
           op == TOM_TK_GT || op == TOM_TK_GE;
}

/* Décompose un fait (expression, négation) en faits linéaires : `and`
 * fournit chaque fait, `not` retourne l'opérateur, `or` ne fournit rien. */
static void expand_fact(const TomNode *e, bool neg, int origin, const TomResolution *res,
                        const TomTypes *ty, const TomNode *fn, LinFact *out, size_t *nout,
                        size_t cap) {
    if (!e) return;
    if (e->kind == TOM_N_BINARY && e->op == TOM_TK_KW_AND && !neg) {
        expand_fact(e->a, false, origin, res, ty, fn, out, nout, cap);
        expand_fact(e->b, false, origin, res, ty, fn, out, nout, cap);
        return;
    }
    if (e->kind == TOM_N_UNARY && e->op == TOM_TK_KW_NOT) {
        expand_fact(e->a, !neg, origin, res, ty, fn, out, nout, cap);
        return;
    }
    if (e->kind == TOM_N_BINARY && is_compare_op(e->op)) {
        Lin a, b;
        if (!lin_from_expr(e->a, res, ty, fn, &a) || !lin_from_expr(e->b, res, ty, fn, &b))
            return;
        if (*nout >= cap) return;
        LinFact *f = &out[(*nout)++];
        f->d = a;
        lin_add(&f->d, &b, -1);
        if (!f->d.ok) {
            (*nout)--;
            return;
        }
        f->op = neg ? flip_op(e->op) : e->op;
        f->origin = origin;
    }
}

/* Intervalle de (d sans la variable v) : forme du reste. */
static I128 rest_interval(const Lin *d, VarKey v, const VarIntervals *vis) {
    Lin r;
    memset(&r, 0, sizeof r);
    r.ok = true;
    r.cst = d->cst;
    for (size_t i = 0; i < d->n; i++)
        if (!key_eq(d->vars[i], v)) lin_add_var(&r, d->vars[i], d->coeff[i]);
    return lin_interval(&r, vis);
}

/* Division entière exacte à arrondi sûr, pour un diviseur k > 0 :
 * floor_div rend le plus grand entier <= a/k, ceil_div le plus petit
 * entier >= a/k. Depuis la 1.2, les formes linéaires admettent des
 * coefficients de module > 1 (multiplication par une constante, §6.3,
 * et sommes répétées d'une même variable) : le resserrement doit
 * diviser par le coefficient, avec l'arrondi qui garde la borne
 * valide pour toutes les valeurs du reste. Pour c = ±1, ces formules
 * redonnent exactement les bornes historiques (lim - rest, rest - lim). */
static tom_i128 floor_div(tom_i128 a, tom_i128 k) {
    if (a >= 0) return a / k;
    return -((-a + k - 1) / k);
}
static tom_i128 ceil_div(tom_i128 a, tom_i128 k) {
    if (a >= 0) return (a + k - 1) / k;
    return -((-a) / k);
}

/* Resserre les intervalles à partir d'un fait, pour chaque variable de d.
 * Renvoie false si un intervalle devient vide (faits contradictoires). */
static bool tighten_one(const LinFact *f, VarIntervals *vis) {
    for (size_t i = 0; i < f->d.n; i++) {
        VarKey v = f->d.vars[i];
        int32_t c = f->d.coeff[i];
        I128 rest = rest_interval(&f->d, v, vis);
        VarInterval *vi = vi_find(vis, v);
        if (!vi) continue;
        /* D = c*v + Rest. Bornes selon l'opérateur. */
        if (f->op == TOM_TK_LE || f->op == TOM_TK_LT || f->op == TOM_TK_EQ) {
            /* D <= 0 (ou <= -1 pour <) : c*v <= lim - Rest. */
            tom_i128 lim = f->op == TOM_TK_LT ? -1 : 0;
            if (c > 0) {
                if (rest.has_lo) apply_hi(vi, floor_div(lim - rest.lo, c));
            } else {
                if (rest.has_lo) apply_lo(vi, ceil_div(rest.lo - lim, -(tom_i128)c));
            }
        }
        if (f->op == TOM_TK_GE || f->op == TOM_TK_GT || f->op == TOM_TK_EQ) {
            /* D >= 0 (ou >= 1 pour >) : c*v >= lim - Rest. */
            tom_i128 lim = f->op == TOM_TK_GT ? 1 : 0;
            if (c > 0) {
                if (rest.has_hi) apply_lo(vi, ceil_div(lim - rest.hi, c));
            } else {
                if (rest.has_hi) apply_hi(vi, floor_div(rest.hi - lim, -(tom_i128)c));
            }
        }
        if (vi->empty) return false;
    }
    return true;
}

static bool build_intervals(const LinFact *facts, size_t n, VarIntervals *vis) {
    memset(vis, 0, sizeof *vis);
    for (int iter = 0; iter < 32; iter++) {
        bool changed = false;
        size_t before = vis->n;
        for (size_t i = 0; i < n; i++) {
            /* Mémorise les bornes pour détecter le point fixe. */
            int64_t lo[32], hi[32];
            bool hlo[32], hhi[32];
            for (size_t j = 0; j < vis->n; j++) {
                lo[j] = vis->items[j].lo;
                hi[j] = vis->items[j].hi;
                hlo[j] = vis->items[j].has_lo;
                hhi[j] = vis->items[j].has_hi;
            }
            if (!tighten_one(&facts[i], vis)) return false;
            for (size_t j = 0; j < vis->n; j++) {
                if (j >= before || lo[j] != vis->items[j].lo || hi[j] != vis->items[j].hi ||
                    hlo[j] != vis->items[j].has_lo || hhi[j] != vis->items[j].has_hi)
                    changed = true;
            }
        }
        if (!changed) break;
    }
    for (size_t i = 0; i < vis->n; i++)
        if (vis->items[i].empty) return false;
    return true;
}

/* ------------------------------------------------------------------ */
/* Évaluation constante (R1)                                           */

typedef struct {
    int kind; /* 0 : non constant, 1 : Bool, 2 : Int, 3 : UInt, 4 : erreur */
    bool b;
    int64_t i;
    uint64_t u;
} CVal;

static CVal cval_none(void) {
    CVal v;
    memset(&v, 0, sizeof v);
    return v;
}

static CVal const_eval(const TomNode *e, const TomTypes *ty) {
    CVal v = cval_none();
    switch (e->kind) {
    case TOM_N_BOOL:
        v.kind = 1;
        v.b = e->bool_value;
        return v;
    case TOM_N_INT:
        if (ty->node_type[e->id] == TOM_TY_INT) {
            if (e->token->int_value > (uint64_t)INT64_MAX) {
                v.kind = 4;
                return v;
            }
            v.kind = 2;
            v.i = (int64_t)e->token->int_value;
            return v;
        }
        if (ty->node_type[e->id] == TOM_TY_UINT) {
            v.kind = 3;
            v.u = e->token->int_value;
            return v;
        }
        return v;
    case TOM_N_UNARY: {
        if (e->op == TOM_TK_KW_NOT) {
            CVal a = const_eval(e->a, ty);
            if (a.kind == 4) return a;
            if (a.kind != 1) return v;
            v.kind = 1;
            v.b = !a.b;
            return v;
        }
        if (e->op != TOM_TK_MINUS) return v;
        /* Moins unaire sur un littéral entier : -9223372036854775808 est
         * le seul cas où la valeur dépasse INT64_MAX. */
        if (e->a->kind == TOM_N_INT) {
            uint64_t raw = e->a->token->int_value;
            if (raw == (uint64_t)INT64_MAX + 1u) {
                v.kind = 2;
                v.i = INT64_MIN;
                return v;
            }
            if (raw > (uint64_t)INT64_MAX) {
                v.kind = 4;
                return v;
            }
            v.kind = 2;
            v.i = -(int64_t)raw;
            return v;
        }
        CVal a = const_eval(e->a, ty);
        if (a.kind == 4) return a;
        if (a.kind != 2) return v;
        if (a.i == INT64_MIN) {
            v.kind = 4;
            return v;
        }
        v.kind = 2;
        v.i = -a.i;
        return v;
    }
    case TOM_N_BINARY: {
        if (e->op == TOM_TK_KW_AND || e->op == TOM_TK_KW_OR) {
            CVal a = const_eval(e->a, ty);
            if (a.kind == 4) return a;
            if (a.kind != 1) return v;
            if (e->op == TOM_TK_KW_AND && !a.b) {
                v.kind = 1;
                v.b = false;
                return v;
            }
            if (e->op == TOM_TK_KW_OR && a.b) {
                v.kind = 1;
                v.b = true;
                return v;
            }
            CVal b = const_eval(e->b, ty);
            if (b.kind == 4) return b;
            if (b.kind != 1) return v;
            v.kind = 1;
            v.b = b.b;
            return v;
        }
        CVal a = const_eval(e->a, ty);
        if (a.kind == 4) return a;
        CVal b = const_eval(e->b, ty);
        if (b.kind == 4) return b;
        if (a.kind == 0 || b.kind == 0 || a.kind != b.kind) return v;
        if (a.kind == 1) {
            if (e->op == TOM_TK_EQ || e->op == TOM_TK_NE) {
                v.kind = 1;
                v.b = e->op == TOM_TK_EQ ? a.b == b.b : a.b != b.b;
            }
            return v;
        }
        if (a.kind == 2) {
            tom_i128 x = a.i, y = b.i, r = 0;
            switch (e->op) {
            case TOM_TK_PLUS: r = x + y; break;
            case TOM_TK_MINUS: r = x - y; break;
            case TOM_TK_STAR: r = x * y; break;
            case TOM_TK_SLASH:
                if (y == 0 || (x == INT64_MIN && y == -1)) {
                    v.kind = 4;
                    return v;
                }
                r = x / y;
                break;
            case TOM_TK_PERCENT:
                if (y == 0 || (x == INT64_MIN && y == -1)) {
                    v.kind = 4;
                    return v;
                }
                r = x % y;
                break;
            case TOM_TK_EQ: v.kind = 1; v.b = x == y; return v;
            case TOM_TK_NE: v.kind = 1; v.b = x != y; return v;
            case TOM_TK_LT: v.kind = 1; v.b = x < y; return v;
            case TOM_TK_LE: v.kind = 1; v.b = x <= y; return v;
            case TOM_TK_GT: v.kind = 1; v.b = x > y; return v;
            case TOM_TK_GE: v.kind = 1; v.b = x >= y; return v;
            default: return v;
            }
            if (r < (tom_i128)INT64_MIN || r > (tom_i128)INT64_MAX) {
                v.kind = 4;
                return v;
            }
            v.kind = 2;
            v.i = (int64_t)r;
            return v;
        }
        /* UInt */
        tom_i128 x = a.u, y = b.u, r = 0;
        switch (e->op) {
        case TOM_TK_PLUS: r = x + y; break;
        case TOM_TK_MINUS: r = x - y; break;
        case TOM_TK_STAR: r = x * y; break;
        case TOM_TK_SLASH:
            if (y == 0) {
                v.kind = 4;
                return v;
            }
            r = x / y;
            break;
        case TOM_TK_PERCENT:
            if (y == 0) {
                v.kind = 4;
                return v;
            }
            r = x % y;
            break;
        case TOM_TK_EQ: v.kind = 1; v.b = x == y; return v;
        case TOM_TK_NE: v.kind = 1; v.b = x != y; return v;
        case TOM_TK_LT: v.kind = 1; v.b = x < y; return v;
        case TOM_TK_LE: v.kind = 1; v.b = x <= y; return v;
        case TOM_TK_GT: v.kind = 1; v.b = x > y; return v;
        case TOM_TK_GE: v.kind = 1; v.b = x >= y; return v;
        default: return v;
        }
        if (r < 0 || r > (tom_i128)UINT64_MAX) {
            v.kind = 4;
            return v;
        }
        v.kind = 3;
        v.u = (uint64_t)r;
        return v;
    }
    default:
        return v;
    }
}

/* Vrai si une sous-expression de e, faite uniquement de littéraux, a une
 * évaluation constante qui lèverait une erreur d'exécution (dépassement
 * ou division par zéro) : le prouveur ne doit alors ni prouver ni réfuter
 * cette (sous-)expression, même par R2. */
static bool const_error_in(const TomNode *e, const TomTypes *ty) {
    if (!e) return false;
    CVal v = const_eval(e, ty);
    if (v.kind == 4) return true;
    if (v.kind != 0) return false; /* constante sans erreur : ses enfants non plus */
    switch (e->kind) {
    case TOM_N_UNARY:
    case TOM_N_TRY:
    case TOM_N_MEMBER: return const_error_in(e->a, ty);
    case TOM_N_BINARY:
    case TOM_N_INDEX: return const_error_in(e->a, ty) || const_error_in(e->b, ty);
    case TOM_N_CALL:
        if (const_error_in(e->a, ty)) return true;
        for (size_t i = 0; i < e->list.count; i++)
            if (const_error_in(e->list.items[i], ty)) return true;
        return false;
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < e->list.count; i++)
            if (const_error_in(e->list.items[i], ty)) return true;
        return false;
    default: return false;
    }
}

/* ------------------------------------------------------------------ */
/* Décision d'une comparaison (R2, décision directe)                   */

typedef enum { PR_PROVED, PR_FAILED, PR_RUNTIME } Pr;

typedef struct {
    bool has_lo, has_hi;
    tom_i128 lo, hi;
} Range;

static size_t op_ranges(TomTokenKind op, Range *out) {
    /* Plages de D pour lesquelles la comparaison est vraie. */
    switch (op) {
    case TOM_TK_LT: out[0] = (Range){false, true, 0, -1}; return 1;
    case TOM_TK_LE: out[0] = (Range){false, true, 0, 0}; return 1;
    case TOM_TK_GT: out[0] = (Range){true, false, 1, 0}; return 1;
    case TOM_TK_GE: out[0] = (Range){true, false, 0, 0}; return 1;
    case TOM_TK_EQ: out[0] = (Range){true, true, 0, 0}; return 1;
    case TOM_TK_NE:
        out[0] = (Range){false, true, 0, -1};
        out[1] = (Range){true, false, 1, 0};
        return 2;
    default: return 0;
    }
}

static bool range_contains(const Range *big, const Range *small) {
    if (small->has_lo && (!big->has_lo || big->lo > small->lo)) return false;
    if (small->has_hi && (!big->has_hi || big->hi < small->hi)) return false;
    return true;
}

static bool ranges_overlap(const Range *a, const Range *b) {
    tom_i128 lo = a->has_lo && b->has_lo ? (a->lo > b->lo ? a->lo : b->lo)
                  : a->has_lo            ? a->lo
                                         : b->lo;
    tom_i128 hi = a->has_hi && b->has_hi ? (a->hi < b->hi ? a->hi : b->hi)
                  : a->has_hi            ? a->hi
                                         : b->hi;
    bool has_lo = a->has_lo || b->has_lo;
    bool has_hi = a->has_hi || b->has_hi;
    if (has_lo && has_hi) return lo <= hi;
    return true;
}

typedef struct {
    bool r1, r2, r3, r4;
} Use;

/* ------------------------------------------------------------------ */
/* Règle R4 — intervalles compositionnels (1.2, OD-096, §6.8)          */
/* Intervalle d'une expression arithmétique Int quelconque, calculé    */
/* compositionnellement à partir des intervalles des variables (mêmes  */
/* faits que R2). Une borne absente vaut l'infini du bon signe ;        */
/* l'intervalle « plein » n'a aucune borne. Entiers exacts (tom_i128) ; */
/* un produit qui déborderait même tom_i128 rend l'intervalle plein.   */

static I128 ci_full(void) {
    I128 r;
    memset(&r, 0, sizeof r);
    return r;
}

static I128 ci_singleton(tom_i128 v) {
    I128 r;
    memset(&r, 0, sizeof r);
    r.has_lo = true;
    r.has_hi = true;
    r.lo = v;
    r.hi = v;
    return r;
}

static bool ci_is_zero(const I128 *a) {
    return a->has_lo && a->has_hi && a->lo == 0 && a->hi == 0;
}

static I128 ci_neg(const I128 *a) {
    I128 r = ci_full();
    if (a->has_hi) {
        r.has_lo = true;
        r.lo = -a->hi;
    }
    if (a->has_lo) {
        r.has_hi = true;
        r.hi = -a->lo;
    }
    return r;
}

static I128 ci_add(const I128 *a, const I128 *b) {
    I128 r = ci_full();
    if (a->has_lo && b->has_lo) {
        tom_i128 v;
        if (!__builtin_add_overflow(a->lo, b->lo, &v)) {
            r.has_lo = true;
            r.lo = v;
        }
    }
    if (a->has_hi && b->has_hi) {
        tom_i128 v;
        if (!__builtin_add_overflow(a->hi, b->hi, &v)) {
            r.has_hi = true;
            r.hi = v;
        }
    }
    return r;
}

static I128 ci_sub(const I128 *a, const I128 *b) {
    I128 nb = ci_neg(b);
    return ci_add(a, &nb);
}

/* Produit d'une borne (éventuellement infinie) par une autre :
 * rend -1 (-infini), 0 (valeur finie dans *out), 1 (+infini) ou
 * 2 (indéterminé : infini × 0 — l'enveloppe devient pleine). */
static int ci_bound_mul(bool ainf, int asign, tom_i128 aval, bool binf, int bsign, tom_i128 bval,
                        tom_i128 *out) {
    if (ainf && binf) return asign * bsign > 0 ? 1 : -1;
    if (ainf) {
        if (bval == 0) return 2;
        return asign * (bval > 0 ? 1 : -1) > 0 ? 1 : -1;
    }
    if (binf) {
        if (aval == 0) return 2;
        return bsign * (aval > 0 ? 1 : -1) > 0 ? 1 : -1;
    }
    if (__builtin_mul_overflow(aval, bval, out)) return (aval > 0) == (bval > 0) ? 1 : -1;
    return 0;
}

static I128 ci_mul(const I128 *a, const I128 *b) {
    if (ci_is_zero(a) || ci_is_zero(b)) return ci_singleton(0);
    /* Bornes étendues : absente basse = -infini, absente haute = +infini. */
    bool ainf[2] = {!a->has_lo, !a->has_hi};
    int asign[2] = {-1, 1};
    tom_i128 aval[2] = {a->lo, a->hi};
    bool binf[2] = {!b->has_lo, !b->has_hi};
    int bsign[2] = {-1, 1};
    tom_i128 bval[2] = {b->lo, b->hi};
    int lo_kind = 1, hi_kind = -1; /* kinds des coins extrêmes */
    tom_i128 lo_v = 0, hi_v = 0;
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            tom_i128 v = 0;
            int k = ci_bound_mul(ainf[i], asign[i], aval[i], binf[j], bsign[j], bval[j], &v);
            if (k == 2) return ci_full();
            if (k < lo_kind || (k == 0 && lo_kind == 0 && v < lo_v)) {
                lo_kind = k;
                lo_v = v;
            }
            if (k > hi_kind || (k == 0 && hi_kind == 0 && v > hi_v)) {
                hi_kind = k;
                hi_v = v;
            }
        }
    }
    I128 r = ci_full();
    if (lo_kind == 0) {
        r.has_lo = true;
        r.lo = lo_v;
    }
    if (hi_kind == 0) {
        r.has_hi = true;
        r.hi = hi_v;
    }
    return r;
}

static bool ci_contains_zero(const I128 *a) {
    return (!a->has_lo || a->lo <= 0) && (!a->has_hi || a->hi >= 0);
}

static I128 ci_div(const I128 *a, const I128 *b) {
    if (ci_contains_zero(b)) return ci_full();
    if (ci_is_zero(a)) return ci_singleton(0);
    if (!a->has_lo || !a->has_hi || !b->has_lo || !b->has_hi) return ci_full();
    tom_i128 q[4] = {a->lo / b->lo, a->lo / b->hi, a->hi / b->lo, a->hi / b->hi};
    tom_i128 lo = q[0], hi = q[0];
    for (int i = 1; i < 4; i++) {
        if (q[i] < lo) lo = q[i];
        if (q[i] > hi) hi = q[i];
    }
    I128 r = ci_full();
    r.has_lo = true;
    r.lo = lo;
    r.has_hi = true;
    r.hi = hi;
    return r;
}

static I128 ci_mod(const I128 *a, const I128 *b) {
    if (ci_contains_zero(b)) return ci_full();
    if (ci_is_zero(a)) return ci_singleton(0);
    I128 r = ci_full();
    if (b->has_lo && b->has_hi) {
        /* Borne par le module maximal du diviseur et le signe du
         * dividende : |reste| < |diviseur|, signe du dividende. */
        tom_i128 alo = b->lo < 0 ? -b->lo : b->lo;
        tom_i128 ahi = b->hi < 0 ? -b->hi : b->hi;
        tom_i128 bound = (alo > ahi ? alo : ahi) - 1;
        if (a->has_lo) {
            r.has_lo = true;
            r.lo = a->lo >= 0 ? 0 : (a->lo > -bound ? a->lo : -bound);
        } else {
            r.has_lo = true;
            r.lo = -bound;
        }
        if (a->has_hi) {
            r.has_hi = true;
            r.hi = a->hi <= 0 ? 0 : (a->hi < bound ? a->hi : bound);
        } else {
            r.has_hi = true;
            r.hi = bound;
        }
        return r;
    }
    /* Diviseur non borné des deux côtés : |reste| <= |dividende|. */
    if (a->has_lo) {
        r.has_lo = true;
        r.lo = a->lo < 0 ? a->lo : 0;
    }
    if (a->has_hi) {
        r.has_hi = true;
        r.hi = a->hi > 0 ? a->hi : 0;
    }
    return r;
}

static I128 comp_interval(const TomNode *e, const VarIntervals *vis, const TomResolution *res,
                          const TomTypes *ty, const TomNode *fn, const I128 *result_ci) {
    switch (e->kind) {
    case TOM_N_INT: {
        if (ty->node_type[e->id] != TOM_TY_INT) return ci_full();
        if (e->token->int_value > (uint64_t)INT64_MAX) return ci_full();
        return ci_singleton((tom_i128)(int64_t)e->token->int_value);
    }
    case TOM_N_IDENT: {
        if (ty->node_type[e->id] != TOM_TY_INT) return ci_full();
        /* EC-1 (§6.8) : `result` reçoit l'intervalle compositionnel de
         * l'expression de retour, calculé par build_pctx() — c'est lui
         * qui rend la division et le reste prouvables via `result`,
         * la liaison linéaire FACT_BIND ne couvrant que les formes
         * linéaires. */
        const TomSymbol *sym = tom_symbol_of(res, e);
        if (sym && sym->kind == TOM_SYM_RESULT && result_ci) return *result_ci;
        const VarInterval *vi = vi_get(vis, ident_key(res, e, fn));
        if (!vi) return ci_full();
        I128 r = ci_full();
        r.has_lo = vi->has_lo;
        r.lo = vi->lo;
        r.has_hi = vi->has_hi;
        r.hi = vi->hi;
        r.overflow = vi->overflow;
        return r;
    }
    case TOM_N_UNARY: {
        if (e->op != TOM_TK_MINUS) return ci_full();
        I128 sub = comp_interval(e->a, vis, res, ty, fn, result_ci);
        I128 r = ci_neg(&sub);
        r.overflow = sub.overflow;
        return r;
    }
    case TOM_N_BINARY: {
        if (e->op != TOM_TK_PLUS && e->op != TOM_TK_MINUS && e->op != TOM_TK_STAR &&
            e->op != TOM_TK_SLASH && e->op != TOM_TK_PERCENT)
            return ci_full();
        if (ty->node_type[e->id] != TOM_TY_INT) return ci_full();
        I128 a = comp_interval(e->a, vis, res, ty, fn, result_ci);
        I128 b = comp_interval(e->b, vis, res, ty, fn, result_ci);
        I128 r;
        switch (e->op) {
        case TOM_TK_PLUS: r = ci_add(&a, &b); break;
        case TOM_TK_MINUS: r = ci_sub(&a, &b); break;
        case TOM_TK_STAR: r = ci_mul(&a, &b); break;
        case TOM_TK_SLASH: r = ci_div(&a, &b); break;
        default: r = ci_mod(&a, &b); break;
        }
        r.overflow = a.overflow || b.overflow;
        return r;
    }
    default:
        return ci_full();
    }
}

/* Vrai si une variable Int mentionnée dans e a une borne marquée
 * « overflow » dans vis : R4 ne décide alors pas (§6.8, garde-fou). */
static bool expr_var_overflow(const TomNode *e, const VarIntervals *vis, const TomResolution *res,
                              const TomNode *fn) {
    if (!e) return false;
    if (e->kind == TOM_N_IDENT) {
        const VarInterval *vi = vi_get(vis, ident_key(res, e, fn));
        return vi && vi->overflow;
    }
    switch (e->kind) {
    case TOM_N_UNARY:
    case TOM_N_TRY:
    case TOM_N_MEMBER: return expr_var_overflow(e->a, vis, res, fn);
    case TOM_N_BINARY:
    case TOM_N_INDEX:
        return expr_var_overflow(e->a, vis, res, fn) || expr_var_overflow(e->b, vis, res, fn);
    case TOM_N_CALL:
        if (expr_var_overflow(e->a, vis, res, fn)) return true;
        for (size_t i = 0; i < e->list.count; i++)
            if (expr_var_overflow(e->list.items[i], vis, res, fn)) return true;
        return false;
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < e->list.count; i++)
            if (expr_var_overflow(e->list.items[i], vis, res, fn)) return true;
        return false;
    default: return false;
    }
}

/* Décision d'une comparaison depuis les intervalles de ses deux membres. */
static Pr ci_decide(const I128 *a, TomTokenKind op, const I128 *b) {
    if ((a->has_lo && a->has_hi && a->lo > a->hi) || (b->has_lo && b->has_hi && b->lo > b->hi))
        return PR_RUNTIME; /* intervalle vide : vacuité traitée en amont */
    switch (op) {
    case TOM_TK_LT:
        if (a->has_hi && b->has_lo && a->hi < b->lo) return PR_PROVED;
        if (a->has_lo && b->has_hi && a->lo >= b->hi) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_LE:
        if (a->has_hi && b->has_lo && a->hi <= b->lo) return PR_PROVED;
        if (a->has_lo && b->has_hi && a->lo > b->hi) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_GT:
        if (a->has_lo && b->has_hi && a->lo > b->hi) return PR_PROVED;
        if (a->has_hi && b->has_lo && a->hi <= b->lo) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_GE:
        if (a->has_lo && b->has_hi && a->lo >= b->hi) return PR_PROVED;
        if (a->has_hi && b->has_lo && a->hi < b->lo) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_EQ:
        if (a->has_lo && a->has_hi && b->has_lo && b->has_hi && a->lo == a->hi &&
            b->lo == b->hi && a->lo == b->lo)
            return PR_PROVED;
        if ((a->has_hi && b->has_lo && a->hi < b->lo) || (b->has_hi && a->has_lo && b->hi < a->lo))
            return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_NE:
        if ((a->has_hi && b->has_lo && a->hi < b->lo) || (b->has_hi && a->has_lo && b->hi < a->lo))
            return PR_PROVED;
        if (a->has_lo && a->has_hi && b->has_lo && b->has_hi && a->lo == a->hi &&
            b->lo == b->hi && a->lo == b->lo)
            return PR_FAILED;
        return PR_RUNTIME;
    default:
        return PR_RUNTIME;
    }
}



/* Décision directe : la comparaison est elle-même un fait (même forme
 * linéaire D). Renvoie l'origine du fait décisif, ou -1. */
static int direct_decide(const Lin *d, TomTokenKind op, const LinFact *facts, size_t nfacts,
                         Pr *out) {
    Range goal[2];
    size_t ng = op_ranges(op, goal);
    if (ng == 0) return -1;
    int refuting = -1;
    for (size_t i = 0; i < nfacts; i++) {
        if (!lin_equal(d, &facts[i].d)) continue;
        Range fr[2];
        size_t nf = op_ranges(facts[i].op, fr);
        bool subset = true;
        for (size_t j = 0; j < nf; j++) {
            bool in = false;
            for (size_t k = 0; k < ng; k++)
                if (range_contains(&goal[k], &fr[j])) in = true;
            if (!in) subset = false;
        }
        if (subset) {
            *out = PR_PROVED;
            return facts[i].origin;
        }
        bool disjoint = true;
        for (size_t j = 0; j < nf && disjoint; j++)
            for (size_t k = 0; k < ng; k++)
                if (ranges_overlap(&fr[j], &goal[k])) disjoint = false;
        if (disjoint && refuting < 0) refuting = facts[i].origin;
    }
    if (refuting >= 0) {
        *out = PR_FAILED;
        return refuting;
    }
    return -1;
}

static Pr interval_decide(const Lin *d, TomTokenKind op, const VarIntervals *vis) {
    I128 iv = lin_interval(d, vis);
    if (iv.overflow) return PR_RUNTIME;
    if (iv.has_lo && iv.has_hi && iv.lo > iv.hi) return PR_RUNTIME; /* vide : vacuité traitée avant */
    switch (op) {
    case TOM_TK_LT:
        if (iv.has_hi && iv.hi < 0) return PR_PROVED;
        if (iv.has_lo && iv.lo >= 0) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_LE:
        if (iv.has_hi && iv.hi <= 0) return PR_PROVED;
        if (iv.has_lo && iv.lo > 0) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_GT:
        if (iv.has_lo && iv.lo > 0) return PR_PROVED;
        if (iv.has_hi && iv.hi <= 0) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_GE:
        if (iv.has_lo && iv.lo >= 0) return PR_PROVED;
        if (iv.has_hi && iv.hi < 0) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_EQ:
        if (iv.has_lo && iv.has_hi && iv.lo == 0 && iv.hi == 0) return PR_PROVED;
        if ((iv.has_hi && iv.hi < 0) || (iv.has_lo && iv.lo > 0)) return PR_FAILED;
        return PR_RUNTIME;
    case TOM_TK_NE:
        if ((iv.has_hi && iv.hi < 0) || (iv.has_lo && iv.lo > 0)) return PR_PROVED;
        if (iv.has_lo && iv.has_hi && iv.lo == 0 && iv.hi == 0) return PR_FAILED;
        return PR_RUNTIME;
    default:
        return PR_RUNTIME;
    }
}

/* ------------------------------------------------------------------ */
/* Faits et sorties                                                     */

typedef struct {
    const TomNode *expr;
    bool neg;
    int origin;
    size_t amark, smark; /* nombres d'affectations / masquages au moment du fait */
} Fact;

typedef struct {
    Fact facts[48];
    size_t nfacts;
    uint32_t assigned[32];
    size_t na;
    struct {
        const char *name;
        uint32_t len;
    } shadow[32];
    size_t ns;
} Ctx;

typedef struct {
    const TomNode *ret_expr; /* NULL pour une sortie par `?` ou implicite */
    bool is_try;
    bool is_implicit;
    Ctx ctx;
} Exit;

typedef struct {
    Exit items[64];
    size_t n;
} Exits;

static void ctx_add_fact(Ctx *c, const TomNode *expr, bool neg, int origin) {
    if (c->nfacts >= 48) return;
    Fact *f = &c->facts[c->nfacts++];
    f->expr = expr;
    f->neg = neg;
    f->origin = origin;
    f->amark = c->na;
    f->smark = c->ns;
}

static void ctx_add_assigned(Ctx *c, uint32_t sym) {
    if (c->na < 32) c->assigned[c->na++] = sym;
}

static void ctx_add_shadow(Ctx *c, const char *name, uint32_t len) {
    if (c->ns < 32) {
        c->shadow[c->ns].name = name;
        c->shadow[c->ns].len = len;
        c->ns++;
    }
}

static void merge_assigned(Ctx *dst, const Ctx *src) {
    for (size_t i = dst->na; i < src->na && dst->na < 32; i++) dst->assigned[dst->na++] = src->assigned[i];
}

static void add_exit(Exits *ex, const TomNode *ret_expr, bool is_try, bool is_implicit,
                     const Ctx *ctx) {
    if (ex->n >= 64) return;
    Exit *e = &ex->items[ex->n++];
    e->ret_expr = ret_expr;
    e->is_try = is_try;
    e->is_implicit = is_implicit;
    e->ctx = *ctx;
}

static void collect_try_expr(const TomNode *e, const Ctx *ctx, Exits *ex) {
    if (!e) return;
    if (e->kind == TOM_N_TRY) {
        add_exit(ex, NULL, true, false, ctx);
        collect_try_expr(e->a, ctx, ex);
        return;
    }
    switch (e->kind) {
    case TOM_N_UNARY:
    case TOM_N_MEMBER: collect_try_expr(e->a, ctx, ex); break;
    case TOM_N_BINARY:
    case TOM_N_INDEX:
        collect_try_expr(e->a, ctx, ex);
        collect_try_expr(e->b, ctx, ex);
        break;
    case TOM_N_CALL:
        collect_try_expr(e->a, ctx, ex);
        for (size_t i = 0; i < e->list.count; i++) collect_try_expr(e->list.items[i], ctx, ex);
        break;
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < e->list.count; i++) collect_try_expr(e->list.items[i], ctx, ex);
        break;
    default: break;
    }
}

static const TomNode *assign_root(const TomNode *e) {
    while (e && (e->kind == TOM_N_MEMBER || e->kind == TOM_N_INDEX)) e = e->a;
    return e;
}

static void collect_pattern_names(const TomNode *pat, Ctx *ctx) {
    if (!pat) return;
    if (pat->kind == TOM_N_PAT_BIND) {
        if (!(pat->name_len == 1 && pat->name[0] == '_')) ctx_add_shadow(ctx, pat->name, pat->name_len);
        return;
    }
    if (pat->kind == TOM_N_PAT_VARIANT)
        for (size_t i = 0; i < pat->list.count; i++) collect_pattern_names(pat->list.items[i], ctx);
}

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
    case TOM_N_IF: {
        if (!n->has_else) return false;
        for (size_t i = 0; i < n->list.count; i++)
            if (!list_returns(&n->list.items[i]->list)) return false;
        return list_returns(&n->list2);
    }
    case TOM_N_WHILE:
        return n->a->kind == TOM_N_BOOL && n->a->bool_value && !list_contains_break(&n->list);
    case TOM_N_MATCH: {
        if (n->list.count == 0) return false;
        for (size_t i = 0; i < n->list.count; i++)
            if (!list_returns(&n->list.items[i]->list)) return false;
        return true;
    }
    case TOM_N_UNSAFE: return list_returns(&n->list);
    default: return false;
    }
}
static bool list_returns(const TomNodeList *l) {
    for (size_t i = 0; i < l->count; i++)
        if (stmt_returns(l->items[i])) return true;
    return false;
}

static void walk_list(Ctx *ctx, const TomNodeList *l, const TomResolution *res, Exits *ex) {
    Ctx cur = *ctx;
    for (size_t i = 0; i < l->count; i++) {
        const TomNode *n = l->items[i];
        switch (n->kind) {
        case TOM_N_CONTRACT:
            break;
        case TOM_N_LET:
            collect_try_expr(n->b, &cur, ex);
            ctx_add_shadow(&cur, n->name, n->name_len);
            break;
        case TOM_N_ASSIGN: {
            collect_try_expr(n->a, &cur, ex);
            collect_try_expr(n->b, &cur, ex);
            const TomNode *root = assign_root(n->a);
            if (root && root->kind == TOM_N_IDENT) {
                const TomSymbol *s = tom_symbol_of(res, root);
                if (s) ctx_add_assigned(&cur, s->id);
            }
            break;
        }
        case TOM_N_RETURN:
            collect_try_expr(n->a, &cur, ex);
            add_exit(ex, n->a, false, false, &cur);
            *ctx = cur;
            return; /* la suite de ce bloc est inaccessible */
        case TOM_N_EXPR_STMT:
            collect_try_expr(n->a, &cur, ex);
            break;
        case TOM_N_IF: {
            for (size_t b = 0; b < n->list.count; b++) {
                const TomNode *br = n->list.items[b];
                collect_try_expr(br->a, &cur, ex);
                Ctx bctx = cur;
                for (size_t j = 0; j < b; j++)
                    ctx_add_fact(&bctx, n->list.items[j]->a, true, FACT_IF);
                ctx_add_fact(&bctx, br->a, false, FACT_IF);
                walk_list(&bctx, &br->list, res, ex);
                merge_assigned(&cur, &bctx);
            }
            if (n->has_else) {
                Ctx ectx = cur;
                for (size_t j = 0; j < n->list.count; j++)
                    ctx_add_fact(&ectx, n->list.items[j]->a, true, FACT_IF);
                walk_list(&ectx, &n->list2, res, ex);
                merge_assigned(&cur, &ectx);
            }
            if (stmt_returns(n)) {
                *ctx = cur;
                return;
            }
            break;
        }
        case TOM_N_WHILE: {
            collect_try_expr(n->a, &cur, ex);
            Ctx bctx = cur;
            walk_list(&bctx, &n->list, res, ex);
            merge_assigned(&cur, &bctx);
            if (stmt_returns(n)) {
                *ctx = cur;
                return;
            }
            break;
        }
        case TOM_N_FOR: {
            collect_try_expr(n->a, &cur, ex);
            Ctx bctx = cur;
            ctx_add_shadow(&bctx, n->name, n->name_len);
            walk_list(&bctx, &n->list, res, ex);
            merge_assigned(&cur, &bctx);
            break;
        }
        case TOM_N_MATCH: {
            collect_try_expr(n->a, &cur, ex);
            for (size_t a = 0; a < n->list.count; a++) {
                const TomNode *arm = n->list.items[a];
                Ctx actx = cur;
                collect_pattern_names(arm->b, &actx);
                walk_list(&actx, &arm->list, res, ex);
                merge_assigned(&cur, &actx);
            }
            if (stmt_returns(n)) {
                *ctx = cur;
                return;
            }
            break;
        }
        case TOM_N_UNSAFE: {
            /* 0.6 (OD-079) : bloc transparent pour le vérificateur. */
            Ctx bctx = cur;
            walk_list(&bctx, &n->list, res, ex);
            merge_assigned(&cur, &bctx);
            if (stmt_returns(n)) {
                *ctx = cur;
                return;
            }
            break;
        }
        default:
            break;
        }
    }
    *ctx = cur;
}

/* ------------------------------------------------------------------ */
/* Contexte de preuve par sortie et évaluation d'une clause            */

typedef struct {
    Fact facts[64];
    size_t nfacts;
    LinFact linfacts[64];
    size_t nlin;
    VarIntervals vis;
    bool contradictory;
    bool has_if;
    /* EC-1 (§6.8) : intervalle compositionnel de l'expression de
     * retour, lié à `result` (absent pour une sortie par `?` ou
     * implicite, §6.5 : ret_expr vaut alors NULL). */
    I128 result_ci;
    bool has_result_ci;
} PCtx;

static void check_ident_valid(const TomNode *e, const Ctx *ctx, size_t amark, size_t smark,
                              const TomResolution *res, bool *ok) {
    if (!e || !*ok) return;
    if (e->kind == TOM_N_IDENT) {
        const TomSymbol *s = tom_symbol_of(res, e);
        if (!s || s->kind == TOM_SYM_FUNC || s->kind == TOM_SYM_BUILTIN ||
            s->kind == TOM_SYM_CTOR || s->kind == TOM_SYM_USER_CTOR ||
            s->kind == TOM_SYM_RESULT)
            return;
        for (size_t i = amark; i < ctx->na; i++)
            if (ctx->assigned[i] == s->id) {
                *ok = false;
                return;
            }
        for (size_t i = smark; i < ctx->ns; i++)
            if (ctx->shadow[i].len == e->name_len &&
                memcmp(ctx->shadow[i].name, e->name, e->name_len) == 0) {
                *ok = false;
                return;
            }
        return;
    }
    switch (e->kind) {
    case TOM_N_UNARY:
    case TOM_N_TRY:
    case TOM_N_MEMBER: check_ident_valid(e->a, ctx, amark, smark, res, ok); break;
    case TOM_N_BINARY:
    case TOM_N_INDEX:
        check_ident_valid(e->a, ctx, amark, smark, res, ok);
        check_ident_valid(e->b, ctx, amark, smark, res, ok);
        break;
    case TOM_N_CALL:
        check_ident_valid(e->a, ctx, amark, smark, res, ok);
        for (size_t i = 0; i < e->list.count; i++)
            check_ident_valid(e->list.items[i], ctx, amark, smark, res, ok);
        break;
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < e->list.count; i++)
            check_ident_valid(e->list.items[i], ctx, amark, smark, res, ok);
        break;
    default: break;
    }
}

static bool fact_valid(const Fact *f, const Ctx *ctx, const TomResolution *res) {
    bool ok = true;
    check_ident_valid(f->expr, ctx, f->amark, f->smark, res, &ok);
    return ok;
}

static void build_pctx(const Ctx *exit_ctx, const TomNode *const *reqs, size_t nreq,
                       const TomNode *ret_expr, const TomNode *fn, const TomResolution *res,
                       const TomTypes *ty, PCtx *out) {
    memset(out, 0, sizeof *out);
    for (size_t i = 0; i < nreq; i++) {
        Fact f = {reqs[i], false, FACT_REQ, 0, 0};
        if (exit_ctx && !fact_valid(&f, exit_ctx, res)) continue;
        if (out->nfacts < 64) out->facts[out->nfacts++] = f;
    }
    if (exit_ctx) {
        for (size_t i = 0; i < exit_ctx->nfacts; i++) {
            const Fact *f = &exit_ctx->facts[i];
            if (!fact_valid(f, exit_ctx, res)) continue;
            if (out->nfacts < 64) out->facts[out->nfacts++] = *f;
        }
    }
    for (size_t i = 0; i < out->nfacts; i++) {
        if (out->facts[i].origin == FACT_IF) out->has_if = true;
        expand_fact(out->facts[i].expr, out->facts[i].neg, out->facts[i].origin, res, ty, fn,
                    out->linfacts, &out->nlin, 64);
    }
    /* Liaison result == expression de retour (sortie normale, Int). */
    if (ret_expr && ty->fn_ret[fn->id] == TOM_TY_INT && out->nlin < 64) {
        Lin r;
        if (lin_from_expr(ret_expr, res, ty, fn, &r) && r.ok) {
            LinFact *f = &out->linfacts[out->nlin++];
            memset(&f->d, 0, sizeof f->d);
            f->d.ok = true;
            VarKey rk = {true, fn->id};
            lin_add_var(&f->d, rk, 1);
            lin_add(&f->d, &r, -1);
            f->op = TOM_TK_EQ;
            f->origin = FACT_BIND;
        }
    }
    out->contradictory = !build_intervals(out->linfacts, out->nlin, &out->vis);
    /* EC-1 (§6.8) : liaison compositionnelle de `result`. La liaison
     * linéaire ci-dessus (FACT_BIND) ne lie `result` que si
     * l'expression de retour est une forme linéaire ; pour un retour
     * non linéaire (division, reste, produit de variables…), `result`
     * n'avait aucun intervalle et R4 ne pouvait rien décider sur lui.
     * On calcule donc aussi l'intervalle compositionnel de
     * l'expression de retour, avec les intervalles de variables du
     * contexte, et comp_interval() le rend pour `result`. Sorties par
     * `?` et implicites : ret_expr vaut NULL, `result` reste sans
     * intervalle (§6.5) ; la liaison linéaire existante n'est pas
     * touchée. Faits contradictoires : pas de liaison — la vacuité
     * est traitée en amont et les intervalles du contexte sont vides. */
    if (!out->contradictory && ret_expr && ty->fn_ret[fn->id] == TOM_TY_INT) {
        out->result_ci = comp_interval(ret_expr, &out->vis, res, ty, fn, NULL);
        out->has_result_ci = true;
    }
}

/* ------------------------------------------------------------------ */
/* Garde R2 — sous-expressions marquées « débordement possible » (§6.3) */
/* Arbitrage EC-2, 2026-12-12 : le marquage du §6.3 est absolu. Si une  */
/* borne d'intervalle d'une (sous-)expression sort de la plage Int,    */
/* aucune preuve R2 ne peut l'utiliser — y compris quand la forme-     */
/* différence fait s'annuler symboliquement la variable concernée      */
/* (ex. `result + 1 > result` avec result pouvant valoir INT64_MAX :   */
/* la constante 1 restante ne prouve rien, l'addition elle-même peut   */
/* déborder à l'exécution).                                            */

/* Intervalle d'une forme linéaire où chaque variable vaut, à défaut
 * de fait, la plage Int pleine (borne basse absente = INT64_MIN,
 * borne haute absente = INT64_MAX) ; vrai si une variable porte la
 * marque overflow/empty ou si une borne calculée, en entiers exacts
 * (tom_i128), sort de [INT64_MIN, INT64_MAX]. */
static bool lin_marked_overflow(const Lin *f, const VarIntervals *vis) {
    tom_i128 lo = f->cst, hi = f->cst;
    for (size_t i = 0; i < f->n; i++) {
        const VarInterval *vi = vi_get(vis, f->vars[i]);
        if (vi && (vi->overflow || vi->empty)) return true;
        tom_i128 vlo = vi && vi->has_lo ? (tom_i128)vi->lo : (tom_i128)INT64_MIN;
        tom_i128 vhi = vi && vi->has_hi ? (tom_i128)vi->hi : (tom_i128)INT64_MAX;
        int32_t c = f->coeff[i];
        if (c > 0) {
            lo += (tom_i128)c * vlo;
            hi += (tom_i128)c * vhi;
        } else {
            lo += (tom_i128)c * vhi;
            hi += (tom_i128)c * vlo;
        }
    }
    return lo < (tom_i128)INT64_MIN || hi > (tom_i128)INT64_MAX;
}

/* Parcours récursif des sous-expressions arithmétiques d'un côté de
 * comparaison (nœuds binaires +, -, * et unaire -, le côté entier
 * lui-même et les feuilles compris) : vrai si l'une d'elles, dès que
 * sa forme linéaire est calculable, est marquée au sens ci-dessus. */
static bool side_marked_overflow(const TomNode *e, const VarIntervals *vis,
                                 const TomResolution *res, const TomTypes *ty,
                                 const TomNode *fn) {
    if (!e) return false;
    Lin f;
    if (lin_from_expr(e, res, ty, fn, &f) && f.ok && lin_marked_overflow(&f, vis))
        return true;
    if (e->kind == TOM_N_BINARY &&
        (e->op == TOM_TK_PLUS || e->op == TOM_TK_MINUS || e->op == TOM_TK_STAR))
        return side_marked_overflow(e->a, vis, res, ty, fn) ||
               side_marked_overflow(e->b, vis, res, ty, fn);
    if (e->kind == TOM_N_UNARY && e->op == TOM_TK_MINUS)
        return side_marked_overflow(e->a, vis, res, ty, fn);
    return false;
}

/* R4 (§6.8) : décide la comparaison `e` depuis les intervalles
 * compositionnels de ses deux membres. Garde-fous : Int seulement, et
 * aucune décision si une borne de variable porte le marqueur overflow
 * (l'erreur constante est déjà exclue en amont par const_error_in). */
static Pr r4_decide(const TomNode *e, const PCtx *ctx, const TomResolution *res,
                    const TomTypes *ty, const TomNode *fn) {
    if (ty->node_type[e->a->id] != TOM_TY_INT || ty->node_type[e->b->id] != TOM_TY_INT)
        return PR_RUNTIME;
    if (expr_var_overflow(e, &ctx->vis, res, fn)) return PR_RUNTIME;
    /* EC-1 : l'intervalle de `result`, quand build_pctx() l'a lié. */
    const I128 *result_ci = ctx->has_result_ci ? &ctx->result_ci : NULL;
    I128 a = comp_interval(e->a, &ctx->vis, res, ty, fn, result_ci);
    I128 b = comp_interval(e->b, &ctx->vis, res, ty, fn, result_ci);
    if (a.overflow || b.overflow) return PR_RUNTIME;
    return ci_decide(&a, e->op, &b);
}

static Pr prove_expr(const TomNode *e, const PCtx *ctx, const TomResolution *res,
                     const TomTypes *ty, const TomNode *fn, Use *use) {
    switch (e->kind) {
    case TOM_N_BOOL:
        use->r1 = true;
        return e->bool_value ? PR_PROVED : PR_FAILED;
    case TOM_N_BINARY:
        if (e->op == TOM_TK_KW_AND) {
            Pr a = prove_expr(e->a, ctx, res, ty, fn, use);
            Pr b = prove_expr(e->b, ctx, res, ty, fn, use);
            if (a == PR_PROVED && b == PR_PROVED) return PR_PROVED;
            if (a == PR_FAILED || b == PR_FAILED) return PR_FAILED;
            return PR_RUNTIME;
        }
        if (e->op == TOM_TK_KW_OR) {
            Pr a = prove_expr(e->a, ctx, res, ty, fn, use);
            Pr b = prove_expr(e->b, ctx, res, ty, fn, use);
            if (a == PR_PROVED || b == PR_PROVED) return PR_PROVED;
            if (a == PR_FAILED && b == PR_FAILED) return PR_FAILED;
            return PR_RUNTIME;
        }
        if (!is_compare_op(e->op)) return PR_RUNTIME;
        if (const_error_in(e, ty)) return PR_RUNTIME;
        /* 0.5 (OD-073) : le prouveur ne prouve aucune égalité
         * composite — une comparaison ==/!= dont un opérande est de
         * type Option, Result, Array ou utilisateur reste au mieux
         * RUNTIME_CHECKED, même si les formes linéaires ou constantes
         * évoluent. */
        if (e->op == TOM_TK_EQ || e->op == TOM_TK_NE) {
            TomTypeKind ka = tom_type_kind(ty->node_type[e->a->id]);
            TomTypeKind kb = tom_type_kind(ty->node_type[e->b->id]);
            if (ka == TOM_TYK_OPTION || ka == TOM_TYK_RESULT || ka == TOM_TYK_USER ||
                ka == TOM_TYK_ARRAY || kb == TOM_TYK_OPTION || kb == TOM_TYK_RESULT ||
                kb == TOM_TYK_USER || kb == TOM_TYK_ARRAY)
                return PR_RUNTIME;
        }
        {
            CVal cv = const_eval(e, ty);
            if (cv.kind == 1) {
                use->r1 = true;
                return cv.b ? PR_PROVED : PR_FAILED;
            }
            if (cv.kind == 4) return PR_RUNTIME;
        }
        {
            /* EC-2 (§6.3, arbitrage EC-2, 2026-12-12) : si un côté de
             * la comparaison contient une sous-expression marquée
             * « débordement possible », tout le bloc R2 est sauté
             * (ni décision directe ni décision par intervalles sur la
             * forme-différence, dont l'annulation symbolique masquait
             * le débordement) et l'on passe directement à R4, dont le
             * régime d'intervalles exacts (§6.8) est inchangé. */
            bool r2_marked = side_marked_overflow(e->a, &ctx->vis, res, ty, fn) ||
                             side_marked_overflow(e->b, &ctx->vis, res, ty, fn);
            Lin a, b;
            if (!r2_marked && lin_from_expr(e->a, res, ty, fn, &a) &&
                lin_from_expr(e->b, res, ty, fn, &b)) {
                Lin d = a;
                lin_add(&d, &b, -1);
                if (d.ok) {
                    Pr r;
                    int origin = direct_decide(&d, e->op, ctx->linfacts, ctx->nlin, &r);
                    if (origin >= 0) {
                        use->r2 = true;
                        if (origin == FACT_IF) use->r3 = true;
                        return r;
                    }
                    r = interval_decide(&d, e->op, &ctx->vis);
                    if (r != PR_RUNTIME) {
                        use->r2 = true;
                        if (ctx->has_if) use->r3 = true;
                        return r;
                    }
                }
            }
            /* R4 (§6.8) : le traitement linéaire a échoué ou n'a pas
             * décidé — intervalles compositionnels des deux membres. */
            Pr r4 = r4_decide(e, ctx, res, ty, fn);
            if (r4 != PR_RUNTIME) {
                use->r4 = true;
                if (ctx->has_if) use->r3 = true;
            }
            return r4;
        }
    case TOM_N_UNARY:
        if (e->op == TOM_TK_KW_NOT) {
            Pr a = prove_expr(e->a, ctx, res, ty, fn, use);
            if (a == PR_PROVED) return PR_FAILED;
            if (a == PR_FAILED) return PR_PROVED;
            return PR_RUNTIME;
        }
        return PR_RUNTIME;
    case TOM_N_IDENT: {
        if (ty->node_type[e->id] != TOM_TY_BOOL) return PR_RUNTIME;
        const TomSymbol *goal = tom_symbol_of(res, e);
        if (!goal) return PR_RUNTIME;
        for (size_t i = 0; i < ctx->nfacts; i++) {
            const TomNode *fe = ctx->facts[i].expr;
            bool neg = ctx->facts[i].neg;
            if (fe->kind == TOM_N_UNARY && fe->op == TOM_TK_KW_NOT) {
                fe = fe->a;
                neg = !neg;
            }
            if (fe->kind != TOM_N_IDENT) continue;
            const TomSymbol *fs = tom_symbol_of(res, fe);
            if (!fs || fs->id != goal->id || fs->kind != goal->kind) continue;
            if (ctx->facts[i].origin == FACT_IF) use->r3 = true;
            else use->r2 = true;
            return neg ? PR_FAILED : PR_PROVED;
        }
        return PR_RUNTIME;
    }
    default:
        return PR_RUNTIME;
    }
}

/* ------------------------------------------------------------------ */
/* Analyse PGO du corps (spec/pgo.md §3, 1.2, OD-096)                  */
/* Interprétation abstraite par intervalles sur le corps de chaque     */
/* fonction, zêta et lambda. Les intervalles réutilisent I128 et les   */
/* opérations compositionnelles ci_* de R4 (bornes absentes = infini) ; */
/* l'intervalle plein d'un type est sa plage finie. L'environnement est */
/* dynamique (clé = indice de symbole) ; une liaison absente vaut      */
/* l'intervalle plein de son type. Aucun diagnostic, aucun effet sur   */
/* les obligations : seuls out->pgo.by_node et les compteurs (pendant  */
/* les passages de marquage uniquement) sont produits.                 */

static tom_i128 piv_type_lo(TomType t) { return t == TOM_TY_UINT ? 0 : (tom_i128)INT64_MIN; }
static tom_i128 piv_type_hi(TomType t) {
    return t == TOM_TY_UINT ? (tom_i128)UINT64_MAX : (tom_i128)INT64_MAX;
}

static I128 piv_full_type(TomType t) {
    I128 r;
    memset(&r, 0, sizeof r);
    r.has_lo = true;
    r.lo = piv_type_lo(t);
    r.has_hi = true;
    r.hi = piv_type_hi(t);
    return r;
}

static I128 piv_full_for(TomType t) {
    if (t == TOM_TY_INT || t == TOM_TY_UINT) return piv_full_type(t);
    return ci_full();
}

/* Intersection avec la plage du type (une liaison ne tient que des
 * valeurs de son type : au-delà, l'opération productrice aurait levé
 * TOM-RUN-001/002 avant la liaison). */
static I128 piv_clamp_type(I128 a, TomType t) {
    tom_i128 lo = piv_type_lo(t), hi = piv_type_hi(t);
    if (!a.has_lo || a.lo < lo) {
        a.has_lo = true;
        a.lo = lo;
    }
    if (!a.has_hi || a.hi > hi) {
        a.has_hi = true;
        a.hi = hi;
    }
    if (a.lo > a.hi) return piv_full_type(t);
    return a;
}

static bool piv_contains_val(const I128 *a, tom_i128 v) {
    return (!a->has_lo || a->lo <= v) && (!a->has_hi || v <= a->hi);
}

static bool piv_within(const I128 *a, TomType t) {
    return a->has_lo && a->has_hi && a->lo >= piv_type_lo(t) && a->hi <= piv_type_hi(t);
}

static I128 piv_div(const I128 *a, const I128 *b, TomType t) {
    if (ci_contains_zero(b)) return piv_full_type(t);
    return ci_div(a, b);
}

static I128 piv_mod(const I128 *a, const I128 *b, TomType t) {
    if (ci_contains_zero(b)) return piv_full_type(t);
    return ci_mod(a, b);
}

static I128 piv_abs(const I128 *a) {
    I128 r = ci_full();
    r.has_lo = true;
    r.lo = 0;
    if (a->has_lo && a->lo > 0) r.lo = a->lo;
    else if (a->has_hi && a->hi < 0) r.lo = -a->hi;
    if (a->has_lo && a->has_hi) {
        tom_i128 alo = a->lo < 0 ? -a->lo : a->lo;
        tom_i128 ahi = a->hi < 0 ? -a->hi : a->hi;
        r.has_hi = true;
        r.hi = alo > ahi ? alo : ahi;
    }
    return r;
}

static I128 piv_op(TomTokenKind op, const I128 *a, const I128 *b, TomType t) {
    switch (op) {
    case TOM_TK_PLUS: return ci_add(a, b);
    case TOM_TK_MINUS: return ci_sub(a, b);
    case TOM_TK_STAR: return ci_mul(a, b);
    case TOM_TK_SLASH: return piv_div(a, b, t);
    default: return piv_mod(a, b, t);
    }
}

/* Condition de preuve de spec/pgo.md §2 pour une opération binaire. */
static bool piv_prove_binary(TomTokenKind op, TomType t, const I128 *a, const I128 *b,
                             const I128 *r) {
    if (!piv_within(r, t)) return false;
    if (op == TOM_TK_SLASH || op == TOM_TK_PERCENT) {
        if (piv_contains_val(b, 0)) return false;
        if (t == TOM_TY_INT && piv_contains_val(a, (tom_i128)INT64_MIN) &&
            piv_contains_val(b, -1))
            return false;
    }
    return true;
}

/* Environnement dynamique : intervalles par indice de symbole. */
typedef struct {
    uint32_t sym;
    TomType ty;
    I128 iv; /* toujours resserré à la plage de ty */
} PBind;

typedef struct {
    PBind *items;
    size_t n, cap;
} PEnv;

static void penv_free(PEnv *e) {
    free(e->items);
    e->items = NULL;
    e->n = 0;
    e->cap = 0;
}

static void penv_clone(PEnv *dst, const PEnv *src) {
    dst->items = NULL;
    dst->n = 0;
    dst->cap = 0;
    if (src->n == 0) return;
    dst->items = xrealloc(NULL, src->n * sizeof *dst->items);
    memcpy(dst->items, src->items, src->n * sizeof *dst->items);
    dst->n = src->n;
    dst->cap = src->n;
}

static I128 *penv_get(PEnv *e, uint32_t sym) {
    for (size_t i = 0; i < e->n; i++)
        if (e->items[i].sym == sym) return &e->items[i].iv;
    return NULL;
}

static void penv_set(PEnv *e, uint32_t sym, TomType ty, I128 iv) {
    iv = piv_clamp_type(iv, ty);
    for (size_t i = 0; i < e->n; i++) {
        if (e->items[i].sym == sym) {
            e->items[i].ty = ty;
            e->items[i].iv = iv;
            return;
        }
    }
    if (e->n == e->cap) {
        e->cap = e->cap ? e->cap * 2 : 16;
        e->items = xrealloc(e->items, e->cap * sizeof *e->items);
    }
    e->items[e->n].sym = sym;
    e->items[e->n].ty = ty;
    e->items[e->n].iv = iv;
    e->n++;
}

static bool penv_equal(const PEnv *a, const PEnv *b) {
    if (a->n != b->n) return false;
    for (size_t i = 0; i < a->n; i++) {
        const I128 *bv = NULL;
        TomType bty = TOM_TY_ERROR;
        for (size_t j = 0; j < b->n; j++)
            if (b->items[j].sym == a->items[i].sym) {
                bv = &b->items[j].iv;
                bty = b->items[j].ty;
            }
        if (!bv || bty != a->items[i].ty) return false;
        const I128 *av = &a->items[i].iv;
        if (av->has_lo != bv->has_lo || av->has_hi != bv->has_hi || av->lo != bv->lo ||
            av->hi != bv->hi)
            return false;
    }
    return true;
}

/* dst := enveloppe (borne à borne) de dst et src. Une liaison absente
 * d'un côté y vaut l'intervalle plein de son type. */
static void penv_join_into(PEnv *dst, const PEnv *src) {
    for (size_t i = 0; i < dst->n; i++) {
        I128 other = piv_full_type(dst->items[i].ty);
        for (size_t j = 0; j < src->n; j++)
            if (src->items[j].sym == dst->items[i].sym) other = src->items[j].iv;
        I128 *d = &dst->items[i].iv;
        if (!other.has_lo || !d->has_lo) d->has_lo = false;
        else if (other.lo < d->lo) d->lo = other.lo;
        if (!other.has_hi || !d->has_hi) d->has_hi = false;
        else if (other.hi > d->hi) d->hi = other.hi;
        *d = piv_clamp_type(*d, dst->items[i].ty);
    }
    for (size_t j = 0; j < src->n; j++) {
        bool found = false;
        for (size_t i = 0; i < dst->n; i++)
            if (dst->items[i].sym == src->items[j].sym) found = true;
        if (!found)
            penv_set(dst, src->items[j].sym, src->items[j].ty,
                     piv_full_type(src->items[j].ty));
    }
}

typedef struct {
    const TomResolution *res;
    const TomTypes *ty;
    TomVerification *out;
    bool *lambda_done; /* par id de nœud, taille nnodes */
} PgoA;

/* Type déclaré d'une liaison (via le nœud de déclaration du symbole). */
static TomType pgo_sym_type(const PgoA *a, uint32_t sym) {
    if (sym >= a->res->nsyms) return TOM_TY_ERROR;
    const TomSymbol *s = &a->res->syms[sym];
    if (!s->decl) return TOM_TY_ERROR;
    return a->ty->node_type[s->decl->id];
}

static I128 pgo_var_iv(const PgoA *a, PEnv *env, VarKey k) {
    if (k.is_result) return piv_full_type(TOM_TY_INT);
    I128 *iv = penv_get(env, k.id);
    if (iv) return *iv;
    TomType t = pgo_sym_type(a, k.id);
    if (t != TOM_TY_INT && t != TOM_TY_UINT) t = TOM_TY_INT;
    return piv_full_type(t);
}

/* Resserrement de l'environnement dynamique par un fait linéaire :
 * mêmes formules que tighten_one (division exacte à arrondi sûr),
 * sur des intervalles toujours finis (plages de types). Renvoie false
 * si le fait rend une liaison vide (faits contradictoires : on cesse
 * tout resserrement, l'environnement courant reste sain). */
static bool dyn_tighten_one(const LinFact *f, PEnv *env, const PgoA *a) {
    for (size_t i = 0; i < f->d.n; i++) {
        VarKey v = f->d.vars[i];
        if (v.is_result) continue;
        int32_t c = f->d.coeff[i];
        /* Intervalle du reste (d sans v). */
        I128 rest;
        memset(&rest, 0, sizeof rest);
        rest.has_lo = true;
        rest.has_hi = true;
        rest.lo = f->d.cst;
        rest.hi = f->d.cst;
        for (size_t j = 0; j < f->d.n; j++) {
            if (j == i) continue;
            I128 iv = pgo_var_iv(a, env, f->d.vars[j]);
            int32_t cj = f->d.coeff[j];
            if (cj > 0) {
                rest.lo += (tom_i128)cj * iv.lo;
                rest.hi += (tom_i128)cj * iv.hi;
            } else {
                rest.lo += (tom_i128)cj * iv.hi;
                rest.hi += (tom_i128)cj * iv.lo;
            }
        }
        TomType vt = pgo_sym_type(a, v.id);
        if (vt != TOM_TY_INT && vt != TOM_TY_UINT) vt = TOM_TY_INT;
        I128 cur = pgo_var_iv(a, env, v);
        if (f->op == TOM_TK_LE || f->op == TOM_TK_LT || f->op == TOM_TK_EQ) {
            tom_i128 lim = f->op == TOM_TK_LT ? -1 : 0;
            if (c > 0) {
                tom_i128 bnd = floor_div(lim - rest.lo, c);
                if (bnd < cur.hi) cur.hi = bnd;
            } else {
                tom_i128 bnd = ceil_div(rest.lo - lim, -(tom_i128)c);
                if (bnd > cur.lo) cur.lo = bnd;
            }
        }
        if (f->op == TOM_TK_GE || f->op == TOM_TK_GT || f->op == TOM_TK_EQ) {
            tom_i128 lim = f->op == TOM_TK_GT ? 1 : 0;
            if (c > 0) {
                tom_i128 bnd = ceil_div(lim - rest.hi, c);
                if (bnd > cur.lo) cur.lo = bnd;
            } else {
                tom_i128 bnd = floor_div(rest.hi - lim, -(tom_i128)c);
                if (bnd < cur.hi) cur.hi = bnd;
            }
        }
        if (cur.lo > cur.hi) return false;
        penv_set(env, v.id, vt, cur);
    }
    return true;
}

static void dyn_tighten(const LinFact *facts, size_t n, PEnv *env, const PgoA *a) {
    for (int iter = 0; iter < 32; iter++) {
        PEnv before;
        penv_clone(&before, env);
        bool ok = true;
        for (size_t i = 0; i < n && ok; i++) ok = dyn_tighten_one(&facts[i], env, a);
        bool changed = !penv_equal(&before, env);
        penv_free(&before);
        if (!ok || !changed) break;
    }
}

/* Resserre env par les faits d'une condition (négation si neg). */
static void pgo_tighten_cond(PgoA *a, PEnv *env, const TomNode *cond, bool neg,
                             const TomNode *fn) {
    LinFact facts[64];
    size_t n = 0;
    expand_fact(cond, neg, FACT_IF, a->res, a->ty, fn, facts, &n, 64);
    dyn_tighten(facts, n, env, a);
}

static void pgo_mark(PgoA *a, const TomNode *node, bool proven, bool marking) {
    if (!marking) return;
    a->out->pgo.total_ops++;
    if (proven) {
        a->out->pgo.proven_ops++;
        if (node->id < a->out->pgo.nnodes) a->out->pgo.by_node[node->id] = true;
    }
}

static I128 pgo_expr(PgoA *a, const TomNode *e, PEnv *env, bool marking, const TomNode *fn);
static void pgo_stmts(PgoA *a, const TomNodeList *l, PEnv *env, bool marking,
                      const TomNode *fn);

/* Corps d'une lambda, analysé au point de définition : paramètres
 * pleins, captures aux intervalles courants (spec/pgo.md §3.1). */
static void pgo_lambda_body(PgoA *a, const TomNode *lam, PEnv *env, bool marking,
                            const TomNode *fn) {
    PEnv lenv;
    memset(&lenv, 0, sizeof lenv);
    const TomCaptureList *cl = &a->res->captures[lam->id];
    for (size_t i = 0; i < cl->count; i++) {
        uint32_t sid = cl->syms[i];
        TomType t = pgo_sym_type(a, sid);
        if (t != TOM_TY_INT && t != TOM_TY_UINT) continue;
        I128 *cur = penv_get(env, sid);
        penv_set(&lenv, sid, t, cur ? *cur : piv_full_type(t));
    }
    for (size_t i = 0; i < lam->list.count; i++) {
        const TomNode *prm = lam->list.items[i];
        const TomSymbol *s = tom_symbol_of(a->res, prm);
        TomType t = a->ty->node_type[prm->id];
        if (s && (t == TOM_TY_INT || t == TOM_TY_UINT))
            penv_set(&lenv, s->id, t, piv_full_type(t));
    }
    if (lam->a) (void)pgo_expr(a, lam->a, &lenv, marking, fn);
    penv_free(&lenv);
    if (marking && lam->id < a->out->pgo.nnodes) a->lambda_done[lam->id] = true;
}

static I128 pgo_expr(PgoA *a, const TomNode *e, PEnv *env, bool marking, const TomNode *fn) {
    TomType t = a->ty->node_type[e->id];
    switch (e->kind) {
    case TOM_N_INT: {
        if (t == TOM_TY_UINT) return ci_singleton((tom_i128)e->token->int_value);
        if (t == TOM_TY_INT) {
            if (e->token->int_value > (uint64_t)INT64_MAX) return piv_full_type(TOM_TY_INT);
            return ci_singleton((tom_i128)(int64_t)e->token->int_value);
        }
        return ci_full();
    }
    case TOM_N_IDENT: {
        if (t != TOM_TY_INT && t != TOM_TY_UINT) return ci_full();
        const TomSymbol *s = tom_symbol_of(a->res, e);
        if (s && (s->kind == TOM_SYM_LOCAL || s->kind == TOM_SYM_PARAM)) {
            I128 *iv = penv_get(env, s->id);
            if (iv) return *iv;
        }
        return piv_full_type(t);
    }
    case TOM_N_UNARY: {
        if (e->op == TOM_TK_MINUS) {
            /* Cas neg_literal (OD-020) : le couple (moins unaire,
             * littéral) vaut exactement l'opposé de la valeur brute —
             * en particulier -9223372036854775808 vaut INT64_MIN. Le
             * littéral brut dépasse INT64_MAX : son intervalle
             * « plein » (piv_full_type) composé par ci_neg donnerait
             * [-INT64_MAX, 2^63], qui NE CONTIENT PAS la valeur réelle
             * INT64_MIN — l'analyse deviendrait non sûre (faux prouvé
             * sur -(-9223372036854775808), détecté par le fuzzing
             * différentiel de la 1.2). Court-circuit : singleton
             * exact, sans marquage (les backends émettent une
             * constante pour ce couple, pas une opération). */
            if (t == TOM_TY_INT && a->ty->neg_literal && a->ty->neg_literal[e->id] &&
                e->a && e->a->kind == TOM_N_INT) {
                uint64_t raw = e->a->token->int_value;
                if (raw <= (uint64_t)INT64_MAX + 1u)
                    return ci_singleton(-(tom_i128)raw);
                return ci_full();
            }
            I128 sub = pgo_expr(a, e->a, env, marking, fn);
            if (t == TOM_TY_INT) {
                pgo_mark(a, e, !piv_contains_val(&sub, (tom_i128)INT64_MIN), marking);
                /* L'image par ci_neg d'un intervalle fini peut sortir
                 * de la plage du type (borne haute 2^63 pour l'opposé
                 * de INT64_MIN) : resserrer à la plage du type — toute
                 * valeur réelle produite par un Int y tient, une
                 * erreur éventuelle étant levée avant la production. */
                return piv_clamp_type(ci_neg(&sub), TOM_TY_INT);
            }
            return ci_neg(&sub);
        }
        (void)pgo_expr(a, e->a, env, marking, fn);
        return ci_full();
    }
    case TOM_N_BINARY: {
        if (e->op == TOM_TK_PLUS || e->op == TOM_TK_MINUS || e->op == TOM_TK_STAR ||
            e->op == TOM_TK_SLASH || e->op == TOM_TK_PERCENT) {
            I128 x = pgo_expr(a, e->a, env, marking, fn);
            I128 y = pgo_expr(a, e->b, env, marking, fn);
            if (t != TOM_TY_INT && t != TOM_TY_UINT) return ci_full();
            I128 r = piv_op(e->op, &x, &y, t);
            pgo_mark(a, e, piv_prove_binary(e->op, t, &x, &y, &r), marking);
            return r;
        }
        (void)pgo_expr(a, e->a, env, marking, fn);
        (void)pgo_expr(a, e->b, env, marking, fn);
        return ci_full();
    }
    case TOM_N_CALL: {
        const TomSymbol *cs =
            e->a->kind == TOM_N_IDENT ? tom_symbol_of(a->res, e->a) : NULL;
        if (cs && cs->kind == TOM_SYM_BUILTIN &&
            (cs->builtin == TOM_B_ARRAY_LEN || cs->builtin == TOM_B_BYTE_LEN)) {
            for (size_t i = 0; i < e->list.count; i++)
                (void)pgo_expr(a, e->list.items[i], env, marking, fn);
            I128 r;
            memset(&r, 0, sizeof r);
            r.has_lo = true;
            r.lo = 0;
            r.has_hi = true;
            r.hi = (tom_i128)INT64_MAX;
            return r;
        }
        if (cs && cs->kind == TOM_SYM_BUILTIN && cs->builtin == TOM_B_ABS &&
            e->list.count == 1 && a->ty->node_type[e->list.items[0]->id] == TOM_TY_INT) {
            I128 x = pgo_expr(a, e->list.items[0], env, marking, fn);
            return piv_abs(&x);
        }
        (void)pgo_expr(a, e->a, env, marking, fn);
        for (size_t i = 0; i < e->list.count; i++)
            (void)pgo_expr(a, e->list.items[i], env, marking, fn);
        return piv_full_for(t);
    }
    case TOM_N_LAMBDA:
        pgo_lambda_body(a, e, env, marking, fn);
        return ci_full();
    case TOM_N_MEMBER:
        (void)pgo_expr(a, e->a, env, marking, fn);
        return piv_full_for(t);
    case TOM_N_INDEX:
        (void)pgo_expr(a, e->a, env, marking, fn);
        (void)pgo_expr(a, e->b, env, marking, fn);
        return piv_full_for(t);
    case TOM_N_ARRAY_LIT:
        for (size_t i = 0; i < e->list.count; i++)
            (void)pgo_expr(a, e->list.items[i], env, marking, fn);
        return ci_full();
    case TOM_N_TRY:
        (void)pgo_expr(a, e->a, env, marking, fn);
        return piv_full_for(t);
    case TOM_N_MATCH: {
        /* Défensif (match est une instruction en TOM) : bras dans des
         * copies de l'environnement, comme en instruction. */
        (void)pgo_expr(a, e->a, env, marking, fn);
        for (size_t i = 0; i < e->list.count; i++) {
            PEnv aenv;
            penv_clone(&aenv, env);
            pgo_stmts(a, &e->list.items[i]->list, &aenv, marking, fn);
            penv_free(&aenv);
        }
        return ci_full();
    }
    default:
        if (e->a) (void)pgo_expr(a, e->a, env, marking, fn);
        if (e->b) (void)pgo_expr(a, e->b, env, marking, fn);
        for (size_t i = 0; i < e->list.count; i++)
            (void)pgo_expr(a, e->list.items[i], env, marking, fn);
        return ci_full();
    }
}

/* Évalue les sous-expressions d'une cible membre/indexée (les
 * conteneurs restent opaques : aucun intervalle de liaison). */
static void pgo_target_subexprs(PgoA *a, const TomNode *target, PEnv *env, bool marking,
                                const TomNode *fn) {
    if (target->kind == TOM_N_MEMBER) {
        (void)pgo_expr(a, target->a, env, marking, fn);
    } else if (target->kind == TOM_N_INDEX) {
        (void)pgo_expr(a, target->a, env, marking, fn);
        (void)pgo_expr(a, target->b, env, marking, fn);
    }
}

static void pgo_stmt(PgoA *a, const TomNode *n, PEnv *env, bool marking, const TomNode *fn) {
    switch (n->kind) {
    case TOM_N_CONTRACT:
    case TOM_N_ZETA_CLAUSE:
    case TOM_N_BREAK:
    case TOM_N_CONTINUE:
        break;
    case TOM_N_LET: {
        I128 iv = n->b ? pgo_expr(a, n->b, env, marking, fn) : ci_full();
        const TomSymbol *s = tom_symbol_of(a->res, n);
        TomType t = a->ty->node_type[n->id];
        if (s && (t == TOM_TY_INT || t == TOM_TY_UINT)) penv_set(env, s->id, t, iv);
        break;
    }
    case TOM_N_ASSIGN: {
        const TomNode *target = n->a;
        TomType tt = a->ty->node_type[target->id];
        if (n->op == TOM_TK_ASSIGN) {
            pgo_target_subexprs(a, target, env, marking, fn);
            I128 iv = pgo_expr(a, n->b, env, marking, fn);
            if (target->kind == TOM_N_IDENT) {
                const TomSymbol *s = tom_symbol_of(a->res, target);
                if (s && (tt == TOM_TY_INT || tt == TOM_TY_UINT))
                    penv_set(env, s->id, tt, iv);
            }
            break;
        }
        TomTokenKind bop = n->op == TOM_TK_PLUS_ASSIGN    ? TOM_TK_PLUS
                           : n->op == TOM_TK_MINUS_ASSIGN ? TOM_TK_MINUS
                           : n->op == TOM_TK_STAR_ASSIGN  ? TOM_TK_STAR
                           : n->op == TOM_TK_SLASH_ASSIGN ? TOM_TK_SLASH
                                                          : TOM_TK_PERCENT;
        I128 tiv;
        const TomSymbol *tsym = NULL;
        if (target->kind == TOM_N_IDENT) {
            tsym = tom_symbol_of(a->res, target);
            I128 *cur = tsym ? penv_get(env, tsym->id) : NULL;
            tiv = cur ? *cur : piv_full_for(tt);
        } else {
            pgo_target_subexprs(a, target, env, marking, fn);
            tiv = piv_full_for(tt);
        }
        I128 y = pgo_expr(a, n->b, env, marking, fn);
        if (tt == TOM_TY_INT || tt == TOM_TY_UINT) {
            I128 r = piv_op(bop, &tiv, &y, tt);
            pgo_mark(a, n, piv_prove_binary(bop, tt, &tiv, &y, &r), marking);
            if (tsym) penv_set(env, tsym->id, tt, r);
        }
        break;
    }
    case TOM_N_RETURN:
        if (n->a) (void)pgo_expr(a, n->a, env, marking, fn);
        break;
    case TOM_N_EXPR_STMT:
        (void)pgo_expr(a, n->a, env, marking, fn);
        break;
    case TOM_N_IF: {
        PEnv entry;
        penv_clone(&entry, env);
        for (size_t i = 0; i < n->list.count; i++)
            (void)pgo_expr(a, n->list.items[i]->a, &entry, marking, fn);
        PEnv joined;
        memset(&joined, 0, sizeof joined);
        bool have = false;
        for (size_t i = 0; i < n->list.count; i++) {
            const TomNode *br = n->list.items[i];
            PEnv benv;
            penv_clone(&benv, &entry);
            for (size_t j = 0; j < i; j++)
                pgo_tighten_cond(a, &benv, n->list.items[j]->a, true, fn);
            pgo_tighten_cond(a, &benv, br->a, false, fn);
            pgo_stmts(a, &br->list, &benv, marking, fn);
            if (!have) {
                joined = benv;
                have = true;
            } else {
                penv_join_into(&joined, &benv);
                penv_free(&benv);
            }
        }
        if (n->has_else) {
            PEnv eenv;
            penv_clone(&eenv, &entry);
            for (size_t j = 0; j < n->list.count; j++)
                pgo_tighten_cond(a, &eenv, n->list.items[j]->a, true, fn);
            pgo_stmts(a, &n->list2, &eenv, marking, fn);
            if (!have) {
                joined = eenv;
                have = true;
            } else {
                penv_join_into(&joined, &eenv);
                penv_free(&eenv);
            }
        } else {
            if (!have) {
                penv_clone(&joined, &entry);
                have = true;
            } else {
                penv_join_into(&joined, &entry);
            }
        }
        penv_free(&entry);
        penv_free(env);
        *env = joined;
        break;
    }
    case TOM_N_WHILE: {
        PEnv entry, head;
        penv_clone(&entry, env);
        penv_clone(&head, &entry);
        for (int iter = 0; iter < 16; iter++) {
            PEnv body;
            penv_clone(&body, &head);
            pgo_tighten_cond(a, &body, n->a, false, fn);
            pgo_stmts(a, &n->list, &body, false, fn);
            PEnv nh;
            penv_clone(&nh, &entry);
            penv_join_into(&nh, &body);
            penv_free(&body);
            /* Élargissement : toute borne instable part à la plage du type. */
            for (size_t i = 0; i < nh.n; i++) {
                I128 *hb = penv_get(&head, nh.items[i].sym);
                I128 *nb = &nh.items[i].iv;
                if (!hb) {
                    *nb = piv_full_type(nh.items[i].ty);
                    continue;
                }
                if (nb->has_lo != hb->has_lo || nb->lo != hb->lo) {
                    nb->has_lo = true;
                    nb->lo = piv_type_lo(nh.items[i].ty);
                }
                if (nb->has_hi != hb->has_hi || nb->hi != hb->hi) {
                    nb->has_hi = true;
                    nb->hi = piv_type_hi(nh.items[i].ty);
                }
            }
            bool same = penv_equal(&nh, &head);
            penv_free(&head);
            head = nh;
            if (same) break;
        }
        /* Passage de marquage unique, tête convergée resserrée par la condition. */
        (void)pgo_expr(a, n->a, &head, marking, fn);
        PEnv fbody;
        penv_clone(&fbody, &head);
        pgo_tighten_cond(a, &fbody, n->a, false, fn);
        pgo_stmts(a, &n->list, &fbody, marking, fn);
        penv_free(&fbody);
        penv_free(&entry);
        penv_free(env);
        *env = head;
        break;
    }
    case TOM_N_FOR: {
        (void)pgo_expr(a, n->a, env, marking, fn);
        PEnv entry, head;
        penv_clone(&entry, env);
        penv_clone(&head, &entry);
        for (int iter = 0; iter < 16; iter++) {
            PEnv body;
            penv_clone(&body, &head);
            pgo_stmts(a, &n->list, &body, false, fn);
            PEnv nh;
            penv_clone(&nh, &entry);
            penv_join_into(&nh, &body);
            penv_free(&body);
            for (size_t i = 0; i < nh.n; i++) {
                I128 *hb = penv_get(&head, nh.items[i].sym);
                I128 *nb = &nh.items[i].iv;
                if (!hb) {
                    *nb = piv_full_type(nh.items[i].ty);
                    continue;
                }
                if (nb->has_lo != hb->has_lo || nb->lo != hb->lo) {
                    nb->has_lo = true;
                    nb->lo = piv_type_lo(nh.items[i].ty);
                }
                if (nb->has_hi != hb->has_hi || nb->hi != hb->hi) {
                    nb->has_hi = true;
                    nb->hi = piv_type_hi(nh.items[i].ty);
                }
            }
            bool same = penv_equal(&nh, &head);
            penv_free(&head);
            head = nh;
            if (same) break;
        }
        PEnv fbody;
        penv_clone(&fbody, &head);
        pgo_stmts(a, &n->list, &fbody, marking, fn);
        penv_free(&fbody);
        penv_free(&entry);
        penv_free(env);
        *env = head;
        break;
    }
    case TOM_N_MATCH: {
        (void)pgo_expr(a, n->a, env, marking, fn);
        PEnv entry;
        penv_clone(&entry, env);
        PEnv joined;
        memset(&joined, 0, sizeof joined);
        bool have = false;
        for (size_t i = 0; i < n->list.count; i++) {
            PEnv aenv;
            penv_clone(&aenv, &entry);
            /* Liaisons de motif : intervalle plein — elles sont absentes
             * de l'environnement, ce qui vaut plein à la lecture. */
            pgo_stmts(a, &n->list.items[i]->list, &aenv, marking, fn);
            if (!have) {
                joined = aenv;
                have = true;
            } else {
                penv_join_into(&joined, &aenv);
                penv_free(&aenv);
            }
        }
        penv_free(&entry);
        if (have) {
            penv_free(env);
            *env = joined;
        }
        break;
    }
    case TOM_N_UNSAFE:
        pgo_stmts(a, &n->list, env, marking, fn);
        break;
    default:
        if (n->a) (void)pgo_expr(a, n->a, env, marking, fn);
        if (n->b) (void)pgo_expr(a, n->b, env, marking, fn);
        break;
    }
}

static void pgo_stmts(PgoA *a, const TomNodeList *l, PEnv *env, bool marking,
                      const TomNode *fn) {
    for (size_t i = 0; i < l->count; i++) {
        const TomNode *n = l->items[i];
        pgo_stmt(a, n, env, marking, fn);
        /* Après un return/break/continue, la suite du bloc est
         * inaccessible : l'environnement ne doit pas en dépendre. */
        if (n->kind == TOM_N_RETURN || n->kind == TOM_N_BREAK || n->kind == TOM_N_CONTINUE)
            break;
    }
}

/* Analyse d'une fonction ou d'une zêta : paramètres pleins, puis
 * resserrement par les faits des requires (spec/pgo.md §3.1). */
static void pgo_analyze_fn(PgoA *a, const TomNode *fn) {
    PEnv env;
    memset(&env, 0, sizeof env);
    for (size_t i = 0; i < fn->list.count; i++) {
        const TomNode *prm = fn->list.items[i];
        const TomSymbol *s = tom_symbol_of(a->res, prm);
        TomType t = a->ty->node_type[prm->id];
        if (s && (t == TOM_TY_INT || t == TOM_TY_UINT))
            penv_set(&env, s->id, t, piv_full_type(t));
    }
    for (size_t i = 0; i < fn->list2.count; i++) {
        const TomNode *c = fn->list2.items[i];
        if (c->kind != TOM_N_CONTRACT || !c->is_requires) continue;
        LinFact facts[64];
        size_t n = 0;
        expand_fact(c->a, false, FACT_REQ, a->res, a->ty, fn, facts, &n, 64);
        dyn_tighten(facts, n, &env, a);
    }
    pgo_stmts(a, &fn->list2, &env, true, fn);
    penv_free(&env);
}

/* ------------------------------------------------------------------ */
/* Passe 5                                                             */

static const char *level_for(TomProofStatus st, bool is_requires) {
    switch (st) {
    case TOM_PROOF_FAILED: return "P0";
    case TOM_PROOF_UNKNOWN: return "P1";
    case TOM_PROOF_RUNTIME_CHECKED: return is_requires ? "P2" : "P3";
    case TOM_PROOF_PROVED: return is_requires ? "P4" : "P5";
    }
    return "P2";
}

static void format_rules(const Use *u, char *buf, size_t n) {
    buf[0] = '\0';
    size_t k = 0;
    const char *names[4] = {"R1", "R2", "R3", "R4"};
    bool flags[4] = {u->r1, u->r2, u->r3, u->r4};
    for (int i = 0; i < 4; i++) {
        if (!flags[i]) continue;
        if (k > 0 && k + 1 < n) buf[k++] = ',';
        size_t m = strlen(names[i]);
        if (k + m < n) {
            memcpy(buf + k, names[i], m);
            k += m;
        }
    }
    buf[k] = '\0';
}

static int by_clause_start(const void *pa, const void *pb) {
    const TomObligation *a = pa, *b = pb;
    uint32_t sa = a->clause->token ? a->clause->token->span.start : a->clause->span.start;
    uint32_t sb = b->clause->token ? b->clause->token->span.start : b->clause->span.start;
    if (sa != sb) return sa < sb ? -1 : 1;
    return 0;
}

int tom_verify(const TomAst *ast, const TomResolution *res, const TomTypes *types,
               const unsigned char *src, size_t src_len, const char *file,
               TomVerification *out, TomDiagList *diags) {
    (void)file;
    memset(out, 0, sizeof *out);
    const TomNodeList *items = &ast->root->list;
    for (size_t fi = 0; fi < items->count; fi++) {
        const TomNode *fn = items->items[fi];
        /* ZÊTA : les clauses des zêtas forment des obligations comme
         * celles des fonctions (spec/zeta.md §2). */
        if (fn->kind != TOM_N_FUNC && fn->kind != TOM_N_ZETA_DECL) continue;
        const TomNode *clauses[64];
        size_t nclauses = 0;
        for (size_t i = 0; i < fn->list2.count && nclauses < 64; i++)
            if (fn->list2.items[i]->kind == TOM_N_CONTRACT) clauses[nclauses++] = fn->list2.items[i];
        if (nclauses == 0) continue;
        const TomNode *req_exprs[64];
        size_t nreq = 0;
        bool has_ensures = false;
        for (size_t i = 0; i < nclauses; i++) {
            if (clauses[i]->is_requires) req_exprs[nreq++] = clauses[i]->a;
            else has_ensures = true;
        }
        Exits ex;
        memset(&ex, 0, sizeof ex);
        if (has_ensures) {
            Ctx ctx;
            memset(&ctx, 0, sizeof ctx);
            walk_list(&ctx, &fn->list2, res, &ex);
            if (types->fn_ret[fn->id] == TOM_TY_UNIT && !list_returns(&fn->list2)) {
                Ctx ectx;
                memset(&ectx, 0, sizeof ectx);
                add_exit(&ex, NULL, false, true, &ectx);
            }
        }
        size_t prev_req = 0; /* nombre de `requires` avant la clause courante */
        for (size_t ci = 0; ci < nclauses; ci++) {
            const TomNode *cl = clauses[ci];
            TomProofStatus status;
            Use use;
            memset(&use, 0, sizeof use);
            bool vacuous = false;
            if (cl->is_requires) {
                PCtx pc;
                build_pctx(NULL, req_exprs, prev_req, NULL, fn, res, types, &pc);
                prev_req++;
                Pr r = prove_expr(cl->a, &pc, res, types, fn, &use);
                if (pc.contradictory) {
                    status = TOM_PROOF_PROVED;
                    vacuous = true;
                    use.r2 = true;
                } else if (r == PR_PROVED) status = TOM_PROOF_PROVED;
                else if (r == PR_FAILED) status = TOM_PROOF_FAILED;
                else {
                    /* RUNTIME_CHECKED : aucune règle n'a établi le statut,
                     * les règles partielles ne sont pas créditées. */
                    status = TOM_PROOF_RUNTIME_CHECKED;
                    memset(&use, 0, sizeof use);
                }
            } else {
                bool any_failed = false, all_proved = ex.n > 0;
                bool all_vacuous = ex.n > 0;
                Use use_all;
                memset(&use_all, 0, sizeof use_all);
                Use use_fail;
                memset(&use_fail, 0, sizeof use_fail);
                for (size_t ei = 0; ei < ex.n; ei++) {
                    PCtx pc;
                    build_pctx(&ex.items[ei].ctx, req_exprs, nreq, ex.items[ei].ret_expr, fn,
                               res, types, &pc);
                    Use eu;
                    memset(&eu, 0, sizeof eu);
                    Pr r = prove_expr(cl->a, &pc, res, types, fn, &eu);
                    if (pc.contradictory) {
                        eu.r2 = true;
                        r = PR_PROVED;
                    } else {
                        all_vacuous = false;
                    }
                    if (r == PR_FAILED) {
                        any_failed = true;
                        use_fail.r1 = use_fail.r1 || eu.r1;
                        use_fail.r2 = use_fail.r2 || eu.r2;
                        use_fail.r3 = use_fail.r3 || eu.r3;
                        use_fail.r4 = use_fail.r4 || eu.r4;
                    }
                    if (r != PR_PROVED) all_proved = false;
                    use_all.r1 = use_all.r1 || eu.r1;
                    use_all.r2 = use_all.r2 || eu.r2;
                    use_all.r3 = use_all.r3 || eu.r3;
                    use_all.r4 = use_all.r4 || eu.r4;
                }
                if (any_failed) {
                    status = TOM_PROOF_FAILED;
                    use = use_fail;
                } else if (all_proved) {
                    status = TOM_PROOF_PROVED;
                    use = use_all;
                    vacuous = all_vacuous;
                } else {
                    status = TOM_PROOF_RUNTIME_CHECKED;
                }
            }
            if (out->count == out->cap) {
                out->cap = out->cap ? out->cap * 2 : 16;
                out->items = xrealloc(out->items, out->cap * sizeof *out->items);
            }
            TomObligation *ob = &out->items[out->count++];
            memset(ob, 0, sizeof *ob);
            ob->fn = fn;
            ob->clause = cl;
            ob->is_requires = cl->is_requires;
            ob->status = status;
            snprintf(ob->level, sizeof ob->level, "%s", level_for(status, cl->is_requires));
            format_rules(&use, ob->rules, sizeof ob->rules);
            if (status == TOM_PROOF_PROVED) {
                if (vacuous)
                    snprintf(ob->reason, sizeof ob->reason,
                             "faits contradictoires : sortie inatteignable");
                else if (use.r1 && !use.r2)
                    snprintf(ob->reason, sizeof ob->reason, "constante vraie");
                else
                    snprintf(ob->reason, sizeof ob->reason,
                             "intervalles : comparaison toujours vraie");
            } else if (status == TOM_PROOF_FAILED) {
                if (use.r1 && !use.r2)
                    snprintf(ob->reason, sizeof ob->reason, "constante fausse");
                else
                    snprintf(ob->reason, sizeof ob->reason,
                             "intervalles : comparaison toujours fausse");
            }
            ob->clause_text =
                clause_text(src, src_len, cl->a->span.start, cl->a->span.end);
            if (status == TOM_PROOF_FAILED) {
                TomSpan span = cl->token ? cl->token->span : cl->span;
                tom_diag_add(diags, "TOM-VERIFY-002", TOM_SEV_WARNING, span,
                             "corriger la clause ou le corps de la fonction ; le détail "
                             "(fonction, clause, règle) figure dans le rapport "
                             "« tomc check --contracts »",
                             "obligation de contrat prouvée fausse dans « %.*s » : %s %s",
                             (int)fn->name_len, fn->name,
                             cl->is_requires ? "requires" : "ensures", ob->clause_text);
            }
        }
    }
    if (out->count > 1)
        qsort(out->items, out->count, sizeof *out->items, by_clause_start);
    out->obligations = out->count;
    /* Analyse PGO (spec/pgo.md §3) : inconditionnelle — elle couvre
     * aussi les fonctions et zêtas sans clause de contrat, les
     * méthodes d'implémentations et les lambdas. */
    out->pgo.nnodes = types->nnodes;
    out->pgo.by_node = calloc(out->pgo.nnodes ? out->pgo.nnodes : 1, sizeof *out->pgo.by_node);
    if (!out->pgo.by_node) exit(70);
    {
        PgoA pa;
        memset(&pa, 0, sizeof pa);
        pa.res = res;
        pa.ty = types;
        pa.out = out;
        pa.lambda_done = calloc(types->nnodes ? types->nnodes : 1, sizeof *pa.lambda_done);
        if (!pa.lambda_done) exit(70);
        for (size_t i = 0; i < ast->count; i++) {
            const TomNode *node = ast->nodes[i];
            if ((node->kind == TOM_N_FUNC || node->kind == TOM_N_ZETA_DECL) &&
                node->list2.count > 0)
                pgo_analyze_fn(&pa, node);
        }
        /* Lambdas jamais atteintes par un corps analysé (p. ex. dans
         * une déclaration de chaîne) : analysées isolément, captures
         * et paramètres pleins. */
        for (size_t i = 0; i < ast->count; i++) {
            const TomNode *node = ast->nodes[i];
            if (node->kind == TOM_N_LAMBDA && node->id < types->nnodes &&
                !pa.lambda_done[node->id]) {
                PEnv empty;
                memset(&empty, 0, sizeof empty);
                pgo_lambda_body(&pa, node, &empty, true, node);
                penv_free(&empty);
            }
        }
        free(pa.lambda_done);
    }
    return 1;
}

bool tom_pgo_proven(const TomVerification *v, uint32_t node_id) {
    if (!v || !v->pgo.by_node || node_id >= v->pgo.nnodes) return false;
    return v->pgo.by_node[node_id];
}

void tom_verification_free(TomVerification *v) {
    for (size_t i = 0; i < v->count; i++) free(v->items[i].clause_text);
    free(v->items);
    free(v->pgo.by_node);
    memset(v, 0, sizeof *v);
}
