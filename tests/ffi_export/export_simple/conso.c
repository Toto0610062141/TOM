#include <stdio.h>
#include <stdlib.h>

/* L'en-tête GÉNÉRÉ par « tomc build --shared --header » est inclus
 * deux fois de suite : la garde d'inclusion doit le permettre. */
#include "exports.h"
#include "exports.h"

static int64_t dbl(int64_t x) { return 2 * x; }

int main(void) {
    if (tom_ffi_abi_version() != 1) {
        printf("ABI KO\n");
        return 1;
    }
    int64_t tab[4] = {10, 20, 30, 40};
    tom_mirror_user__lib__pointc *p = NULL;
    int64_t s = somme(tab, 4, &p);
    int64_t c = carre(7);
    int64_t a = applique_export(4, dbl);
    printf("%lld %lld %.1f %.1f %lld\n", (long long)c, (long long)s, p->x, p->y,
           (long long)a);
    tom_ffi_free(p);
    return 0;
}
