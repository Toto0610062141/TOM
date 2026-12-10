#include <stdbool.h>
#include <stdint.h>

/* Aller-retour Float, Bool et UInt. */
double c_half(double x) { return x / 2.0; }
bool c_neg(bool b) { return !b; }
uint64_t c_inc_u(uint64_t x) { return x + 1; }
