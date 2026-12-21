/* TOM 2.0 — backend natif x86-64 (étape 2 : couverture complète).
 *
 * Consomme le même module TOM-IR que le backend LLVM (tom_ir_build,
 * spec/ir.md) et émet de l'assembleur x86-64 texte (syntaxe GAS,
 * convention System V) : les fonctions TOM deviennent des fonctions
 * machine, les aides du runtime C (tom_b_*, tom_rt_*, tom_str_*,
 * tom_arr_*, tom_ffi_*) sont appelées avec la même ABI que celle que
 * le backend LLVM reproduit pour clang (voir l'en-tête de
 * compiler/backend_llvm/llvmgen.c).
 *
 * Périmètre de l'étape 2 (plan TOM 2.0) : tout le langage — types
 * scalaires (Int, UInt, Float, Bool, Byte, String, CString, Unit,
 * IoError, ParseError), tableaux, structures, énumérations,
 * Option/Result en valeur, types génériques spécialisés (déjà
 * monomorphisés dans l'IR), fermetures, opérations de la
 * bibliothèque standard (OD-076) et appels externes FFI
 * (convention System V, ABI OD-097 : classification des agrégats
 * jusqu'à 16 octets, pointeur caché au-delà). Chaque valeur IR vit
 * dans une zone de pile de la taille exacte de son type ; les
 * dispositions (offsets, alignements) sont celles du backend C11 /
 * LLVM. L'égalité profonde (OD-073) et le retain/release sont émis
 * par des aides générées par type, comme chez le backend LLVM.
 * Toute forme non couverte fait échouer la génération : le pilote
 * rapporte TOM-BUILD-006, jamais de contournement silencieux.
 *
 * Génération déterministe (annexe du plan, idée Pomar) : la sortie ne
 * dépend que du module IR — ni horodatage, ni adresse, ni ordre de
 * hachage ; les emplacements de pile sont affectés dans l'ordre de
 * première rencontre des valeurs, les aides dans l'ordre de première
 * demande. */
#ifndef TOM_NATIVE_H
#define TOM_NATIVE_H

#include <stdbool.h>
#include <stdio.h>

#include "../ir/ir.h"

/* Émet l'assembleur du module sur out. source_path : chemin du
 * fichier d'entrée (celui que le point d'entrée passe à
 * tom_rt_init, comme le backend LLVM) ; main_line / main_col :
 * position de la fonction main (pour tom_rt_exit_code).
 * Rend false si le module contient une forme non couverte. */
bool tom_nativegen(FILE *out, const TomIrModule *m, const char *source_path, int main_line,
                   int main_col);

#endif
