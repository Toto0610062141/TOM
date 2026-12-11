#include <stdint.h>

/* Emprunt lecture (défaut, FFI-F-02) : depuis le niveau B, le
 * prototype dérivé est « const » pour Array comme pour
 * « extern struct » (« const Nom * ») — résolution de la note
 * d'implémentation du niveau A. Ces définitions « const » doivent
 * correspondre aux prototypes émis par les deux backends. */
struct pointc { int64_t x; int64_t y; };

int64_t sum_point(const struct pointc *p) { return p->x + p->y; }

int64_t sum_arr(const int64_t *xs, int64_t len) {
    int64_t s = 0;
    for (int64_t i = 0; i < len; i++) s += xs[i];
    return s;
}
