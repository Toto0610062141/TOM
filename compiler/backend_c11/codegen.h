/* TOM — passe 6 : backend C11 (bootstrap, OD-055).
 * Lowering : chaque sous-expression est calculée dans un temporaire, dans
 * l'ordre du source, ce qui garantit l'évaluation de gauche à droite
 * (OD-048) indépendamment des choix du compilateur C ; and/or deviennent
 * des branchements (court-circuit). Arithmétique entière vérifiée par le
 * runtime (OD-053). Le C produit inclut le runtime : un seul fichier. */
#ifndef TOM_CODEGEN_H
#define TOM_CODEGEN_H

#include <stdio.h>

#include "../typecheck/typecheck.h"

/* Écrit le programme C complet. runtime_src : texte de runtime/tom_runtime.h.
 * source/src_len : source TOM (pour le texte des clauses de contrat).
 * Précondition : résolution et typage sans erreur. */
void tom_codegen_c11(FILE *out, const TomAst *ast, const TomResolution *res,
                     const TomTypes *types, const char *source_name, const char *runtime_src,
                     const unsigned char *source, size_t src_len);

/* 0.5 : génération d'un programme multi-modules complet (les types de
 * toutes les unités partagent le même interning).
 * ZÊTA : zeta_trace instrumente les exécutions de zêtas (--zeta-trace,
 * spec/zeta.md §8) ; sans zêta ni trace, aucun code Zêta n'est émis. */
void tom_codegen_program(FILE *out, const TomProgram *prog, const char *runtime_src,
                         bool zeta_trace);

#endif
