#include <stdint.h>
#include <stddef.h>

/* Array[T] en paramètre (FFI-D-03) : deux paramètres C
 * (const T *ptr, int64_t len), données contiguës du tableau TOM,
 * sans copie. Cas limite tableau vide : len == 0 (le pointeur peut
 * être NULL ou valide — le C ne le déréférence pas, FFI-D-03). */
int64_t sum_ints(const int64_t *xs, int64_t len) {
    int64_t s = 0;
    for (int64_t i = 0; i < len; i++) s += xs[i];
    return s;
}

int64_t sum_bytes(const uint8_t *bs, int64_t len) {
    int64_t s = 0;
    for (int64_t i = 0; i < len; i++) s += bs[i];
    return s;
}

double sum_floats(const double *fs, int64_t len) {
    double s = 0;
    for (int64_t i = 0; i < len; i++) s += fs[i];
    return s;
}

int64_t count_ints(const int64_t *xs, int64_t len) {
    (void)xs;
    return len;
}
