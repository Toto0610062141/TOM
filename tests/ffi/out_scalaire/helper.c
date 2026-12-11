#include <stdint.h>

/* « out » sur un scalaire (FFI-F-06), patron « longueur » façon
 * zlib : C reçoit un « int64_t * » ; il LIT d'abord la valeur
 * initiale (la capacité, 64) puis ÉCRIT le résultat (la longueur
 * réellement produite, plafonnée à 5). */
int64_t write_name(int64_t *n) {
    int64_t cap = *n;
    *n = cap > 5 ? 5 : cap;
    return 0;
}
