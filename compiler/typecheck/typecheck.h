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
     * de nœud d'appel : fonction d'implémentation et son unité. Pour un
     * appel générique borné (premier argument de type paramètre),
     * call_impl désigne la signature du trait et call_trait le trait :
     * le backend résout l'implémentation à la spécialisation. */
    const TomNode **call_impl;
    const void **call_impl_unit; /* const TomModule * de l'implémentation */
    const TomNode **call_trait;
    /* 0.5 : type cible de chaque TOM_N_IMPL (par id de nœud), avec les
     * paramètres de type de l'impl comme paramètres abstraits. */
    TomType *impl_target;
    /* ZÊTA : type Zeta de chaque déclaration TOM_N_ZETA_DECL et
     * TOM_N_CHAIN_DECL (par id de nœud), calculé à partir des
     * signatures (entrée, sortie, contexte interné, effets). Pour
     * les chaînes, zeta_done marque le calcul effectué (le membre
     * droit peut référencer des chaînes d'autres unités : le calcul
     * est récursif et mémoïsé). */
    TomType *zeta_type;
    bool *zeta_done;
} TomTypes;

bool tom_typecheck(const TomAst *ast, const TomResolution *res, TomTypes *types,
                   TomDiagList *diags);

/* 0.5 : typage d'un programme entier (les TomTypes de chaque unité sont
 * alloués et rangés dans l'unité). Renvoie true sans erreur. */
bool tom_typecheck_program(TomProgram *prog);

void tom_types_free(TomTypes *types);

#endif
