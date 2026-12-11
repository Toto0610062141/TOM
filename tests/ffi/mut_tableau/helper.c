#include <stdint.h>

/* « mut » sur Array[T] (FFI-F-03) : pointeur NON const + longueur.
 * fill_seq écrit (i+1)*10 dans le tampon prêté ; reverse inverse en
 * place. Le détachement (copie à l'écriture) fait par le code produit
 * avant l'appel garantit que l'autre référence TOM (« alias ») ne
 * voit pas la mutation. */
void fill_seq(int64_t *xs, int64_t len) {
    for (int64_t i = 0; i < len; i++) xs[i] = (i + 1) * 10;
}

void reverse(int64_t *xs, int64_t len) {
    for (int64_t i = 0; i < len / 2; i++) {
        int64_t t = xs[i];
        xs[i] = xs[len - 1 - i];
        xs[len - 1 - i] = t;
    }
}
