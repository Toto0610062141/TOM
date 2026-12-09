/* TOM — pilote : chargement d'un programme multi-modules (0.5, DR-07).
 * Un fichier = un module ; les imports sont résolus par le pilote :
 * « std.* » depuis les sources embarquées, sinon chemin relatif au
 * fichier important, puis à la racine du projet (répertoire du tom.toml
 * transmis par l'appelant, à défaut celui du fichier d'entrée).
 * L'ordre des modules est le post-ordre DFS des imports (dépendances
 * d'abord, entrée en dernier). Les cycles sont TOM-NAME-008, les modules
 * introuvables TOM-NAME-007, émis dans les diagnostics de l'importateur
 * à la position du nœud d'import. */
#ifndef TOM_PROGRAM_H
#define TOM_PROGRAM_H

#include <stdbool.h>
#include <stddef.h>

#include "../diag/diag.h"
#include "../resolver/resolver.h"

typedef struct {
    TomProgram prog;
    bool load_failed; /* lex/parse d'une unité, cycle ou import manquant */
} TomProgramLoad;

/* Charge les unités (lex + parse + câblage des imports), sans résoudre.
 * project_root peut être NULL. Renvoie false si un fichier est illisible
 * (message déjà affiché sur stderr). */
bool tom_program_load(TomProgramLoad *pl, const char *entry_path, const char *project_root);

/* Crée une unité en mémoire (source possédée par l'appelant, copiée) et
 * l'ajoute au programme ; ses imports doivent être câblés à la main dans
 * imports[] avant tom_program_compile. Renvoie l'unité ou NULL. */
TomModule *tom_program_add_source(TomProgramLoad *pl, const char *name, const char *path,
                                  const char *src, size_t len);

/* Résolution + typage + vérification de toutes les unités (la
 * vérification ne tourne que si les passes précédentes sont propres).
 * Renvoie true sans erreur. */
bool tom_program_compile(TomProgramLoad *pl);

/* Diagnostics de toutes les unités, dans l'ordre des modules. */
void tom_program_print_diags(const TomProgramLoad *pl, bool json);

/* Libère toutes les unités et le programme. */
void tom_program_free(TomProgramLoad *pl);

/* Lit et valide <root>/tom.toml s'il existe : champs name, version,
 * entry (chaînes). Un champ inconnu ou une ligne mal formée est
 * TOM-BUILD-003 (ajouté à diags). Renvoie 0 si le fichier est absent ou
 * valide, -1 s'il est mal formé. entry_out reçoit le champ entry
 * (« main.tom » par défaut). */
int tom_read_manifest(const char *root, char *entry_out, size_t entry_cap, TomDiagList *diags);

#endif
