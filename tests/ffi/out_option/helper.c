#include <stdint.h>
#include <stdlib.h>

/* « out » sur Option[opaque] (FFI-F-06) : C reçoit l'adresse d'un
 * pointeur nu et y écrit NULL (None) ou une poignée (Some). Le
 * marshalling pointeur <-> Option est produit par le compilateur
 * des deux côtés de l'appel. */
struct impl { int64_t v; };

int64_t maybe_open(int64_t flag, struct tom_opaque_Handle **out) {
    if (!flag) {
        *out = NULL;
        return 0;
    }
    struct impl *p = malloc(sizeof *p);
    p->v = 9;
    *out = (struct tom_opaque_Handle *)p;
    return 0;
}

int64_t handle_value(struct tom_opaque_Handle *h) {
    return ((struct impl *)h)->v;
}

void close_handle(struct tom_opaque_Handle *h) { free(h); }
