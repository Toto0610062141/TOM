#include <stdint.h>

/* « extern struct » rempli par le C via le pointeur (FFI-E-07,
 * FFI-E-13) : passage par pointeur, struct miroir de même disposition
 * (champ Byte, champ imbriqué par valeur). */
struct inner { int64_t a; uint8_t b; };
struct pointc { double x; double y; struct inner inner; uint8_t tag; };

void fill_point(struct pointc *p) {
    p->x = 3.25;
    p->y = -1.5;
    p->inner.a = 7;
    p->inner.b = 77;
    p->tag = 3;
}
