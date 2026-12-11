#include <stdint.h>

/* « out » sur « extern struct » (FFI-F-06) : C reçoit un « Nom ** » —
 * l'adresse de la cellule qui contient le pointeur de la boîte
 * fraîche allouée par le code produit avant l'appel ; il écrit les
 * champs par le pointeur (« *out »). */
struct pointc { int64_t x; int64_t y; };

void make_point(struct pointc **out, int64_t v) {
    (*out)->x = v;
    (*out)->y = v * 2;
}
