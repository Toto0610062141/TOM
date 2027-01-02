/* TOM — optimiseur de code machine du backend natif. Voir regopt.h.
 *
 * Étapes, pour chaque fonction :
 *   1. lecture du texte vers une forme à trois adresses (d = a op b) ;
 *   2. élévation des cases de pile dont l'adresse n'est pas prise ;
 *   3. simplification : durées de vie séparées, copies et constantes
 *      propagées, calculs constants, sauts enfilés, code mort ;
 *   4. intégration des petites fonctions, puis nouvelle simplification ;
 *   5. fusion des copies, coloriage, écriture de l'assembleur. */
#define _POSIX_C_SOURCE 200809L
#include "regopt.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Outils                                                              */

static void *xcalloc(size_t n, size_t sz) {
    void *p = calloc(n ? n : 1, sz);
    if (!p) exit(70);
    return p;
}
static void *xrealloc(void *p, size_t sz) {
    p = realloc(p, sz ? sz : 1);
    if (!p) exit(70);
    return p;
}

typedef struct { char *buf; size_t len, cap; } Buf;

static void buf_add(Buf *b, const char *s, size_t n) {
    if (b->len + n + 1 > b->cap) {
        b->cap = (b->len + n + 1) * 2;
        b->buf = xrealloc(b->buf, b->cap);
    }
    memcpy(b->buf + b->len, s, n);
    b->len += n;
    b->buf[b->len] = '\0';
}
static void buf_fmt(Buf *b, const char *fmt, ...) {
    char tmp[1600];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n > 0) buf_add(b, tmp, (size_t)n < sizeof tmp ? (size_t)n : sizeof tmp - 1);
}

typedef uint64_t Word;
#define WORDS(n) (((size_t)(n) + 63) / 64)
static bool bs_has(const Word *b, int i) { return (b[i >> 6] >> (i & 63)) & 1; }
static void bs_set(Word *b, int i) { b[i >> 6] |= (Word)1 << (i & 63); }
static void bs_clr(Word *b, int i) { b[i >> 6] &= ~((Word)1 << (i & 63)); }

/* ------------------------------------------------------------------ */
/* Registres et forme intermédiaire                                    */

enum { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15, NPHYS };
/* La case 4 (%rsp, jamais allouable) porte la vie des drapeaux. */
#define FLAGS RSP

static const char *const N64[] = {"%rax", "%rcx", "%rdx", "%rbx", "%rsp", "%rbp", "%rsi", "%rdi",
                                  "%r8", "%r9", "%r10", "%r11", "%r12", "%r13", "%r14", "%r15"};
static const char *const N32[] = {"%eax", "%ecx", "%edx", "%ebx", "%esp", "%ebp", "%esi", "%edi",
                                  "%r8d", "%r9d", "%r10d", "%r11d", "%r12d", "%r13d", "%r14d", "%r15d"};
static const char *const N8[] = {"%al", "%cl", "%dl", "%bl", "%spl", "%bpl", "%sil", "%dil",
                                 "%r8b", "%r9b", "%r10b", "%r11b", "%r12b", "%r13b", "%r14b", "%r15b"};

#define M(r) (1u << (r))
/* Ensembles de registres selon l'ABI de la cible (même condition que
 * TOM_NATWIN dans nativegen.c). Win64 : %rsi et %rdi sont préservés
 * par l'appelé, les arguments entiers tiennent dans %rcx, %rdx, %r8
 * et %r9, le premier argument est %rcx, et toute fonction qui appelle
 * doit réserver 32 octets d'ombre d'appel au bas de son cadre. Les
 * échanges de scratch() empruntent alors %xmm5/%xmm4 : volatils dans
 * les deux ABI et jamais émis par nativegen, là où %xmm6 à %xmm15
 * sont préservés par l'appelé sous Win64. */
#if defined(_WIN32) && defined(__x86_64__)
#define RO_WIN64 1
#define CALLER_SAVED (M(RAX) | M(RCX) | M(RDX) | M(R8) | M(R9) | M(R10) | M(R11))
#define CALLEE_SAVED (M(RBX) | M(RSI) | M(RDI) | M(R12) | M(R13) | M(R14) | M(R15))
#define ARG_REGS (M(RCX) | M(RDX) | M(R8) | M(R9))
#define RO_ARG0 RCX
#define RO_SHADOW 32
#define RO_XMM_HI 5
#else
#define CALLER_SAVED (M(RAX) | M(RCX) | M(RDX) | M(RSI) | M(RDI) | M(R8) | M(R9) | M(R10) | M(R11))
#define CALLEE_SAVED (M(RBX) | M(R12) | M(R13) | M(R14) | M(R15))
#define ARG_REGS (M(RDI) | M(RSI) | M(RDX) | M(RCX) | M(R8) | M(R9))
#define RO_ARG0 RDI
#define RO_SHADOW 0
#define RO_XMM_HI 15
#endif
/* %r11 est réservé aux échanges mémoire-mémoire de l'écriture finale. */
#define ALLOCABLE ((CALLER_SAVED & ~M(R11)) | CALLEE_SAVED)

typedef enum { K_NO, K_REG, K_IMM, K_MEM, K_XMM } OKind;

typedef struct {
    uint8_t k, sc;   /* sc : échelle de l'index */
    int r, x;        /* registre (REG, XMM) ou base/index (MEM), -1 si absent */
    int64_t i;       /* immédiat ou déplacement */
    const char *sym; /* symbole relatif à %rip */
} Opd;

typedef enum {
    O_NOP, O_LAB,
    O_MOV,   /* d = a, 8 octets */
    O_ZX4,   /* d = a sur 4 octets, étendu par des zéros */
    O_SX4,   /* d = a sur 4 octets, étendu par le signe */
    O_ZX1,   /* d = a sur 1 octet, étendu par des zéros */
    O_ST1,   /* octet a rangé à l'adresse d */
    O_INSB,  /* d = a dont l'octet bas est remplacé par b */
    O_LEA,
    O_ADD, O_SUB, O_AND, O_OR, O_XOR, O_IMUL,
    O_SHL, O_SHR, O_SAR, O_BTC,
    O_NEG, O_NOT,
    O_RMW,   /* mem d = mem d op b ; opération dans cc */
    O_CMP, O_TEST,
    O_SETCC, O_JCC, O_JMP,
    O_QUO, O_REM, /* cc = 1 : signé */
    O_UMULH, /* moitié haute du produit non signé */
    O_UMUL,  /* produit non signé ; CF = débordement */
    O_CALL, O_CALLI, O_RET, O_UD2,
    O_RETAIN, O_RELEASE, /* comptage du pointeur a ; cc : 0 chaîne, 1 tableau, 2 boîte */
    O_XOP    /* forme flottante recopiée : opérandes a puis d */
} Op;

enum { F_COLD = 1, F_NORET = 2,
       F_REF = 4,   /* accès au compteur de références (en-tête, octet 0) */
       F_LEN = 8,   /* lecture de la longueur d'un tableau */
       F_FREE = 16  /* appel qui ne fait que libérer */ };

typedef struct {
    uint8_t op, cc, w, fl;
    Opd d, a, b;
    int lab;          /* étiquette (LAB, JMP, JCC) */
    unsigned regs;    /* registres lus par un appel */
    int stk;          /* octets d'arguments passés par la pile */
    const char *sym;  /* cible d'appel ou mnémonique */
} Ins;

/* Conditions, dans l'ordre du codage machine : cc ^ 1 = négation. */
enum { CO, CNO, CB, CAE, CE, CNE, CBE, CA, CS, CNS, CP, CNP, CL, CGE, CLE, CG };
static const char *const CCN[] = {"o", "no", "b", "ae", "e", "ne", "be", "a",
                                  "s", "ns", "p", "np", "l", "ge", "le", "g"};

typedef struct { long lo, hi; bool one; } Zone; /* one : un seul octet utile */

typedef struct Fn {
    const char *name;
    Ins *v;
    int n, cap;
    int nv;     /* prochain registre virtuel ; les 16 premiers sont physiques */
    int nlab;
    uint8_t *labcold;
    int caplab;
    Zone *z;
    int nz, capz;
    long low;   /* plus bas déplacement local utilisé */
    int retregs;
    bool ok;
    int size;   /* instructions chaudes après simplification */
    int sites;  /* sites d'appel directs */
    int state;  /* 0 : à faire, 1 : en cours, 2 : prête */
    bool rec;   /* participe à une récursion directe ou indirecte */
} Fn;

/* Abandonne l'optimisation d'une fonction : son texte d'origine sera
 * recopié. La ligne n'est montrée qu'avec TOM_REGOPT_DEBUG. */
static void refuse(Fn *f, int line) {
    if (f->ok && getenv("TOM_REGOPT_DEBUG")) fprintf(stderr, "[regopt] %s : refus ligne %d\n", f->name, line);
    f->ok = false;
}

static Opd o_no(void) { Opd o = {K_NO, 1, -1, -1, 0, NULL}; return o; }
static Opd o_reg(int r) { Opd o = {K_REG, 1, r, -1, 0, NULL}; return o; }
static Opd o_imm(int64_t i) { Opd o = {K_IMM, 1, -1, -1, i, NULL}; return o; }
static bool is_reg(const Opd *o) { return o->k == K_REG; }
static bool is_imm(const Opd *o) { return o->k == K_IMM; }
static bool is_mem(const Opd *o) { return o->k == K_MEM; }
static bool is_v(const Opd *o) { return o->k == K_REG && o->r >= NPHYS; }
static bool fits32(int64_t i) { return i >= INT32_MIN && i <= INT32_MAX; }
static bool same_opd(const Opd *p, const Opd *q) {
    return p->k == q->k && p->r == q->r && p->x == q->x && p->i == q->i && p->sc == q->sc &&
           p->sym == q->sym;
}
static bool is_alu(int op) { return op >= O_ADD && op <= O_IMUL; }
static bool is_shift(int op) { return op >= O_SHL && op <= O_SAR; }

static Ins *fn_push(Fn *f) {
    if (f->n == f->cap) {
        f->cap = f->cap ? f->cap * 2 : 64;
        f->v = xrealloc(f->v, (size_t)f->cap * sizeof *f->v);
    }
    Ins *i = &f->v[f->n++];
    memset(i, 0, sizeof *i);
    i->d = i->a = i->b = o_no();
    i->w = 8;
    return i;
}
static int fn_label(Fn *f, bool cold) {
    if (f->nlab == f->caplab) {
        f->caplab = f->caplab ? f->caplab * 2 : 32;
        f->labcold = xrealloc(f->labcold, (size_t)f->caplab);
    }
    f->labcold[f->nlab] = cold;
    return f->nlab++;
}
static void fn_zone(Fn *f, long lo, long hi, bool one) {
    if (f->nz == f->capz) {
        f->capz = f->capz ? f->capz * 2 : 32;
        f->z = xrealloc(f->z, (size_t)f->capz * sizeof *f->z);
    }
    f->z[f->nz].lo = lo;
    f->z[f->nz].hi = hi;
    f->z[f->nz].one = one;
    f->nz++;
    if (lo < f->low) f->low = lo;
}
static void compact(Fn *f) {
    int w = 0;
    for (int i = 0; i < f->n; i++)
        if (f->v[i].op != O_NOP) f->v[w++] = f->v[i];
    f->n = w;
}

/* Registres lus par une instruction (opérandes explicites). */
static int reads(const Ins *i, int out[8]) {
    int n = 0;
    const Opd *o[3] = {&i->a, &i->b, &i->d};
    for (int k = 0; k < 3; k++) {
        if (o[k]->k == K_MEM) {
            if (o[k]->r >= 0 && o[k]->r != RBP && o[k]->r != RSP) out[n++] = o[k]->r;
            if (o[k]->x >= 0) out[n++] = o[k]->x;
        } else if (o[k]->k == K_REG && k < 2) {
            out[n++] = o[k]->r;
        }
    }
    return n;
}
static int writes(const Ins *i) { return i->d.k == K_REG ? i->d.r : -1; }

/* Registres physiques lus / écrits implicitement. */
static unsigned phys_reads(const Fn *f, const Ins *i) {
    if (i->op == O_CALL) return i->regs;
    if (i->op == O_CALLI) return i->regs | M(RAX);
    if (i->op == O_RET)
        return f->retregs == 2 ? M(RAX) | M(RDX) : f->retregs == 1 ? M(RAX) : 0;
    return 0;
}
static unsigned phys_writes(const Ins *i) {
    return i->op == O_CALL || i->op == O_CALLI ? CALLER_SAVED : 0;
}
/* Écritures physiques implicites que writes() ne rend pas : mulq et
 * divq/idivq écrivent %rdx (moitié haute du produit, reste de la
 * division) en plus de %rax ; un décalage à compte en registre met
 * son compte dans %rcx à la génération. Une valeur physique logée
 * dans un de ces registres ne survit donc pas à ces instructions, et
 * aucun déplacement d'instruction ne doit la faire traverser. */
static unsigned implicit_writes(const Ins *i) {
    switch (i->op) {
    case O_UMUL: case O_UMULH: case O_QUO: case O_REM:
        return M(RAX) | M(RDX);
    default: break;
    }
    if (is_shift(i->op) && i->b.k == K_REG) return M(RCX);
    return 0;
}
/* L'opérande cite-t-il un registre physique du masque ? */
static bool opd_mentions_phys(const Opd *o, unsigned mask) {
    if (o->k == K_REG) return o->r >= 0 && o->r < NPHYS && (mask & M(o->r)) != 0;
    if (o->k == K_MEM)
        return (o->r >= 0 && o->r < NPHYS && (mask & M(o->r)) != 0) ||
               (o->x >= 0 && o->x < NPHYS && (mask & M(o->x)) != 0);
    return false;
}
static bool sets_flags(const Ins *i) {
    switch (i->op) {
    case O_ADD: case O_SUB: case O_AND: case O_OR: case O_XOR: case O_IMUL: case O_SHL:
    case O_SHR: case O_SAR: case O_BTC: case O_NEG: case O_RMW: case O_CMP: case O_TEST:
    case O_QUO: case O_REM: case O_UMUL: case O_UMULH: case O_CALL: case O_CALLI: case O_RETAIN: case O_RELEASE:
        return true;
    case O_XOP: return !strcmp(i->sym, "ucomisd");
    default: return false;
    }
}
static bool uses_flags(const Ins *i) { return i->op == O_SETCC || i->op == O_JCC; }
static bool ends_block(const Ins *i) {
    return i->op == O_JMP || i->op == O_JCC || i->op == O_RET || i->op == O_UD2 ||
           ((i->op == O_CALL) && (i->fl & F_NORET));
}
static bool falls_through(const Ins *i) { return !ends_block(i) || i->op == O_JCC; }
static bool has_effect(const Ins *i) {
    switch (i->op) {
    case O_LAB: case O_ST1: case O_RMW: case O_JCC: case O_JMP: case O_CALL: case O_CALLI:
    case O_RET: case O_UD2: case O_XOP: case O_RETAIN: case O_RELEASE:
        return true;
    default: return i->d.k == K_MEM;
    }
}
/* Les drapeaux écrits par l'instruction p sont-ils lus ? */
static bool flags_used(const Fn *f, int p) {
    for (int j = p + 1; j < f->n; j++) {
        const Ins *i = &f->v[j];
        if (i->op == O_NOP) continue;
        if (uses_flags(i)) return true;
        if (sets_flags(i) || i->op == O_LAB || i->op == O_JMP || i->op == O_RET || i->op == O_UD2)
            return false;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Lecture de l'assembleur émis par nativegen.c                        */

typedef struct { const char *name; int len; int id; } LabName;
typedef struct {
    Fn *f;
    const TomRegFunc *src;
    LabName *labs;
    int nlabs, caplabs;
} Parse;

static char *dupn(const char *s, size_t n) {
    char *r = xcalloc(n + 1, 1);
    memcpy(r, s, n);
    return r;
}

static int lab_id(Parse *p, const char *s, int len) {
    /* Les étiquettes proches sont les plus fréquentes : recherche arrière. */
    for (int i = p->nlabs - 1; i >= 0; i--)
        if (p->labs[i].len == len && !memcmp(p->labs[i].name, s, (size_t)len)) return p->labs[i].id;
    if (p->nlabs == p->caplabs) {
        p->caplabs = p->caplabs ? p->caplabs * 2 : 64;
        p->labs = xrealloc(p->labs, (size_t)p->caplabs * sizeof *p->labs);
    }
    LabName *l = &p->labs[p->nlabs++];
    l->name = s;
    l->len = len;
    l->id = fn_label(p->f, false);
    return l->id;
}

/* Lit un nom de registre ; *w reçoit sa largeur. */
static int parse_reg(const char **ps, int *w) {
    const char *s = *ps;
    int len = 1;
    while ((s[len] >= 'a' && s[len] <= 'z') || (s[len] >= '0' && s[len] <= '9')) len++;
    const char *const *tab[3] = {N64, N32, N8};
    static const int WW[3] = {8, 4, 1};
    for (int t = 0; t < 3; t++)
        for (int r = 0; r < NPHYS; r++)
            if ((int)strlen(tab[t][r]) == len && !memcmp(tab[t][r], s, (size_t)len)) {
                *ps = s + len;
                *w = WW[t];
                return r;
            }
    return -1;
}

static bool parse_opd(Parse *p, const char **ps, Opd *o, int *w) {
    const char *s = *ps;
    *o = o_no();
    if (*s == '$') {
        char *e;
        *o = o_imm((int64_t)strtoll(s + 1, &e, 10));
        if (s[1] != '-' && (s[1] < '0' || s[1] > '9')) return false;
        *ps = e;
        return true;
    }
    if (*s == '%') {
        if (!strncmp(s, "%xmm", 4)) {
            char *e;
            o->k = K_XMM;
            o->r = (int)strtol(s + 4, &e, 10);
            *ps = e;
            return true;
        }
        int r = parse_reg(ps, w);
        if (r < 0) return false;
        *o = o_reg(r);
        return true;
    }
    o->k = K_MEM;
    if ((*s >= '0' && *s <= '9') || *s == '-') {
        char *e;
        o->i = strtoll(s, &e, 10);
        s = e;
    } else if (*s != '(') {
        const char *e = strchr(s, '(');
        if (!e || strncmp(e, "(%rip)", 6)) return false;
        o->sym = dupn(s, (size_t)(e - s));
        *ps = e + 6;
        return true;
    }
    if (*s != '(') return false;
    s++;
    int rw = 0;
    o->r = parse_reg(&s, &rw);
    if (o->r < 0 || rw != 8) return false;
    if (*s == ',') {
        s++;
        o->x = parse_reg(&s, &rw);
        if (o->x < 0 || rw != 8 || *s != ',') return false;
        o->sc = (uint8_t)strtol(s + 1, (char **)&s, 10);
    }
    if (*s != ')') return false;
    *ps = s + 1;
    if (o->r == RBP && o->x < 0 && o->i < 0) {
        /* Bas du cadre : arguments sortants, repérés depuis %rsp. */
        long j = (long)o->i + p->src->framesize;
        if (p->src->framesize > 0 && j < p->src->outbytes + RO_SHADOW) {
            o->r = RSP;
            o->i = j;
        }
    }
    return true;
}

static int cc_of(const char *s, size_t n) {
    static const struct { const char *n; int c; } ALT[] = {
        {"z", CE}, {"nz", CNE}, {"c", CB}, {"nc", CAE}, {NULL, 0}};
    for (int i = 0; i < 16; i++)
        if (strlen(CCN[i]) == n && !memcmp(CCN[i], s, n)) return i;
    for (int i = 0; ALT[i].n; i++)
        if (strlen(ALT[i].n) == n && !memcmp(ALT[i].n, s, n)) return ALT[i].c;
    return -1;
}

/* Fusionne « movq B, %rcx ; divq %rcx » et l'extension du dividende en
 * une paire quotient / reste sans registre imposé. */
static bool parse_div(Fn *f, const Opd *src, bool sgn) {
    Ins *l = f->n ? &f->v[f->n - 1] : NULL;
    Ins *k = f->n > 1 ? &f->v[f->n - 2] : NULL;
    Ins *ext = NULL, *mv = NULL;
    #define IS_EXT(q) ((q) && (sgn ? ((q)->op == O_XOP && !strcmp((q)->sym, "cqo"))               \
                                   : ((q)->op == O_MOV && (q)->d.k == K_REG && (q)->d.r == RDX &&  \
                                      (q)->a.k == K_IMM && (q)->a.i == 0)))
    if (IS_EXT(l)) ext = l;
    else if (l && l->op == O_MOV && l->d.k == K_REG && l->d.r == RCX && IS_EXT(k)) { mv = l; ext = k; }
    #undef IS_EXT
    if (!ext || src->k != K_REG || src->r != RCX) return false;
    if (mv) { *ext = *mv; }
    f->n--;
    Ins *q = fn_push(f);
    q->op = O_QUO;
    q->cc = sgn;
    q->a = o_reg(RAX);
    q->b = o_reg(RCX);
    q->d = o_reg(R11); /* provisoire : %rax reste lisible pour le reste */
    q = fn_push(f);
    q->op = O_REM;
    q->cc = sgn;
    q->a = o_reg(RAX);
    q->b = o_reg(RCX);
    q->d = o_reg(RDX);
    q = fn_push(f);
    q->op = O_MOV;
    q->d = o_reg(RAX);
    q->a = o_reg(R11);
    return true;
}

static const struct { const char *n; int op; } ALUN[] = {
    {"addq", O_ADD}, {"subq", O_SUB}, {"andq", O_AND}, {"orq", O_OR}, {"xorq", O_XOR},
    {"imulq", O_IMUL}, {"shlq", O_SHL}, {"shrq", O_SHR}, {"sarq", O_SAR}, {"btcq", O_BTC}, {NULL, 0}};

/* Analyse une ligne d'instruction ; rend false si la forme est inconnue. */
static bool parse_line(Parse *p, const char *s, const char *e) {
    Fn *f = p->f;
    /* Annotation de nativegen : « # a=<masque> s=<pile> f=<attributs> ». */
    unsigned amask = ARG_REGS | M(RAX), aflags = 0;
    int astk = -1;
    const char *hash = memchr(s, '#', (size_t)(e - s));
    if (hash) {
        const char *q;
        if ((q = strstr(hash, "a=")) && q < e) amask = (unsigned)strtoul(q + 2, NULL, 16);
        if ((q = strstr(hash, "s=")) && q < e) astk = (int)strtol(q + 2, NULL, 10);
        if ((q = strstr(hash, "f=")) && q < e) aflags = (unsigned)strtoul(q + 2, NULL, 10);
        e = hash;
    }
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
    if (s == e) return true;
    if (*s != '\t') { /* étiquette */
        if (e[-1] != ':') return false;
        int id = lab_id(p, s, (int)(e - s - 1));
        if (aflags & F_COLD) f->labcold[id] = 1;
        Ins *i = fn_push(f);
        i->op = O_LAB;
        i->lab = id;
        return true;
    }
    s++;
    char line[1400];
    size_t len = (size_t)(e - s);
    if (len >= sizeof line) return false;
    memcpy(line, s, len);
    line[len] = '\0';
    char *sp = strchr(line, ' ');
    char mn[32];
    size_t ml = sp ? (size_t)(sp - line) : len;
    if (ml >= sizeof mn) return false;
    memcpy(mn, line, ml);
    mn[ml] = '\0';
    const char *args = sp ? sp + 1 : line + len;

    if (mn[0] == 'j') {
        int cc = -1;
        if (strcmp(mn, "jmp") && (cc = cc_of(mn + 1, ml - 1)) < 0) return false;
        if (args[0] != '.') return false; /* saut terminal vers une autre fonction */
        Ins *i;
        int id = lab_id(p, s + (args - line), (int)strlen(args));
        i = fn_push(f);
        i->op = cc < 0 ? O_JMP : O_JCC;
        i->cc = (uint8_t)(cc < 0 ? 0 : cc);
        i->lab = id;
        return true;
    }
    if (!strcmp(mn, "call")) {
        Ins *i = fn_push(f);
        if (!strcmp(args, "*%rax")) i->op = O_CALLI;
        else {
            i->op = O_CALL;
            i->sym = dupn(args, strlen(args));
        }
        i->regs = amask;
        i->stk = astk;
        i->fl = (uint8_t)aflags;
        return true;
    }
    if (!strcmp(mn, "leave") || !strcmp(mn, "cqo")) {
        if (mn[0] == 'l') return true; /* absorbé par ret */
        Ins *i = fn_push(f);
        i->op = O_XOP;
        i->sym = "cqo";
        return true;
    }
    if (!strcmp(mn, "ret")) { fn_push(f)->op = O_RET; return true; }
    if (!strcmp(mn, "ud2")) { fn_push(f)->op = O_UD2; return true; }

    Opd o[3];
    int w[3] = {0, 0, 0}, n = 0;
    const char *q = args;
    while (*q) {
        if (n == 3 || !parse_opd(p, &q, &o[n], &w[n])) return false;
        n++;
        if (*q == ',') { q++; while (*q == ' ') q++; }
        else if (*q) return false;
    }
    if (!strcmp(mn, "pushq") || !strcmp(mn, "popq")) {
        /* Sauvegardes du prologue des aides : refaites par l'allocateur. */
        return n == 1 && o[0].k == K_REG &&
               ((CALLEE_SAVED | M(RBP)) & M(o[0].r)) && (o[0].r == RBP || p->src->nzones == 0);
    }
    if (n == 2 && o[1].k == K_REG && o[1].r == RSP)
        return (!strcmp(mn, "subq") || !strcmp(mn, "addq")) && o[0].k == K_IMM;
    if (n == 2 && !strcmp(mn, "movq") && o[0].k == K_REG && o[0].r == RSP)
        return o[1].k == K_REG && o[1].r == RBP;
    for (int k = 0; k < n; k++)
        if (o[k].k == K_REG && (o[k].r == RBP || o[k].r == RSP)) return false;

    bool x = false;
    for (int k = 0; k < n; k++) if (o[k].k == K_XMM) x = true;
    if (x) {
        static const char *const XN[] = {"movsd", "addsd", "subsd", "mulsd", "divsd", "ucomisd", NULL};
        for (int k = 0; XN[k]; k++)
            if (!strcmp(mn, XN[k]) && n == 2 && o[0].k != K_REG && o[1].k != K_REG) {
                Ins *i = fn_push(f);
                i->op = O_XOP;
                i->sym = XN[k];
                i->a = o[0];
                i->d = o[1];
                return true;
            }
        return false;
    }
    if (!strcmp(mn, "tom_retain") || !strcmp(mn, "tom_release")) {
        if (n != 1 || o[0].k != K_REG) return false;
        Ins *i = fn_push(f);
        i->op = mn[6] == 't' ? O_RETAIN : O_RELEASE;
        i->cc = (uint8_t)aflags;
        i->a = o[0];
        return true;
    }
    if (!strcmp(mn, "movq") || !strcmp(mn, "movabsq")) {
        if (n != 2 || (o[0].k == K_REG && w[0] != 8) || (o[1].k == K_REG && w[1] != 8)) return false;
        Ins *i = fn_push(f);
        i->op = O_MOV;
        i->a = o[0];
        i->d = o[1];
        return true;
    }
    if (!strcmp(mn, "movl")) {
        if (n != 2 || o[1].k != K_REG || w[1] != 4) return false;
        Ins *i = fn_push(f);
        i->op = O_ZX4;
        if (o[0].k == K_IMM) { i->op = O_MOV; o[0].i = (int64_t)(uint32_t)o[0].i; }
        i->a = o[0];
        i->d = o[1];
        return true;
    }
    if (!strcmp(mn, "movzbq") || !strcmp(mn, "movslq")) {
        if (n != 2 || o[1].k != K_REG || w[1] != 8) return false;
        Ins *i = fn_push(f);
        i->op = mn[3] == 'z' ? O_ZX1 : O_SX4;
        i->a = o[0];
        i->d = o[1];
        return true;
    }
    if (!strcmp(mn, "movb")) {
        if (n != 2) return false;
        Ins *i = fn_push(f);
        if (o[1].k == K_REG) { i->op = O_ZX1; } /* octet de transit : haut jamais lu */
        else i->op = O_ST1;
        if (o[0].k == K_IMM) {
            o[0].i &= 255;
            if (i->op == O_ZX1) i->op = O_MOV;
        }
        i->a = o[0];
        i->d = o[1];
        return true;
    }
    if (!strcmp(mn, "leaq")) {
        if (n != 2 || o[0].k != K_MEM || o[1].k != K_REG) return false;
        Ins *i = fn_push(f);
        i->op = O_LEA;
        i->a = o[0];
        i->d = o[1];
        return true;
    }
    if (!strcmp(mn, "xorl")) {
        if (n != 2 || !same_opd(&o[0], &o[1]) || o[0].k != K_REG) return false;
        Ins *i = fn_push(f);
        i->op = O_MOV;
        i->a = o_imm(0);
        i->d = o[1];
        return true;
    }
    if (!strncmp(mn, "set", 3) && n == 1 && o[0].k == K_REG) {
        int cc = cc_of(mn + 3, ml - 3);
        if (cc < 0) return false;
        Ins *i = fn_push(f);
        i->op = O_SETCC;
        i->cc = (uint8_t)cc;
        i->d = o[0];
        return true;
    }
    if (!strncmp(mn, "cmp", 3) || !strncmp(mn, "test", 4)) {
        char c = mn[ml - 1];
        if (n != 2 || (c != 'q' && c != 'l' && c != 'b')) return false;
        Ins *i = fn_push(f);
        i->op = mn[0] == 'c' ? O_CMP : O_TEST;
        i->w = c == 'q' ? 8 : c == 'l' ? 4 : 1;
        i->a = o[1];
        i->b = o[0];
        return true;
    }
    if (!strcmp(mn, "idivq") || !strcmp(mn, "divq"))
        return n == 1 && parse_div(f, &o[0], mn[0] == 'i');
    if (!strcmp(mn, "mulq") && n == 1 && o[0].k == K_REG) {
        Ins *i = fn_push(f);
        i->op = O_UMUL;
        i->a = i->d = o_reg(RAX);
        i->b = o[0];
        return true;
    }
    if ((!strcmp(mn, "negq") || !strcmp(mn, "notq")) && n == 1 && o[0].k == K_REG) {
        Ins *i = fn_push(f);
        i->op = mn[2] == 'g' ? O_NEG : O_NOT;
        i->a = i->d = o[0];
        return true;
    }
    if (!strcmp(mn, "incq") && n == 1) {
        Ins *i = fn_push(f);
        i->op = o[0].k == K_MEM ? O_RMW : O_ADD;
        i->cc = O_ADD;
        i->b = o_imm(1);
        i->d = o[0];
        if (o[0].k == K_REG) i->a = o[0];
        return true;
    }
    if (!strcmp(mn, "andb") && n == 2 && o[0].k == K_REG && o[1].k == K_REG) {
        /* Booléens 0/1 : le et logique sur 8 octets donne le même octet bas. */
        Ins *i = fn_push(f);
        i->op = O_AND;
        i->a = i->d = o[1];
        i->b = o[0];
        return true;
    }
    for (int k = 0; ALUN[k].n; k++) {
        if (strcmp(mn, ALUN[k].n)) continue;
        Ins *i;
        if (n == 3 && ALUN[k].op == O_IMUL && o[0].k == K_IMM && o[2].k == K_REG) {
            i = fn_push(f);
            i->op = O_IMUL;
            i->a = o[1];
            i->b = o[0];
            i->d = o[2];
            return true;
        }
        if (n != 2) return false;
        i = fn_push(f);
        i->op = (uint8_t)ALUN[k].op;
        if (is_shift(i->op) && !(o[0].k == K_IMM || (o[0].k == K_REG && o[0].r == RCX && w[0] == 1)))
            return false;
        if (o[1].k == K_MEM) {
            if (!is_alu(i->op) || i->op == O_IMUL || o[0].k == K_MEM) return false;
            i->cc = i->op;
            i->op = O_RMW;
        } else {
            i->a = o[1];
        }
        i->b = o[0];
        i->d = o[1];
        return true;
    }
    return false;
}

static bool parse_line_tagged(Parse *p, const char *s, const char *e) {
    int n0 = p->f->n;
    if (!parse_line(p, s, e)) return false;
    const char *h = memchr(s, '#', (size_t)(e - s));
    const char *q = h ? strstr(h, "f=") : NULL;
    if (q && q < e && p->f->n == n0 + 1 && p->f->v[n0].op != O_LAB &&
        p->f->v[n0].op != O_RETAIN && p->f->v[n0].op != O_RELEASE)
        p->f->v[n0].fl = (uint8_t)strtoul(q + 2, NULL, 10);
    return true;
}

static bool line_lit(const char *s, const char *e, const char *lit) {
    size_t n = strlen(lit);
    return (size_t)(e - s) == n && !strncmp(s, lit, n);
}

/* Prologue Win64 à sondage de pile : huit lignes fixes émises par
 * ctx_prologue (nativegen.c) quand le cadre dépasse 4088 octets.
 * Son seul effet est d'engager les pages du cadre ; il est donc
 * sauté ici, et l'écriture finale émet le sien si le nouveau cadre
 * le demande. Renvoie la position après l'idiome, ou NULL. */
static const char *probe_skip(const char *s, const char *end) {
    const char *ln[8], *le[8], *p = s;
    for (int k = 0; k < 8; k++) {
        if (p >= end) return NULL;
        const char *e = memchr(p, '\n', (size_t)(end - p));
        if (!e) e = end;
        ln[k] = p;
        le[k] = e;
        p = e + 1;
    }
    const char *mov = "\tmovq $";
    size_t movn = strlen(mov);
    if ((size_t)(le[0] - ln[0]) <= movn + 6 || strncmp(ln[0], mov, movn)) return NULL;
    if (strncmp(le[0] - 6, ", %rax", 6)) return NULL;
    for (const char *q = ln[0] + movn; q < le[0] - 6; q++)
        if (*q < '0' || *q > '9') return NULL;
    if (le[1] <= ln[1] + 1 || *ln[1] == '\t' || le[1][-1] != ':') return NULL;
    size_t labn = (size_t)(le[1] - ln[1] - 1);
    if (!line_lit(ln[2], le[2], "\tsubq $4096, %rsp")) return NULL;
    if (!line_lit(ln[3], le[3], "\ttestq %rsp, (%rsp)")) return NULL;
    if (!line_lit(ln[4], le[4], "\tsubq $4096, %rax")) return NULL;
    const char *jge = "\tjge ";
    size_t jgen = strlen(jge);
    if ((size_t)(le[5] - ln[5]) != jgen + labn || strncmp(ln[5], jge, jgen) ||
        strncmp(ln[5] + jgen, ln[1], labn)) return NULL;
    if (!line_lit(ln[6], le[6], "\tsubq %rax, %rsp")) return NULL;
    if (!line_lit(ln[7], le[7], "\taddq $8, %rsp")) return NULL;
    return p;
}

static void parse_fn(Fn *f, const char *text, const TomRegFunc *src) {
    Parse p;
    memset(&p, 0, sizeof p);
    p.f = f;
    p.src = src;
    f->name = src->name;
    f->nv = NPHYS;
    f->retregs = src->retregs;
    f->ok = true;
    for (size_t i = 0; i < src->nzones; i++) {
        long sz = (src->zones[i].size + 7) / 8 * 8;
        if (sz < 8) sz = 8;
        fn_zone(f, src->zones[i].disp, src->zones[i].disp + sz, src->zones[i].size == 1);
    }
    /* Zone tampon : un seul bloc, jamais élevé (adresses calculées). */
    if (src->framesize + f->low > src->outbytes + RO_SHADOW)
        fn_zone(f, -src->framesize + src->outbytes + RO_SHADOW, f->low, false);
    const char *s = text + src->beg, *end = text + src->end;
    bool first = true;
    while (s < end && f->ok) {
        const char *e = memchr(s, '\n', (size_t)(end - s));
        if (!e) e = end;
        if (first) first = false; /* étiquette de la fonction */
        else {
            if (f->n == 0) {
                const char *np = probe_skip(s, end);
                if (np) { s = np; continue; }
            }
            if (e > s && !parse_line_tagged(&p, s, e)) {
                refuse(f, __LINE__);
                if (getenv("TOM_REGOPT_DEBUG")) fprintf(stderr, "[regopt] ? %.*s\n", (int)(e - s), s);
            }
        }
        s = e + 1;
    }
    /* Toute adresse locale doit tomber dans une zone connue. */
    for (int i = 0; i < f->n && f->ok; i++) {
        Opd *o[3] = {&f->v[i].a, &f->v[i].b, &f->v[i].d};
        for (int k = 0; k < 3; k++) {
            if (!is_mem(o[k])) continue;
            if (o[k]->r == RSP && f->v[i].op == O_LEA) refuse(f, __LINE__);
            if (o[k]->r == RBP && o[k]->i < 0 && src->nzones == 0) refuse(f, __LINE__);
        }
        if (f->v[i].op == O_XOP && !strcmp(f->v[i].sym, "cqo")) refuse(f, __LINE__);
    }
    free(p.labs);
}

/* ------------------------------------------------------------------ */
/* Graphe de contrôle et durées de vie                                 */

typedef struct { int beg, end; int s[2]; int ns; } Blk;
typedef struct {
    Blk *b;
    int nb;
    int nv;
    size_t w;     /* mots par ensemble */
    Word *in, *out;
} Cfg;

static void cfg_blocks(const Fn *f, Cfg *c) {
    memset(c, 0, sizeof *c);
    int cap = 1;
    for (int i = 0; i < f->n; i++)
        if (f->v[i].op == O_LAB || ends_block(&f->v[i])) cap++;
    c->b = xcalloc((size_t)cap + 1, sizeof *c->b);
    int *lb = xcalloc((size_t)f->nlab, sizeof *lb);
    int beg = 0;
    for (int i = 0; i <= f->n; i++) {
        bool cut = i == f->n || (f->v[i].op == O_LAB && i > beg);
        if (cut && i > beg) { c->b[c->nb].beg = beg; c->b[c->nb++].end = i; beg = i; }
        if (i < f->n) {
            if (f->v[i].op == O_LAB) lb[f->v[i].lab] = c->nb;
            if (ends_block(&f->v[i])) {
                c->b[c->nb].beg = beg;
                c->b[c->nb++].end = i + 1;
                beg = i + 1;
            }
        }
    }
    for (int b = 0; b < c->nb; b++) {
        const Ins *l = &f->v[c->b[b].end - 1];
        if (falls_through(l) && b + 1 < c->nb) c->b[b].s[c->b[b].ns++] = b + 1;
        if (l->op == O_JMP || l->op == O_JCC) c->b[b].s[c->b[b].ns++] = lb[l->lab];
    }
    free(lb);
}

/* Fait reculer l'ensemble « vivant » à travers l'instruction i. */
static void live_step(const Fn *f, const Ins *i, Word *l) {
    int d = writes(i);
    if (d >= 0) bs_clr(l, d);
    unsigned pw = phys_writes(i);
    if (pw) l[0] &= ~(Word)pw;
    l[0] |= phys_reads(f, i);
    int r[8], n = reads(i, r);
    for (int k = 0; k < n; k++) bs_set(l, r[k]);
}

static void cfg_live(const Fn *f, Cfg *c) {
    cfg_blocks(f, c);
    c->nv = f->nv;
    c->w = WORDS(f->nv);
    size_t tot = (size_t)c->nb * c->w;
    c->in = xcalloc(tot, sizeof(Word));
    c->out = xcalloc(tot, sizeof(Word));
    Word *use = xcalloc(tot, sizeof(Word)), *def = xcalloc(tot, sizeof(Word));
    for (int b = 0; b < c->nb; b++) {
        Word *u = use + (size_t)b * c->w, *d = def + (size_t)b * c->w;
        for (int i = c->b[b].beg; i < c->b[b].end; i++) {
            const Ins *x = &f->v[i];
            int r[8], n = reads(x, r);
            for (int k = 0; k < n; k++) if (!bs_has(d, r[k])) bs_set(u, r[k]);
            u[0] |= phys_reads(f, x) & ~d[0];
            d[0] |= phys_writes(x);
            int wr = writes(x);
            if (wr >= 0) bs_set(d, wr);
        }
    }
    for (bool ch = true; ch;) {
        ch = false;
        for (int b = c->nb - 1; b >= 0; b--) {
            Word *o = c->out + (size_t)b * c->w, *in = c->in + (size_t)b * c->w;
            const Word *u = use + (size_t)b * c->w, *d = def + (size_t)b * c->w;
            for (int k = 0; k < c->b[b].ns; k++) {
                const Word *si = c->in + (size_t)c->b[b].s[k] * c->w;
                for (size_t q = 0; q < c->w; q++) o[q] |= si[q];
            }
            for (size_t q = 0; q < c->w; q++) {
                Word nv = u[q] | (o[q] & ~d[q]);
                if (nv != in[q]) { in[q] = nv; ch = true; }
            }
        }
    }
    free(use);
    free(def);
}
static void cfg_free(Cfg *c) { free(c->b); free(c->in); free(c->out); }

/* Sauts : enfilage, suppression des sauts vers la suite, code mort. */
static bool simplify_cfg(Fn *f) {
    bool any = false;
    for (int round = 0; round < 8; round++) {
        bool ch = false;
        compact(f);
        int *at = xcalloc((size_t)f->nlab, sizeof *at);
        int *refs = xcalloc((size_t)f->nlab, sizeof *refs);
        for (int i = 0; i < f->n; i++) if (f->v[i].op == O_LAB) at[f->v[i].lab] = i;
        for (int i = 0; i < f->n; i++) {
            Ins *x = &f->v[i];
            if (x->op != O_JMP && x->op != O_JCC) continue;
            for (int hop = 0; hop < 16; hop++) {
                int j = at[x->lab];
                while (j < f->n && f->v[j].op == O_LAB) j++;
                if (j < f->n && f->v[j].op == O_JMP && f->v[j].lab != x->lab) {
                    x->lab = f->v[j].lab;
                    ch = true;
                } else break;
            }
        }
        /* jcc L1 ; jmp L2 ; L1:  →  jncc L2 ; L1: */
        for (int i = 0; i + 2 < f->n; i++) {
            Ins *x = &f->v[i], *y = &f->v[i + 1];
            if (x->op == O_JCC && y->op == O_JMP) {
                for (int j = i + 2; j < f->n && f->v[j].op == O_LAB; j++)
                    if (f->v[j].lab == x->lab) {
                        x->cc ^= 1;
                        x->lab = y->lab;
                        y->op = O_NOP;
                        ch = true;
                        break;
                    }
            }
        }
        /* Saut vers la suite immédiate. */
        for (int i = 0; i < f->n; i++) {
            Ins *x = &f->v[i];
            if (x->op != O_JMP && x->op != O_JCC) continue;
            for (int j = i + 1; j < f->n && (f->v[j].op == O_LAB || f->v[j].op == O_NOP); j++)
                if (f->v[j].op == O_LAB && f->v[j].lab == x->lab) { x->op = O_NOP; ch = true; break; }
        }
        compact(f);
        /* Blocs inaccessibles. */
        Cfg c;
        cfg_blocks(f, &c);
        uint8_t *seen = xcalloc((size_t)c.nb, 1);
        int *st = xcalloc((size_t)c.nb + 1, sizeof *st);
        int sp = 0;
        if (c.nb) { st[sp++] = 0; seen[0] = 1; }
        while (sp) {
            int b = st[--sp];
            for (int k = 0; k < c.b[b].ns; k++)
                if (!seen[c.b[b].s[k]]) { seen[c.b[b].s[k]] = 1; st[sp++] = c.b[b].s[k]; }
        }
        for (int b = 0; b < c.nb; b++)
            if (!seen[b]) {
                for (int i = c.b[b].beg; i < c.b[b].end; i++) f->v[i].op = O_NOP;
                ch = true;
            }
        free(seen);
        free(st);
        cfg_free(&c);
        for (int i = 0; i < f->n; i++)
            if (f->v[i].op == O_JMP || f->v[i].op == O_JCC) refs[f->v[i].lab]++;
        for (int i = 0; i < f->n; i++)
            if (f->v[i].op == O_LAB && !refs[f->v[i].lab] && !f->labcold[f->v[i].lab]) {
                f->v[i].op = O_NOP;
                ch = true;
            }
        free(at);
        free(refs);
        if (!ch) break;
        any = true;
    }
    compact(f);
    return any;
}

/* ------------------------------------------------------------------ */
/* Élévation des cases de pile                                         */

static int cmp_zone(const void *a, const void *b) {
    const Zone *x = a, *y = b;
    return x->lo != y->lo ? (x->lo < y->lo ? -1 : 1) : x->hi != y->hi ? (x->hi < y->hi ? -1 : 1) : 0;
}
/* Réunit les zones qui se recouvrent (alias posés par nativegen). */
static void merge_zones(Fn *f) {
    if (!f->nz) return;
    qsort(f->z, (size_t)f->nz, sizeof *f->z, cmp_zone);
    int w = 0;
    for (int i = 1; i < f->nz; i++) {
        if (f->z[i].lo < f->z[w].hi) {
            if (f->z[i].hi != f->z[w].hi || f->z[i].lo != f->z[w].lo) f->z[w].one = false;
            else f->z[w].one = f->z[w].one || f->z[i].one; /* résultat de cmp, typé Int, rangé dans un Bool */
            if (f->z[i].hi > f->z[w].hi) f->z[w].hi = f->z[i].hi;
        } else f->z[++w] = f->z[i];
    }
    f->nz = w + 1;
}
static int zone_of(const Fn *f, long d) {
    int lo = 0, hi = f->nz - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (d < f->z[m].lo) hi = m - 1;
        else if (d >= f->z[m].hi) lo = m + 1;
        else return m;
    }
    return -1;
}

static bool local_mem(const Opd *o) { return o->k == K_MEM && o->r == RBP && o->i < 0; }

static bool promote(Fn *f) {
    merge_zones(f);
    size_t nq = (size_t)(-f->low / 8 + 1);
    uint8_t *bad = xcalloc((size_t)nq, 1), *seen = xcalloc(nq, 1);
    uint8_t *zbad = xcalloc((size_t)f->nz, 1);
    bool any = false;
    #define Q(d) ((size_t)((-(d) + 7) / 8))
    for (int p = 0; p < f->n; p++) {
        Ins *i = &f->v[p];
        Opd *o[3] = {&i->a, &i->b, &i->d};
        for (int k = 0; k < 3; k++) {
            if (!local_mem(o[k])) continue;
            long d = (long)o[k]->i;
            int z = zone_of(f, d);
            if (z < 0) { refuse(f, __LINE__); goto out; }
            if (i->op == O_LEA || o[k]->x >= 0) { zbad[z] = 1; continue; }
            int w = 8;
            if (i->op == O_ZX1 || i->op == O_ST1) w = 1;
            else if (i->op == O_ZX4 || i->op == O_SX4) w = 4;
            else if (i->op == O_CMP || i->op == O_TEST) w = i->w;
            size_t q = Q(d);
            if ((d & 7) != 0 || i->op == O_XOP) {
                bad[q] = 1;
                if (w == 8 && (d & 7) && q > 0) bad[q - 1] = 1;
            } else seen[q] |= (uint8_t)w;
        }
    }
    int *id = xcalloc(nq, sizeof *id);
    for (int p = 0; p < f->n; p++) {
        Ins *i = &f->v[p];
        Opd *o[3] = {&i->a, &i->b, &i->d};
        for (int k = 0; k < 3; k++) {
            if (!local_mem(o[k]) || i->op == O_LEA) continue;
            long d = (long)o[k]->i;
            size_t q = Q(d);
            int z = zone_of(f, d);
            if (zbad[z] || bad[q] || (d & 7) || ((seen[q] & 4) && (seen[q] & 1))) continue;
            if (!id[q]) id[q] = f->nv++;
            *o[k] = o_reg(id[q]);
            any = true;
            if (k == 2 && i->op == O_ST1) {
                if (f->z[z].one) { /* seul l'octet bas a un sens */
                    i->op = i->a.k == K_IMM ? O_MOV : O_ZX1;
                } else {
                    i->op = O_INSB;
                    i->b = i->a;
                    i->a = i->d;
                }
            } else if (k == 2 && i->op == O_RMW) {
                i->op = i->cc;
                i->a = i->d;
            }
        }
    }
    free(id);
    #undef Q
out:
    free(bad);
    free(seen);
    free(zbad);
    return any;
}

/* ------------------------------------------------------------------ */
/* Séparation des durées de vie (« webs »)                             */

static int uf_find(int *u, int x) {
    while (u[x] != x) { u[x] = u[u[x]]; x = u[x]; }
    return x;
}
static void uf_join(int *u, int a, int b) {
    a = uf_find(u, a);
    b = uf_find(u, b);
    if (a < b) u[b] = a; else if (b < a) u[a] = b;
}

/* Parcours commun aux deux temps (construction puis renommage) : la
 * numérotation des nœuds est la même, car le parcours est le même. */
static void split_webs(Fn *f) {
    Cfg c;
    cfg_live(f, &c);
    int *base = xcalloc((size_t)c.nb + 1, sizeof *base);
    int nn = 0;
    for (int b = 0; b < c.nb; b++) {
        base[b] = nn;
        const Word *in = c.in + (size_t)b * c.w;
        for (size_t q = 0; q < c.w; q++) nn += __builtin_popcountll(in[q]);
    }
    int nlive = nn;
    nn += f->n * 3 + 1; /* au plus une écriture, plus deux résultats d'appel */
    int *uf = xcalloc((size_t)nn, sizeof *uf);
    int *orig = xcalloc((size_t)nn, sizeof *orig); /* registre physique imposé */
    int *cur = xcalloc((size_t)f->nv, sizeof *cur);
    for (int i = 0; i < nn; i++) { uf[i] = i; orig[i] = -1; }
    int *name = NULL;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            name = xcalloc((size_t)nn, sizeof *name);
            for (int i = 0; i < nn; i++)
                if (orig[i] >= 0) name[uf_find(uf, i)] = orig[i] + 1;
            f->nv = NPHYS;
        }
        int next = nlive;
        for (int b = 0; b < c.nb; b++) {
            const Word *in = c.in + (size_t)b * c.w;
            int k = base[b];
            for (size_t q = 0; q < c.w; q++)
                for (Word m = in[q]; m; m &= m - 1) {
                    int r = (int)(q * 64) + __builtin_ctzll(m);
                    if (pass == 0 && b == 0 && r < NPHYS) orig[k] = r;
                    cur[r] = k++;
                }
            for (int p = c.b[b].beg; p < c.b[b].end; p++) {
                Ins *x = &f->v[p];
                if (pass == 0) {
                    int rd[8], nr = reads(x, rd);
                    for (int j = 0; j < nr; j++) if (cur[rd[j]] < 0) refuse(f, __LINE__);
                    if (!f->ok) goto out;
                    for (unsigned m = phys_reads(f, x); m; m &= m - 1) {
                        int r = __builtin_ctz(m);
                        if (cur[r] >= 0) orig[cur[r]] = r;
                    }
                } else {
                    Opd *o[3] = {&x->a, &x->b, &x->d};
                    for (int j = 0; j < 3; j++) {
                        if (o[j]->k == K_REG && j < 2) {
                            int w = uf_find(uf, cur[o[j]->r]);
                            if (!name[w]) name[w] = ++f->nv;
                            o[j]->r = name[w] - 1;
                        } else if (o[j]->k == K_MEM) {
                            if (o[j]->r >= 0 && o[j]->r != RBP && o[j]->r != RSP) {
                                int w = uf_find(uf, cur[o[j]->r]);
                                if (!name[w]) name[w] = ++f->nv;
                                o[j]->r = name[w] - 1;
                            }
                            if (o[j]->x >= 0) {
                                int w = uf_find(uf, cur[o[j]->x]);
                                if (!name[w]) name[w] = ++f->nv;
                                o[j]->x = name[w] - 1;
                            }
                        }
                    }
                }
                if (phys_writes(x)) {
                    for (int r = 0; r < NPHYS; r++) if (CALLER_SAVED & M(r)) cur[r] = -1;
                    cur[RAX] = next++;
                    cur[RDX] = next++;
                    if (pass == 0) { orig[cur[RAX]] = RAX; orig[cur[RDX]] = RDX; }
                }
                int d = writes(x);
                if (d >= 0) {
                    cur[d] = next++;
                    if (pass == 1) {
                        int w = uf_find(uf, cur[d]);
                        if (!name[w]) name[w] = ++f->nv;
                        x->d.r = name[w] - 1;
                    }
                }
            }
            if (pass == 0)
                for (int s = 0; s < c.b[b].ns; s++) {
                    int t = c.b[b].s[s], kk = base[t];
                    const Word *ti = c.in + (size_t)t * c.w;
                    for (size_t q = 0; q < c.w; q++)
                        for (Word m = ti[q]; m; m &= m - 1) {
                            int r = (int)(q * 64) + __builtin_ctzll(m);
                            if (cur[r] >= 0) uf_join(uf, cur[r], kk);
                            kk++;
                        }
                }
        }
    }
out:
    free(base); free(uf); free(orig); free(cur); free(name);
    cfg_free(&c);
}

/* ------------------------------------------------------------------ */
/* Propagation des copies, des constantes et des adresses locales      */

static bool operand_imm_ok(const Ins *i, int which, int64_t v) {
    switch (i->op) {
    case O_MOV: return i->d.k == K_REG || fits32(v);
    case O_ZX1: case O_ZX4: case O_SX4: case O_NEG: case O_NOT: return true;
    case O_UMULH: return true;
    case O_ST1: return which == 0;
    case O_INSB: return true;
    case O_CMP: case O_TEST: case O_ADD: case O_SUB: case O_AND: case O_OR: case O_XOR:
    case O_IMUL: case O_RMW: case O_QUO: case O_REM: case O_UMUL:
        return fits32(v);
    case O_SHL: case O_SHR: case O_SAR: return which == 1 || fits32(v);
    default: return false;
    }
}

static bool propagate(Fn *f) {
    bool any = false;
    int nv = f->nv;
    int *defs = xcalloc((size_t)nv, sizeof *defs), *at = xcalloc((size_t)nv, sizeof *at);
    int *rep = xcalloc((size_t)nv, sizeof *rep);  /* copie : registre source */
    int *head = xcalloc((size_t)nv, sizeof *head), *nxt = xcalloc((size_t)nv, sizeof *nxt);
    for (int i = 0; i < f->n; i++) {
        int d = writes(&f->v[i]);
        if (d >= 0) { defs[d]++; at[d] = i; }
    }
    int ncand = 0;
    for (int v = 0; v < nv; v++) { rep[v] = -1; head[v] = nxt[v] = -1; }
    for (int v = NPHYS; v < nv; v++) {
        if (defs[v] != 1) continue;
        const Ins *x = &f->v[at[v]];
        if (x->op == O_MOV && is_v(&x->a) && x->a.r != v) {
            rep[v] = x->a.r;
            nxt[v] = head[x->a.r];
            head[x->a.r] = v;
            ncand++;
        }
    }
    if (ncand) {
        /* v remplacé par s seulement si s n'est jamais réécrit pendant la
         * vie de v. */
        Cfg c;
        cfg_live(f, &c);
        Word *l = xcalloc(c.w, sizeof(Word));
        for (int b = 0; b < c.nb; b++) {
            memcpy(l, c.out + (size_t)b * c.w, c.w * sizeof(Word));
            for (int p = c.b[b].end - 1; p >= c.b[b].beg; p--) {
                int d = writes(&f->v[p]);
                if (d >= NPHYS)
                    for (int v = head[d]; v >= 0; v = nxt[v])
                        if (bs_has(l, v)) rep[v] = -1;
                live_step(f, &f->v[p], l);
            }
        }
        /* Une valeur vivante à l'entrée n'est pas définie partout. */
        for (int v = NPHYS; v < nv; v++)
            if (rep[v] >= 0 && c.nb && bs_has(c.in, v)) rep[v] = -1;
        free(l);
        cfg_free(&c);
        /* Une seule marche par tour : s ne doit pas être remplacé lui-même. */
        for (int v = NPHYS; v < nv; v++)
            if (rep[v] >= 0 && rep[rep[v]] >= 0) {
                int s = rep[v];
                (void)s;
                rep[v] = -2 - rep[v];
            }
        for (int v = NPHYS; v < nv; v++) if (rep[v] < -1) rep[v] = -1;
    }
    for (int p = 0; p < f->n; p++) {
        Ins *i = &f->v[p];
        Opd *o[3] = {&i->a, &i->b, &i->d};
        for (int k = 0; k < 3; k++) {
            if (o[k]->k == K_REG && k < 2 && o[k]->r >= NPHYS) {
                int v = o[k]->r;
                if (rep[v] >= 0) { o[k]->r = rep[v]; any = true; continue; }
                if (defs[v] != 1) continue;
                const Ins *x = &f->v[at[v]];
                if (x->op == O_MOV && is_imm(&x->a) && operand_imm_ok(i, k, x->a.i)) {
                    *o[k] = x->a;
                    any = true;
                } else if (x->op == O_LEA && i->op == O_MOV && i->d.k == K_REG && k == 0 &&
                           x->a.x < 0 && (x->a.r == RBP || x->a.r < 0) && &f->v[at[v]] != i) {
                    i->op = O_LEA;
                    i->a = x->a;
                    any = true;
                }
            } else if (o[k]->k == K_MEM) {
                if (o[k]->x >= NPHYS) {
                    int v = o[k]->x;
                    if (rep[v] >= 0) { o[k]->x = rep[v]; any = true; }
                    else if (defs[v] == 1) {
                        const Ins *x = &f->v[at[v]];
                        if (x->op == O_MOV && is_imm(&x->a) && fits32(x->a.i) &&
                            fits32(o[k]->i + x->a.i * o[k]->sc)) {
                            o[k]->i += x->a.i * o[k]->sc;
                            o[k]->x = -1;
                            o[k]->sc = 1;
                            any = true;
                        }
                    }
                }
                if (o[k]->r >= NPHYS) {
                    int v = o[k]->r;
                    if (rep[v] >= 0) { o[k]->r = rep[v]; any = true; }
                    else if (defs[v] == 1) {
                        const Ins *x = &f->v[at[v]];
                        if (x->op == O_LEA && x->a.r == RBP && x->a.x < 0 && o[k]->x < 0) {
                            o[k]->r = RBP;
                            o[k]->i += x->a.i;
                            any = true;
                        }
                    }
                }
            }
        }
    }
    free(defs); free(at); free(rep); free(head); free(nxt);
    return any;
}

/* ------------------------------------------------------------------ */
/* Calculs constants et formes moins coûteuses                         */

static int log2_exact(int64_t v) {
    uint64_t u = (uint64_t)v;
    return u && !(u & (u - 1)) ? __builtin_ctzll(u) : -1;
}
static bool alu_eval(int op, uint64_t a, uint64_t b, uint64_t *r) {
    switch (op) {
    case O_ADD: *r = a + b; return true;
    case O_SUB: *r = a - b; return true;
    case O_AND: *r = a & b; return true;
    case O_OR: *r = a | b; return true;
    case O_XOR: *r = a ^ b; return true;
    case O_IMUL: *r = a * b; return true;
    case O_SHL: *r = a << (b & 63); return true;
    case O_SHR: *r = a >> (b & 63); return true;
    case O_SAR: *r = (uint64_t)((int64_t)a >> (b & 63)); return true;
    default: return false;
    }
}
/* Condition d'une comparaison de constantes (8, 4 ou 1 octets). */
static int cmp_eval(int cc, int w, int64_t a, int64_t b) {
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    if (w == 4) { a = (int32_t)a; b = (int32_t)b; ua = (uint32_t)ua; ub = (uint32_t)ub; }
    if (w == 1) { a = (int8_t)a; b = (int8_t)b; ua = (uint8_t)ua; ub = (uint8_t)ub; }
    switch (cc) {
    case CE: return a == b;
    case CNE: return a != b;
    case CB: return ua < ub;
    case CAE: return ua >= ub;
    case CBE: return ua <= ub;
    case CA: return ua > ub;
    case CL: return a < b;
    case CGE: return a >= b;
    case CLE: return a <= b;
    case CG: return a > b;
    default: return -1;
    }
}
static void to_mov(Ins *i, Opd a) {
    i->op = O_MOV;
    i->w = 8;
    i->a = a;
    i->b = o_no();
}

/* Majorant prouvé d'une valeur : nombre de bits utiles (64 = inconnu). */
static int known_bits(const Fn *f, const int *defs, const int *at, const Opd *o, int depth) {
    if (is_imm(o)) return o->i < 0 ? 64 : o->i == 0 ? 0 : 64 - __builtin_clzll((uint64_t)o->i);
    if (!is_v(o) || defs[o->r] != 1 || depth > 6) return 64;
    const Ins *x = &f->v[at[o->r]];
    int a, b;
    switch (x->op) {
    /* setcc n'écrit que l'octet bas : le reste du registre est quelconque
     * tant qu'une extension ne l'a pas remis à zéro. */
    case O_ZX1:
        if (is_v(&x->a) && defs[x->a.r] == 1 && f->v[at[x->a.r]].op == O_SETCC) return 1;
        a = known_bits(f, defs, at, &x->a, depth + 1); return a < 8 ? a : 8;
    case O_ZX4: a = known_bits(f, defs, at, &x->a, depth + 1); return a < 32 ? a : 32;
    case O_REM:
        if (x->cc || !is_imm(&x->b)) return 64;
        a = known_bits(f, defs, at, &x->b, 0);
        return a;
    case O_MOV: return known_bits(f, defs, at, &x->a, depth + 1);
    case O_AND:
        a = known_bits(f, defs, at, &x->a, depth + 1);
        b = known_bits(f, defs, at, &x->b, depth + 1);
        return a < b ? a : b;
    case O_OR: case O_XOR:
        a = known_bits(f, defs, at, &x->a, depth + 1);
        b = known_bits(f, defs, at, &x->b, depth + 1);
        return a > b ? a : b;
    case O_ADD:
        a = known_bits(f, defs, at, &x->a, depth + 1);
        b = known_bits(f, defs, at, &x->b, depth + 1);
        a = (a > b ? a : b) + 1;
        return a > 64 ? 64 : a;
    case O_IMUL:
        a = known_bits(f, defs, at, &x->a, depth + 1) + known_bits(f, defs, at, &x->b, depth + 1);
        return a > 64 ? 64 : a;
    case O_SHR:
        a = known_bits(f, defs, at, &x->a, depth + 1);
        if (!is_imm(&x->b)) return a;
        a -= (int)(x->b.i & 63);
        return a < 0 ? 0 : a;
    case O_SHL:
        if (!is_imm(&x->b)) return 64;
        a = known_bits(f, defs, at, &x->a, depth + 1) + (int)(x->b.i & 63);
        return a > 64 ? 64 : a;
    default: return 64;
    }
}

static bool commutes(int op) { return op == O_ADD || op == O_AND || op == O_OR || op == O_XOR || op == O_IMUL; }

static bool fold(Fn *f) {
    bool any = false;
    int *defs = xcalloc((size_t)f->nv, sizeof *defs), *at = xcalloc((size_t)f->nv, sizeof *at);
    for (int i = 0; i < f->n; i++) {
        int d = writes(&f->v[i]);
        if (d >= 0) { defs[d]++; at[d] = i; }
    }
    int n0 = f->n; /* des instructions peuvent être ajoutées en fin puis insérées */
    Ins *add = NULL;
    int *addat = NULL, nadd = 0, capadd = 0;
    #define INSERT_BEFORE(p, ins) do {                                              \
        if (nadd == capadd) {                                                        \
            capadd = capadd ? capadd * 2 : 32;                                       \
            add = xrealloc(add, (size_t)capadd * sizeof *add);                       \
            addat = xrealloc(addat, (size_t)capadd * sizeof *addat);                 \
        }                                                                            \
        add[nadd] = (ins);                                                           \
        addat[nadd++] = (p);                                                         \
    } while (0)
    for (int p = 0; p < n0; p++) {
        Ins *i = &f->v[p];
        Ins old = *i;
        switch (i->op) {
        case O_ZX1:
            if (is_imm(&i->a)) to_mov(i, o_imm(i->a.i & 255));
            else if (is_v(&i->a) && known_bits(f, defs, at, &i->a, 0) <= 8) {
                /* setcc laisse le haut du registre indéfini */
                if (defs[i->a.r] == 1 && f->v[at[i->a.r]].op != O_SETCC) to_mov(i, i->a);
            }
            break;
        case O_ZX4:
            if (is_imm(&i->a)) to_mov(i, o_imm((int64_t)(uint32_t)i->a.i));
            else if (is_v(&i->a) && known_bits(f, defs, at, &i->a, 0) <= 32) to_mov(i, i->a);
            break;
        case O_SX4: if (is_imm(&i->a)) to_mov(i, o_imm((int32_t)i->a.i)); break;
        case O_INSB:
            if (is_imm(&i->a) && is_imm(&i->b))
                to_mov(i, o_imm((i->a.i & ~(int64_t)255) | (i->b.i & 255)));
            else if (is_imm(&i->a) && (i->a.i & ~(int64_t)255) == 0) {
                i->op = O_ZX1;
                i->a = i->b;
                i->b = o_no();
            }
            break;
        case O_NEG: if (is_imm(&i->a) && !flags_used(f, p)) to_mov(i, o_imm((int64_t)(0 - (uint64_t)i->a.i))); break;
        case O_NOT: if (is_imm(&i->a)) to_mov(i, o_imm(~i->a.i)); break;
        case O_ADD: case O_SUB: case O_AND: case O_OR: case O_XOR: case O_IMUL:
        case O_SHL: case O_SHR: case O_SAR: {
            if (commutes(i->op) && is_imm(&i->a) && !is_imm(&i->b)) {
                Opd t = i->a;
                i->a = i->b;
                i->b = t;
            }
            /* 2x = x + x : même drapeau de débordement signé, latence moindre. */
            if (i->op == O_IMUL && is_imm(&i->b) && i->b.i == 2 && is_reg(&i->a) && p + 1 < f->n &&
                f->v[p + 1].op == O_JCC && f->v[p + 1].cc == CO) {
                i->op = O_ADD;
                i->b = i->a;
                break;
            }
            /* Débordement impossible d'après le nombre de bits utiles. */
            if ((i->op == O_ADD || i->op == O_IMUL) && p + 1 < f->n && f->v[p + 1].op == O_JCC &&
                (f->v[p + 1].cc == CO || (f->v[p + 1].cc == CB && i->op == O_ADD))) {
                int ka = known_bits(f, defs, at, &i->a, 0), kb = known_bits(f, defs, at, &i->b, 0);
                int lim = f->v[p + 1].cc == CO ? 62 : 63;
                if (i->op == O_ADD ? (ka <= lim && kb <= lim) : ka + kb <= 63) {
                    f->v[p + 1].op = O_NOP;
                    any = true;
                }
            }
            if (!is_imm(&i->b)) {
                if (i->op == O_XOR && is_reg(&i->a) && same_opd(&i->a, &i->b) && !flags_used(f, p))
                    to_mov(i, o_imm(0));
                break;
            }
            uint64_t r;
            bool fu = flags_used(f, p);
            if (is_imm(&i->a) && alu_eval(i->op, (uint64_t)i->a.i, (uint64_t)i->b.i, &r)) {
                bool ovf = fu; /* débordement vérifié : seulement si impossible */
                int64_t sr;
                if (fu && p + 1 < f->n && f->v[p + 1].op == O_JCC && f->v[p + 1].cc == CO) {
                    if (i->op == O_ADD) ovf = __builtin_add_overflow(i->a.i, i->b.i, &sr);
                    else if (i->op == O_SUB) ovf = __builtin_sub_overflow(i->a.i, i->b.i, &sr);
                    else if (i->op == O_IMUL) ovf = __builtin_mul_overflow(i->a.i, i->b.i, &sr);
                    if (!ovf) f->v[p + 1].op = O_NOP;
                }
                if (!ovf) to_mov(i, o_imm((int64_t)r));
                break;
            }
            if (fu) break;
            int64_t k = i->b.i;
            if ((k == 0 && (i->op == O_ADD || i->op == O_SUB || i->op == O_OR || i->op == O_XOR ||
                            is_shift(i->op))) ||
                (k == 1 && i->op == O_IMUL) || (k == -1 && i->op == O_AND))
                to_mov(i, i->a);
            else if (k == 0 && (i->op == O_IMUL || i->op == O_AND)) to_mov(i, o_imm(0));
            else if (i->op == O_AND && k == 255) { i->op = O_ZX1; i->b = o_no(); }
            else if (i->op == O_AND && k == (int64_t)UINT32_MAX) { i->op = O_ZX4; i->b = o_no(); }
            else if (i->op == O_IMUL && k > 0 && log2_exact(k) > 0) {
                i->op = O_SHL;
                i->b = o_imm(log2_exact(k));
            } else if (i->op == O_AND && k > 0 && is_v(&i->a)) {
                int lg = log2_exact(k + 1);
                if (lg > 0 && known_bits(f, defs, at, &i->a, 0) <= lg) to_mov(i, i->a);
            }
            break;
        }
        case O_UMUL:
            if (known_bits(f, defs, at, &i->a, 0) + known_bits(f, defs, at, &i->b, 0) <= 64 ||
                !flags_used(f, p)) {
                if (flags_used(f, p) && !(p + 1 < f->n && f->v[p + 1].op == O_JCC && f->v[p + 1].cc == CB))
                    break;
                if (flags_used(f, p)) f->v[p + 1].op = O_NOP;
                i->op = O_IMUL;
            }
            break;
        case O_QUO: case O_REM: {
            if (!is_imm(&i->b) || i->b.i == 0) break;
            int64_t k = i->b.i;
            if (is_imm(&i->a)) {
                if (i->cc && k == -1) break;
                int64_t q = i->cc ? i->a.i / k : (int64_t)((uint64_t)i->a.i / (uint64_t)k);
                int64_t m = i->cc ? i->a.i % k : (int64_t)((uint64_t)i->a.i % (uint64_t)k);
                to_mov(i, o_imm(i->op == O_QUO ? q : m));
                break;
            }
            int lg = k > 0 ? log2_exact(k) : -1;
            bool pos = !i->cc || known_bits(f, defs, at, &i->a, 0) < 64;
            if (lg < 0 && k > 2 && is_reg(&i->a) && (i->cc || known_bits(f, defs, at, &i->a, 0) < 64)) {
                /* Division par constante : q = haut(n * m) >> e, avec
                 * 2^e < k < 2^(e+1) et m = plafond(2^(64+e) / k). Exact pour
                 * tout n <= 2^63 : m*k - 2^(64+e) < k < 2^(e+1), donc
                 * l'erreur n*(m*k - 2^(64+e)) reste sous 2^(64+e). */
                int e = 63 - __builtin_clzll((uint64_t)k);
                __extension__ typedef unsigned __int128 U128;
                uint64_t m = (uint64_t)((((U128)1 << (64 + e)) + (U128)(uint64_t)k - 1) / (uint64_t)k);
                int v0 = f->nv;
                Ins t = *i;
                bool rem = i->op == O_REM;
                Opd n = i->a, sg = o_no();
                t.cc = 0;
                #define NEWV() o_reg(f->nv++)
                #define STEP(OP, A, B) (t.op = (OP), t.a = (A), t.b = (B), t.d = NEWV())
                if (!pos) { /* n = |a|, signe rétabli à la fin */
                    STEP(O_SAR, i->a, o_imm(63)); INSERT_BEFORE(p, t); sg = t.d;
                    STEP(O_XOR, i->a, sg); INSERT_BEFORE(p, t); n = t.d;
                    STEP(O_SUB, n, sg); INSERT_BEFORE(p, t); n = t.d;
                }
                STEP(O_UMULH, n, o_imm((int64_t)m)); INSERT_BEFORE(p, t);
                Opd q = t.d;
                if (e > 0) { STEP(O_SHR, q, o_imm(e)); INSERT_BEFORE(p, t); q = t.d; }
                if (!pos) {
                    STEP(O_XOR, q, sg); INSERT_BEFORE(p, t); q = t.d;
                    STEP(O_SUB, q, sg); INSERT_BEFORE(p, t); q = t.d;
                }
                if (rem) {
                    STEP(O_IMUL, q, o_imm(k)); INSERT_BEFORE(p, t);
                    i->op = O_SUB;
                    i->b = t.d;
                    i->cc = 0;
                } else to_mov(i, q);
                #undef STEP
                #undef NEWV
                any = true;
                defs = xrealloc(defs, (size_t)f->nv * sizeof *defs);
                at = xrealloc(at, (size_t)f->nv * sizeof *at);
                for (int v = v0; v < f->nv; v++) { defs[v] = 2; at[v] = 0; }
                break;
            }
            if (lg < 0) break;
            if (pos) {
                if (i->op == O_QUO) { i->op = O_SHR; i->b = o_imm(lg); }
                else { i->op = O_AND; i->b = o_imm(k - 1); }
                i->cc = 0;
                break;
            }
            if (lg == 0) { if (i->op == O_QUO) to_mov(i, i->a); else to_mov(i, o_imm(0)); break; }
            /* Signé : biais = (a < 0 ? 2^k - 1 : 0), troncature vers zéro. */
            int t1 = f->nv++, t2 = f->nv++, t3 = f->nv++;
            Ins s = *i;
            s.cc = 0;
            s.op = O_SAR; s.d = o_reg(t1); s.a = i->a; s.b = o_imm(63);
            INSERT_BEFORE(p, s);
            s.op = O_SHR; s.d = o_reg(t2); s.a = o_reg(t1); s.b = o_imm(64 - lg);
            INSERT_BEFORE(p, s);
            s.op = O_ADD; s.d = o_reg(t3); s.a = i->a; s.b = o_reg(t2);
            INSERT_BEFORE(p, s);
            i->cc = 0;
            if (i->op == O_QUO) { i->op = O_SAR; i->a = o_reg(t3); i->b = o_imm(lg); }
            else {
                int t4 = f->nv++;
                s.op = O_AND; s.d = o_reg(t4); s.a = o_reg(t3); s.b = o_imm(k - 1);
                INSERT_BEFORE(p, s);
                i->op = O_SUB; i->a = o_reg(t4); i->b = o_reg(t2);
            }
            any = true;
            defs = xrealloc(defs, (size_t)f->nv * sizeof *defs);
            at = xrealloc(at, (size_t)f->nv * sizeof *at);
            for (int v = t1; v < f->nv; v++) { defs[v] = 2; at[v] = 0; }
            break;
        }
        case O_TEST:
            if (is_reg(&i->a) && same_opd(&i->a, &i->b)) { i->op = O_CMP; i->b = o_imm(0); }
            else if (is_imm(&i->a) && is_imm(&i->b)) { i->op = O_CMP; i->a.i &= i->b.i; i->b.i = 0; }
            break;
        case O_CMP: {
            if (is_imm(&i->a) && !is_imm(&i->b)) {
                /* cmp k, x : retourne la comparaison et ses lecteurs. */
                static const uint8_t SW[16] = {CO, CNO, CA, CBE, CE, CNE, CAE, CB,
                                               CS, CNS, CP, CNP, CG, CLE, CGE, CL};
                bool okk = true;
                for (int j = p + 1; j < f->n; j++) {
                    int op = f->v[j].op;
                    if (uses_flags(&f->v[j])) { if (f->v[j].cc < 2 || (f->v[j].cc >= CS && f->v[j].cc <= CNP)) okk = false; }
                    else if (sets_flags(&f->v[j]) || op == O_LAB || op == O_JMP || op == O_RET) break;
                }
                if (!okk) break;
                for (int j = p + 1; j < f->n; j++) {
                    int op = f->v[j].op;
                    if (uses_flags(&f->v[j])) f->v[j].cc = SW[f->v[j].cc];
                    else if (sets_flags(&f->v[j]) || op == O_LAB || op == O_JMP || op == O_RET) break;
                }
                Opd t = i->a;
                i->a = i->b;
                i->b = t;
            }
            if (i->w == 1 && is_imm(&i->b) && is_v(&i->a) && known_bits(f, defs, at, &i->a, 0) <= 7 &&
                i->b.i >= 0 && defs[i->a.r] == 1 && f->v[at[i->a.r]].op != O_SETCC)
                i->w = 8;
            /* Résultat connu : comparaison de constantes, ou x >= 0 pour
             * une valeur dont le bit de signe est prouvé nul. */
            for (int j = p + 1; j < f->n; j++) {
                Ins *u = &f->v[j];
                if (u->op == O_NOP) continue;
                if (!uses_flags(u)) {
                    if (sets_flags(u) || u->op == O_LAB || u->op == O_JMP || u->op == O_RET) break;
                    continue;
                }
                int r = -1;
                int cc = u->cc == CS ? CL : u->cc == CNS ? CGE : u->cc;
                if ((u->cc == CS || u->cc == CNS) && !(is_imm(&i->b) && i->b.i == 0)) cc = u->cc;
                if (is_imm(&i->a) && is_imm(&i->b)) r = cmp_eval(cc, i->w, i->a.i, i->b.i);
                else if (i->w == 8 && is_reg(&i->a) && same_opd(&i->a, &i->b))
                    r = cmp_eval(cc, 8, 0, 0);
                else if (i->w == 8 && is_imm(&i->b) && is_v(&i->a)) {
                    int kb = known_bits(f, defs, at, &i->a, 0);
                    if (kb < 64) {
                        if (i->b.i <= 0 && cc == CL) r = 0;
                        else if (i->b.i <= 0 && cc == CGE) r = 1;
                        else if (i->b.i < 0 && (cc == CLE || cc == CE)) r = 0;
                        else if (i->b.i < 0 && (cc == CG || cc == CNE)) r = 1;
                        else if (i->b.i > 0 && kb < 63 && i->b.i >= (int64_t)1 << kb) {
                            if (cc == CL || cc == CB || cc == CLE || cc == CBE || cc == CNE) r = 1;
                            else if (cc == CGE || cc == CAE || cc == CG || cc == CA || cc == CE) r = 0;
                        }
                    }
                }
                if (r < 0) continue;
                any = true;
                if (u->op == O_SETCC) to_mov(u, o_imm(r));
                else if (r) { u->op = O_JMP; break; }
                else u->op = O_NOP;
            }
            break;
        }
        default: break;
        }
        if (memcmp(&old, i, sizeof old)) any = true;
    }
    if (nadd) {
        Ins *nv = xcalloc((size_t)(f->n + nadd), sizeof *nv);
        int w = 0, q = 0;
        for (int p = 0; p < f->n; p++) {
            while (q < nadd && addat[q] == p) nv[w++] = add[q++];
            nv[w++] = f->v[p];
        }
        free(f->v);
        f->v = nv;
        f->n = f->cap = w;
    }
    #undef INSERT_BEFORE
    free(add); free(addat); free(defs); free(at);
    compact(f);
    return any;
}

/* setcc ; movzb ; cmp $0 ; jne  →  jcc direct, quand rien n'écrase les
 * drapeaux entre les deux. */
static bool fuse_bool(Fn *f) {
    bool any = false;
    for (int p = 0; p < f->n; p++) {
        if (f->v[p].op != O_SETCC) continue;
        int t = f->v[p].d.r, t2 = -1;
        for (int j = p + 1; j < f->n; j++) {
            Ins *x = &f->v[j];
            if (x->op == O_NOP) continue;
            if ((x->op == O_ZX1 || x->op == O_MOV) && is_reg(&x->a) && (x->a.r == t || x->a.r == t2) &&
                x->d.k == K_REG) { t2 = x->d.r; continue; }
            if (x->op == O_CMP && is_reg(&x->a) && (x->a.r == t || x->a.r == t2) && is_imm(&x->b) &&
                x->b.i == 0 && j + 1 < f->n && f->v[j + 1].op == O_JCC &&
                (f->v[j + 1].cc == CNE || f->v[j + 1].cc == CE)) {
                f->v[j + 1].cc = (uint8_t)(f->v[j + 1].cc == CNE ? f->v[p].cc : f->v[p].cc ^ 1);
                x->op = O_NOP;
                any = true;
                break;
            }
            if (sets_flags(x) || x->op == O_LAB || ends_block(x)) break;
            int d = writes(x);
            if (d == t || d == t2) break;
        }
    }
    if (any) compact(f);
    return any;
}

/* Recopie un petit bloc de test « cmp ; jcc » à la place d'un saut vers
 * ce bloc, quand la valeur testée vient d'être posée : les booléens de
 * « and » et « or » deviennent des sauts directs. */
static bool dup_tests(Fn *f) {
    typedef struct { int from, to, cont; } Dup;
    int *at = xcalloc((size_t)f->nlab, sizeof *at);
    int *ins = xcalloc((size_t)f->n + 1, sizeof *ins); /* étiquette + 1 à insérer */
    Dup *dup = xcalloc((size_t)f->n, sizeof *dup);
    for (int i = 0; i < f->nlab; i++) at[i] = -1;
    for (int i = 0; i < f->n; i++) if (f->v[i].op == O_LAB) at[f->v[i].lab] = i;
    int budget = 400;
    bool any = false;
    for (int p = 0; p < f->n && budget > 0; p++) {
        if (f->v[p].op != O_JMP || at[f->v[p].lab] < 0) continue;
        int j = at[f->v[p].lab] + 1, k = j;
        while (j < f->n && f->v[j].op == O_LAB) j = k = j + 1;
        while (k < f->n && k < j + 3 && (f->v[k].op == O_MOV || f->v[k].op == O_ZX1) &&
               f->v[k].d.k == K_REG && is_reg(&f->v[k].a)) k++;
        if (k + 2 >= f->n || f->v[k].op != O_CMP || !is_v(&f->v[k].a) || !is_imm(&f->v[k].b) ||
            f->v[k + 1].op != O_JCC) continue;
        int v = f->v[k].a.r;
        for (int m = k - 1; m >= j; m--) if (f->v[m].d.r == v) v = f->v[m].a.r;
        bool feeds = false;
        for (int m = p - 1; m >= 0 && m > p - 8; m--) {
            if (f->v[m].op == O_LAB || ends_block(&f->v[m])) break;
            if (writes(&f->v[m]) == v) { feeds = true; break; }
        }
        if (!feeds) continue;
        const Ins *nx = &f->v[k + 2];
        int cont;
        if (nx->op == O_JMP || nx->op == O_LAB) cont = nx->lab;
        else {
            if (!ins[k + 2]) ins[k + 2] = fn_label(f, false) + 1;
            cont = ins[k + 2] - 1;
        }
        dup[p].from = j;
        dup[p].to = k + 2;
        dup[p].cont = cont;
        budget--;
        any = true;
    }
    if (any) {
        Fn g = *f;
        g.v = NULL;
        g.n = g.cap = 0;
        for (int p = 0; p < f->n; p++) {
            if (ins[p]) { Ins *q = fn_push(&g); q->op = O_LAB; q->lab = ins[p] - 1; }
            if (dup[p].to) {
                for (int m = dup[p].from; m < dup[p].to; m++) *fn_push(&g) = f->v[m];
                Ins *q = fn_push(&g);
                q->op = O_JMP;
                q->lab = dup[p].cont;
            } else *fn_push(&g) = f->v[p];
        }
        free(f->v);
        f->v = g.v;
        f->n = g.n;
        f->cap = g.cap;
    }
    free(at);
    free(ins);
    free(dup);
    return any;
}

/* « setcc v ; … ; jcc L » sur les mêmes drapeaux, L testant v : la valeur
 * de v est connue sur chaque branche, le test de L est court-circuité.
 * Les copies de v faites par L deviennent des constantes, dans un petit
 * bloc de passage ajouté en fin de fonction. */
static bool thread_known(Fn *f) {
    int *at = xcalloc((size_t)f->nlab, sizeof *at);
    for (int i = 0; i < f->nlab; i++) at[i] = -1;
    for (int i = 0; i < f->n; i++) if (f->v[i].op == O_LAB) at[f->v[i].lab] = i;
    int nlab0 = f->nlab, n0 = f->n;
    bool any = false;
    for (int p = 0; p + 1 < n0; p++) {
        if (f->v[p].op != O_JCC) continue;
        for (int side = 0; side < 2; side++) {
            /* côté 0 : saut pris ; côté 1 : « jmp » qui suit le jcc */
            int e = p + side;
            if (side && f->v[e].op != O_JMP) break;
            int lab = f->v[e].lab;
            if (lab >= nlab0 || at[lab] < 0) continue;
            int j = at[lab];
            while (j < n0 && f->v[j].op == O_LAB) j++;
            int k = j;
            while (k < n0 && k < j + 4 && (f->v[k].op == O_MOV || f->v[k].op == O_ZX1) &&
                   is_v(&f->v[k].d) && is_reg(&f->v[k].a)) k++;
            if (k + 2 >= n0 || f->v[k].op != O_CMP || !is_v(&f->v[k].a) || !is_imm(&f->v[k].b) ||
                f->v[k].b.i != 0 || f->v[k + 1].op != O_JCC ||
                (f->v[k + 1].cc != CE && f->v[k + 1].cc != CNE)) continue;
            int v = f->v[k].a.r;
            bool okk = true;
            for (int m = k - 1; m >= j; m--) {
                if (f->v[m].d.r == v) v = f->v[m].a.r;
            }
            for (int m = j; m < k; m++) if (f->v[m].a.r != v) okk = false;
            if (!okk) continue;
            /* v = extension de setcc, dans le bloc du saut */
            int w = -1, val = -1;
            for (int m = p - 1; m >= 0; m--) {
                const Ins *x = &f->v[m];
                if (x->op == O_NOP) continue;
                if (x->op == O_LAB || ends_block(x)) break;
                if (w < 0 && writes(x) == v) {
                    if ((x->op != O_ZX1 && x->op != O_MOV) || !is_v(&x->a)) break;
                    w = x->a.r;
                    continue;
                }
                if (w >= 0 && writes(x) == w) {
                    if (x->op == O_ZX1 && is_v(&x->a)) { w = x->a.r; continue; }
                    if (x->op != O_SETCC) break;
                    if (x->cc == f->v[p].cc) val = side ? 0 : 1;
                    else if (x->cc == (f->v[p].cc ^ 1)) val = side ? 1 : 0;
                    break;
                }
                if (sets_flags(x)) break;
            }
            if (val < 0) continue;
            const Ins *nx = &f->v[k + 2];
            int taken = f->v[k + 1].lab, other;
            if (nx->op == O_JMP || nx->op == O_LAB) other = nx->lab; else continue;
            int to = (f->v[k + 1].cc == CNE) == (val == 1) ? taken : other;
            if (k > j) {
                int t = fn_label(f, false);
                Ins *q = fn_push(f);
                q->op = O_LAB;
                q->lab = t;
                for (int m = j; m < k; m++) {
                    q = fn_push(f);
                    q->op = O_MOV;
                    q->d = f->v[m].d;
                    q->a = o_imm(val);
                }
                q = fn_push(f);
                q->op = O_JMP;
                q->lab = to;
                to = t;
            }
            f->v[e].lab = to;
            any = true;
        }
    }
    free(at);
    return any;
}

/* Rend explicite la chute dans un bloc étiqueté, pour dup_tests. */
static void explicit_falls(Fn *f) {
    Fn g = *f;
    g.v = NULL;
    g.n = g.cap = 0;
    for (int p = 0; p < f->n; p++) {
        if (f->v[p].op == O_LAB && p > 0 && f->v[p - 1].op != O_LAB && falls_through(&f->v[p - 1]) &&
            f->v[p - 1].op != O_JCC) {
            Ins *q = fn_push(&g);
            q->op = O_JMP;
            q->lab = f->v[p].lab;
        }
        *fn_push(&g) = f->v[p];
    }
    free(f->v);
    f->v = g.v;
    f->n = g.n;
    f->cap = g.cap;
}

static bool dce(Fn *f) {
    Cfg c;
    cfg_live(f, &c);
    bool any = false;
    Word *l = xcalloc(c.w, sizeof(Word));
    for (int b = 0; b < c.nb; b++) {
        memcpy(l, c.out + (size_t)b * c.w, c.w * sizeof(Word));
        for (int p = c.b[b].end - 1; p >= c.b[b].beg; p--) {
            Ins *i = &f->v[p];
            int d = writes(i);
            bool dead = !has_effect(i) && (d < 0 || !bs_has(l, d));
            if (i->op == O_MOV && is_reg(&i->a) && d == i->a.r) dead = true;
            if (dead && sets_flags(i) && flags_used(f, p)) {
                dead = false;
            }
            if (dead) { i->op = O_NOP; any = true; continue; }
            live_step(f, i, l);
        }
    }
    free(l);
    cfg_free(&c);
    if (any) compact(f);
    return any;
}

/* ------------------------------------------------------------------ */
/* Expressions disponibles et faits de branchement                     */

/* Une ligne de table : une expression déjà calculée (tenue par r), ou un
 * fait « comparaison a, b : l'ensemble de relations possibles est set ». */
typedef struct {
    uint8_t op, w, cc, set, sgn, mem; /* mem : 0 non, 1 donnée, 2 longueur, 3 pile fixe */
    Opd a, b;
    int r;
} Avail;
#define AVMAX 40
typedef struct { Avail e[AVMAX]; int n; } Table;

static bool opd_uses(const Opd *o, int r) {
    return (o->k == K_REG && o->r == r) || (o->k == K_MEM && (o->r == r || o->x == r));
}
static void tab_kill_reg(Table *t, int r) {
    int w = 0;
    for (int i = 0; i < t->n; i++)
        if (t->e[i].r != r && !opd_uses(&t->e[i].a, r) && !opd_uses(&t->e[i].b, r)) t->e[w++] = t->e[i];
    t->n = w;
}
static void tab_kill_mem(Table *t, bool len, bool pile) {
    int w = 0;
    for (int i = 0; i < t->n; i++) {
        int m = t->e[i].mem;
        if (m == 1 || (len && m == 2) || (pile && m == 3)) continue;
        t->e[w++] = t->e[i];
    }
    t->n = w;
}
static void tab_add(Table *t, const Avail *a) {
    if (t->n == AVMAX) {
        memmove(t->e, t->e + 1, (AVMAX - 1) * sizeof *t->e);
        t->n--;
    }
    t->e[t->n++] = *a;
}
enum { S_LT = 1, S_EQ = 2, S_GT = 4 };
static bool cc_set(int cc, int *set, int *sgn) {
    *sgn = -1;
    switch (cc) {
    case CE: *set = S_EQ; return true;
    case CNE: *set = S_LT | S_GT; return true;
    case CL: *set = S_LT; *sgn = 1; return true;
    case CLE: *set = S_LT | S_EQ; *sgn = 1; return true;
    case CG: *set = S_GT; *sgn = 1; return true;
    case CGE: *set = S_GT | S_EQ; *sgn = 1; return true;
    case CB: *set = S_LT; *sgn = 0; return true;
    case CBE: *set = S_LT | S_EQ; *sgn = 0; return true;
    case CA: *set = S_GT; *sgn = 0; return true;
    case CAE: *set = S_GT | S_EQ; *sgn = 0; return true;
    default: return false;
    }
}
/* Rend 1/0 si la condition cc est décidée par les faits, -1 sinon. */
static int tab_decide(const Table *t, const Ins *cmp, int cc) {
    int set, sgn;
    if (cc == CS && is_imm(&cmp->b) && cmp->b.i == 0) cc = CL;
    if (cc == CNS && is_imm(&cmp->b) && cmp->b.i == 0) cc = CGE;
    if (!cc_set(cc, &set, &sgn)) return -1;
    int poss = S_LT | S_EQ | S_GT;
    for (int i = 0; i < t->n; i++) {
        const Avail *e = &t->e[i];
        if (e->op != O_CMP || e->w != cmp->w || !same_opd(&e->a, &cmp->a) || !same_opd(&e->b, &cmp->b))
            continue;
        if (e->sgn == 2) { /* égalité seule : relations d'ordre inconnues */
            if (e->set == S_EQ) poss &= S_EQ;
            else poss &= S_LT | S_GT;
        } else if (sgn < 0) {
            if (!(e->set & S_EQ)) poss &= S_LT | S_GT;
            else if (e->set == S_EQ) poss &= S_EQ;
        } else if (e->sgn == sgn) poss &= e->set;
    }
    if (!(poss & ~set)) return 1;
    if (!(poss & set)) return 0;
    return -1;
}

static bool mem_class(const Fn *f, const Ins *i, const Opd *m, uint8_t *cls) {
    (void)f;
    if (i->fl & F_REF) return false;
    if (m->r == RSP) return false;
    *cls = (i->fl & F_LEN) ? 2 : (m->r == RBP && m->i >= 0) ? 0 : m->r == RBP ? 3 : 1;
    if (m->sym) *cls = 0;
    return true;
}

static bool avail_eq(const Avail *p, const Avail *q) {
    return p->op == q->op && p->w == q->w && p->cc == q->cc && p->set == q->set && p->sgn == q->sgn &&
           p->mem == q->mem && p->r == q->r && same_opd(&p->a, &q->a) && same_opd(&p->b, &q->b);
}

/* Dominateur immédiat de chaque bloc (algorithme itératif de Cooper,
 * Harvey et Kennedy, sur un parcours en post-ordre inverse). */
static int *dominators(const Cfg *c, int **pl, const int *np) {
    int nb = c->nb;
    int *idom = xcalloc((size_t)nb + 1, sizeof *idom), *num = xcalloc((size_t)nb + 1, sizeof *num);
    int *ord = xcalloc((size_t)nb + 1, sizeof *ord), *st = xcalloc((size_t)nb + 1, sizeof *st);
    uint8_t *it = xcalloc((size_t)nb + 1, 1);
    for (int b = 0; b < nb; b++) { idom[b] = -1; num[b] = -1; }
    int n = 0, sp = 0;
    if (nb) { st[sp++] = 0; num[0] = 0; }
    while (sp) {
        int b = st[sp - 1];
        if (it[b] < c->b[b].ns) {
            int t = c->b[b].s[it[b]++];
            if (num[t] < 0) { num[t] = 0; st[sp++] = t; }
        } else { num[b] = n; ord[n++] = b; sp--; }
    }
    if (nb) idom[0] = 0;
    for (bool ch = true; ch;) {
        ch = false;
        for (int k = n - 2; k >= 0; k--) {
            int b = ord[k], d = -1;
            for (int j = 0; j < np[b]; j++) {
                int q = pl[b][j];
                if (idom[q] < 0) continue;
                if (d < 0) { d = q; continue; }
                while (d != q) {
                    while (num[d] < num[q]) d = idom[d];
                    while (num[q] < num[d]) q = idom[q];
                }
            }
            if (d >= 0 && idom[b] != d) { idom[b] = d; ch = true; }
        }
    }
    free(num); free(ord); free(st); free(it);
    return idom;
}

static bool opd_const(const Opd *o, const int *defs) {
    if (o->k == K_NO || o->k == K_IMM) return true;
    return o->k == K_REG && o->r >= NPHYS && defs[o->r] == 1;
}

static bool available(Fn *f) {
    Cfg c;
    cfg_blocks(f, &c);
    int *defs = xcalloc((size_t)f->nv, sizeof *defs);
    for (int i = 0; i < f->n; i++) { int d = writes(&f->v[i]); if (d >= 0) defs[d]++; }
    int *np = xcalloc((size_t)c.nb + 1, sizeof *np), *pr = xcalloc((size_t)c.nb + 1, sizeof *pr);
    int **pl = xcalloc((size_t)c.nb + 1, sizeof *pl);
    for (int b = 0; b < c.nb; b++) for (int k = 0; k < c.b[b].ns; k++) np[c.b[b].s[k]]++;
    for (int b = 0; b < c.nb; b++) pl[b] = xcalloc((size_t)np[b], sizeof(int));
    for (int b = 0; b < c.nb; b++)
        for (int k = 0; k < c.b[b].ns; k++) { int s = c.b[b].s[k]; pl[s][pr[s]++] = b; }
    Table *tab = xcalloc((size_t)c.nb, sizeof *tab);
    int *idom = dominators(&c, pl, np);
    bool any = false;
    for (int b = 0; b < c.nb; b++) {
        Table *t = &tab[b];
        bool ready = np[b] > 0 && b > 0;
        for (int k = 0; k < np[b]; k++) if (pl[b][k] >= b) ready = false;
        if (ready) {
            *t = tab[pl[b][0]];
            for (int k = 1; k < np[b]; k++) {
                const Table *o = &tab[pl[b][k]];
                int w = 0;
                for (int i = 0; i < t->n; i++)
                    for (int j = 0; j < o->n; j++)
                        if (avail_eq(&t->e[i], &o->e[j])) { t->e[w++] = t->e[i]; break; }
                t->n = w;
            }
        }
        if (b > 0 && idom[b] >= 0 && idom[b] < b && !(ready && np[b] == 1)) {
            /* Un fait portant sur des valeurs définies une seule fois reste
             * vrai dans tout bloc dominé, boucles comprises. */
            const Table *o = &tab[idom[b]];
            for (int i = 0; i < o->n; i++) {
                const Avail *q = &o->e[i];
                if (q->op != O_CMP || !opd_const(&q->a, defs) || !opd_const(&q->b, defs)) continue;
                bool dup = false;
                for (int j = 0; j < t->n; j++) if (avail_eq(&t->e[j], q)) { dup = true; break; }
                if (!dup) tab_add(t, q);
            }
        }
        if (ready && np[b] == 1) {
            /* Fait porté par l'arête du saut conditionnel. */
            int p = pl[b][0];
            const Ins *j = &f->v[c.b[p].end - 1];
            if (j->op == O_JCC && c.b[p].ns == 2 && c.b[p].s[0] != c.b[p].s[1]) {
                int q = c.b[p].end - 2;
                while (q >= c.b[p].beg && !sets_flags(&f->v[q])) q--;
                if (q >= c.b[p].beg && f->v[q].op == O_CMP && f->v[q].a.k == K_REG &&
                    (f->v[q].b.k == K_REG || f->v[q].b.k == K_IMM)) {
                    bool same = true;
                    for (int z = q + 1; z < c.b[p].end; z++) {
                        int d = writes(&f->v[z]);
                        if (d >= 0 && (opd_uses(&f->v[q].a, d) || opd_uses(&f->v[q].b, d))) same = false;
                    }
                    int cc = j->cc, set, sgn;
                    if (cc == CS && is_imm(&f->v[q].b) && f->v[q].b.i == 0) cc = CL;
                    if (cc == CNS && is_imm(&f->v[q].b) && f->v[q].b.i == 0) cc = CGE;
                    if (c.b[p].s[1] != b) cc ^= 1;
                    if (same && cc_set(cc, &set, &sgn)) {
                        Avail e;
                        memset(&e, 0, sizeof e);
                        e.op = O_CMP;
                        e.w = f->v[q].w;
                        e.a = f->v[q].a;
                        e.b = f->v[q].b;
                        e.set = (uint8_t)set;
                        e.sgn = (uint8_t)(sgn < 0 ? 2 : sgn);
                        e.r = -1;
                        tab_add(t, &e);
                    }
                }
            }
        }
        for (int p = c.b[b].beg; p < c.b[b].end; p++) {
            Ins *i = &f->v[p];
            if (i->op == O_CMP && i->a.k == K_REG && (i->b.k == K_REG || i->b.k == K_IMM)) {
                /* Lecteurs des drapeaux dans le bloc : décidés par les faits ? */
                for (int j = p + 1; j < c.b[b].end; j++) {
                    Ins *u = &f->v[j];
                    if (uses_flags(u)) {
                        int r = tab_decide(t, i, u->cc);
                        if (r < 0) continue;
                        any = true;
                        if (u->op == O_SETCC) to_mov(u, o_imm(r));
                        else if (r) u->op = O_JMP;
                        else u->op = O_NOP;
                    } else if (sets_flags(u)) break;
                }
                continue;
            }
            Avail e;
            memset(&e, 0, sizeof e);
            bool cand = false;
            int d = writes(i);
            if (d >= NPHYS) {
                switch (i->op) {
                case O_MOV: case O_ZX1:
                    cand = i->a.k == K_MEM && mem_class(f, i, &i->a, &e.mem);
                    break;
                case O_LEA: case O_NOT:
                    cand = true;
                    break;
                case O_ADD: case O_SUB: case O_AND: case O_OR: case O_XOR: case O_IMUL:
                case O_SHL: case O_SHR: case O_SAR:
                    cand = i->a.k != K_MEM && i->b.k != K_MEM && !flags_used(f, p);
                    break;
                case O_QUO: case O_REM: case O_UMULH: cand = i->b.k != K_MEM; break;
                default: break;
                }
            }
            if (cand) {
                e.op = i->op;
                e.w = i->w;
                e.cc = i->cc;
                e.a = i->a;
                e.b = i->b;
                int hit = -1;
                for (int k = 0; k < t->n; k++) {
                    const Avail *q = &t->e[k];
                    if (q->op == e.op && q->mem == e.mem && q->cc == e.cc && same_opd(&q->a, &e.a) &&
                        same_opd(&q->b, &e.b)) { hit = q->r; break; }
                }
                if (hit >= 0 && hit != d) {
                    to_mov(i, o_reg(hit));
                    i->cc = 0;
                    i->fl = 0;
                    any = true;
                    cand = false;
                }
            }
            if (i->op == O_CALL || i->op == O_CALLI) {
                if (!(i->fl & F_FREE)) tab_kill_mem(t, true, true);
            } else if (i->d.k == K_MEM && !(i->fl & F_REF) && i->d.r != RSP) {
                tab_kill_mem(t, false, true);
            }
            if (d >= 0) {
                tab_kill_reg(t, d);
                if (cand && !opd_uses(&i->a, d) && !opd_uses(&i->b, d)) {
                    e.r = d;
                    tab_add(t, &e);
                }
            }
            if (phys_writes(i))
                for (int r = 0; r < NPHYS; r++) if (CALLER_SAVED & M(r)) tab_kill_reg(t, r);
            /* Écritures implicites (mulq/divq : %rax et %rdx ; décalage à
             * compte en registre : %rcx) : un fait « valeur dans ce
             * registre » ne leur survit pas. */
            unsigned iw = implicit_writes(i);
            for (int r = 0; r < NPHYS; r++) if (iw & M(r)) tab_kill_reg(t, r);
        }
    }
    for (int b = 0; b < c.nb; b++) free(pl[b]);
    free(pl); free(np); free(pr); free(tab); free(idom); free(defs);
    cfg_free(&c);
    if (any) compact(f);
    return any;
}

/* leaq 48(a,i,8), p ; movq (p), r  →  movq 48(a,i,8), r */
static void fold_addresses(Fn *f) {
    int *uses = xcalloc((size_t)f->nv, sizeof *uses);
    for (int p = 0; p < f->n; p++) {
        int r[8], n = reads(&f->v[p], r);
        for (int k = 0; k < n; k++) uses[r[k]]++;
    }
    for (int p = 0; p < f->n; p++) {
        Ins *l = &f->v[p];
        if (l->op != O_LEA || !is_v(&l->d) || l->a.sym || uses[l->d.r] > 8) continue;
        int v = l->d.r, left = uses[v];
        int found = 0;
        for (int pass = 0; pass < 2; pass++) {
            for (int j = p + 1; j < f->n; j++) {
                Ins *x = &f->v[j];
                if (x->op == O_LAB || (ends_block(x) && x->op != O_JCC)) break;
                Opd *o[3] = {&x->a, &x->b, &x->d};
                for (int k = 0; k < 3; k++)
                    if (o[k]->k == K_MEM && o[k]->r == v && o[k]->x < 0 && fits32(o[k]->i + l->a.i)) {
                        if (pass == 0) found++;
                        else {
                            int64_t disp = o[k]->i + l->a.i;
                            *o[k] = l->a;
                            o[k]->i = disp;
                        }
                    }
                int d = writes(x);
                if (d >= 0 && (d == v || d == l->a.r || d == l->a.x)) break;
                if (found == left && pass == 0) break;
            }
            if (found != left || !found) break;
        }
    }
    free(uses);
}

/* Rapproche un chargement de son premier usage, sur le chemin en
 * séquence, tant qu'aucune écriture ne s'interpose : les structures
 * lues d'un bloc n'occupent plus un registre par champ dès le début. */
static void sink_loads(Fn *f) {
    int *defs = xcalloc((size_t)f->nv, sizeof *defs);
    for (int i = 0; i < f->n; i++) { int d = writes(&f->v[i]); if (d >= 0) defs[d]++; }
    Cfg c;
    cfg_live(f, &c);
    int *blk = xcalloc((size_t)f->nlab, sizeof *blk);
    for (int b = 0; b < c.nb; b++)
        for (int i = c.b[b].beg; i < c.b[b].end && f->v[i].op == O_LAB; i++) blk[f->v[i].lab] = b;
    for (int p = f->n - 1; p >= 0; p--) {
        const Ins l = f->v[p];
        if (l.op != O_MOV || l.a.k != K_MEM || l.a.sym || l.a.r == RSP || !is_v(&l.d) || defs[l.d.r] != 1)
            continue;
        int v = l.d.r, j;
        for (j = p + 1; j < f->n; j++) {
            const Ins *x = &f->v[j];
            if (x->op == O_LAB || x->op == O_CALL || x->op == O_CALLI || x->op == O_XOP) break;
            if (opd_uses(&x->a, v) || opd_uses(&x->b, v) || opd_uses(&x->d, v)) break;
            if (x->d.k == K_MEM && x->d.r != RSP && !(l.a.r == RBP && l.a.i >= 0)) break;
            int d = writes(x);
            if (d >= 0 && (opd_uses(&l.a, d) || d < NPHYS)) break;
            /* L'adresse peut citer %rax/%rdx physiques (indice mis en
             * place pour l'appel de repli) : mulq/divq les écrasent
             * sans que writes() le dise. */
            if (opd_mentions_phys(&l.a, implicit_writes(x))) break;
            if (ends_block(x)) {
                if (x->op != O_JCC) break;
                if (bs_has(c.in + (size_t)blk[x->lab] * c.w, v)) break;
            }
        }
        if (j - 1 <= p + 1) continue;
        memmove(&f->v[p], &f->v[p + 1], (size_t)(j - 1 - p) * sizeof *f->v);
        f->v[j - 1] = l;
    }
    free(blk);
    free(defs);
    cfg_free(&c);
}

/* Charge utilisée une seule fois, juste après : opérande mémoire. */
static void fold_loads(Fn *f) {
    int *uses = xcalloc((size_t)f->nv, sizeof *uses), *defs = xcalloc((size_t)f->nv, sizeof *defs);
    for (int p = 0; p < f->n; p++) {
        int r[8], n = reads(&f->v[p], r);
        for (int k = 0; k < n; k++) uses[r[k]]++;
        int d = writes(&f->v[p]);
        if (d >= 0) defs[d]++;
    }
    for (int p = 0; p < f->n; p++) {
        Ins *l = &f->v[p];
        if (l->op != O_MOV || l->a.k != K_MEM || !is_v(&l->d) || uses[l->d.r] != 1 || defs[l->d.r] != 1)
            continue;
        int v = l->d.r;
        for (int j = p + 1; j < f->n && j < p + 12; j++) {
            Ins *x = &f->v[j];
            if (x->op == O_LAB || (ends_block(x) && x->op != O_JCC) || x->op == O_CALL || x->op == O_CALLI) break;
            if (opd_uses(&x->a, v) || opd_uses(&x->b, v) || opd_uses(&x->d, v)) {
                bool alu = is_alu(x->op) || (x->op == O_CMP && x->w == 8);
                if (!alu) break;
                if (is_reg(&x->a) && x->a.r == v && commutes(x->op) && is_reg(&x->b) && x->b.r != v) {
                    Opd t = x->a;
                    x->a = x->b;
                    x->b = t;
                }
                if (is_reg(&x->b) && x->b.r == v && x->a.k == K_REG) {
                    x->b = l->a;
                    l->op = O_NOP;
                } else if (x->op == O_CMP && is_reg(&x->a) && x->a.r == v && x->b.k == K_IMM) {
                    x->a = l->a;
                    l->op = O_NOP;
                }
                break;
            }
            if (x->d.k == K_MEM) break;
            int d = writes(x);
            if (d >= 0 && opd_uses(&l->a, d)) break;
            if (opd_mentions_phys(&l->a, implicit_writes(x))) break;
        }
    }
    free(uses);
    free(defs);
    compact(f);
}

/* ------------------------------------------------------------------ */
/* Comptage de références                                              */

/* Appels du runtime qui n'abaissent aucun compteur : ils empruntent
 * leurs arguments. */
static bool neutral_call(const Ins *i) {
    if (i->op != O_CALL) return false;
    if (i->fl & F_NORET) return true;
    return !strncmp(i->sym, "tom_b_", 6) || !strcmp(i->sym, "tom_str_eq") ||
           !strcmp(i->sym, "tom_arr_new") || !strcmp(i->sym, "tom_arr_push");
}

/* Annule « retain p … release p » quand rien, entre les deux, ne peut
 * abaisser ou observer un compteur : ni release étranger, ni appel
 * inconnu, ni test « seul propriétaire » (détachement avant écriture).
 * Le compteur vaut alors au moins 1 pendant toute la fenêtre grâce au
 * propriétaire d'origine, et retrouve la même valeur après elle. Tous
 * les chemins partis du retain doivent atteindre un release de p, et ces
 * release ne doivent être atteignables que par lui. */
static bool cancel_refs(Fn *f) {
    bool any = false;
    Cfg c;
    cfg_blocks(f, &c);
    int *defs = xcalloc((size_t)f->nv, sizeof *defs), *at = xcalloc((size_t)f->nv, sizeof *at);
    int *np = xcalloc((size_t)c.nb + 1, sizeof *np), *seen = xcalloc((size_t)c.nb + 1, sizeof *seen);
    int *st = xcalloc((size_t)c.nb + 1, sizeof *st), *in = xcalloc((size_t)c.nb + 1, sizeof *in);
    int *vis = xcalloc((size_t)c.nb + 1, sizeof *vis);
    for (int b = 0; b < c.nb; b++) for (int k = 0; k < c.b[b].ns; k++) np[c.b[b].s[k]]++;
    for (int i = 0; i < f->n; i++) { int d = writes(&f->v[i]); if (d >= 0) { defs[d]++; at[d] = i; } }
    int stamp = 0;
    for (int b0 = 0; b0 < c.nb; b0++)
        for (int p0 = c.b[b0].beg; p0 < c.b[b0].end; p0++) {
            Ins *i0 = &f->v[p0];
            if (i0->op != O_RETAIN && i0->op != O_RELEASE) continue;
            if (!is_v(&i0->a)) continue;
            int v = i0->a.r;
            /* Littéral : objet immortel, jamais compté. */
            if (defs[v] == 1 && f->v[at[v]].op == O_LEA && f->v[at[v]].a.sym) { i0->op = O_NOP; any = true; continue; }
            if (i0->op != O_RETAIN) continue;
            int rel[16], nrel = 0;
            bool ok = true;
            stamp++;
            int sp = 0, nvis = 0, budget = 400;
            st[sp++] = b0;
            bool first = true;
            while (sp && ok) {
                int b = st[--sp];
                int own[8], cnt[8], nown = 0; /* retenus dans ce bloc, dans la fenêtre */
                bool hit = false;
                for (int p = first ? p0 + 1 : c.b[b].beg; p < c.b[b].end && ok && !hit; p++) {
                    const Ins *x = &f->v[p];
                    if (--budget < 0) ok = false;
                    int d = writes(x);
                    if (d == v) { ok = false; break; }
                    for (int k = 0; k < nown; k++) if (own[k] == d) cnt[k] = 0;
                    if (x->op == O_RELEASE) {
                        if (x->a.r == v) {
                            if (nrel == 16) ok = false; else rel[nrel++] = p;
                            hit = true;
                            break;
                        }
                        int k = 0;
                        while (k < nown && !(own[k] == x->a.r && cnt[k] > 0)) k++;
                        if (k == nown) ok = false; else cnt[k]--;
                    } else if (x->op == O_RETAIN) {
                        int k = 0;
                        while (k < nown && own[k] != x->a.r) k++;
                        if (k < nown) cnt[k]++;
                        else if (nown < 8) { own[nown] = x->a.r; cnt[nown++] = 1; }
                    } else if (x->op == O_CALLI || x->op == O_RET || (x->op == O_CALL && !neutral_call(x)) ||
                               ((x->fl & F_REF) && x->op != O_CALL && x->op != O_LAB)) {
                        ok = false;
                    }
                }
                first = false;
                if (!ok || hit) continue;
                for (int k = 0; k < c.b[b].ns; k++) {
                    int t = c.b[b].s[k];
                    if (t == b0) { ok = false; break; }
                    if (seen[t] != stamp) {
                        seen[t] = stamp;
                        in[t] = 0;
                        vis[nvis++] = t;
                        st[sp++] = t;
                    }
                    in[t]++;
                }
            }
            for (int k = 0; k < nvis && ok; k++) if (in[vis[k]] != np[vis[k]]) ok = false;
            if (!ok || !nrel) continue;
            i0->op = O_NOP;
            for (int k = 0; k < nrel; k++) f->v[rel[k]].op = O_NOP;
            any = true;
        }
    free(defs); free(at); free(np); free(seen); free(st); free(in); free(vis);
    cfg_free(&c);
    if (any) compact(f);
    return any;
}

/* Décalage du compteur d'une boîte FFI : l'en-tête du runtime a la
 * taille de l'alignement maximal de la plateforme. */
#define BOX_HDR ((int64_t)sizeof(max_align_t))

/* Développe les comptages restants : gardes nul et immortel, puis
 * libération par le runtime, hors du chemin courant. */
static void lower_refs(Fn *f) {
    Fn g = *f;
    g.v = NULL;
    g.n = g.cap = 0;
    #define PUT(OP) (q = fn_push(&g), q->op = (OP), q)
    #define JUMP(CC, L) (PUT(O_JCC)->cc = (CC), q->lab = (L))
    for (int p = 0; p < f->n; p++) {
        Ins x = f->v[p], *q;
        if (x.op != O_RETAIN && x.op != O_RELEASE) { *fn_push(&g) = x; continue; }
        int done = fn_label(&g, false);
        Opd m = o_no();
        m.k = K_MEM;
        m.r = x.a.r;
        m.i = x.cc == 2 ? -BOX_HDR : 0;
        PUT(O_CMP)->a = x.a; q->b = o_imm(0);
        JUMP(CE, done);
        if (x.cc != 2) { PUT(O_CMP)->a = m; q->b = o_imm(-1); q->fl = F_REF; JUMP(CE, done); }
        int slow = -1;
        if (x.op == O_RELEASE) {
            slow = fn_label(&g, true);
            PUT(O_CMP)->a = m; q->b = o_imm(1); q->fl = F_REF;
            JUMP(CE, slow);
        }
        PUT(O_RMW)->cc = x.op == O_RETAIN ? O_ADD : O_SUB;
        q->d = m; q->b = o_imm(1); q->fl = F_REF;
        if (x.op == O_RELEASE) {
            PUT(O_JMP)->lab = done;
            PUT(O_LAB)->lab = slow;
            PUT(O_MOV)->d = o_reg(RO_ARG0); q->a = x.a;
            PUT(O_CALL)->sym = x.cc == 0 ? "tom_str_release" : x.cc == 1 ? "tom_arr_release" : "tom_ffi_free";
            q->regs = M(RO_ARG0); q->fl = F_COLD | F_FREE;
        }
        PUT(O_LAB)->lab = done;
    }
    #undef PUT
    #undef JUMP
    f->labcold = g.labcold;
    f->nlab = g.nlab;
    f->caplab = g.caplab;
    free(f->v);
    f->v = g.v;
    f->n = g.n;
    f->cap = g.cap;
}

/* Texte d'une fonction non optimisée : seules les opérations de comptage
 * sont développées, en appels au runtime. Le code direct garde ses
 * valeurs en pile : aucun registre n'est vivant à cet endroit. */
static void copy_raw(Buf *out, const char *s, size_t len) {
    const char *end = s + len;
    while (s < end) {
        const char *e = memchr(s, '\n', (size_t)(end - s));
        if (!e) e = end; else e++;
        if (!strncmp(s, "\ttom_re", 7)) {
            static const char *const T[2][3] = {
                {"tom_str_retain", "tom_arr_retain", "tom_ffi_retain"},
                {"tom_str_release", "tom_arr_release", "tom_ffi_free"}};
            const char *h = memchr(s, '=', (size_t)(e - s));
            buf_fmt(out, "\tcall %s\n", T[s[7] == 'l'][h ? (h[1] - '0') % 3 : 0]);
        } else buf_add(out, s, (size_t)(e - s));
        s = e;
    }
}

/* ------------------------------------------------------------------ */
/* Enchaînement des simplifications                                    */

static void simplify(Fn *f, int rounds) {
    simplify_cfg(f);
    for (int r = 0; r < rounds && f->ok; r++) {
        bool ch = promote(f);
        if (!f->ok) return;
        split_webs(f);
        if (!f->ok) return;
        for (int k = 0; k < 6; k++) {
            bool c2 = propagate(f);
            c2 |= fold(f);
            c2 |= dce(f);
            if (!c2) break;
            ch = true;
        }
        if (r == 0) explicit_falls(f);
        if (r < 2) ch |= dup_tests(f);
        ch |= available(f);
        ch |= fuse_bool(f);
        if (r < 3) ch |= thread_known(f);
        ch |= simplify_cfg(f);
        ch |= dce(f);
        if (!ch) break;
    }
}

/* ------------------------------------------------------------------ */
/* Intégration des fonctions à leur site d'appel                       */

static int find_fn(Fn *fs, const int *order, int n, const char *name) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2, c = strcmp(name, fs[order[m]].name);
        if (!c) return order[m];
        if (c < 0) hi = m - 1; else lo = m + 1;
    }
    return -1;
}

/* Blocs froids : erreurs (sans retour) et branches lentes annoncées. */
static uint8_t *cold_blocks(const Fn *f, const Cfg *c) {
    uint8_t *cold = xcalloc((size_t)c->nb + 1, 1);
    for (int b = 0; b < c->nb; b++) {
        const Ins *l = &f->v[c->b[b].end - 1];
        if (l->op == O_UD2 || (l->op == O_CALL && (l->fl & F_NORET))) cold[b] = 1;
        for (int i = c->b[b].beg; i < c->b[b].end && f->v[i].op == O_LAB; i++)
            if (f->labcold[f->v[i].lab]) cold[b] = 1;
    }
    return cold;
}
static int *loop_depth(const Fn *f, const Cfg *c, const uint8_t *cold) {
    int *dep = xcalloc((size_t)c->nb + 1, sizeof *dep), *diff = xcalloc((size_t)c->nb + 2, sizeof *diff);
    int *far = xcalloc((size_t)c->nb + 1, sizeof *far);
    (void)f;
    /* Une boucle par en-tête : du bloc visé au dernier saut arrière. */
    for (int b = 0; b < c->nb; b++)
        for (int k = 0; k < c->b[b].ns; k++) {
            int s = c->b[b].s[k];
            if (s <= b && !cold[b] && b + 1 > far[s]) far[s] = b + 1;
        }
    for (int s = 0; s < c->nb; s++) if (far[s]) { diff[s]++; diff[far[s]]--; }
    int d = 0;
    for (int b = 0; b < c->nb; b++) { d += diff[b]; dep[b] = d; }
    free(diff);
    free(far);
    return dep;
}

static void measure(Fn *f) {
    Cfg c;
    cfg_blocks(f, &c);
    uint8_t *cold = cold_blocks(f, &c);
    f->size = 0;
    for (int b = 0; b < c.nb; b++)
        if (!cold[b])
            for (int i = c.b[b].beg; i < c.b[b].end; i++) if (f->v[i].op != O_LAB) f->size++;
    free(cold);
    cfg_free(&c);
}

/* Remplace l'appel à la position p par le corps de g. */
static bool inline_at(Fn *f, int p, const Fn *g, Fn *out) {
    int stk = f->v[p].stk;
    if (stk < 0) return false;
    long base = 0;
    int first = p;
    if (stk > 0) {
        /* Arguments de pile : rangés juste avant l'appel, dans le bloc. */
        uint8_t *cov = xcalloc((size_t)stk, 1);
        int got = 0;
        for (int j = p - 1; j >= 0; j--) {
            const Ins *x = &f->v[j];
            if (x->op == O_LAB || x->op == O_CALL || x->op == O_CALLI || ends_block(x)) break;
            if (x->d.k == K_MEM && x->d.r == RSP) {
                int w = x->op == O_ST1 ? 1 : 8;
                for (int q = 0; q < w && x->d.i + q < stk; q++)
                    if (!cov[x->d.i + q]) { cov[x->d.i + q] = 1; got++; }
                first = j;
            }
        }
        /* Chaque case de 8 octets doit avoir reçu une valeur. */
        bool full = true;
        for (int q = 0; q < stk; q += 8) if (!cov[q]) full = false;
        free(cov);
        if (!full || !got) return false;
        base = (f->low - stk) / 16 * 16 - 16;
        while (base + stk > f->low) base -= 16;
        for (int q = 0; q < stk; q += 8) fn_zone(f, base + q, base + q + 8, false);
    }
    long shift = f->low < 0 ? (f->low - 15) / 16 * 16 : 0;
    for (int z = 0; z < g->nz; z++) fn_zone(f, g->z[z].lo + shift, g->z[z].hi + shift, g->z[z].one);
    int lab0 = f->nlab;
    for (int l = 0; l < g->nlab; l++) fn_label(f, g->labcold[l]);
    int cont = fn_label(f, false);
    int v0 = f->nv - NPHYS;
    f->nv += g->nv - NPHYS;
    /* Le préfixe [.., p[ a déjà été recopié dans out par l'appelant ;
     * ses rangements de pile doivent viser la nouvelle zone. */
    if (stk > 0)
        for (int j = out->n - (p - first); j < out->n; j++) {
            Ins *x = &out->v[j];
            if (x->d.k == K_MEM && x->d.r == RSP) { x->d.r = RBP; x->d.i += base; }
        }
    for (int j = 0; j < g->n; j++) {
        Ins x = g->v[j];
        if (x.op == O_RET) {
            Ins *q = fn_push(out);
            q->op = O_JMP;
            q->lab = cont;
            continue;
        }
        if (x.op == O_LAB || x.op == O_JMP || x.op == O_JCC) x.lab += lab0;
        Opd *o[3] = {&x.a, &x.b, &x.d};
        for (int k = 0; k < 3; k++) {
            if (o[k]->k == K_REG && o[k]->r >= NPHYS) o[k]->r += v0;
            if (o[k]->k == K_MEM) {
                if (o[k]->x >= NPHYS) o[k]->x += v0;
                if (o[k]->r >= NPHYS) o[k]->r += v0;
                else if (o[k]->r == RBP) o[k]->i += o[k]->i < 0 ? shift : base - 16;
            }
        }
        *fn_push(out) = x;
    }
    Ins *q = fn_push(out);
    q->op = O_LAB;
    q->lab = cont;
    return true;
}

#define INLINE_SMALL 34    /* intégrée partout */
#define INLINE_LOOP 1000    /* intégrée dans une boucle */
#define INLINE_ONCE 2000   /* intégrée si c'est l'unique appel */
#define INLINE_GROWTH 16000/* plafond d'instructions de l'appelant */

static void inline_calls(Fn *f, Fn *fs, const int *order, int nf) {
    Cfg c;
    cfg_blocks(f, &c);
    uint8_t *cold = cold_blocks(f, &c);
    int *dep = loop_depth(f, &c, cold);
    int grown = f->n;
    Fn out = *f;
    out.v = NULL;
    out.n = out.cap = 0;
    bool any = false;
    for (int b = 0; b < c.nb; b++)
        for (int p = c.b[b].beg; p < c.b[b].end; p++) {
            const Ins *i = &f->v[p];
            if (i->op == O_CALL && !cold[b] && !(i->fl & F_NORET)) {
                int k = find_fn(fs, order, nf, i->sym);
                Fn *g = k >= 0 ? &fs[k] : NULL;
                if (g && g != f && g->ok && g->state == 2 && !g->rec && grown < INLINE_GROWTH &&
                    (g->size <= INLINE_SMALL || (dep[b] > 0 && g->size <= INLINE_LOOP) ||
                     (g->sites == 1 && g->size <= INLINE_ONCE))) {
                    if (inline_at(f, p, g, &out)) { grown += g->n; any = true; continue; }
                }
            }
            *fn_push(&out) = f->v[p];
        }
    free(dep);
    free(cold);
    cfg_free(&c);
    free(f->v);
    f->v = out.v;
    f->n = out.n;
    f->cap = out.cap;
    if (any) simplify(f, 5);
    for (int k = 0; k < 4 && f->ok && cancel_refs(f); k++) simplify(f, 3);
}

/* Traite les fonctions appelées avant l'appelant ; repère les cycles. */
static void visit(Fn *fs, const int *order, int nf, int k, int *stack, int *sp) {
    Fn *f = &fs[k];
    if (f->state == 1) { /* cycle : tout ce qui est au-dessus de k y participe */
        for (int i = *sp - 1; i >= 0; i--) { fs[stack[i]].rec = true; if (stack[i] == k) break; }
        return;
    }
    if (f->state || !f->ok) return;
    f->state = 1;
    stack[(*sp)++] = k;
    for (int p = 0; p < f->n; p++)
        if (f->v[p].op == O_CALL) {
            int g = find_fn(fs, order, nf, f->v[p].sym);
            if (g >= 0) visit(fs, order, nf, g, stack, sp);
        }
    (*sp)--;
    inline_calls(f, fs, order, nf);
    if (f->ok) measure(f);
    f->state = 2;
}

/* ------------------------------------------------------------------ */
/* Allocation des registres                                            */

typedef struct { int *v; int n, cap; } Vec;
static void vec_add(Vec *a, int x) {
    if (a->n == a->cap) {
        a->cap = a->cap ? a->cap * 2 : 8;
        a->v = xrealloc(a->v, (size_t)a->cap * sizeof *a->v);
    }
    a->v[a->n++] = x;
}

typedef struct { int p; int phys; uint64_t w; int next; } Hint; /* p : partenaire ou -1 */

typedef struct {
    int nv;
    int *uf;          /* fusion des copies */
    Vec *adj;
    uint64_t *hash;   /* ensemble des arêtes */
    size_t hcap, hn;
    unsigned *forbid;
    uint64_t *cost;
    int *color;       /* registre, ou -1 : en mémoire */
    int *home;        /* case de pile + 1, 0 si aucune */
    Hint *hint;
    int nhint, caphint;
    int *hhead;
    Vec *cross;       /* par instruction d'appel froid : valeurs traversantes */
} Ra;

static size_t hpos(const Ra *r, uint64_t key) {
    size_t h = (size_t)((key * UINT64_C(0x9E3779B97F4A7C15)) >> 20) & (r->hcap - 1);
    while (r->hash[h] && r->hash[h] != key) h = (h + 1) & (r->hcap - 1);
    return h;
}
static uint64_t ekey(int a, int b) {
    return a < b ? ((uint64_t)(unsigned)a << 32) | (unsigned)b : ((uint64_t)(unsigned)b << 32) | (unsigned)a;
}
static bool edge_has(const Ra *r, int a, int b) { return r->hash[hpos(r, ekey(a, b))] != 0; }
static void edge_add(Ra *r, int a, int b) {
    if (a == b) return;
    if (r->hn * 2 >= r->hcap) {
        uint64_t *old = r->hash;
        size_t oc = r->hcap;
        r->hcap *= 2;
        r->hash = xcalloc(r->hcap, sizeof *r->hash);
        for (size_t i = 0; i < oc; i++) if (old[i]) r->hash[hpos(r, old[i])] = old[i];
        free(old);
    }
    size_t h = hpos(r, ekey(a, b));
    if (r->hash[h]) return;
    r->hash[h] = ekey(a, b);
    r->hn++;
    vec_add(&r->adj[a], b);
    vec_add(&r->adj[b], a);
}
static void hint_add(Ra *r, int v, int p, int phys, uint64_t w) {
    if (r->nhint == r->caphint) {
        r->caphint = r->caphint ? r->caphint * 2 : 64;
        r->hint = xrealloc(r->hint, (size_t)r->caphint * sizeof *r->hint);
    }
    Hint *h = &r->hint[r->nhint];
    h->p = p;
    h->phys = phys;
    h->w = w;
    h->next = r->hhead[v];
    r->hhead[v] = r->nhint++;
}

#define FREQ0 UINT64_C(4096)

static uint64_t *block_freq(const Fn *f, const Cfg *c) {
    uint8_t *cold = cold_blocks(f, c);
    int *dep = loop_depth(f, c, cold);
    uint64_t *fr = xcalloc((size_t)c->nb + 1, sizeof *fr);
    for (int b = 0; b < c->nb; b++) {
        int d = dep[b] > 6 ? 6 : dep[b];
        fr[b] = cold[b] ? FREQ0 / 64 : FREQ0 << (3 * d);
    }
    free(cold);
    free(dep);
    return fr;
}

static void forbid_live(Ra *r, const Word *l, size_t w, int except, unsigned mask) {
    for (size_t q = 0; q < w; q++)
        for (Word m = q ? l[q] : l[0] & ~(Word)0xFFFF; m; m &= m - 1) {
            int v = (int)(q * 64) + __builtin_ctzll(m);
            if (v != except) r->forbid[v] |= mask;
        }
}

static void build_graph(Fn *f, Ra *r, const Cfg *c, const uint64_t *fr) {
    Word *l = xcalloc(c->w, sizeof(Word));
    for (int b = 0; b < c->nb; b++) {
        memcpy(l, c->out + (size_t)b * c->w, c->w * sizeof(Word));
        uint64_t w = fr[b];
        bool coldb = w < FREQ0;
        for (int p = c->b[b].end - 1; p >= c->b[b].beg; p--) {
            const Ins *i = &f->v[p];
            int d = writes(i);
            int src = i->op == O_MOV && is_reg(&i->a) ? i->a.r : -1;
            if (d >= 0) {
                if (d >= NPHYS) {
                    r->cost[d] += w;
                    unsigned ph = (unsigned)(l[0] & 0xFFFF);
                    if (src >= 0 && src < NPHYS) ph &= ~M(src);
                    r->forbid[d] |= ph;
                    for (size_t q = 0; q < c->w; q++)
                        for (Word m = q ? l[q] : l[0] & ~(Word)0xFFFF; m; m &= m - 1) {
                            int v = (int)(q * 64) + __builtin_ctzll(m);
                            if (v != d && v != src) edge_add(r, d, v);
                        }
                } else {
                    forbid_live(r, l, c->w, src, M(d));
                }
            }
            switch (i->op) {
            case O_CALL: case O_CALLI:
                if (i->fl & F_NORET) break;
                /* Le résultat de l'appel ne doit écraser personne. */
                forbid_live(r, l, c->w, -1, (unsigned)l[0] & (M(RAX) | M(RDX)));
                if (coldb) {
                    for (size_t q = 0; q < c->w; q++)
                        for (Word m = q ? l[q] : l[0] & ~(Word)0xFFFF; m; m &= m - 1)
                            vec_add(&r->cross[p], (int)(q * 64) + __builtin_ctzll(m));
                } else forbid_live(r, l, c->w, -1, CALLER_SAVED);
                break;
            case O_QUO: case O_REM: case O_UMUL: case O_UMULH: {
                unsigned mk = M(RAX) | M(RDX);
                forbid_live(r, l, c->w, d, mk);
                if (is_v(&i->b)) r->forbid[i->b.r] |= mk;
                if (i->b.k == K_MEM) {
                    if (i->b.r >= NPHYS) r->forbid[i->b.r] |= mk;
                    if (i->b.x >= NPHYS) r->forbid[i->b.x] |= mk;
                }
                if (is_v(&i->a)) hint_add(r, i->a.r, -1, RAX, w);
                if (d >= NPHYS) hint_add(r, d, -1, i->op == O_REM || i->op == O_UMULH ? RDX : RAX, w);
                break;
            }
            case O_SHL: case O_SHR: case O_SAR:
                if (is_reg(&i->b)) {
                    forbid_live(r, l, c->w, -1, M(RCX));
                    if (d >= NPHYS) r->forbid[d] |= M(RCX);
                    if (is_v(&i->a)) r->forbid[i->a.r] |= M(RCX);
                    if (is_v(&i->b) && !same_opd(&i->a, &i->b)) hint_add(r, i->b.r, -1, RCX, w);
                }
                break;
            default: break;
            }
            if (src >= 0 && d >= 0) {
                if (src < NPHYS && d >= NPHYS) hint_add(r, d, -1, src, w * 2);
                if (d < NPHYS && src >= NPHYS) hint_add(r, src, -1, d, w * 2);
            } else if (d >= NPHYS && is_v(&i->a) &&
                       (is_alu(i->op) || is_shift(i->op) || i->op == O_NEG || i->op == O_NOT ||
                        i->op == O_INSB)) {
                hint_add(r, d, i->a.r, -1, w);
                hint_add(r, i->a.r, d, -1, w);
                if (commutes(i->op) && is_v(&i->b)) {
                    hint_add(r, d, i->b.r, -1, w);
                    hint_add(r, i->b.r, d, -1, w);
                }
            }
            int rd[8], n = reads(i, rd);
            for (int k = 0; k < n; k++) if (rd[k] >= NPHYS) r->cost[rd[k]] += w;
            live_step(f, i, l);
        }
    }
    free(l);
}

typedef struct { uint64_t w; int p; } MoveRef;
static int cmp_move(const void *a, const void *b) {
    const MoveRef *x = a, *y = b;
    return x->w != y->w ? (x->w > y->w ? -1 : 1) : (x->p > y->p) - (x->p < y->p);
}

static void coalesce(Fn *f, Ra *r, const Cfg *c, const uint64_t *fr) {
    MoveRef *mv = xcalloc((size_t)f->n, sizeof *mv);
    int n = 0;
    for (int b = 0; b < c->nb; b++)
        for (int p = c->b[b].beg; p < c->b[b].end; p++)
            if (f->v[p].op == O_MOV && is_v(&f->v[p].a) && is_v(&f->v[p].d)) {
                mv[n].w = fr[b];
                mv[n++].p = p;
            }
    qsort(mv, (size_t)n, sizeof *mv, cmp_move);
    for (int k = 0; k < n; k++) {
        int x = uf_find(r->uf, f->v[mv[k].p].d.r), y = uf_find(r->uf, f->v[mv[k].p].a.r);
        if (x == y || edge_has(r, x, y)) continue;
        unsigned fb = r->forbid[x] | r->forbid[y];
        int av = __builtin_popcount(ALLOCABLE & ~fb);
        if (av < 2) continue;
        if (y < x) { int t = x; x = y; y = t; }
        r->uf[y] = x;
        r->forbid[x] = fb;
        r->cost[x] += r->cost[y];
        for (int j = 0; j < r->adj[y].n; j++) {
            int q = uf_find(r->uf, r->adj[y].v[j]);
            if (q != x) edge_add(r, x, q);
        }
    }
    free(mv);
    /* Les listes d'adjacence ne gardent que des représentants. */
    for (int v = NPHYS; v < r->nv; v++) {
        if (r->uf[v] != v) { r->adj[v].n = 0; continue; }
        Vec *a = &r->adj[v];
        int w = 0;
        for (int j = 0; j < a->n; j++) if (r->uf[a->v[j]] == a->v[j]) a->v[w++] = a->v[j];
        a->n = w;
    }
}

static int pick_color(const Ra *r, int v, unsigned used_callee, bool *newcallee) {
    unsigned av = ALLOCABLE & ~r->forbid[v];
    for (int j = 0; j < r->adj[v].n; j++) {
        int c = r->color[r->adj[v].v[j]];
        if (c >= 0) av &= ~M(c);
    }
    if (!av) return -1;
    int64_t best = INT64_MIN;
    int bc = -1;
    static const int ORD[] = {RAX, RCX, RDX, RSI, RDI, R8, R9, R10, RBX, R12, R13, R14, R15};
    for (size_t k = 0; k < sizeof ORD / sizeof *ORD; k++) {
        int c = ORD[k];
        if (!(av & M(c))) continue;
        int64_t s = 0;
        for (int h = r->hhead[v]; h >= 0; h = r->hint[h].next) {
            const Hint *q = &r->hint[h];
            if (q->phys == c) s += (int64_t)q->w;
            if (q->p >= 0) {
                int o = r->uf[q->p];
                while (r->uf[o] != o) o = r->uf[o];
                if (o != v && r->color[o] == c) s += (int64_t)q->w;
            }
        }
        if ((CALLEE_SAVED & M(c)) && !(used_callee & M(c))) s -= (int64_t)(2 * FREQ0);
        if (s > best) { best = s; bc = c; }
    }
    *newcallee = (CALLEE_SAVED & M(bc)) && !(used_callee & M(bc));
    return bc;
}

static void color_graph(Fn *f, Ra *r) {
    int nv = r->nv;
    int *deg = xcalloc((size_t)nv, sizeof *deg), *stk = xcalloc((size_t)nv, sizeof *stk);
    uint8_t *gone = xcalloc((size_t)nv, 1), *used = xcalloc((size_t)nv, 1);
    int sp = 0, left = 0;
    int *wl = xcalloc((size_t)nv, sizeof *wl);
    int wn = 0;
    (void)f;
    #define AVN(v) __builtin_popcount(ALLOCABLE & ~r->forbid[v])
    for (int v = NPHYS; v < nv; v++) {
        r->color[v] = -1;
        if (r->uf[v] != v || !r->cost[v]) { gone[v] = 1; continue; }
        deg[v] = r->adj[v].n;
        left++;
        if (deg[v] < AVN(v)) { wl[wn++] = v; used[v] = 1; }
    }
    while (left > 0) {
        int v = -1;
        while (wn > 0) { int t = wl[--wn]; if (!gone[t]) { v = t; break; } }
        if (v < 0) {
            /* Aucun nœud facile : retire le moins coûteux par voisin. */
            double bs = 0;
            for (int t = NPHYS; t < nv; t++) {
                if (gone[t]) continue;
                double s = (double)r->cost[t] / (double)(deg[t] + 1);
                if (v < 0 || s < bs) { v = t; bs = s; }
            }
        }
        gone[v] = 1;
        left--;
        stk[sp++] = v;
        for (int j = 0; j < r->adj[v].n; j++) {
            int q = r->adj[v].v[j];
            if (gone[q]) continue;
            deg[q]--;
            if (!used[q] && deg[q] < AVN(q)) { used[q] = 1; wl[wn++] = q; }
        }
    }
    unsigned callee = 0;
    while (sp > 0) {
        int v = stk[--sp];
        bool nc = false;
        int c = pick_color(r, v, callee, &nc);
        if (c >= 0 && nc && r->cost[v] <= 2 * FREQ0) c = -1;
        else if (c < 0) {
            /* Déloge un groupe de voisins moins coûteux que v. */
            uint64_t sum[NPHYS] = {0};
            unsigned can = ALLOCABLE & ~r->forbid[v];
            for (int j = 0; j < r->adj[v].n; j++) {
                int q = r->color[r->adj[v].v[j]];
                if (q >= 0) sum[q] += r->cost[r->adj[v].v[j]];
            }
            int bc = -1;
            for (int k = 0; k < NPHYS; k++)
                if ((can & M(k)) && (bc < 0 || sum[k] < sum[bc])) bc = k;
            if (bc >= 0 && sum[bc] < r->cost[v]) {
                c = bc;
                int start = sp;
                for (int j = 0; j < r->adj[v].n; j++) {
                    int q = r->adj[v].v[j];
                    if (r->color[q] == bc) { r->color[q] = -1; if (used[q] < 4) { used[q] = (uint8_t)(used[q] + 2); stk[sp++] = q; } }
                }
                (void)start;
            }
        }
        r->color[v] = c;
        if (c >= 0) callee |= CALLEE_SAVED & M(c);
    }
    #undef AVN
    free(deg); free(stk); free(gone); free(used); free(wl);
}

/* ------------------------------------------------------------------ */
/* Écriture de l'assembleur                                            */

typedef struct {
    Fn *f;
    Ra *r;
    Buf *o;
    const char *pre;    /* préfixe d'étiquettes */
    long *zoff;         /* nouveau déplacement de chaque zone */
    long homebase;
    unsigned busy;      /* registres cités par l'instruction courante */
    int borrowed[2], nb;
    bool r11free;
    Opd *remat;         /* valeur en mémoire d'origine (argument de pile) */
} Em;

#define EM(...) buf_fmt(e->o, "\t" __VA_ARGS__)

static int root(const Ra *r, int v) {
    while (r->uf[v] != v) v = r->uf[v];
    return v;
}
/* Emplacement final d'un registre virtuel ou physique. */
static Opd loc(Em *e, int v) {
    if (v < NPHYS) return o_reg(v);
    v = root(e->r, v);
    if (e->r->color[v] >= 0) return o_reg(e->r->color[v]);
    if (e->remat[v].k == K_MEM) return e->remat[v];
    Opd m = o_no();
    m.k = K_MEM;
    m.r = RBP;
    m.i = e->homebase - 8L * e->r->home[v];
    m.sym = NULL;
    return m;
}
static int scratch(Em *e) {
    if (e->r11free) { e->r11free = false; return R11; }
    for (int k = RAX; k < NPHYS && e->nb < 2; k++)
        if ((ALLOCABLE & M(k)) && !(e->busy & M(k))) {
            e->busy |= M(k);
            EM("movq %s, %%xmm%d\n", N64[k], RO_XMM_HI - e->nb);
            e->borrowed[e->nb++] = k;
            return k;
        }
    refuse(e->f, __LINE__);
    return R11;
}
static void give_back(Em *e) {
    while (e->nb > 0) {
        e->nb--;
        EM("movq %%xmm%d, %s\n", RO_XMM_HI - e->nb, N64[e->borrowed[e->nb]]);
    }
    e->r11free = true;
}
static const char *str(const Opd *o, int w, char *b, size_t cap) {
    if (o->k == K_REG) return w == 8 ? N64[o->r] : w == 4 ? N32[o->r] : N8[o->r];
    if (o->k == K_IMM) {
        int64_t v = o->i;
        if (w == 1) v = (int8_t)v;
        if (w == 4) v = (int32_t)v;
        snprintf(b, cap, "$%" PRId64, v);
    } else if (o->k == K_XMM) snprintf(b, cap, "%%xmm%d", o->r);
    else if (o->sym) snprintf(b, cap, "%s(%%rip)", o->sym);
    else if (o->x >= 0 && o->r >= 0)
        snprintf(b, cap, "%" PRId64 "(%s,%s,%d)", o->i, N64[o->r], N64[o->x], o->sc);
    else if (o->i) snprintf(b, cap, "%" PRId64 "(%s)", o->i, N64[o->r]);
    else snprintf(b, cap, "(%s)", N64[o->r]);
    return b;
}
#define S(o, w) str(&(o), (w), (char[1400]){0}, 1400)

static bool mentions(const Opd *m, int r) {
    return (m->k == K_REG && m->r == r) || (m->k == K_MEM && (m->r == r || m->x == r));
}

/* Traduit un opérande : registres alloués, adresses de pile finales. */
static Opd low(Em *e, const Opd *o) {
    if (o->k == K_REG) return loc(e, o->r);
    if (o->k != K_MEM || o->sym) return *o;
    Opd m = *o;
    if (m.r == RBP) {
        if (m.i < 0) {
            int z = zone_of(e->f, (long)m.i);
            if (z < 0) { refuse(e->f, __LINE__); return m; }
            m.i = m.i - e->f->z[z].lo + e->zoff[z];
        }
    } else if (m.r != RSP) {
        Opd b = loc(e, m.r);
        if (b.k == K_MEM) {
            int t = scratch(e);
            EM("movq %s, %s\n", S(b, 8), N64[t]);
            b = o_reg(t);
        }
        m.r = b.r;
    }
    if (m.x >= 0) {
        Opd x = loc(e, m.x);
        if (x.k == K_MEM) {
            int t = scratch(e);
            EM("movq %s, %s\n", S(x, 8), N64[t]);
            x = o_reg(t);
        }
        m.x = x.r;
    }
    return m;
}
static void mark_busy(Em *e, const Ins *i) {
    e->busy = M(RSP) | M(RBP) | M(R11);
    const Opd *o[3] = {&i->a, &i->b, &i->d};
    for (int k = 0; k < 3; k++) {
        int q[2] = {-1, -1};
        if (o[k]->k == K_REG) q[0] = o[k]->r;
        if (o[k]->k == K_MEM) { q[0] = o[k]->r; q[1] = o[k]->x; }
        for (int j = 0; j < 2; j++)
            if (q[j] >= 0) { Opd l = loc(e, q[j]); if (l.k == K_REG) e->busy |= M(l.r); }
    }
    if (i->op == O_QUO || i->op == O_REM || i->op == O_UMUL || i->op == O_UMULH) e->busy |= M(RAX) | M(RDX);
    if (is_shift(i->op) && i->b.k == K_REG) e->busy |= M(RCX);
}

static void put_imm(Em *e, int r, int64_t v, bool flags_live) {
    if (v == 0 && !flags_live) EM("xorl %s, %s\n", N32[r], N32[r]);
    else if (v >= 0 && v <= (int64_t)UINT32_MAX) EM("movl $%" PRId64 ", %s\n", v, N32[r]);
    else if (fits32(v)) EM("movq $%" PRId64 ", %s\n", v, N64[r]);
    else EM("movabsq $%" PRId64 ", %s\n", v, N64[r]);
}
static void move8(Em *e, Opd a, Opd d, bool flags_live) {
    if (same_opd(&a, &d)) return;
    if (a.k == K_IMM) {
        if (d.k == K_REG) { put_imm(e, d.r, a.i, flags_live); return; }
        if (fits32(a.i)) { EM("movq %s, %s\n", S(a, 8), S(d, 8)); return; }
    }
    if (d.k == K_MEM && a.k != K_REG) {
        int t = scratch(e);
        move8(e, a, o_reg(t), flags_live);
        EM("movq %s, %s\n", N64[t], S(d, 8));
        return;
    }
    EM("movq %s, %s\n", S(a, 8), S(d, 8));
}
static const char *alu_name(int op) {
    switch (op) {
    case O_ADD: return "addq";
    case O_SUB: return "subq";
    case O_AND: return "andq";
    case O_OR: return "orq";
    case O_XOR: return "xorq";
    case O_IMUL: return "imulq";
    case O_SHL: return "shlq";
    case O_SHR: return "shrq";
    case O_SAR: return "sarq";
    default: return "btcq";
    }
}

static void emit_ins(Em *e, int p) {
    Fn *f = e->f;
    const Ins *i = &f->v[p];
    e->nb = 0;
    e->r11free = true;
    mark_busy(e, i);
    bool fl = false;
    if (i->op == O_MOV && is_imm(&i->a)) {
        /* xorl écrase les drapeaux : interdit s'ils servent encore. */
        for (int j = p + 1; j < f->n; j++) {
            if (uses_flags(&f->v[j])) { fl = true; break; }
            if (sets_flags(&f->v[j]) || f->v[j].op == O_LAB || f->v[j].op == O_JMP || f->v[j].op == O_RET) break;
        }
    }
    switch (i->op) {
    case O_LAB: buf_fmt(e->o, "%s%d:\n", e->pre, i->lab); return;
    case O_JMP: EM("jmp %s%d\n", e->pre, i->lab); return;
    case O_JCC: EM("j%s %s%d\n", CCN[i->cc], e->pre, i->lab); return;
    case O_UD2: EM("ud2\n"); return;
    case O_MOV: {
        Opd a = low(e, &i->a), d = low(e, &i->d);
        move8(e, a, d, fl);
        break;
    }
    case O_ZX1: case O_ZX4: case O_SX4: {
        Opd a = low(e, &i->a), d = low(e, &i->d);
        if (a.k == K_IMM) {
            int64_t v = i->op == O_ZX1 ? (a.i & 255) : i->op == O_ZX4 ? (int64_t)(uint32_t)a.i : (int32_t)a.i;
            move8(e, o_imm(v), d, true);
            break;
        }
        int t = d.k == K_REG ? d.r : scratch(e);
        if (i->op == O_ZX1) EM("movzbl %s, %s\n", S(a, 1), N32[t]);
        else if (i->op == O_ZX4) EM("movl %s, %s\n", S(a, 4), N32[t]);
        else EM("movslq %s, %s\n", S(a, 4), N64[t]);
        if (d.k == K_MEM) EM("movq %s, %s\n", N64[t], S(d, 8));
        break;
    }
    case O_ST1: {
        Opd a = low(e, &i->a), d = low(e, &i->d);
        if (a.k == K_MEM) {
            int t = scratch(e);
            EM("movzbl %s, %s\n", S(a, 1), N32[t]);
            a = o_reg(t);
        }
        EM("movb %s, %s\n", S(a, 1), S(d, 1));
        break;
    }
    case O_INSB: {
        Opd a = low(e, &i->a), b = low(e, &i->b), d = low(e, &i->d);
        if (d.k == K_MEM && same_opd(&a, &d) && b.k != K_MEM) {
            EM("movb %s, %s\n", S(b, 1), S(d, 1));
            break;
        }
        int t = d.k == K_REG && !(mentions(&b, d.r) && !same_opd(&a, &d)) ? d.r : scratch(e);
        move8(e, a, o_reg(t), true);
        EM("movb %s, %s\n", S(b, 1), N8[t]);
        move8(e, o_reg(t), d, true);
        break;
    }
    case O_LEA: {
        Opd a = low(e, &i->a), d = low(e, &i->d);
        int t = d.k == K_REG ? d.r : scratch(e);
        if (!a.sym && a.x < 0 && a.i == 0) EM("movq %s, %s\n", N64[a.r], N64[t]);
        else EM("leaq %s, %s\n", S(a, 8), N64[t]);
        if (d.k == K_MEM) EM("movq %s, %s\n", N64[t], S(d, 8));
        break;
    }
    case O_ADD: case O_SUB: case O_AND: case O_OR: case O_XOR: case O_IMUL: {
        Opd a = low(e, &i->a), b = low(e, &i->b), d = low(e, &i->d);
        bool fu = flags_used(f, p);
        const char *mn = alu_name(i->op);
        if (commutes(i->op) && d.k == K_REG && mentions(&b, d.r) && b.k == K_REG && !same_opd(&a, &d)) {
            Opd t = a;
            a = b;
            b = t;
        }
        if (i->op == O_IMUL && b.k == K_IMM && fits32(b.i) && a.k != K_IMM) {
            int t = d.k == K_REG ? d.r : scratch(e);
            if (!fu && a.k == K_REG && (b.i == 3 || b.i == 5 || b.i == 9))
                EM("leaq (%s,%s,%d), %s\n", N64[a.r], N64[a.r], (int)b.i - 1, N64[t]);
            else EM("imulq %s, %s, %s\n", S(b, 8), S(a, 8), N64[t]);
            if (d.k == K_MEM) EM("movq %s, %s\n", N64[t], S(d, 8));
            break;
        }
        if (d.k == K_MEM && same_opd(&a, &d) && i->op != O_IMUL && b.k != K_MEM &&
            !(b.k == K_IMM && !fits32(b.i))) {
            EM("%s %s, %s\n", mn, S(b, 8), S(d, 8));
            break;
        }
        if (!fu && d.k == K_REG && a.k == K_REG && a.r != d.r && (i->op == O_ADD || i->op == O_SUB)) {
            if (b.k == K_REG && i->op == O_ADD) {
                EM("leaq (%s,%s,1), %s\n", N64[a.r], N64[b.r], N64[d.r]);
                break;
            }
            if (b.k == K_IMM && b.i > INT32_MIN && b.i <= INT32_MAX) {
                EM("leaq %" PRId64 "(%s), %s\n", i->op == O_ADD ? b.i : -b.i, N64[a.r], N64[d.r]);
                break;
            }
        }
        int t = d.k == K_REG && (same_opd(&a, &d) || !mentions(&b, d.r)) ? d.r : scratch(e);
        if (b.k == K_IMM && !fits32(b.i)) {
            int u = scratch(e);
            put_imm(e, u, b.i, true);
            b = o_reg(u);
        }
        move8(e, a, o_reg(t), true);
        EM("%s %s, %s\n", mn, S(b, 8), N64[t]);
        if (d.k == K_MEM || d.r != t) EM("movq %s, %s\n", N64[t], S(d, 8));
        break;
    }
    case O_SHL: case O_SHR: case O_SAR: case O_BTC: {
        Opd a = low(e, &i->a), b = low(e, &i->b), d = low(e, &i->d);
        if (b.k != K_IMM) { move8(e, b, o_reg(RCX), true); b = o_reg(RCX); }
        else b.i &= 63;
        int t = d.k == K_REG ? d.r : scratch(e);
        move8(e, a, o_reg(t), true);
        EM("%s %s, %s\n", alu_name(i->op), S(b, 1), N64[t]);
        if (d.k == K_MEM) EM("movq %s, %s\n", N64[t], S(d, 8));
        break;
    }
    case O_NEG: case O_NOT: {
        Opd a = low(e, &i->a), d = low(e, &i->d);
        int t = d.k == K_REG ? d.r : scratch(e);
        move8(e, a, o_reg(t), true);
        EM("%s %s\n", i->op == O_NEG ? "negq" : "notq", N64[t]);
        if (d.k == K_MEM) EM("movq %s, %s\n", N64[t], S(d, 8));
        break;
    }
    case O_RMW: {
        Opd b = low(e, &i->b), d = low(e, &i->d);
        if (b.k == K_MEM || (b.k == K_IMM && !fits32(b.i))) {
            int t = scratch(e);
            move8(e, b, o_reg(t), true);
            b = o_reg(t);
        }
        EM("%s %s, %s\n", alu_name(i->cc), S(b, 8), S(d, 8));
        break;
    }
    case O_CMP: case O_TEST: {
        Opd a = low(e, &i->a), b = low(e, &i->b);
        const char *sf = i->w == 8 ? "q" : i->w == 4 ? "l" : "b";
        if (i->op == O_CMP && b.k == K_IMM && b.i == 0 && a.k == K_REG) {
            if (i->w == 8) EM("testq %s, %s\n", N64[a.r], N64[a.r]);
            else EM("test%s %s, %s\n", sf, S(a, i->w), S(a, i->w));
            break;
        }
        if (a.k == K_IMM || (a.k == K_MEM && b.k == K_MEM)) {
            int t = scratch(e);
            if (a.k == K_IMM) put_imm(e, t, a.i, false);
            else if (i->w == 1) EM("movzbl %s, %s\n", S(a, 1), N32[t]);
            else if (i->w == 4) EM("movl %s, %s\n", S(a, 4), N32[t]);
            else EM("movq %s, %s\n", S(a, 8), N64[t]);
            a = o_reg(t);
        }
        if (b.k == K_IMM && i->w == 8 && !fits32(b.i)) {
            int t = scratch(e);
            put_imm(e, t, b.i, false);
            b = o_reg(t);
        }
        EM("%s%s %s, %s\n", i->op == O_CMP ? "cmp" : "test", sf, S(b, i->w), S(a, i->w));
        break;
    }
    case O_SETCC: {
        Opd d = low(e, &i->d);
        EM("set%s %s\n", CCN[i->cc], S(d, 1));
        break;
    }
    case O_QUO: case O_REM: case O_UMUL: case O_UMULH: {
        Opd a = low(e, &i->a), b = low(e, &i->b), d = low(e, &i->d);
        if (b.k == K_IMM) {
            int t = scratch(e);
            put_imm(e, t, b.i, true);
            b = o_reg(t);
        }
        move8(e, a, o_reg(RAX), true);
        if (i->op == O_UMUL || i->op == O_UMULH) EM("mulq %s\n", S(b, 8));
        else {
            if (i->cc) EM("cqo\n");
            else EM("xorl %%edx, %%edx\n");
            EM("%s %s\n", i->cc ? "idivq" : "divq", S(b, 8));
        }
        move8(e, o_reg(i->op == O_REM || i->op == O_UMULH ? RDX : RAX), d, true);
        break;
    }
    case O_CALL: case O_CALLI: {
        const Vec *x = &e->r->cross[p];
        int saved[NPHYS], ns = 0;
        unsigned done = 0;
        for (int k = 0; k < x->n; k++) {
            int v = root(e->r, x->v[k]);
            int c = e->r->color[v];
            if (c < 0 || !(CALLER_SAVED & M(c)) || (done & M(c))) continue;
            done |= M(c);
            saved[ns++] = v;
        }
        for (int k = 0; k < ns; k++)
            EM("movq %s, %ld(%%rbp)\n", N64[e->r->color[saved[k]]], e->homebase - 8L * e->r->home[saved[k]]);
        if (i->op == O_CALLI) EM("call *%%rax\n");
        else EM("call %s\n", i->sym);
        for (int k = 0; k < ns; k++)
            EM("movq %ld(%%rbp), %s\n", e->homebase - 8L * e->r->home[saved[k]], N64[e->r->color[saved[k]]]);
        return;
    }
    case O_XOP: {
        Opd a = low(e, &i->a), d = low(e, &i->d);
        EM("%s %s, %s\n", i->sym, S(a, 8), S(d, 8));
        break;
    }
    default: refuse(f, __LINE__); return;
    }
    give_back(e);
}

/* Place les blocs froids en fin de fonction : le chemin courant est
 * contigu en mémoire. */
static void layout(Fn *f) {
    Cfg c;
    cfg_blocks(f, &c);
    uint8_t *cold = cold_blocks(f, &c);
    int *lab = xcalloc((size_t)c.nb + 1, sizeof *lab);
    for (int b = 0; b < c.nb; b++) {
        lab[b] = -1;
        if (f->v[c.b[b].beg].op == O_LAB) lab[b] = f->v[c.b[b].beg].lab;
    }
    Fn g = *f;
    g.v = NULL;
    g.n = g.cap = 0;
    if (c.nb) cold[0] = 0;
    for (int b = 0; b < c.nb; b++)
        if (lab[b] < 0) lab[b] = fn_label(f, false) | (1 << 30);
    for (int pass = 0; pass < 2; pass++)
        for (int b = 0; b < c.nb; b++) {
            if (cold[b] != pass) continue;
            if (lab[b] & (1 << 30)) { Ins *q = fn_push(&g); q->op = O_LAB; q->lab = lab[b] & ~(1 << 30); }
            for (int i = c.b[b].beg; i < c.b[b].end; i++) *fn_push(&g) = f->v[i];
            if (falls_through(&f->v[c.b[b].end - 1]) && b + 1 < c.nb) {
                Ins *q = fn_push(&g);
                q->op = O_JMP;
                q->lab = lab[b + 1] & ~(1 << 30);
            }
        }
    free(f->v);
    f->v = g.v;
    f->n = g.n;
    f->cap = g.cap;
    /* Les étiquettes froides ne servent plus qu'à estimer la fréquence. */
    free(lab);
    free(cold);
    cfg_free(&c);
    simplify_cfg(f);
}

static void generate(Fn *f, int idx, Buf *out) {
    lower_refs(f);
    simplify(f, 3);
    if (!f->ok) return;
    layout(f);
    fold_addresses(f);
    dce(f);
    sink_loads(f);
    fold_loads(f);
    dce(f);
    split_webs(f);
    if (!f->ok) return;
    Cfg c;
    cfg_live(f, &c);
    uint64_t *fr = block_freq(f, &c);
    Ra r;
    memset(&r, 0, sizeof r);
    r.nv = f->nv;
    size_t nv = (size_t)f->nv;
    r.uf = xcalloc(nv, sizeof *r.uf);
    r.adj = xcalloc(nv, sizeof *r.adj);
    r.hcap = 1024;
    r.hash = xcalloc(r.hcap, sizeof *r.hash);
    r.forbid = xcalloc(nv, sizeof *r.forbid);
    r.cost = xcalloc(nv, sizeof *r.cost);
    r.color = xcalloc(nv, sizeof *r.color);
    r.home = xcalloc(nv, sizeof *r.home);
    r.hhead = xcalloc(nv, sizeof *r.hhead);
    r.cross = xcalloc((size_t)f->n, sizeof *r.cross);
    for (int v = 0; v < f->nv; v++) { r.uf[v] = v; r.hhead[v] = -1; }
    build_graph(f, &r, &c, fr);
    coalesce(f, &r, &c, fr);
    /* Les préférences des valeurs fusionnées rejoignent leur représentant. */
    for (int v = NPHYS; v < f->nv; v++) {
        int t = root(&r, v);
        if (t == v || r.hhead[v] < 0) continue;
        int h = r.hhead[v];
        while (r.hint[h].next >= 0) h = r.hint[h].next;
        r.hint[h].next = r.hhead[t];
        r.hhead[t] = r.hhead[v];
        r.hhead[v] = -1;
    }
    color_graph(f, &r);

    Em e;
    memset(&e, 0, sizeof e);
    e.f = f;
    e.r = &r;
    e.remat = xcalloc(nv, sizeof *e.remat);
    int *defs = xcalloc(nv, sizeof *defs), *at = xcalloc(nv, sizeof *at);
    for (int i = 0; i < f->n; i++) {
        int d = writes(&f->v[i]);
        if (d >= NPHYS) { d = root(&r, d); defs[d]++; at[d] = i; }
    }
    /* Argument de pile jamais modifié : sa case d'arrivée suffit. */
    for (int v = NPHYS; v < f->nv; v++)
        if (defs[v] == 1 && r.color[v] < 0) {
            const Ins *x = &f->v[at[v]];
            if (x->op == O_MOV && x->a.k == K_MEM && x->a.r == RBP && x->a.i >= 16) e.remat[v] = x->a;
        }
    /* Cases des valeurs en mémoire ou sauvées autour d'un appel froid. */
    uint8_t *need = xcalloc(nv, 1);
    for (int v = NPHYS; v < f->nv; v++)
        if (root(&r, v) == v && r.color[v] < 0 && r.cost[v] && e.remat[v].k != K_MEM) need[v] = 1;
    bool calls = false;
    long outb = 0;
    for (int i = 0; i < f->n; i++) {
        if (f->v[i].op == O_CALL || f->v[i].op == O_CALLI) calls = true;
        if (f->v[i].d.k == K_MEM && f->v[i].d.r == RSP && f->v[i].d.i + 8 > outb) outb = (long)f->v[i].d.i + 8;
        for (int k = 0; k < r.cross[i].n; k++) {
            int v = root(&r, r.cross[i].v[k]);
            if (r.color[v] >= 0 && (CALLER_SAVED & M(r.color[v]))) need[v] = 1;
        }
    }
    /* Win64 : l'ombre d'appel est due dès qu'une fonction appelle,
     * même si aucun argument de pile ni aucune copie par référence
     * n'a produit de rangement relatif à %rsp. */
    if (calls && outb < RO_SHADOW) outb = RO_SHADOW;
    int nhome = 0;
    for (int v = NPHYS; v < f->nv; v++) {
        if (!need[v]) continue;
        uint8_t *tk = xcalloc((size_t)nhome + 2, 1);
        for (int j = 0; j < r.adj[v].n; j++) tk[r.home[r.adj[v].v[j]]] = 1;
        int h = 1;
        while (h <= nhome && tk[h]) h++;
        free(tk);
        if (h > nhome) nhome = h;
        r.home[v] = h;
    }
    /* Zones restées en mémoire : tassées sous %rbp. */
    long off = 0;
    bool frame = false;
    e.zoff = xcalloc((size_t)f->nz, sizeof *e.zoff);
    for (int i = 0; i < f->n; i++) {
        const Opd *o[3] = {&f->v[i].a, &f->v[i].b, &f->v[i].d};
        for (int k = 0; k < 3; k++) {
            if (o[k]->k == K_MEM && o[k]->r == RBP) frame = true;
            if (!local_mem(o[k])) continue;
            int z = zone_of(f, (long)o[k]->i);
            if (z < 0) { refuse(f, __LINE__); break; }
            if (!e.zoff[z]) { off -= f->z[z].hi - f->z[z].lo; e.zoff[z] = off; }
        }
    }
    e.homebase = off;
    off -= 8L * nhome;
    unsigned cs = 0;
    for (int v = NPHYS; v < f->nv; v++)
        if (r.uf[v] == v && r.color[v] >= 0) cs |= CALLEE_SAVED & M(r.color[v]);
    for (int i = 0; i < f->n; i++) { int d = writes(&f->v[i]); if (d >= 0 && d < NPHYS) cs |= CALLEE_SAVED & M(d); }
    long csbase = off;
    off -= 8L * __builtin_popcount(cs);
    long size = (-off + outb + 15) / 16 * 16;
    for (int v = NPHYS; v < f->nv; v++) if (e.remat[v].k == K_MEM) frame = true;
    frame = frame || calls || size > 0;
    char pre[32];
    snprintf(pre, sizeof pre, ".Lr%d_", idx);
    e.pre = pre;
    Buf body = {NULL, 0, 0};
    e.o = &body;
    buf_fmt(&body, "%s:\n", f->name);
    if (frame) {
        buf_fmt(&body, "\tpushq %%rbp\n\tmovq %%rsp, %%rbp\n");
#ifdef RO_WIN64
        if (size > 4088) {
            /* Même sondage de pile que ctx_prologue (nativegen.c) :
             * les pages du cadre sont engagées par touches de
             * 4096 octets, sans dépendance à __chkstk. */
            buf_fmt(&body, "\tmovq $%ld, %%rax\n%sW:\n\tsubq $4096, %%rsp\n\ttestq %%rsp, (%%rsp)\n\tsubq $4096, %%rax\n\tjge %sW\n\tsubq %%rax, %%rsp\n\taddq $8, %%rsp\n",
                    size + 8, pre, pre);
        } else
#endif
        if (size > 0) buf_fmt(&body, "\tsubq $%ld, %%rsp\n", size);
    }
    long k = csbase;
    for (int q = 0; q < NPHYS; q++)
        if (cs & M(q)) { k -= 8; buf_fmt(&body, "\tmovq %s, %ld(%%rbp)\n", N64[q], k); }
    for (int i = 0; i < f->n && f->ok; i++) {
        if (f->v[i].op == O_NOP) continue;
        int d = writes(&f->v[i]);
        if (d >= NPHYS && e.remat[root(&r, d)].k == K_MEM) continue;
        if (f->v[i].op == O_RET) {
            k = csbase;
            for (int q = 0; q < NPHYS; q++)
                if (cs & M(q)) { k -= 8; buf_fmt(&body, "\tmovq %ld(%%rbp), %s\n", k, N64[q]); }
            if (frame) buf_fmt(&body, "\tleave\n");
            buf_fmt(&body, "\tret\n");
            continue;
        }
        emit_ins(&e, i);
    }
    if (f->ok) buf_add(out, body.buf, body.len);
    free(body.buf);
    free(need); free(defs); free(at); free(e.remat); free(e.zoff);
    for (int v = 0; v < f->nv; v++) free(r.adj[v].v);
    for (int i = 0; i < f->n; i++) free(r.cross[i].v);
    free(r.uf); free(r.adj); free(r.hash); free(r.forbid); free(r.cost); free(r.color);
    free(r.home); free(r.hhead); free(r.hint); free(r.cross); free(fr);
    cfg_free(&c);
}

/* ------------------------------------------------------------------ */
/* Point d'entrée                                                      */

static const Fn *sort_base;
static int cmp_name(const void *a, const void *b) {
    return strcmp(sort_base[*(const int *)a].name, sort_base[*(const int *)b].name);
}

char *tom_regopt(const char *text, size_t len, const TomRegFunc *funcs, size_t nfuncs) {
    int nf = (int)nfuncs;
    Fn *fs = xcalloc(nfuncs, sizeof *fs);
    int *order = xcalloc(nfuncs, sizeof *order), *stack = xcalloc(nfuncs + 1, sizeof *stack);
    for (int i = 0; i < nf; i++) {
        parse_fn(&fs[i], text, &funcs[i]);
        if (fs[i].ok) simplify(&fs[i], 4);
        if (fs[i].ok) measure(&fs[i]);
        order[i] = i;
    }
    sort_base = fs;
    qsort(order, nfuncs, sizeof *order, cmp_name);
    for (int i = 0; i < nf; i++)
        if (fs[i].ok)
            for (int p = 0; p < fs[i].n; p++)
                if (fs[i].v[p].op == O_CALL) {
                    int g = find_fn(fs, order, nf, fs[i].v[p].sym);
                    if (g >= 0) fs[g].sites++;
                }
    int sp = 0;
    for (int i = 0; i < nf; i++) visit(fs, order, nf, i, stack, &sp);
    Buf out = {NULL, 0, 0};
    size_t pos = 0;
    for (int i = 0; i < nf; i++) {
        copy_raw(&out, text + pos, funcs[i].beg - pos);
        if (fs[i].ok) generate(&fs[i], i, &out);
        if (!fs[i].ok) {
            copy_raw(&out, text + funcs[i].beg, funcs[i].end - funcs[i].beg);
        }
        pos = funcs[i].end;
    }
    copy_raw(&out, text + pos, len - pos);
    for (int i = 0; i < nf; i++) { free(fs[i].v); free(fs[i].z); free(fs[i].labcold); }
    free(fs);
    free(order);
    free(stack);
    return out.buf;
}
