#include <stdint.h>

/* « extern struct » construit par TOM (FFI-E-11) : forme pleine et
 * forme zéro « Nom() » ; le C vérifie les valeurs reçues par
 * pointeur. check_point : (int)(x*2) + (int)(y*2) + a + b + tag
 * = 3 + 5 + 7 + 9 + 3 = 27. check_zero : somme des champs, 0 si la
 * boîte zéro est bien zéro. */
struct inner { int64_t a; uint8_t b; };
struct pointc { double x; double y; struct inner inner; uint8_t tag; };

int64_t check_point(const struct pointc *p) {
    return (int64_t)(p->x * 2) + (int64_t)(p->y * 2) + p->inner.a +
           p->inner.b + p->tag;
}

int64_t check_zero(const struct pointc *p) {
    return (int64_t)(p->x + p->y) + p->inner.a + p->inner.b + p->tag;
}
