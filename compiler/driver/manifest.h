/* TOM — manifeste de build (« tomc build --manifest », DR-10).
 * Un manifeste décrit un binaire produit de façon reproductible :
 * version de tomc, commande C normalisée, nom du source et empreintes
 * SHA-256 du source, du C généré et du binaire. Le JSON est déterministe :
 * aucune date, aucun chemin temporaire, aucune donnée variable. */
#ifndef TOM_MANIFEST_H
#define TOM_MANIFEST_H

#include <stddef.h>

/* Écrit le manifeste JSON dans le fichier path (créé ou remplacé).
 * Les chaînes tomc_version, target, cc_command et source_name sont
 * écrites via tom_json_string ; src, c_src et exe sont les contenus
 * complets dont on calcule les empreintes SHA-256 (peuvent être NULL
 * si la longueur correspondante est 0). Renvoie 0 en succès, -1 si
 * l'écriture échoue (chemin invalide, disque plein, etc.). */
int tom_write_manifest(const char *path, const char *tomc_version, const char *target,
                       const char *cc_command, const char *source_name,
                       const unsigned char *src, size_t src_len,
                       const unsigned char *c_src, size_t c_len,
                       const unsigned char *exe, size_t exe_len);

#endif
