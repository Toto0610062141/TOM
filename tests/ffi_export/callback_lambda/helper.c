#include <stdint.h>

/* Même forme que callback_sync : le callback est ici une lambda TOM
 * sans capture, abaissée en fonction C ordinaire (trampoline sans
 * environnement, FFI-G-02). */
int64_t somme_callbacks(int64_t n, int64_t (*f)(int64_t)) {
    int64_t s = 0;
    for (int64_t i = 0; i < n; i++) s += f(i);
    return s;
}
