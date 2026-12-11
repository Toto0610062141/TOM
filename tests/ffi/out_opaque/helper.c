#include <stdint.h>
#include <stdlib.h>

/* « out » sur un type opaque (FFI-F-06), patron « sqlite3_open » :
 * C reçoit un pointeur vers le pointeur opaque (« T ** » au niveau
 * ABI — ici « struct tom_opaque_Handle ** ») et y écrit la poignée
 * allouée. La variable TOM est initialisée par null_handle (NULL),
 * comme un « sqlite3 *db = NULL » avant l'ouverture. */
struct impl { int64_t v; };

struct tom_opaque_Handle *null_handle(void) { return NULL; }

int64_t open_handle(struct tom_opaque_Handle **out) {
    struct impl *p = malloc(sizeof *p);
    p->v = 42;
    *out = (struct tom_opaque_Handle *)p;
    return 0;
}

int64_t handle_value(struct tom_opaque_Handle *h) {
    return ((struct impl *)h)->v;
}

void close_handle(struct tom_opaque_Handle *h) { free(h); }
