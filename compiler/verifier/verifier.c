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
    dst->cst += sign * src->cst;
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
            /* D <= 0 (ou <= -1 pour <) */
            tom_i128 lim = f->op == TOM_TK_LT ? -1 : 0;
            if (c > 0) {
                if (rest.has_lo) apply_hi(vi, lim - rest.lo);
            } else {
                if (rest.has_lo) apply_lo(vi, rest.lo - lim);
            }
        }
        if (f->op == TOM_TK_GE || f->op == TOM_TK_GT || f->op == TOM_TK_EQ) {
            tom_i128 lim = f->op == TOM_TK_GT ? 1 : 0;
            if (c > 0) {
                if (rest.has_hi) apply_lo(vi, lim - rest.hi);
            } else {
                if (rest.has_hi) apply_hi(vi, rest.hi - lim);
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
    bool r1, r2, r3;
} Use;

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
            Lin a, b;
            if (!lin_from_expr(e->a, res, ty, fn, &a) || !lin_from_expr(e->b, res, ty, fn, &b))
                return PR_RUNTIME;
            Lin d = a;
            lin_add(&d, &b, -1);
            if (!d.ok) return PR_RUNTIME;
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
            }
            return r;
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
    const char *names[3] = {"R1", "R2", "R3"};
    bool flags[3] = {u->r1, u->r2, u->r3};
    for (int i = 0; i < 3; i++) {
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
                    }
                    if (r != PR_PROVED) all_proved = false;
                    use_all.r1 = use_all.r1 || eu.r1;
                    use_all.r2 = use_all.r2 || eu.r2;
                    use_all.r3 = use_all.r3 || eu.r3;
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
    return 1;
}

void tom_verification_free(TomVerification *v) {
    for (size_t i = 0; i < v->count; i++) free(v->items[i].clause_text);
    free(v->items);
    memset(v, 0, sizeof *v);
}
