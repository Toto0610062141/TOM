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

typedef enum {
    TOM_SYM_BUILTIN, /* fonction du prélude */
    TOM_SYM_CTOR,    /* constructeur Some, None, Ok, Err (OD-065) */
    TOM_SYM_USER_CTOR, /* 0.3 (DR-02) : constructeur de variant d'enum ou de struct */
    TOM_SYM_FUNC,    /* fonction de niveau fichier */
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
    const TomNode *decl;   /* TOM_N_TYPE_DECL */
    const char *name;
    uint32_t name_len;
    bool is_enum;
    uint32_t ntype_params; /* nombre de paramètres de type (list3 de la déclaration) */
} TomTypeInfo;

typedef struct {
    TomSymbol *syms;
    size_t nsyms, cap;
    /* node_sym[id du nœud] = indice de symbole + 1 (0 : aucun). Renseigné
     * pour les déclarations (FUNC, PARAM, LET) et les usages (IDENT). */
    uint32_t *node_sym;
    size_t nnodes;
    const TomNode *main_fn; /* NULL si absent */
    /* Déclarations de types utilisateur du fichier, dans l'ordre du source. */
    TomTypeInfo *types;
    size_t ntypes, captypes;
} TomResolution;

/* Renvoie true sans erreur (les avertissements sont admis). */
bool tom_resolve(const TomAst *ast, TomResolution *res, TomDiagList *diags);

const TomSymbol *tom_symbol_of(const TomResolution *res, const TomNode *n);

/* Déclaration de type utilisateur par son nom (NULL si inconnue), et
 * constructeur utilisateur (variant ou struct) par son nom (NULL sinon). */
const TomTypeInfo *tom_type_decl_of(const TomResolution *res, const char *name, uint32_t len);
const TomSymbol *tom_user_ctor_of(const TomResolution *res, const char *name, uint32_t len);

void tom_resolution_free(TomResolution *res);

#endif
