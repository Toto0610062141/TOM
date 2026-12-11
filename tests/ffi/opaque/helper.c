#include <stdint.h>
#include <stdlib.h>

/* Poignée opaque (FFI-E-01…E-04) : le C fabrique une structure à
 * valeur magique, TOM la reçoit, la repasse, le C la vérifie et la
 * libère. Le nom « struct tom_opaque_Handle » est celui du typedef
 * émis par le backend C11 ; côté LLVM, seul le pointeur compte. */
struct impl { int64_t v; };

struct tom_opaque_Handle *make_handle(int64_t x) {
    struct impl *p = malloc(sizeof *p);
    p->v = x;
    return (struct tom_opaque_Handle *)p;
}

int64_t handle_value(struct tom_opaque_Handle *h) {
    return ((struct impl *)h)->v;
}

void free_handle(struct tom_opaque_Handle *h) { free(h); }
