/* TOM — tomfmt (commande « tomc fmt », DR-10, jalon 0.2).
 * Forme canonique sans configuration : indentation de 4 espaces ; une
 * espace autour des opérateurs binaires et après chaque virgule ; aucune
 * espace intérieure aux parenthèses ni avant une virgule ; une ligne vide
 * entre deux fonctions ; fichier terminé par un seul « \n ».
 * Le formatage part de l'AST (jamais du texte source par regex) : les
 * littéraux gardent leur texte source (0xFF reste 0xFF), les parenthèses
 * explicites sont conservées, les commentaires du lexer sont replacés
 * (seuls sur leur ligne à l'indentation de l'instruction suivante, en fin
 * de ligne après deux espaces). Le résultat est idempotent. */
#ifndef TOM_FMT_H
#define TOM_FMT_H

#include <stdbool.h>
#include <stddef.h>

#include "../diag/diag.h"

/* Formate src[0..len) (lex avec commentaires, puis parse). Renvoie false
 * si une erreur de lex ou de parse a été émise (diagnostics dans diags) ;
 * sinon *out reçoit le texte formaté alloué (à libérer par l'appelant). */
bool tom_fmt(const unsigned char *src, size_t len, char **out, TomDiagList *diags);

#endif
