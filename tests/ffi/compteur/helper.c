#include <stdint.h>

/* Fonction C à état : compteur global partagé entre les appels.
 * c_bump (void) prouve aussi le retour Unit. */
static int64_t compteur = 0;

int64_t c_next(void) {
    compteur += 1;
    return compteur;
}

void c_bump(void) { compteur += 10; }
