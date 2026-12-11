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
    TOM_N_PROGRAM,   /* list : déclarations (imports, fonctions, types,
                       * traits, impls) ; is_unsafe_module (0.6, OD-079) :
                       * le fichier commence par « unsafe module » */
    TOM_N_EXTERN,    /* 0.6 (OD-079) : déclaration « extern def » — mêmes
                       * champs qu'une signature de trait (FUNC abstrait) :
                       * name, is_pub, list : PARAM, a : TYPE ou NULL,
                       * list2 vide ; le symbole C est le nom TOM exact */
    TOM_N_EXTERN_TYPE, /* 1.3 (OD-097, FFI-E-01) : déclaration « extern
                       * type Nom » — type opaque (pointeur C) ; name,
                       * is_pub ; aucun champ, aucun corps */
    TOM_N_UNSAFE,    /* 0.6 (OD-079) : bloc « unsafe: » — list : corps ;
                       * transparent après typage */
    TOM_N_IMPORT,    /* 0.5 (DR-07, OD-070) : name = chemin pointé complet
                       * (« std.text » : tranche du source du premier au
                       * dernier segment) */
    TOM_N_FUNC,      /* name, is_pub, is_pure, list : PARAM, a : TYPE ou NULL,
                       * list2 : corps, list3 : TYPE_PARAM. Dans un trait :
                       * is_abstract = signature sans corps, list2 vide. */
    TOM_N_PARAM,     /* name, a : TYPE (NULL pour un paramètre de lambda
                       * sans annotation) */
    TOM_N_TYPE,      /* name, list : arguments de type ; mod/mod_len :
                       * qualifiant de module (« module.Type ») ; type
                       * fonction (0.5, OD-071) : name = « fn », list =
                       * types des paramètres, a = type de retour */
    TOM_N_TYPE_DECL, /* name, is_pub, is_enum (enum si vrai, struct sinon),
                       * list : VARIANT ou FIELD, list3 : TYPE_PARAM */
    TOM_N_TRAIT,     /* 0.5 (DR-02 partie 2, OD-072) : name, is_pub,
                       * list : FUNC signatures (is_abstract) */
    TOM_N_IMPL,      /* 0.5 (OD-072) : name = nom du trait, mod/mod_len =
                       * module du trait ou NULL, a : TYPE cible,
                       * list : FUNC définitions, list3 : TYPE_PARAM */
    TOM_N_VARIANT,   /* name, has_args, list : TYPE de charge */
    TOM_N_FIELD,     /* name, a : TYPE */
    TOM_N_TYPE_PARAM, /* name : paramètre de type (def, enum, struct, impl) ;
                       * name2/name2_len : borne de trait (0.5, OD-072),
                       * mod/mod_len : qualifiant de module de la borne */
    TOM_N_LET,       /* name, is_mut, a : TYPE ou NULL, b : valeur */
    TOM_N_ASSIGN,    /* op (=, +=, -=, *=, /=, %=), a : cible IDENT, MEMBER ou
                       * INDEX (chaînés, sans appel ni ?), b : valeur */
    TOM_N_RETURN,    /* a : valeur ou NULL */
    TOM_N_CONTRACT,  /* 0.4 (DR-08) : clause de contrat en tête de corps de
                       * fonction ; is_requires (requires si vrai, ensures
                       * sinon), a : expression, token : mot-clé */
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
    TOM_N_CALL,      /* a : appelé, list : arguments, list3 : TYPE (arguments
                       * de type, appel générique f[T](x)) */
    TOM_N_MEMBER,    /* a : objet, name */
    TOM_N_INDEX,     /* a : objet, b : indice */
    TOM_N_ARRAY_LIT, /* list : éléments (vide autorisé) */
    TOM_N_LAMBDA,    /* 0.5 (DR-13, OD-071) : list : PARAM, a : expression
                       * corps */
    TOM_N_TRY,       /* a : opérande de ? */
    TOM_N_MATCH,     /* a : expression examinée, list : ARM (OD-064) */
    TOM_N_ARM,       /* name : nom du motif (compat 0.1 : Some, None, Ok, Err,
                       * _), has_args, a : BIND ou NULL (compat 0.1 : la
                       * liaison unique, quand le motif n'en a qu'une ;
                       * NULL sinon), b : racine de l'arbre de motifs
                       * (PAT_*), list : corps */
    TOM_N_BIND,      /* name : nom lié par le motif (peut être _) */
    TOM_N_PAT_VARIANT, /* name, has_args, list : sous-motifs */
    TOM_N_PAT_BIND,  /* name : nom lié (ou _ = joker) */
    TOM_N_PAT_LIT,   /* token (entier, flottant, chaîne) ou bool_value */
    TOM_N_ZETA_DECL, /* ZÊTA (spec/zeta.md) : mêmes champs qu'une FUNC
                       * (name, is_pub, list : PARAM, a : TYPE ou NULL,
                       * list2 : corps, list3 : TYPE_PARAM — non vide
                       * rejeté au typage, OD-091) */
    TOM_N_CHAIN_DECL, /* ZÊTA : « chain nom = expression » au niveau
                       * fichier ; name, is_pub, a : expression (doit
                       * être de type Zeta) */
    TOM_N_ZETA_REF,  /* ZÊTA : « zeta nom » ou « zeta alias.nom » ;
                       * name, mod/mod_len : qualifiant de module */
    TOM_N_ZETA_CLAUSE, /* ZÊTA : clause de tête de corps de zêta ;
                       * op = KW_CONTEXT (list : CTX_RES) ou KW_EFFECTS
                       * (list : IDENT des catégories) ; token : mot-clé */
    TOM_N_CTX_RES,   /* ZÊTA : une ressource de clause « context » ;
                       * name, a : TYPE */
    TOM_N_INJECT     /* ZÊTA : argument nommé d'injection de « run » ;
                       * name, a : expression valeur */
} TomNodeKind;

/* 1.3 (OD-097, spec/ffi.md §6) : modes de propriété des paramètres
 * des déclarations « extern def » (et, au niveau C, « export def »).
 * Le défaut (TOM_FFI_BORROW) est l'emprunt en lecture. Le mode est
 * porté par le nœud TOM_N_PARAM (champ ffi_mode). */
typedef enum {
    TOM_FFI_BORROW = 0, /* (défaut) emprunt en lecture, durée de l'appel */
    TOM_FFI_MUT = 1,    /* emprunt mutable, durée de l'appel */
    TOM_FFI_OWNED = 2,  /* transfert de propriété à C */
    TOM_FFI_OUT = 3     /* paramètre écrit par C */
} TomFfiMode;

static inline const char *tom_ffi_mode_name(int mode) {
    switch (mode) {
    case TOM_FFI_MUT: return "mut";
    case TOM_FFI_OWNED: return "owned";
    case TOM_FFI_OUT: return "out";
    default: return "";
    }
}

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
    const char *mod;        /* 0.5 : qualifiant de module (TYPE : « module.Type » ;
                               * IMPL : module du trait), tranche du source ou NULL */
    uint32_t mod_len;
    const char *name2;      /* 0.5 : borne de trait d'un TYPE_PARAM, tranche
                               * du source ou NULL */
    uint32_t name2_len;
    const TomToken *token;  /* littéraux (non possédé : la liste de tokens doit survivre à l'AST) */
    bool is_pub, is_mut, is_pure, has_else, bool_value, has_args, is_enum, is_requires;
    bool is_unsafe_module;  /* 0.6 (OD-079) : PROGRAM seulement */
    bool is_export;         /* 1.3 niveau C (OD-097, FFI-G-06) : FUNC déclarée
                               * « export def » — signature FFI, symbole C exact
                               * exposé par le programme produit */
    bool is_extern_struct;  /* 1.3 (OD-097, FFI-E-07) : TYPE_DECL déclaré
                               * « extern struct » (boîte tas, disposition C) */
    bool is_abstract;       /* 0.5 : vrai pour une signature de trait (FUNC
                               * sans corps) */
    uint8_t ffi_mode;       /* 1.3 (OD-097) : PARAM d'une déclaration
                               * « extern » seulement — TomFfiMode ;
                               * TOM_FFI_BORROW (0) partout ailleurs */
    uint32_t parens;        /* nombre de paires de parenthèses autour de l'expression */
    TomNode *a, *b;
    TomNodeList list, list2, list3;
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
