/* TOM — couche TOM Optimizer (1.5, OD-099, spec/optimizer.md).
 *
 * Opère sur la forme textuelle canonique des instructions
 * (spec/ir.md §4), comme le backend LLVM : le module IR est la
 * représentation partagée, l'Optimizer la transforme une seule fois
 * pour tous ses consommateurs.
 *
 * Pliage de constantes (OPT-F) : une instruction dont les opérandes
 * sont des temporaires définis par des « const » de la même fonction
 * est remplacée par la constante résultat. L'arithmétique entière
 * vérifiée n'est pliée que si l'opération ne peut pas échouer,
 * jugée en arithmétique élargie exacte (__int128 / __uint128_t) :
 * débordement, diviseur nul, INT64_MIN / -1 et négation de
 * INT64_MIN laissent l'instruction intacte, et l'erreur
 * TOM-RUN-001/002 reste levée à l'exécution (OPT-F-02). Les formes
 * natives « n » (non fautives par construction, OD-096) et les
 * flottants (IEEE-754) se plient librement (OPT-F-03/04) ; la
 * constante Float est réémise en « %a », le format de l'IR, qui se
 * relit à l'identique.
 *
 * Élimination de code mort (OPT-D) : blocs inaccessibles depuis
 * « entry » après pliage des branchements (OPT-D-01), puis
 * instructions à résultat inutilisé de la seule liste blanche
 * OPT-D-02 (const, load, arithmétique native et flottante,
 * cmp/eq/not, get.tag/get.field), itérée jusqu'à point fixe. Les
 * exclusions d'OPT-D-03 (arithmétique vérifiée, get.index, appels,
 * retain/release, constructions make, store, set, detach,
 * check.contract, alloc) ne sont jamais supprimées. */

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "optimizer.h"

/* Arithmétique élargie exacte pour les gardes d'OPT-F-02 : même
 * parade que le vérificateur (compiler/verifier/verifier.c). */
#if defined(__SIZEOF_INT128__)
__extension__ typedef __int128 opt_i128;
__extension__ typedef unsigned __int128 opt_u128;
#else
#error "l'Optimizer exige __int128 (GCC ou Clang)"
#endif

static char *xstrdup2(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (!p) exit(70);
    memcpy(p, s, n);
    return p;
}

static char *xstrndup2(const char *s, size_t n) {
    char *p = malloc(n + 1);
    if (!p) exit(70);
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

static bool starts(const char *s, const char *prefix) {
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

/* ------------------------------------------------------------------ */
/* Valeurs constantes connues                                          */

enum { CV_NONE, CV_INT, CV_UINT, CV_FLOAT, CV_BOOL, CV_STRING };

typedef struct {
    int kind;
    int64_t i;
    uint64_t u;
    double d;
    bool b;
    char *s; /* littéral chaîne complet, guillemets compris (CV_STRING) */
} CVal;

typedef struct {
    char *reg;
    CVal v;
} CEnt;

typedef struct {
    CEnt *items;
    size_t n, cap;
} CTab;

static void ctab_set(CTab *t, const char *reg, const CVal *v) {
    for (size_t i = 0; i < t->n; i++) {
        if (!strcmp(t->items[i].reg, reg)) {
            free(t->items[i].v.s);
            t->items[i].v = *v;
            t->items[i].v.s = v->s ? xstrdup2(v->s) : NULL;
            return;
        }
    }
    if (t->n == t->cap) {
        t->cap = t->cap ? t->cap * 2 : 32;
        t->items = realloc(t->items, t->cap * sizeof *t->items);
        if (!t->items) exit(70);
    }
    t->items[t->n].reg = xstrdup2(reg);
    t->items[t->n].v = *v;
    t->items[t->n].v.s = v->s ? xstrdup2(v->s) : NULL;
    t->n++;
}

static const CVal *ctab_get(const CTab *t, const char *reg) {
    for (size_t i = 0; i < t->n; i++)
        if (!strcmp(t->items[i].reg, reg)) return &t->items[i].v;
    return NULL;
}

static void ctab_free(CTab *t) {
    for (size_t i = 0; i < t->n; i++) {
        free(t->items[i].reg);
        free(t->items[i].v.s);
    }
    free(t->items);
    t->items = NULL;
    t->n = t->cap = 0;
}

/* ------------------------------------------------------------------ */
/* Analyse lexicale minimale des instructions                          */

/* Si l'instruction est une affectation « %lhs = <rhs> », rend le
 * pointeur sur <rhs> et écrit la longueur de %lhs dans *lhs_len. */
static const char *assign_rhs(const char *text, size_t *lhs_len) {
    if (text[0] != '%') return NULL;
    const char *sp = strchr(text, ' ');
    if (!sp || sp[1] != '=' || sp[2] != ' ') return NULL;
    *lhs_len = (size_t)(sp - text);
    return sp + 3;
}

/* Premier mot de s (jusqu'à l'espace), copié dans buf. */
static void first_word(const char *s, char *buf, size_t cap) {
    size_t n = 0;
    while (s[n] && s[n] != ' ' && n + 1 < cap) n++;
    memcpy(buf, s, n);
    buf[n] = '\0';
}

/* Registres « %... » présents dans s[0..len) : au plus cap, rendus
 * comme chaînes allouées (à libérer). */
static size_t scan_regs(const char *s, size_t len, char **out, size_t cap) {
    size_t n = 0;
    for (size_t i = 0; i < len && n < cap; i++) {
        if (s[i] != '%') continue;
        size_t j = i + 1;
        while (j < len && ((s[j] >= 'a' && s[j] <= 'z') || (s[j] >= '0' && s[j] <= '9'))) j++;
        if (j == i + 1) continue;
        out[n++] = xstrndup2(s + i, j - i);
        i = j - 1;
    }
    return n;
}

/* Analyse « %t = const <littéral> : <Type> ». Le type est le mot qui
 * suit le DERNIER « : » (les littéraux chaînes peuvent contenir
 * « : »). Rend false si la forme ou le type ne sont pas reconnus. */
static bool parse_const(const char *rhs, CVal *v) {
    if (!starts(rhs, "const ")) return false;
    const char *lit = rhs + 6;
    const char *last = NULL;
    for (const char *q = lit; (q = strstr(q, " : ")) != NULL; q++) last = q;
    if (!last || last == lit) return false;
    const char *type = last + 3;
    if (strchr(type, ' ') || strchr(type, '@')) return false;
    char *litstr = xstrndup2(lit, (size_t)(last - lit));
    bool ok = true;
    memset(v, 0, sizeof *v);
    if (!strcmp(type, "Int")) {
        char *end = NULL;
        long long x = strtoll(litstr, &end, 10);
        if (!end || *end) ok = false;
        v->kind = CV_INT;
        v->i = (int64_t)x;
    } else if (!strcmp(type, "UInt")) {
        char *end = NULL;
        unsigned long long x = strtoull(litstr, &end, 10);
        if (!end || *end) ok = false;
        v->kind = CV_UINT;
        v->u = (uint64_t)x;
    } else if (!strcmp(type, "Float")) {
        char *end = NULL;
        double x = strtod(litstr, &end);
        if (!end || *end) ok = false;
        v->kind = CV_FLOAT;
        v->d = x;
    } else if (!strcmp(type, "Bool")) {
        if (!strcmp(litstr, "true")) { v->kind = CV_BOOL; v->b = true; }
        else if (!strcmp(litstr, "false")) { v->kind = CV_BOOL; v->b = false; }
        else ok = false;
    } else if (!strcmp(type, "String")) {
        v->kind = CV_STRING;
        v->s = litstr;
        litstr = NULL;
    } else {
        ok = false;
    }
    free(litstr);
    return ok;
}

/* Forme textuelle d'une constante pliée : « %lhs = const <r> : <T> ». */
static char *format_const(const char *lhs, const CVal *v) {
    char buf[256];
    switch (v->kind) {
    case CV_INT:
        snprintf(buf, sizeof buf, "%s = const %lld : Int", lhs, (long long)v->i);
        break;
    case CV_UINT:
        snprintf(buf, sizeof buf, "%s = const %llu : UInt", lhs,
                 (unsigned long long)v->u);
        break;
    case CV_FLOAT:
        /* « %a » : format exact des constantes Float de l'IR
         * (OPT-F-04) — aller-retour bit à bit par strtod. */
        snprintf(buf, sizeof buf, "%s = const %a : Float", lhs, v->d);
        break;
    case CV_BOOL:
        snprintf(buf, sizeof buf, "%s = const %s : Bool", lhs, v->b ? "true" : "false");
        break;
    default:
        return NULL;
    }
    return xstrdup2(buf);
}

/* ------------------------------------------------------------------ */
/* Évaluation pliée                                                    */

static bool fold_int_checked(const char *base, int64_t a, int64_t b, int64_t *r) {
    opt_i128 x;
    if (!strcmp(base, "iadd")) x = (opt_i128)a + (opt_i128)b;
    else if (!strcmp(base, "isub")) x = (opt_i128)a - (opt_i128)b;
    else if (!strcmp(base, "imul")) x = (opt_i128)a * (opt_i128)b;
    else if (!strcmp(base, "idiv")) {
        if (b == 0 || (a == INT64_MIN && b == -1)) return false;
        *r = a / b;
        return true;
    } else if (!strcmp(base, "imod")) {
        if (b == 0 || (a == INT64_MIN && b == -1)) return false;
        *r = a % b;
        return true;
    } else return false;
    if (x < (opt_i128)INT64_MIN || x > (opt_i128)INT64_MAX) return false;
    *r = (int64_t)x;
    return true;
}

static bool fold_uint_checked(const char *base, uint64_t a, uint64_t b, uint64_t *r) {
    opt_u128 x;
    if (!strcmp(base, "uadd")) x = (opt_u128)a + (opt_u128)b;
    else if (!strcmp(base, "usub")) {
        if (a < b) return false;
        *r = a - b;
        return true;
    } else if (!strcmp(base, "umul")) x = (opt_u128)a * (opt_u128)b;
    else if (!strcmp(base, "udiv")) {
        if (b == 0) return false;
        *r = a / b;
        return true;
    } else if (!strcmp(base, "umod")) {
        if (b == 0) return false;
        *r = a % b;
        return true;
    } else return false;
    if (x > (opt_u128)UINT64_MAX) return false;
    *r = (uint64_t)x;
    return true;
}

/* Évalue une instruction d'affectation dont les opérandes sont des
 * constantes connues ; en cas de succès, écrit le résultat dans
 * *out et rend true. Tout cas non couvert rend false (instruction
 * laissée intacte). */
static bool eval_fold(const char *rhs, const CTab *tab, CVal *out) {
    char op[16];
    first_word(rhs, op, sizeof op);
    const char *args = rhs + strlen(op);
    if (*args == ' ') args++;
    /* Région des opérandes : jusqu'au premier « : » de type (les
     * opérandes ne contiennent ni chaîne ni « : »). */
    const char *sep = strstr(args, " : ");
    if (!sep) return false;
    size_t arglen = (size_t)(sep - args);

    memset(out, 0, sizeof *out);

    if (!strcmp(op, "cmp")) {
        char sub[8];
        first_word(args, sub, sizeof sub);
        char *regs[4];
        size_t nr = scan_regs(args, arglen, regs, 4);
        bool ok = false;
        if (nr == 2) {
            const CVal *a = ctab_get(tab, regs[0]);
            const CVal *b = ctab_get(tab, regs[1]);
            if (a && b && a->kind == b->kind) {
                bool lt = false, gt = false, eq = false, known = true;
                if (a->kind == CV_INT) { lt = a->i < b->i; gt = a->i > b->i; eq = a->i == b->i; }
                else if (a->kind == CV_UINT) { lt = a->u < b->u; gt = a->u > b->u; eq = a->u == b->u; }
                else if (a->kind == CV_FLOAT) { lt = a->d < b->d; gt = a->d > b->d; eq = a->d == b->d; }
                else known = false;
                if (known) {
                    out->kind = CV_BOOL;
                    if (!strcmp(sub, "lt")) out->b = lt;
                    else if (!strcmp(sub, "le")) out->b = lt || eq;
                    else if (!strcmp(sub, "gt")) out->b = gt;
                    else if (!strcmp(sub, "ge")) out->b = gt || eq;
                    else known = false;
                    ok = known;
                }
            }
        }
        for (size_t i = 0; i < nr; i++) free(regs[i]);
        return ok;
    }

    if (!strcmp(op, "eq")) {
        char *regs[4];
        size_t nr = scan_regs(args, arglen, regs, 4);
        bool ok = false;
        if (nr == 2) {
            const CVal *a = ctab_get(tab, regs[0]);
            const CVal *b = ctab_get(tab, regs[1]);
            if (a && b && a->kind == b->kind) {
                out->kind = CV_BOOL;
                switch (a->kind) {
                case CV_INT: out->b = a->i == b->i; ok = true; break;
                case CV_UINT: out->b = a->u == b->u; ok = true; break;
                case CV_FLOAT: out->b = a->d == b->d; ok = true; break;
                case CV_BOOL: out->b = a->b == b->b; ok = true; break;
                case CV_STRING: out->b = !strcmp(a->s, b->s); ok = true; break;
                default: break;
                }
            }
        }
        for (size_t i = 0; i < nr; i++) free(regs[i]);
        return ok;
    }

    if (!strcmp(op, "not") || !strcmp(op, "ineg") || !strcmp(op, "inegn") ||
        !strcmp(op, "fneg")) {
        char *regs[2];
        size_t nr = scan_regs(args, arglen, regs, 2);
        bool ok = false;
        if (nr == 1) {
            const CVal *a = ctab_get(tab, regs[0]);
            if (a) {
                if (!strcmp(op, "not") && a->kind == CV_BOOL) {
                    out->kind = CV_BOOL;
                    out->b = !a->b;
                    ok = true;
                } else if (!strcmp(op, "ineg") && a->kind == CV_INT && a->i != INT64_MIN) {
                    out->kind = CV_INT;
                    out->i = -a->i;
                    ok = true;
                } else if (!strcmp(op, "inegn") && a->kind == CV_INT) {
                    out->kind = CV_INT;
                    out->i = (int64_t)(0 - (uint64_t)a->i);
                    ok = true;
                } else if (!strcmp(op, "fneg") && a->kind == CV_FLOAT) {
                    out->kind = CV_FLOAT;
                    out->d = -a->d;
                    ok = true;
                }
            }
        }
        for (size_t i = 0; i < nr; i++) free(regs[i]);
        return ok;
    }

    /* Arithmétique binaire : iadd/isub/imul/idiv/imod, formes UInt,
     * formes natives « n », fadd/fsub/fmul/fdiv. */
    {
        bool native = false;
        char base[16];
        snprintf(base, sizeof base, "%s", op);
        size_t bl = strlen(base);
        if (bl > 1 && base[bl - 1] == 'n') {
            base[bl - 1] = '\0';
            native = true;
        }
        bool is_int = !strcmp(base, "iadd") || !strcmp(base, "isub") ||
                      !strcmp(base, "imul") || !strcmp(base, "idiv") ||
                      !strcmp(base, "imod");
        bool is_uint = !strcmp(base, "uadd") || !strcmp(base, "usub") ||
                       !strcmp(base, "umul") || !strcmp(base, "udiv") ||
                       !strcmp(base, "umod");
        bool is_float = !strcmp(base, "fadd") || !strcmp(base, "fsub") ||
                        !strcmp(base, "fmul") || !strcmp(base, "fdiv");
        if (!is_int && !is_uint && !is_float) return false;
        if (is_float && native) return false;
        char *regs[4];
        size_t nr = scan_regs(args, arglen, regs, 4);
        bool ok = false;
        if (nr == 2) {
            const CVal *a = ctab_get(tab, regs[0]);
            const CVal *b = ctab_get(tab, regs[1]);
            if (a && b) {
                if (is_int && a->kind == CV_INT && b->kind == CV_INT) {
                    int64_t r = 0;
                    if (native) {
                        uint64_t ua = (uint64_t)a->i, ub = (uint64_t)b->i;
                        if (!strcmp(base, "iadd")) r = (int64_t)(ua + ub);
                        else if (!strcmp(base, "isub")) r = (int64_t)(ua - ub);
                        else if (!strcmp(base, "imul")) r = (int64_t)(ua * ub);
                        else if (!strcmp(base, "idiv")) {
                            if (b->i == 0 || (a->i == INT64_MIN && b->i == -1)) r = 0;
                            else r = a->i / b->i;
                            ok = !(b->i == 0 || (a->i == INT64_MIN && b->i == -1));
                            if (ok) { out->kind = CV_INT; out->i = r; }
                            for (size_t i = 0; i < nr; i++) free(regs[i]);
                            return ok;
                        } else if (!strcmp(base, "imod")) {
                            if (b->i == 0 || (a->i == INT64_MIN && b->i == -1)) r = 0;
                            else r = a->i % b->i;
                            ok = !(b->i == 0 || (a->i == INT64_MIN && b->i == -1));
                            if (ok) { out->kind = CV_INT; out->i = r; }
                            for (size_t i = 0; i < nr; i++) free(regs[i]);
                            return ok;
                        }
                        out->kind = CV_INT;
                        out->i = r;
                        ok = true;
                    } else if (fold_int_checked(base, a->i, b->i, &r)) {
                        out->kind = CV_INT;
                        out->i = r;
                        ok = true;
                    }
                } else if (is_uint && a->kind == CV_UINT && b->kind == CV_UINT) {
                    uint64_t r = 0;
                    if (native) {
                        if (!strcmp(base, "uadd")) r = a->u + b->u;
                        else if (!strcmp(base, "usub")) r = a->u - b->u;
                        else if (!strcmp(base, "umul")) r = a->u * b->u;
                        else if (!strcmp(base, "udiv")) {
                            if (b->u == 0) { for (size_t i = 0; i < nr; i++) free(regs[i]); return false; }
                            r = a->u / b->u;
                        } else if (!strcmp(base, "umod")) {
                            if (b->u == 0) { for (size_t i = 0; i < nr; i++) free(regs[i]); return false; }
                            r = a->u % b->u;
                        }
                        out->kind = CV_UINT;
                        out->u = r;
                        ok = true;
                    } else if (fold_uint_checked(base, a->u, b->u, &r)) {
                        out->kind = CV_UINT;
                        out->u = r;
                        ok = true;
                    }
                } else if (is_float && a->kind == CV_FLOAT && b->kind == CV_FLOAT) {
                    out->kind = CV_FLOAT;
                    if (!strcmp(base, "fadd")) out->d = a->d + b->d;
                    else if (!strcmp(base, "fsub")) out->d = a->d - b->d;
                    else if (!strcmp(base, "fmul")) out->d = a->d * b->d;
                    else out->d = a->d / b->d; /* IEEE : /0 ⇒ ±inf/NaN */
                    ok = true;
                }
            }
        }
        for (size_t i = 0; i < nr; i++) free(regs[i]);
        return ok;
    }
}

/* ------------------------------------------------------------------ */
/* Passe de pliage (par fonction)                                      */

static void fold_function(TomIrFunc *f) {
    CTab tab;
    memset(&tab, 0, sizeof tab);
    for (size_t b = 0; b < f->nblocks; b++) {
        TomIrBlock *blk = &f->blocks[b];
        for (size_t j = 0; j < blk->count; j++) {
            char *text = blk->instrs[j].text;
            size_t lhs_len = 0;
            const char *rhs = assign_rhs(text, &lhs_len);
            if (rhs) {
                char *lhs = xstrndup2(text, lhs_len);
                CVal v;
                if (parse_const(rhs, &v)) {
                    ctab_set(&tab, lhs, &v);
                    free(v.s);
                } else {
                    CVal out;
                    if (eval_fold(rhs, &tab, &out)) {
                        char *nt = format_const(lhs, &out);
                        if (nt) {
                            free(blk->instrs[j].text);
                            blk->instrs[j].text = nt;
                            ctab_set(&tab, lhs, &out);
                        }
                    }
                }
                free(lhs);
            } else if (starts(text, "cbr ")) {
                /* « cbr %c -> bbA, bbB » sur condition constante :
                 * devient « br -> bbA » ou « br -> bbB » (OPT-F-01). */
                char *regs[2];
                const char *arrow = strstr(text, " -> ");
                if (arrow) {
                    size_t nr = scan_regs(text + 4, (size_t)(arrow - (text + 4)), regs, 2);
                    if (nr == 1) {
                        const CVal *c = ctab_get(&tab, regs[0]);
                        if (c && c->kind == CV_BOOL) {
                            const char *targets = arrow + 4;
                            const char *comma = strchr(targets, ',');
                            char *target = NULL;
                            if (comma) {
                                target = c->b ? xstrndup2(targets, (size_t)(comma - targets))
                                              : xstrdup2(comma + 2);
                            }
                            if (target) {
                                char buf[128];
                                snprintf(buf, sizeof buf, "br -> %s", target);
                                free(blk->instrs[j].text);
                                blk->instrs[j].text = xstrdup2(buf);
                                free(target);
                            }
                        }
                    }
                    for (size_t i = 0; i < nr; i++) free(regs[i]);
                }
            }
        }
    }
    ctab_free(&tab);
}

/* ------------------------------------------------------------------ */
/* Blocs inaccessibles (OPT-D-01)                                      */

static long block_index(const TomIrFunc *f, const char *label) {
    for (size_t i = 0; i < f->nblocks; i++)
        if (!strcmp(f->blocks[i].label, label)) return (long)i;
    return -1;
}

static void drop_unreachable(TomIrFunc *f) {
    if (f->nblocks == 0) return;
    bool *reach = calloc(f->nblocks, sizeof *reach);
    if (!reach) exit(70);
    reach[0] = true; /* bloc « entry » */
    bool changed = true;
    while (changed) {
        changed = false;
        for (size_t b = 0; b < f->nblocks; b++) {
            if (!reach[b] || f->blocks[b].count == 0) continue;
            const char *term = f->blocks[b].instrs[f->blocks[b].count - 1].text;
            const char *arrow = strstr(term, " -> ");
            if (!arrow) continue;
            const char *targets = arrow + 4;
            /* Cibles : « bbA » ou « bbA, bbB ». */
            char buf[256];
            snprintf(buf, sizeof buf, "%s", targets);
            for (char *tok = strtok(buf, ", "); tok; tok = strtok(NULL, ", ")) {
                long idx = block_index(f, tok);
                if (idx >= 0 && !reach[idx]) {
                    reach[idx] = true;
                    changed = true;
                }
            }
        }
    }
    size_t w = 0;
    for (size_t b = 0; b < f->nblocks; b++) {
        if (reach[b]) {
            if (w != b) f->blocks[w] = f->blocks[b];
            w++;
        } else {
            free(f->blocks[b].label);
            for (size_t j = 0; j < f->blocks[b].count; j++) free(f->blocks[b].instrs[j].text);
            free(f->blocks[b].instrs);
        }
    }
    f->nblocks = w;
    free(reach);
}

/* ------------------------------------------------------------------ */
/* Instructions mortes (OPT-D-02/03)                                   */

static bool dce_whitelisted(const char *rhs) {
    char op[16];
    first_word(rhs, op, sizeof op);
    static const char *const wl[] = {
        "const", "load", "cmp", "eq", "not", "get.tag", "get.field",
        "fadd", "fsub", "fmul", "fdiv", "fneg",
        "iaddn", "isubn", "imuln", "idivn", "imodn", "inegn",
        "uaddn", "usubn", "umuln", "udivn", "umodn",
        NULL
    };
    for (int i = 0; wl[i]; i++)
        if (!strcmp(op, wl[i])) return true;
    return false;
}

/* Compteurs d'usage par registre : table de hachage nom → usages. Le
 * résultat est le même point fixe que l'élimination une à une (un compte
 * ne fait que décroître), sans reparcourir la fonction à chaque retrait. */
typedef struct { char *reg; size_t uses; } UseEnt;
typedef struct { UseEnt *e; size_t cap; } UseTab;

static UseEnt *use_slot(const UseTab *t, const char *reg) {
    size_t h = 1469598103934665603u;
    for (const char *s = reg; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211u;
    size_t i = (h ^ (h >> 29)) & (t->cap - 1);
    while (t->e[i].reg && strcmp(t->e[i].reg, reg)) i = (i + 1) & (t->cap - 1);
    return &t->e[i];
}

/* Ajoute (sens = 1) ou retire (sens = -1) les usages d'une instruction.
 * Le registre défini compte aussi : dce_function en tient compte. */
static size_t use_count(UseTab *t, const char *text, int sens) {
    size_t len = strlen(text), cap = 1, seen = 0;
    for (size_t i = 0; i < len; i++) if (text[i] == '%') cap++;
    char **regs = malloc(cap * sizeof *regs);
    if (!regs) exit(70);
    seen = scan_regs(text, len, regs, cap);
    for (size_t i = 0; i < seen; i++) {
        if (t) {
            UseEnt *u = use_slot(t, regs[i]);
            if (!u->reg) u->reg = xstrdup2(regs[i]);
            if (sens > 0) u->uses++; else u->uses--;
        }
        free(regs[i]);
    }
    free(regs);
    return seen;
}

static void dce_function(TomIrFunc *f) {
    size_t total = 0;
    for (size_t b = 0; b < f->nblocks; b++)
        for (size_t j = 0; j < f->blocks[b].count; j++)
            total += use_count(NULL, f->blocks[b].instrs[j].text, 1);
    UseTab t = {NULL, 64};
    while (t.cap < total * 2 + 2) t.cap *= 2;
    t.e = calloc(t.cap, sizeof *t.e);
    if (!t.e) exit(70);
    for (size_t b = 0; b < f->nblocks; b++)
        for (size_t j = 0; j < f->blocks[b].count; j++)
            use_count(&t, f->blocks[b].instrs[j].text, 1);
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t b = f->nblocks; b-- > 0;) {
            TomIrBlock *blk = &f->blocks[b];
            for (size_t j = blk->count; j-- > 0;) {
                size_t lhs_len = 0;
                const char *rhs = assign_rhs(blk->instrs[j].text, &lhs_len);
                if (!rhs || !dce_whitelisted(rhs)) continue;
                char *lhs = xstrndup2(blk->instrs[j].text, lhs_len);
                size_t uses = use_slot(&t, lhs)->uses;
                free(lhs);
                if (uses > 1) continue; /* 1 = sa propre définition */
                use_count(&t, blk->instrs[j].text, -1);
                free(blk->instrs[j].text);
                memmove(&blk->instrs[j], &blk->instrs[j + 1],
                        (blk->count - j - 1) * sizeof *blk->instrs);
                blk->count--;
                changed = true;
            }
        }
    }
    for (size_t i = 0; i < t.cap; i++) free(t.e[i].reg);
    free(t.e);
}

/* ------------------------------------------------------------------ */

void tom_ir_optimize(TomIrModule *m) {
    if (!m) return;
    for (size_t i = 0; i < m->nfuncs; i++) {
        fold_function(&m->funcs[i]);
        drop_unreachable(&m->funcs[i]);
        dce_function(&m->funcs[i]);
    }
}
