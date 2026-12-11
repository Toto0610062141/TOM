/* TOM — lexer du sous-ensemble 0.1.
 * Référence : spec/grammar.ebnf (sections « Lexique » et « Règles de mise en
 * page »), spec/keywords.txt, spec/diagnostics.toml.
 * Passe 1 : UTF-8 -> tokens ; indentation, commentaires, spans ;
 * aucune interprétation de types (D04 §2). */
#ifndef TOM_LEXER_H
#define TOM_LEXER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../diag/diag.h"

#define TOM_TOKEN_KINDS(X)                                                    \
    /* structure */                                                           \
    X(EOF, "EOF") X(NEWLINE, "NEWLINE") X(INDENT, "INDENT") X(DEDENT, "DEDENT")\
    /* valeurs */                                                             \
    X(IDENT, "IDENT") X(INT, "INT") X(FLOAT, "FLOAT") X(STRING, "STRING")     \
    X(ERROR, "ERROR") X(RESERVED, "RESERVED")                                 \
    /* mots-clés actifs (keywords.txt) */                                     \
    X(KW_DEF, "def") X(KW_PUB, "pub") X(KW_LET, "let") X(KW_MUT, "mut")       \
    X(KW_RETURN, "return") X(KW_IF, "if") X(KW_ELIF, "elif")                  \
    X(KW_ELSE, "else") X(KW_WHILE, "while") X(KW_FOR, "for") X(KW_IN, "in")   \
    X(KW_AND, "and") X(KW_OR, "or") X(KW_NOT, "not") X(KW_TRUE, "true")       \
    X(KW_FALSE, "false") X(KW_MATCH, "match") X(KW_BREAK, "break")            \
    X(KW_CONTINUE, "continue") X(KW_PURE, "pure") X(KW_ENUM, "enum")            \
    X(KW_STRUCT, "struct") X(KW_REQUIRES, "requires") X(KW_ENSURES, "ensures") \
    X(KW_IMPORT, "import") X(KW_TRAIT, "trait") X(KW_IMPL, "impl")            \
    X(KW_FN, "fn") X(KW_SELF, "Self") X(KW_UNSAFE, "unsafe") \
    X(KW_EXTERN, "extern") X(KW_EXPORT, "export") X(KW_ZETA, "zeta") \
    X(KW_CONTEXT, "context") X(KW_EFFECTS, "effects") X(KW_CHAIN, "chain") \
    /* ponctuation et opérateurs */                                           \
    X(LPAREN, "(") X(RPAREN, ")") X(LBRACKET, "[") X(RBRACKET, "]")           \
    X(COMMA, ",") X(COLON, ":") X(DOT, ".") X(QUESTION, "?") X(ARROW, "->")   \
    X(FATARROW, "=>")                                                         \
    X(PLUS, "+") X(MINUS, "-") X(STAR, "*") X(SLASH, "/") X(PERCENT, "%")     \
    X(ASSIGN, "=") X(EQ, "==") X(NE, "!=") X(LT, "<") X(LE, "<=") X(GT, ">")  \
    X(GE, ">=") X(PLUS_ASSIGN, "+=") X(MINUS_ASSIGN, "-=")                    \
    X(STAR_ASSIGN, "*=") X(SLASH_ASSIGN, "/=") X(PERCENT_ASSIGN, "%=")       \
    X(CHAIN, ">>") X(CHAINQ, ">>?")

typedef enum {
#define TOM_X(name, str) TOM_TK_##name,
    TOM_TOKEN_KINDS(TOM_X)
#undef TOM_X
    TOM_TK__COUNT
} TomTokenKind;

typedef struct {
    TomTokenKind kind;
    TomSpan span;
    const char *text;     /* tranche du source (non possédée) */
    uint32_t text_len;
    /* STRING : valeur après échappements (allouée, UTF-8). */
    char *str_value;
    size_t str_len;
    /* INT : valeur non signée 64 bits ; int_overflow si > UINT64_MAX.
     * La plage du type cible est vérifiée au typage (TOM-TYPE-003). */
    uint64_t int_value;
    bool int_overflow;
    /* FLOAT */
    double float_value;
} TomToken;

typedef struct {
    TomToken *items;
    size_t count;
    size_t cap;
} TomTokenList;

/* Commentaire de fin de ligne (DR-10, 0.2) : le lexer les conserve pour
 * tomc fmt. Le texte inclut le '#' et s'arrête avant '\n'. */
typedef struct {
    TomSpan span;      /* du '#' au dernier caractère avant '\n' */
    const char *text;  /* tranche du source (non possédée), '#' inclus */
    uint32_t text_len;
} TomComment;

typedef struct {
    TomComment *items;
    size_t count;
    size_t cap;
} TomCommentList;

/* Comme tom_lex, en conservant en plus les commentaires dans l'ordre du
 * source (comments peut être NULL : équivalent de tom_lex). */
bool tom_lex_with_comments(const unsigned char *src, size_t len, TomTokenList *out,
                           TomCommentList *comments, TomDiagList *diags);

void tom_comment_list_free(TomCommentList *list);

/* Analyse src[0..len). Renvoie true si aucune erreur n'a été émise.
 * Les tokens sont toujours produits (avec TOM_TK_ERROR en cas d'erreur)
 * et se terminent par TOM_TK_EOF. */
bool tom_lex(const unsigned char *src, size_t len, TomTokenList *out,
             TomDiagList *diags);

void tom_token_list_free(TomTokenList *list);

const char *tom_token_kind_name(TomTokenKind kind);
/* Forme source du token ("def", "(", "->"…) ou nom pour les autres. */
const char *tom_token_kind_text(TomTokenKind kind);

/* Table des mots-clés, exposée pour la vérification de synchronisation
 * avec spec/keywords.txt. */
typedef struct {
    const char *word;
    TomTokenKind kind; /* TOM_TK_RESERVED pour les mots réservés */
} TomKeyword;

extern const TomKeyword tom_keywords[];
extern const size_t tom_keyword_count;

#endif
