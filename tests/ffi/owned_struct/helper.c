#include <stdint.h>

/* « owned » sur « extern struct » (FFI-F-04) : la propriété de la
 * boîte est transférée à C, qui la libère par l'aide publique
 * « tom_ffi_free ». L'aide est DÉCLARÉE ICI, dans cette unité de
 * traduction séparée : la liaison ne réussit que si le runtime
 * l'exporte comme un vrai symbole (niveau B, FFI-E-09) — c'est la
 * preuve du point « aides publiques » du chantier. */
void *tom_ffi_alloc(int64_t size);
void tom_ffi_free(void *ptr);
void *tom_ffi_retain(void *ptr);

struct pointc { int64_t x; int64_t y; };

int64_t consume(struct pointc *p) {
    int64_t r = p->x + p->y;
    tom_ffi_free(p);
    return r;
}
