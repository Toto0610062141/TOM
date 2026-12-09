/* TOM — parser du sous-ensemble 0.1 et AST.
 * Référence : spec/grammar.ebnf (section Syntaxe), spec/operators.toml
 * (OD-003 ratifié), spec/diagnostics.toml (TOM-PARSE-001 à 007).
 * Passe 2 : tokens -> AST ; erreurs syntaxiques récupérables ; positions
 * source conservées ; identifiant unique par nœud (D04 §2-3). */
#ifndef TOM_PARSER_H
#define TOM_PARSER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../diag/diag.h"
#include "../lexer/lexer.h"

typedef enum {
    TOM_N_PROGRAM,   /* list : fonctions */
    TOM_N_FUNC,      /* name, is_pub, is_pure, list : PARAM, a : TYPE ou NULL, list2 : corps */
    TOM_N_PARAM,     /* name, a : TYPE */
    TOM_N_TYPE,      /* name, list : arguments de type */
    TOM_N_LET,       /* name, is_mut, a : TYPE ou NULL, b : valeur */
    TOM_N_ASSIGN,    /* op (=, +=, -=, *=, /=), a : IDENT cible, b : valeur */
    TOM_N_RETURN,    /* a : valeur ou NULL */
    TOM_N_IF,        /* list : IF_BRANCH (if puis elif), list2 : corps du else, has_else */
    TOM_N_IF_BRANCH, /* a : condition, list : corps */
    TOM_N_WHILE,     /* a : condition, list : corps */
    TOM_N_FOR,       /* name : variable, a : itérable, list : corps */
    TOM_N_BREAK,     /* sans enfant (DR-04) */
    TOM_N_CONTINUE,  /* sans enfant (DR-04) */
    TOM_N_EXPR_STMT, /* a : expression */
    TOM_N_IDENT,     /* name */
    TOM_N_INT,       /* token */
    TOM_N_FLOAT,     /* token */
    TOM_N_STRING,    /* token */
    TOM_N_BOOL,      /* bool_value */
    TOM_N_UNARY,     /* op (not, -, +), a */
    TOM_N_BINARY,    /* op, a, b */
    TOM_N_CALL,      /* a : appelé, list : arguments */
    TOM_N_MEMBER,    /* a : objet, name */
    TOM_N_INDEX,     /* a : objet, b : indice */
    TOM_N_TRY,       /* a : opérande de ? */
    TOM_N_MATCH,     /* a : expression examinée, list : ARM (OD-064) */
    TOM_N_ARM,       /* name : motif (Some, None, Ok, Err, _), has_args, a : BIND ou NULL, list : corps */
    TOM_N_BIND       /* name : nom lié par le motif (peut être _) */
} TomNodeKind;

typedef struct TomNode TomNode;

typedef struct {
    TomNode **items;
    size_t count;
    size_t cap;
} TomNodeList;

struct TomNode {
    TomNodeKind kind;
    uint32_t id;            /* unique dans l'AST, ordre de création */
    TomSpan span;           /* du premier au dernier token du nœud */
    TomTokenKind op;
    const char *name;       /* tranche du source, non possédée */
    uint32_t name_len;
    const TomToken *token;  /* littéraux (non possédé : la liste de tokens doit survivre à l'AST) */
    bool is_pub, is_mut, is_pure, has_else, bool_value, has_args;
    uint32_t parens;        /* nombre de paires de parenthèses autour de l'expression */
    TomNode *a, *b;
    TomNodeList list, list2;
};

typedef struct {
    TomNode **nodes;        /* tous les nœuds, pour la libération */
    size_t count;
    size_t cap;
    TomNode *root;          /* TOM_N_PROGRAM, jamais NULL après tom_parse */
} TomAst;

/* Limite d'implémentation : profondeur d'imbrication (blocs et
 * expressions). Au-delà : TOM-PARSE-006. */
#define TOM_PARSE_MAX_DEPTH 1000

/* Analyse les tokens (terminés par EOF). Renvoie true sans erreur.
 * Les tokens ERROR du lexer ne produisent pas de diagnostic supplémentaire. */
bool tom_parse(const TomTokenList *toks, TomAst *ast, TomDiagList *diags);

void tom_ast_free(TomAst *ast);

/* Affichage S-expression stable (snapshots de tests). */
void tom_ast_dump(FILE *out, const TomNode *root);

#endif
