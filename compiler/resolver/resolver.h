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
    TOM_SYM_FUNC,    /* fonction de niveau fichier */
    TOM_SYM_PARAM,
    TOM_SYM_LOCAL    /* let, let mut, ou nom lié par un motif de match */
} TomSymKind;

typedef struct {
    TomSymKind kind;
    const char *name;
    uint32_t name_len;
    const TomNode *decl;   /* FUNC, PARAM, LET ou BIND ; NULL pour BUILTIN et CTOR */
    TomBuiltinId builtin;  /* BUILTIN uniquement */
    TomCtorId ctor;        /* CTOR uniquement */
    bool is_mut;           /* LOCAL déclaré avec let mut */
    uint32_t id;           /* indice dans syms, unique */
} TomSymbol;

typedef struct {
    TomSymbol *syms;
    size_t nsyms, cap;
    /* node_sym[id du nœud] = indice de symbole + 1 (0 : aucun). Renseigné
     * pour les déclarations (FUNC, PARAM, LET) et les usages (IDENT). */
    uint32_t *node_sym;
    size_t nnodes;
    const TomNode *main_fn; /* NULL si absent */
} TomResolution;

/* Renvoie true sans erreur (les avertissements sont admis). */
bool tom_resolve(const TomAst *ast, TomResolution *res, TomDiagList *diags);

const TomSymbol *tom_symbol_of(const TomResolution *res, const TomNode *n);

void tom_resolution_free(TomResolution *res);

#endif
