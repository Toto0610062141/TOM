#include <stdint.h>

/* « mut » sur « extern struct » (FFI-F-03) : pointeur non const sur
 * la structure miroir ; le C modifie les champs, TOM les relit. */
struct pointc { int64_t x; int64_t y; };

void add_to(struct pointc *p, int64_t dx, int64_t dy) {
    p->x += dx;
    p->y += dy;
}
