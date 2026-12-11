/* TOM — passe 3 : résolution des noms (OD-044, OD-045, OD-058).
 * Entrée : AST. Sortie : table des symboles et table « nœud -> symbole »,
 * sans modifier l'AST (D04 §2). */
#ifndef TOM_RESOLVER_H
#define TOM_RESOLVER_H

#include <stdbool.h>
#include <stdint.h>

#include "../common/prelude.h"
#include "../diag/diag.h"
#include "../parser/parser.h"

struct TomTypes;        /* typecheck.h */
struct TomVerification; /* verifier.h */
typedef struct TomModule TomModule;
typedef struct TomProgram TomProgram;

typedef enum {
    TOM_SYM_BUILTIN, /* fonction du prélude */
    TOM_SYM_CTOR,    /* constructeur Some, None, Ok, Err (OD-065) */
    TOM_SYM_USER_CTOR, /* 0.3 (DR-02) : constructeur de variant d'enum ou de struct */
    TOM_SYM_FUNC,    /* fonction de niveau fichier */
    TOM_SYM_ZETA,    /* ZÊTA : déclaration « zeta » de niveau fichier */
    TOM_SYM_CHAIN,   /* ZÊTA : déclaration « chain » de niveau fichier */
    TOM_SYM_ZETA_RUN, /* ZÊTA : pseudo-symbole de la forme d'exécution
                       * « run » (créé paresseusement, decl NULL) */
    TOM_SYM_PARAM,
    TOM_SYM_RESULT,   /* 0.4 (DR-08) : `result` lié dans une clause de contrat ;
                         * type = type de retour de la fonction (typecheck) */
    TOM_SYM_LOCAL    /* let, let mut, ou nom lié par un motif de match */
} TomSymKind;

typedef struct {
    TomSymKind kind;
    const char *name;
    uint32_t name_len;
    const TomNode *decl;   /* FUNC, PARAM, LET, BIND ou PAT_BIND ; VARIANT (USER_CTOR
                              enum) ou TYPE_DECL (USER_CTOR struct) ; NULL pour BUILTIN et CTOR */
    TomBuiltinId builtin;  /* BUILTIN uniquement */
    TomCtorId ctor;        /* CTOR uniquement */
    const TomNode *type_decl; /* USER_CTOR uniquement : déclaration enum/struct */
    uint32_t ctor_index;      /* USER_CTOR enum : indice du variant ; struct : 0 */
    bool is_mut;           /* LOCAL déclaré avec let mut */
    uint32_t id;           /* indice dans syms, unique */
} TomSymbol;

/* Déclaration de type utilisateur (enum ou struct), enregistrée par le
 * resolver : les noms sont uniques dans le fichier (OD-045, TOM-NAME-005).
 * Le typechecker y accède par le nom du type (tom_type_user). */
typedef struct {
    const TomNode *decl;   /* TOM_N_TYPE_DECL ou TOM_N_EXTERN_TYPE (1.3) */
    const char *name;
    uint32_t name_len;
    bool is_enum;
    bool is_opaque;        /* 1.3 (FFI-E-01) : « extern type » — pointeur C opaque */
    bool is_extern_struct; /* 1.3 (FFI-E-07) : « extern struct » — boîte tas */
    uint32_t ntype_params; /* nombre de paramètres de type (list3 de la déclaration) */
    const TomModule *module; /* 0.5 : unité propriétaire (NULL en mode une unité) */
} TomTypeInfo;

/* Déclaration de trait d'une unité (0.5, OD-072). */
typedef struct {
    const TomNode *decl;   /* TOM_N_TRAIT */
    const char *name;
    uint32_t name_len;
} TomTraitInfo;

/* Captures d'une lambda (0.5, OD-071) : indices de symboles de l'unité,
 * dans l'ordre de première rencontre pendant la résolution. */
typedef struct {
    uint32_t *syms;
    size_t count, cap;
} TomCaptureList;

/* Registre d'une implémentation de trait (0.5, OD-072). */
typedef struct {
    const TomModule *mod;       /* unité de l'implémentation */
    const TomNode *impl;        /* TOM_N_IMPL */
    const TomModule *trait_mod; /* unité du trait */
    const TomNode *trait;       /* TOM_N_TRAIT */
} TomImplReg;

typedef struct {
    TomSymbol *syms;
    size_t nsyms, cap;
    /* node_sym[id du nœud] = indice de symbole + 1 (0 : aucun). Renseigné
     * pour les déclarations (FUNC, PARAM, LET) et les usages (IDENT).
     * 0.5 : pour une référence à un symbole d'une autre unité (nœud
     * MEMBER « alias.nom »), node_sym indexe les symboles de l'unité
     * propriétaire et node_xmod donne son indice dans le programme. */
    uint32_t *node_sym;
    uint32_t *node_xmod; /* 0 : unité courante ; sinon indice d'unité + 1 */
    size_t nnodes;
    const TomNode *main_fn; /* NULL si absent */
    /* Déclarations de types utilisateur du fichier, dans l'ordre du source. */
    TomTypeInfo *types;
    size_t ntypes, captypes;
    /* Déclarations de traits du fichier (0.5). */
    TomTraitInfo *traits;
    size_t ntraits, captraits;
    /* Implémentations de traits du fichier (0.5). */
    TomImplReg *impls;
    size_t nimpls, capimpls;
    /* Captures des lambdas, par id de nœud (0.5, OD-071). */
    TomCaptureList *captures;
    /* Programme et unité courante (0.5) ; NULL en mode une unité. */
    const TomProgram *prog;
    const TomModule *module;
} TomResolution;

/* Une unité de compilation (0.5, DR-07) : un fichier = un module. */
struct TomModule {
    char *name;          /* nom pointé complet (« std.text », « util ») */
    uint32_t name_len;
    char *path;          /* chemin affiché dans les diagnostics */
    unsigned char *src;  /* source (possédé, sauf modules embarqués) */
    size_t len;
    bool is_std;         /* module de la bibliothèque standard embarquée */
    TomTokenList toks;
    TomAst ast;
    TomResolution res;
    struct TomTypes *types;
    struct TomVerification *ver;
    TomDiagList diags;
    TomModule **imports; /* parallèle aux TOM_N_IMPORT de l'AST */
    size_t nimports;
};

struct TomProgram {
    TomModule **modules;
    size_t nmodules, capmodules;
    TomModule *entry;
    TomImplReg *impls;
    size_t nimpls, capimpls;
    bool require_main; /* 0.5 : false pour les fichiers de test (tomc test) */
};

/* Renvoie true sans erreur (les avertissements sont admis). */
bool tom_resolve(const TomAst *ast, TomResolution *res, TomDiagList *diags);

/* 0.5 : résolution d'un programme entier. Les unités sont déjà chargées
 * (lex + parse, imports résolus par le pilote). Enchaîne : déclarations
 * de toutes les unités, puis corps de toutes les unités. Les diagnostics
 * vont dans les listes par unité. Renvoie true sans erreur. */
bool tom_resolve_program(TomProgram *prog);

const TomSymbol *tom_symbol_of(const TomResolution *res, const TomNode *n);

/* 0.5 : comme tom_symbol_of, mais suit node_xmod : le symbole rendu
 * appartient à l'unité *mod_out (l'unité de res si référence locale). */
const TomSymbol *tom_symbol_of_x(const TomResolution *res, const TomNode *n,
                                 const TomModule **mod_out);

/* Indice d'une unité dans le programme (0 si absente ou mode une unité). */
uint32_t tom_module_index(const TomProgram *prog, const TomModule *m);

/* Déclaration de type utilisateur par son nom (NULL si inconnue), et
 * constructeur utilisateur (variant ou struct) par son nom (NULL sinon). */
const TomTypeInfo *tom_type_decl_of(const TomResolution *res, const char *name, uint32_t len);
const TomSymbol *tom_user_ctor_of(const TomResolution *res, const char *name, uint32_t len);

/* 0.5 : déclaration de type d'une unité désignée par (module, nom). */
const TomTypeInfo *tom_type_decl_of_mod(const TomProgram *prog, const char *mod,
                                        uint32_t mod_len, const char *name, uint32_t len);

void tom_resolution_free(TomResolution *res);

#endif
