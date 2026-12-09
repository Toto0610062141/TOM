/* TOM — passe 4 : vérification des types et de la mutabilité.
 * Règles : D01 §4-5, OD-038 à OD-043, OD-046 à OD-051, OD-053, OD-058.
 * Sortie : type de chaque expression, par identifiant de nœud (l'AST
 * n'est pas modifié). */
#ifndef TOM_TYPECHECK_H
#define TOM_TYPECHECK_H

#include <stdbool.h>

#include "../common/prelude.h"
#include "../resolver/resolver.h"

typedef struct TomTypes {
    /* Par id de nœud : type des expressions, et type déclaré pour les
     * nœuds de déclaration LET et PARAM. TOM_TY_ERROR si non pertinent. */
    TomType *node_type;
    bool *neg_literal;     /* UNARY - appliqué directement à un littéral entier (OD-020 A) */
    TomType *fn_ret;       /* par id de nœud FUNC : type de retour */
    size_t nnodes;
    /* 0.5 (OD-072) : résolution des appels de méthodes de trait, par id
     * de nœud d'appel : fonction d'implémentation et son unité. */
    const TomNode **call_impl;
    const void **call_impl_unit; /* const TomModule * de l'implémentation */
} TomTypes;

bool tom_typecheck(const TomAst *ast, const TomResolution *res, TomTypes *types,
                   TomDiagList *diags);

void tom_types_free(TomTypes *types);

#endif
