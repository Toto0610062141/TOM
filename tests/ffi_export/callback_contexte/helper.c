#include <stdint.h>
#include <stdlib.h>

/* Déclaration anticipée à portée fichier : sans elle, le « struct »
 * nommé dans le prototype imbriqué du pointeur de fonction aurait
 * une portée de prototype distincte et les types seraient
 * incompatibles. */
struct tom_opaque_Contexte;

/* Patron « contexte » (FFI-G-02) : C enregistre un callback et une
 * poignée opaque, puis invoque le callback PLUS TARD, depuis une
 * autre fonction, pendant que le programme TOM est vivant. Le
 * callback repasse la poignée à un extern qui en lit la valeur. */
struct impl {
    int64_t v;
};

static int64_t (*g_cb)(struct tom_opaque_Contexte *, int64_t);
static struct impl *g_ctx;

struct tom_opaque_Contexte *fabrique_contexte(int64_t v) {
    struct impl *p = malloc(sizeof *p);
    p->v = v;
    return (struct tom_opaque_Contexte *)p;
}

void enregistre(int64_t (*f)(struct tom_opaque_Contexte *, int64_t),
                struct tom_opaque_Contexte *ctx) {
    g_cb = f;
    g_ctx = (struct impl *)ctx;
}

int64_t declenche(int64_t x) {
    return g_cb((struct tom_opaque_Contexte *)g_ctx, x);
}

int64_t lis_contexte(struct tom_opaque_Contexte *c) {
    return ((struct impl *)c)->v;
}
