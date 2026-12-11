/* TOM — passe 6 (bis) : backend LLVM (0.6, OD-078).
 * Traduit un module TOM-IR (compiler/ir/ir.h, format spec/ir.md) en
 * LLVM IR textuel (.ll), assemblé ensuite par le pilote avec clang-18
 * et lié au runtime C compilé en bitcode (llvm-link-18).
 *
 * Le backend consomme la forme textuelle canonique des instructions
 * (spec/ir.md §4) : c'est la consommabilité du format qui est prouvée.
 * ABI (OD-078 point 3) : Int/UInt -> i64, Float -> double,
 * Bool/Unit -> i8, String/Array -> ptr (pointeurs opaques),
 * IoError/ParseError -> i32 ; Option[T] = { i8, T },
 * Result[T, E] = { i8, T, E } ; struct utilisateur : champs dans
 * l'ordre ; enum utilisateur : { i8, rembourrage, charges } —
 * disposition interne libre (voir llvmgen.c) ; fermeture = { ptr, ptr }
 * (pointeur de fonction d'adaptateur, environnement). */
#ifndef TOM_LLVMGEN_H
#define TOM_LLVMGEN_H

#include <stdbool.h>
#include <stdio.h>

#include "../ir/ir.h"

/* Écrit le LLVM IR du module sur out. rt_file : chaîne passée à
 * tom_rt_init (même chaîne que celle du backend C11 : le chemin du
 * fichier d'entrée) ; main_line/main_col : position de la fonction
 * main source, utilisée pour tom_rt_exit_code (comme le C11).
 * Renvoie false si une forme d'instruction est inanalysable ou hors
 * du périmètre OD-078 (le pilote signale alors TOM-BUILD-004). */
/* 1.3 niveau C (FFI-G-11) : shared vrai pour « build --shared » —
 * aucun « main » n'est émis. */
bool tom_llvmgen(FILE *out, const TomIrModule *m, const char *rt_file, int main_line,
                 int main_col, bool shared);

#endif
