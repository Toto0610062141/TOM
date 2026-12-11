/* TOM — lexer du sous-ensemble 0.1. Voir lexer.h et docs/LEXER.md. */
#include "lexer.h"

#include "../common/utf8.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Mots-clés : doit rester identique à spec/keywords.txt              */
/* (vérifié par scripts/check_keywords.sh).                            */

const TomKeyword tom_keywords[] = {
    {"def", TOM_TK_KW_DEF},       {"pub", TOM_TK_KW_PUB},
    {"let", TOM_TK_KW_LET},       {"mut", TOM_TK_KW_MUT},
    {"return", TOM_TK_KW_RETURN}, {"if", TOM_TK_KW_IF},
    {"elif", TOM_TK_KW_ELIF},     {"else", TOM_TK_KW_ELSE},
    {"while", TOM_TK_KW_WHILE},   {"for", TOM_TK_KW_FOR},
    {"in", TOM_TK_KW_IN},         {"and", TOM_TK_KW_AND},
    {"or", TOM_TK_KW_OR},         {"not", TOM_TK_KW_NOT},
    {"true", TOM_TK_KW_TRUE},     {"false", TOM_TK_KW_FALSE},
    {"match", TOM_TK_KW_MATCH},   {"break", TOM_TK_KW_BREAK},
    {"continue", TOM_TK_KW_CONTINUE}, {"pure", TOM_TK_KW_PURE},
    {"enum", TOM_TK_KW_ENUM},       {"struct", TOM_TK_KW_STRUCT},
    {"requires", TOM_TK_KW_REQUIRES}, {"ensures", TOM_TK_KW_ENSURES},
    {"import", TOM_TK_KW_IMPORT},   {"trait", TOM_TK_KW_TRAIT},
    {"impl", TOM_TK_KW_IMPL},       {"fn", TOM_TK_KW_FN},
    {"Self", TOM_TK_KW_SELF},       {"unsafe", TOM_TK_KW_UNSAFE},
    {"extern", TOM_TK_KW_EXTERN},   {"export", TOM_TK_KW_EXPORT},
    {"zeta", TOM_TK_KW_ZETA},
    {"context", TOM_TK_KW_CONTEXT}, {"effects", TOM_TK_KW_EFFECTS},
    {"chain", TOM_TK_KW_CHAIN},     {"function", TOM_TK_RESERVED},
    {"type", TOM_TK_RESERVED},      {"class", TOM_TK_RESERVED},
    {"interface", TOM_TK_RESERVED}, {"module", TOM_TK_RESERVED},
    {"const", TOM_TK_RESERVED},
    {"case", TOM_TK_RESERVED},      {"do", TOM_TK_RESERVED},
    {"try", TOM_TK_RESERVED},       {"catch", TOM_TK_RESERVED},
    {"finally", TOM_TK_RESERVED},   {"throw", TOM_TK_RESERVED},
    {"is", TOM_TK_RESERVED},        {"as", TOM_TK_RESERVED},
    {"extends", TOM_TK_RESERVED},   {"override", TOM_TK_RESERVED},
    {"final", TOM_TK_RESERVED},     {"abstract", TOM_TK_RESERVED},
    {"sealed", TOM_TK_RESERVED},    {"private", TOM_TK_RESERVED},
    {"public", TOM_TK_RESERVED},    {"protected", TOM_TK_RESERVED},
    {"require", TOM_TK_RESERVED},   {"ensure", TOM_TK_RESERVED},
    {"self", TOM_TK_RESERVED},
};
const size_t tom_keyword_count = sizeof tom_keywords / sizeof tom_keywords[0];

const char *tom_token_kind_name(TomTokenKind kind) {
    static const char *const names[] = {
#define TOM_X(name, str) #name,
        TOM_TOKEN_KINDS(TOM_X)
#undef TOM_X
    };
    if ((unsigned)kind >= (unsigned)TOM_TK__COUNT) return "?";
    return names[kind];
}

const char *tom_token_kind_text(TomTokenKind kind) {
    static const char *const texts[] = {
#define TOM_X(name, str) str,
        TOM_TOKEN_KINDS(TOM_X)
#undef TOM_X
    };
    if ((unsigned)kind >= (unsigned)TOM_TK__COUNT) return "?";
    return texts[kind];
}

/* ------------------------------------------------------------------ */
/* Utilitaires                                                         */

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n);
    if (!q) {
        fputs("tomc: mémoire insuffisante\n", stderr);
        exit(70);
    }
    return q;
}

typedef struct {
    char *data;
    size_t len, cap;
} Buf;

static void buf_push(Buf *b, const unsigned char *s, size_t n) {
    if (b->len + n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 16;
        while (nc < b->len + n + 1) nc *= 2;
        b->data = xrealloc(b->data, nc);
        b->cap = nc;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static bool is_digit(int c) { return c >= '0' && c <= '9'; }
static bool is_alpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static bool is_id_start(int c) { return is_alpha(c) || c == '_'; }
static bool is_id_continue(int c) { return is_alpha(c) || is_digit(c) || c == '_'; }

/* Contrôles Unicode (catégorie Cc) autres que TAB, LF, CR. */
static bool is_forbidden_control(uint32_t cp) {
    if (cp == '\t' || cp == '\n' || cp == '\r') return false;
    return cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F);
}

/* ------------------------------------------------------------------ */
/* État                                                                */

typedef struct {
    const unsigned char *src;
    size_t len;
    size_t pos;
    uint32_t line, col;
    int depth;               /* profondeur de ( et [ */
    bool at_line_start;
    bool line_has_token;     /* la ligne logique courante a produit un token */
    uint32_t *indents;       /* pile des largeurs */
    size_t n_indents, cap_indents;
    TomTokenList *out;
    TomCommentList *comments; /* NULL : commentaires jetés (tom_lex) */
    TomDiagList *diags;
} Lexer;

static TomSpan span_here(const Lexer *L) {
    TomSpan s = {(uint32_t)L->pos, (uint32_t)L->pos, L->line, L->col};
    return s;
}

static TomSpan span_from(const Lexer *L, TomSpan start) {
    start.end = (uint32_t)L->pos;
    return start;
}

/* Avance d'un scalaire de n octets (n >= 1). */
static void adv(Lexer *L, size_t n) {
    if (L->src[L->pos] == '\n') {
        L->line++;
        L->col = 1;
    } else {
        L->col++;
    }
    L->pos += n;
}

static int peek(const Lexer *L, size_t k) {
    return L->pos + k < L->len ? L->src[L->pos + k] : -1;
}

static TomToken *emit(Lexer *L, TomTokenKind kind, TomSpan span) {
    TomTokenList *o = L->out;
    if (o->count == o->cap) {
        o->cap = o->cap ? o->cap * 2 : 64;
        o->items = xrealloc(o->items, o->cap * sizeof *o->items);
    }
    TomToken *t = &o->items[o->count++];
    memset(t, 0, sizeof *t);
    t->kind = kind;
    t->span = span;
    t->text = (const char *)L->src + span.start;
    t->text_len = span.end - span.start;
    if (kind != TOM_TK_NEWLINE && kind != TOM_TK_INDENT && kind != TOM_TK_DEDENT &&
        kind != TOM_TK_EOF)
        L->line_has_token = true;
    return t;
}

#define ERR(L, code, span, help, ...) \
    tom_diag_add((L)->diags, code, TOM_SEV_ERROR, span, help, __VA_ARGS__)

static void push_indent(Lexer *L, uint32_t w) {
    if (L->n_indents == L->cap_indents) {
        L->cap_indents = L->cap_indents ? L->cap_indents * 2 : 16;
        L->indents = xrealloc(L->indents, L->cap_indents * sizeof *L->indents);
    }
    L->indents[L->n_indents++] = w;
}

/* ------------------------------------------------------------------ */
/* Indentation (OD-018)                                                */

/* Appelée au début d'une ligne physique, hors délimiteurs. Consomme le
 * préfixe d'espaces. Les lignes vides, d'espaces ou de commentaire seul
 * n'affectent pas la pile. */
static void process_indentation(Lexer *L) {
    size_t p = L->pos;
    uint32_t width = 0;
    bool has_tab = false;
    while (p < L->len && (L->src[p] == ' ' || L->src[p] == '\t')) {
        if (L->src[p] == '\t') has_tab = true;
        width++;
        p++;
    }
    int c = p < L->len ? L->src[p] : -1;
    bool blank = c == -1 || c == '\n' || c == '#' ||
                 (c == '\r' && p + 1 < L->len && L->src[p + 1] == '\n');
    /* Consommer le préfixe (ASCII, une colonne par octet). */
    L->col += (uint32_t)(p - L->pos);
    L->pos = p;
    if (blank) return;

    TomSpan at = span_here(L);
    uint32_t top = L->indents[L->n_indents - 1];
    if (has_tab) {
        ERR(L, "TOM-LEX-002", at, "indenter avec des espaces, quatre par niveau",
            "tabulation dans l'indentation");
        return;
    }
    if (width % 4 != 0) {
        ERR(L, "TOM-LEX-002", at, "un niveau d'indentation vaut quatre espaces",
            "largeur d'indentation de %u espaces, non multiple de 4", (unsigned)width);
        return;
    }
    if (width > top + 4) {
        ERR(L, "TOM-LEX-002", at, "augmenter l'indentation d'un seul niveau à la fois",
            "saut de plus d'un niveau d'indentation (%u puis %u espaces)",
            (unsigned)top, (unsigned)width);
        return;
    }
    if (width > top) {
        push_indent(L, width);
        emit(L, TOM_TK_INDENT, at);
        return;
    }
    while (L->n_indents > 1 && L->indents[L->n_indents - 1] > width) {
        L->n_indents--;
        emit(L, TOM_TK_DEDENT, at);
    }
    if (L->indents[L->n_indents - 1] != width) {
        /* Inatteignable si les deux contrôles précédents passent ; conservé
         * comme garde (A01 §2 : retour à une largeur inconnue). */
        ERR(L, "TOM-LEX-002", at, NULL,
            "retour à une largeur d'indentation inconnue (%u espaces)", (unsigned)width);
    }
}

/* ------------------------------------------------------------------ */
/* Scalaires non ASCII et contrôles                                    */

/* Traite un octet >= 0x80 ou un contrôle à la position courante, dans un
 * contexte où le texte est libre (chaîne ou commentaire). Ajoute le
 * scalaire à b si b != NULL. Renvoie false si une erreur a été émise. */
static bool consume_free_scalar(Lexer *L, Buf *b, const char *context) {
    TomSpan s = span_here(L);
    uint32_t cp;
    int n = tom_utf8_decode(L->src + L->pos, L->len - L->pos, &cp);
    if (n == 0) {
        L->col++;
        L->pos++;
        ERR(L, "TOM-LEX-003", span_from(L, s), NULL,
            "séquence UTF-8 invalide (octet 0x%02X) %s", (unsigned)L->src[s.start], context);
        return false;
    }
    if (is_forbidden_control(cp)) {
        adv(L, (size_t)n);
        ERR(L, "TOM-LEX-007", span_from(L, s),
            NULL, "caractère de contrôle U+%04X interdit %s", (unsigned)cp, context);
        return false;
    }
    if (b) buf_push(b, L->src + L->pos, (size_t)n);
    adv(L, (size_t)n);
    return true;
}

static void skip_comment(Lexer *L) {
    TomSpan s = span_here(L); /* sur le '#' */
    while (L->pos < L->len) {
        unsigned char c = L->src[L->pos];
        if (c == '\n' || c == '\r') break;
        if (c == '\t' || (c >= 0x20 && c < 0x7F)) {
            adv(L, 1);
            continue;
        }
        consume_free_scalar(L, NULL, "dans un commentaire");
    }
    /* Jamais de line_has_token : un commentaire seul ne produit pas de
     * NEWLINE (le flux de tokens est inchangé). */
    if (L->comments) {
        TomCommentList *cl = L->comments;
        if (cl->count == cl->cap) {
            cl->cap = cl->cap ? cl->cap * 2 : 8;
            cl->items = xrealloc(cl->items, cl->cap * sizeof *cl->items);
        }
        TomComment *cm = &cl->items[cl->count++];
        cm->span = span_from(L, s);
        cm->text = (const char *)L->src + s.start;
        cm->text_len = (uint32_t)(L->pos - s.start);
    }
}

/* ------------------------------------------------------------------ */
/* Chaînes (OD-022)                                                    */

static void lex_string(Lexer *L) {
    TomSpan s = span_here(L);
    Buf b = {0};
    buf_push(&b, (const unsigned char *)"", 0);
    adv(L, 1); /* " */
    for (;;) {
        int c = peek(L, 0);
        if (c == -1 || c == '\n' || c == '\r') {
            ERR(L, "TOM-LEX-004", span_from(L, s),
                "fermer la chaîne par \" sur la même ligne",
                "chaîne non terminée");
            emit(L, TOM_TK_ERROR, span_from(L, s));
            free(b.data);
            return;
        }
        if (c == '"') {
            adv(L, 1);
            TomToken *t = emit(L, TOM_TK_STRING, span_from(L, s));
            t->str_value = b.data;
            t->str_len = b.len;
            return;
        }
        if (c == '\\') {
            TomSpan es = span_here(L);
            int e = peek(L, 1);
            const char *rep = NULL;
            switch (e) {
            case '\\': rep = "\\"; break;
            case '"': rep = "\""; break;
            case 'n': rep = "\n"; break;
            case 'r': rep = "\r"; break;
            case 't': rep = "\t"; break;
            default: break;
            }
            if (rep) {
                buf_push(&b, (const unsigned char *)rep, 1);
                adv(L, 1);
                adv(L, 1);
                continue;
            }
            adv(L, 1); /* \ */
            if (e == -1 || e == '\n' || e == '\r') continue; /* -> non terminée */
            uint32_t cp;
            int n = tom_utf8_decode(L->src + L->pos, L->len - L->pos, &cp);
            if (n == 0 || is_forbidden_control(cp) || cp == '\t') {
                ERR(L, "TOM-LEX-005", span_from(L, es),
                    "échappements admis : \\\\ \\\" \\n \\r \\t",
                    "séquence d'échappement invalide");
                continue; /* le caractère suivant sera signalé à son tour */
            }
            adv(L, (size_t)n);
            ERR(L, "TOM-LEX-005", span_from(L, es),
                "échappements admis : \\\\ \\\" \\n \\r \\t",
                "séquence d'échappement invalide « \\%.*s »", n,
                (const char *)L->src + L->pos - n);
            continue;
        }
        if (c == '\t') { /* string_char exclut les contrôles, TAB compris */
            TomSpan ts = span_here(L);
            adv(L, 1);
            ERR(L, "TOM-LEX-007", span_from(L, ts), "écrire \\t dans une chaîne",
                "tabulation brute U+0009 interdite dans une chaîne");
            continue;
        }
        if (c >= 0x20 && c < 0x7F) {
            buf_push(&b, L->src + L->pos, 1);
            adv(L, 1);
            continue;
        }
        consume_free_scalar(L, &b, "dans une chaîne");
    }
}

/* ------------------------------------------------------------------ */
/* Nombres (OD-020, OD-021)                                            */

/* Vérifie digit { ["_"] digit } sur [a, b). */
static bool digits_ok(const unsigned char *a, const unsigned char *b) {
    if (a == b || !is_digit(*a) || !is_digit(b[-1])) return false;
    for (const unsigned char *p = a; p < b; p++) {
        if (*p == '_') {
            if (!is_digit(p[1])) return false; /* « __ » ; b[-1] est un chiffre */
        } else if (!is_digit(*p)) {
            return false;
        }
    }
    return true;
}

static bool base_digit(unsigned char c, int base) {
    if (base == 16)
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    return c == '0' || c == '1';
}

/* Vérifie digit { ["_"] digit } sur [a, b) pour la base donnée. */
static bool base_digits_ok(const unsigned char *a, const unsigned char *b, int base) {
    if (a == b || !base_digit(*a, base) || !base_digit(b[-1], base)) return false;
    for (const unsigned char *q = a; q < b; q++) {
        if (*q == '_') {
            if (!base_digit(q[1], base)) return false; /* « __ » ; b[-1] est un chiffre */
        } else if (!base_digit(*q, base)) {
            return false;
        }
    }
    return true;
}

/* Littéral 0x (hexadécimal) ou 0b (binaire) : valeur entière 64 bits (DR-05).
 * La plage du type cible est vérifiée au typage (TOM-TYPE-003), comme pour
 * les décimaux. */
static void lex_based(Lexer *L, int base) {
    TomSpan s = span_here(L);
    const unsigned char *src = L->src;
    size_t p = L->pos + 2; /* après 0x / 0b */
    while (p < L->len && (base_digit(src[p], base) || src[p] == '_')) p++;
    size_t digits_end = p;
    size_t junk_start = p;
    while (p < L->len && is_id_continue(src[p])) p++;
    bool has_junk = p > junk_start;

    bool ok = !has_junk && base_digits_ok(src + L->pos + 2, src + digits_end, base);

    size_t n = p - L->pos;
    L->col += (uint32_t)n; /* ASCII uniquement */
    L->pos = p;
    TomSpan sp = span_from(L, s);

    if (!ok) {
        const char *help;
        if (digits_end == s.start + 2)
            help = base == 16 ? "un littéral 0x doit contenir au moins un chiffre hexadécimal"
                              : "un littéral 0b doit contenir au moins un chiffre binaire";
        else if (has_junk)
            help = "un nombre ne peut pas être immédiatement suivi d'une lettre ou de « _ »";
        else
            help = "« _ » n'est admis qu'entre deux chiffres";
        ERR(L, "TOM-LEX-006", sp, help, "littéral numérique mal formé « %.*s »",
            (int)n, (const char *)(src + s.start));
        emit(L, TOM_TK_ERROR, sp);
        return;
    }

    uint64_t v = 0;
    bool ovf = false;
    for (const unsigned char *q = src + s.start + 2; q < src + digits_end; q++) {
        if (*q == '_') continue;
        unsigned d;
        if (*q >= '0' && *q <= '9') d = (unsigned)(*q - '0');
        else if (*q >= 'a' && *q <= 'f') d = (unsigned)(*q - 'a') + 10;
        else d = (unsigned)(*q - 'A') + 10;
        if (v > (UINT64_MAX - d) / (uint64_t)base) ovf = true;
        v = v * (uint64_t)base + d;
    }
    TomToken *t = emit(L, TOM_TK_INT, sp);
    t->int_value = ovf ? 0 : v;
    t->int_overflow = ovf;
}

static void lex_number(Lexer *L) {
    TomSpan s = span_here(L);
    const unsigned char *src = L->src;
    size_t p = L->pos;
    if (p + 1 < L->len && src[p] == '0' &&
        (src[p + 1] == 'x' || src[p + 1] == 'X' || src[p + 1] == 'b' || src[p + 1] == 'B')) {
        lex_based(L, src[p + 1] == 'x' || src[p + 1] == 'X' ? 16 : 2);
        return;
    }
    size_t int_end, frac_start = 0, frac_end = 0;
    while (p < L->len && (is_digit(src[p]) || src[p] == '_')) p++;
    int_end = p;
    bool is_float = false;
    if (p + 1 < L->len && src[p] == '.' && is_digit(src[p + 1])) {
        is_float = true;
        p++;
        frac_start = p;
        while (p < L->len && (is_digit(src[p]) || src[p] == '_')) p++;
        frac_end = p;
    }
    /* Exposant (DR-12, OD-021) : seulement après une partie fractionnaire,
     * donc « 1.0e-9 » est accepté mais « 1e3 » reste rejeté. « _ » est admis
     * entre deux chiffres de l'exposant, comme ailleurs dans le nombre. */
    size_t exp_start = 0, exp_end = 0;
    bool has_exp = false;
    if (is_float && p < L->len && (src[p] == 'e' || src[p] == 'E')) {
        has_exp = true;
        p++;
        if (p < L->len && (src[p] == '+' || src[p] == '-')) p++;
        exp_start = p;
        while (p < L->len && (is_digit(src[p]) || src[p] == '_')) p++;
        exp_end = p;
    }
    size_t junk_start = p;
    while (p < L->len && is_id_continue(src[p])) p++;
    bool has_junk = p > junk_start;

    bool ok = !has_junk && digits_ok(src + L->pos, src + int_end) &&
              (!is_float || digits_ok(src + frac_start, src + frac_end)) &&
              (!has_exp || digits_ok(src + exp_start, src + exp_end));

    size_t n = p - L->pos;
    L->col += (uint32_t)n; /* ASCII uniquement */
    L->pos = p;
    TomSpan sp = span_from(L, s);

    if (!ok) {
        const char *help;
        const unsigned char *t = src + s.start;
        if (n >= 2 && t[0] == '0' && (t[1] == 'o' || t[1] == 'O'))
            help = "le préfixe 0o n'est pas supporté (OD-020)";
        else if (has_exp && exp_start == exp_end)
            help = "un exposant doit contenir au moins un chiffre";
        else if (has_junk && (src[junk_start] == 'e' || src[junk_start] == 'E'))
            help = "un exposant exige une partie fractionnaire : écrire 1.0e3";
        else if (has_junk)
            help = "un nombre ne peut pas être immédiatement suivi d'une lettre ou de « _ »";
        else
            help = "« _ » n'est admis qu'entre deux chiffres";
        ERR(L, "TOM-LEX-006", sp, help, "littéral numérique mal formé « %.*s »",
            (int)n, (const char *)t);
        emit(L, TOM_TK_ERROR, sp);
        return;
    }

    if (!is_float) {
        uint64_t v = 0;
        bool ovf = false;
        for (const unsigned char *q = src + s.start; q < src + int_end; q++) {
            if (*q == '_') continue;
            unsigned d = (unsigned)(*q - '0');
            if (v > (UINT64_MAX - d) / 10) ovf = true;
            v = v * 10 + d;
        }
        TomToken *t = emit(L, TOM_TK_INT, sp);
        t->int_value = ovf ? 0 : v;
        t->int_overflow = ovf;
    } else {
        char tmp[512];
        char *buf = n < sizeof tmp ? tmp : xrealloc(NULL, n + 1);
        size_t k = 0;
        for (size_t i = 0; i < n; i++)
            if (src[s.start + i] != '_') buf[k++] = (char)src[s.start + i];
        buf[k] = '\0';
        TomToken *t = emit(L, TOM_TK_FLOAT, sp);
        t->float_value = strtod(buf, NULL);
        if (buf != tmp) free(buf);
    }
}

/* ------------------------------------------------------------------ */
/* Identifiants et mots-clés                                           */

static void lex_ident(Lexer *L) {
    TomSpan s = span_here(L);
    size_t p = L->pos;
    while (p < L->len && is_id_continue(L->src[p])) p++;
    L->col += (uint32_t)(p - L->pos);
    L->pos = p;
    TomSpan sp = span_from(L, s);
    size_t n = sp.end - sp.start;
    TomTokenKind kind = TOM_TK_IDENT;
    for (size_t i = 0; i < tom_keyword_count; i++) {
        if (strlen(tom_keywords[i].word) == n &&
            memcmp(tom_keywords[i].word, L->src + sp.start, n) == 0) {
            kind = tom_keywords[i].kind;
            break;
        }
    }
    emit(L, kind, sp);
}

/* ------------------------------------------------------------------ */
/* Ponctuation                                                         */

static void op(Lexer *L, TomTokenKind kind, size_t n) {
    TomSpan s = span_here(L);
    for (size_t i = 0; i < n; i++) adv(L, 1);
    emit(L, kind, span_from(L, s));
}

static void invalid_ascii(Lexer *L) {
    TomSpan s = span_here(L);
    int c = peek(L, 0);
    const char *help = NULL;
    size_t n = 1;
    switch (c) {
    case '!': help = "utiliser « not » pour la négation"; break;
    case '&':
        help = "utiliser « and »";
        if (peek(L, 1) == '&') n = 2;
        break;
    case '|':
        help = "utiliser « or » ; le pipeline |> n'est pas supporté en 0.1";
        if (peek(L, 1) == '|' || peek(L, 1) == '>') n = 2;
        break;
    case '~': help = "l'opérateur ~ a été retiré du sous-ensemble 0.1 (OD-031)"; break;
    case '^': help = "les opérateurs bit à bit ne sont pas ratifiés (OD-004)"; break;
    case '{': case '}': help = "les blocs sont délimités par l'indentation"; break;
    case ';': help = "une instruction par ligne, sans « ; »"; break;
    case '\'': help = "les littéraux de caractère ne sont pas supportés en 0.1 (OD-022)"; break;
    case '\\': help = "pas de continuation par « \\ » ; utiliser des parenthèses (OD-023)"; break;
    default: break;
    }
    for (size_t i = 0; i < n; i++) adv(L, 1);
    TomSpan sp = span_from(L, s);
    ERR(L, "TOM-LEX-001", sp, help, "caractère inattendu « %.*s »", (int)n,
        (const char *)L->src + s.start);
    emit(L, TOM_TK_ERROR, sp);
}

/* ------------------------------------------------------------------ */
/* Boucle principale                                                   */

static void end_of_line(Lexer *L) {
    /* L->pos est sur '\n'. */
    if (L->depth == 0 && L->line_has_token) {
        TomSpan s = span_here(L);
        s.end = s.start + 1;
        emit(L, TOM_TK_NEWLINE, s);
        L->line_has_token = false;
    }
    adv(L, 1);
    L->at_line_start = true;
}

bool tom_lex(const unsigned char *src, size_t len, TomTokenList *out,
             TomDiagList *diags) {
    return tom_lex_with_comments(src, len, out, NULL, diags);
}

bool tom_lex_with_comments(const unsigned char *src, size_t len, TomTokenList *out,
                           TomCommentList *comments, TomDiagList *diags) {
    Lexer L;
    memset(&L, 0, sizeof L);
    L.src = src;
    L.len = len;
    L.line = 1;
    L.col = 1;
    L.at_line_start = true;
    L.out = out;
    L.comments = comments;
    L.diags = diags;
    size_t errors_before = diags->error_count;
    push_indent(&L, 0);

    if (len >= 3 && src[0] == 0xEF && src[1] == 0xBB && src[2] == 0xBF)
        L.pos = 3; /* BOM ignoré (OD-024) ; ne compte pas comme colonne */

    while (L.pos < L.len || L.at_line_start) {
        if (L.at_line_start) {
            L.at_line_start = false;
            if (L.depth == 0) process_indentation(&L);
            continue;
        }
        int c = L.src[L.pos];
        switch (c) {
        case ' ':
        case '\t':
            adv(&L, 1);
            break;
        case '\n':
            end_of_line(&L);
            break;
        case '\r':
            if (peek(&L, 1) == '\n') {
                L.pos++; /* CRLF -> LF ; le CR n'occupe pas de colonne */
            } else {
                TomSpan s = span_here(&L);
                adv(&L, 1);
                ERR(&L, "TOM-LEX-007", span_from(&L, s),
                    "utiliser LF ou CRLF comme fin de ligne", "CR isolé interdit");
            }
            break;
        case '#':
            skip_comment(&L);
            break;
        case '"':
            lex_string(&L);
            break;
        case '(': L.depth++; op(&L, TOM_TK_LPAREN, 1); break;
        case '[': L.depth++; op(&L, TOM_TK_LBRACKET, 1); break;
        case ')': if (L.depth > 0) L.depth--; op(&L, TOM_TK_RPAREN, 1); break;
        case ']': if (L.depth > 0) L.depth--; op(&L, TOM_TK_RBRACKET, 1); break;
        case ',': op(&L, TOM_TK_COMMA, 1); break;
        case ':': op(&L, TOM_TK_COLON, 1); break;
        case '.': op(&L, TOM_TK_DOT, 1); break;
        case '?': op(&L, TOM_TK_QUESTION, 1); break;
        case '%':
            if (peek(&L, 1) == '=') op(&L, TOM_TK_PERCENT_ASSIGN, 2);
            else op(&L, TOM_TK_PERCENT, 1);
            break;
        case '+':
            if (peek(&L, 1) == '=') op(&L, TOM_TK_PLUS_ASSIGN, 2);
            else op(&L, TOM_TK_PLUS, 1);
            break;
        case '-':
            if (peek(&L, 1) == '>') op(&L, TOM_TK_ARROW, 2);
            else if (peek(&L, 1) == '=') op(&L, TOM_TK_MINUS_ASSIGN, 2);
            else op(&L, TOM_TK_MINUS, 1);
            break;
        case '*':
            if (peek(&L, 1) == '=') op(&L, TOM_TK_STAR_ASSIGN, 2);
            else op(&L, TOM_TK_STAR, 1);
            break;
        case '/':
            if (peek(&L, 1) == '=') op(&L, TOM_TK_SLASH_ASSIGN, 2);
            else op(&L, TOM_TK_SLASH, 1);
            break;
        case '=':
            if (peek(&L, 1) == '=') op(&L, TOM_TK_EQ, 2);
            else if (peek(&L, 1) == '>') op(&L, TOM_TK_FATARROW, 2);
            else op(&L, TOM_TK_ASSIGN, 1);
            break;
        case '!':
            if (peek(&L, 1) == '=') op(&L, TOM_TK_NE, 2);
            else invalid_ascii(&L);
            break;
        case '<':
            if (peek(&L, 1) == '=') op(&L, TOM_TK_LE, 2);
            else op(&L, TOM_TK_LT, 1);
            break;
        case '>':
            /* ZÊTA (OD-085) : « >> » et « >>? » sont des jetons uniques,
             * plus long préfixe avant « >= » et « > ». */
            if (peek(&L, 1) == '>' && peek(&L, 2) == '?') op(&L, TOM_TK_CHAINQ, 3);
            else if (peek(&L, 1) == '>') op(&L, TOM_TK_CHAIN, 2);
            else if (peek(&L, 1) == '=') op(&L, TOM_TK_GE, 2);
            else op(&L, TOM_TK_GT, 1);
            break;
        default:
            if (is_digit(c)) {
                lex_number(&L);
            } else if (is_id_start(c)) {
                lex_ident(&L);
            } else if (c >= 0x80 || is_forbidden_control((uint32_t)c)) {
                TomSpan s = span_here(&L);
                uint32_t cp;
                int n = c >= 0x80 ? tom_utf8_decode(L.src + L.pos, L.len - L.pos, &cp) : 1;
                if (n > 0 && c >= 0x80 && !is_forbidden_control(cp)) {
                    adv(&L, (size_t)n);
                    TomSpan sp = span_from(&L, s);
                    ERR(&L, "TOM-LEX-001", sp,
                        "identifiants ASCII uniquement en 0.1 (OD-024) ; le texte non ASCII "
                        "est admis dans les chaînes et les commentaires",
                        "caractère non ASCII U+%04X hors chaîne ou commentaire", (unsigned)cp);
                    emit(&L, TOM_TK_ERROR, sp);
                } else if (n == 0) {
                    L.col++;
                    L.pos++;
                    TomSpan sp = span_from(&L, s);
                    ERR(&L, "TOM-LEX-003", sp, NULL,
                        "séquence UTF-8 invalide (octet 0x%02X) dans le code", (unsigned)c);
                    emit(&L, TOM_TK_ERROR, sp);
                } else {
                    consume_free_scalar(&L, NULL, "dans le code"); /* contrôle : LEX-007 */
                }
            } else {
                invalid_ascii(&L);
            }
            break;
        }
    }

    /* Fin de fichier : NEWLINE implicite, DEDENT, EOF (OD-024). */
    TomSpan end = span_here(&L);
    if (L.line_has_token) emit(&L, TOM_TK_NEWLINE, end);
    while (L.n_indents > 1) {
        L.n_indents--;
        emit(&L, TOM_TK_DEDENT, end);
    }
    emit(&L, TOM_TK_EOF, end);
    free(L.indents);
    return diags->error_count == errors_before;
}

void tom_comment_list_free(TomCommentList *list) {
    free(list->items);
    memset(list, 0, sizeof *list);
}

void tom_token_list_free(TomTokenList *list) {
    for (size_t i = 0; i < list->count; i++) free(list->items[i].str_value);
    free(list->items);
    memset(list, 0, sizeof *list);
}
