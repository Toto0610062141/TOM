/* embed — outil de construction : transforme un fichier en tableau C.
 * Usage : embed <symbole> <fichier>  (écrit sur la sortie standard)
 * Sert à intégrer runtime/tom_runtime.h et spec/diagnostics.toml dans tomc. */
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 3) {
        fputs("usage : embed <symbole> <fichier>\n", stderr);
        return 2;
    }
    FILE *f = fopen(argv[2], "rb");
    if (!f) {
        fprintf(stderr, "embed: lecture impossible : %s\n", argv[2]);
        return 2;
    }
    printf("/* Généré par tools/embed.c depuis %s — ne pas modifier. */\n", argv[2]);
    printf("const unsigned char %s_bytes[] = {", argv[1]);
    int c;
    unsigned long n = 0;
    while ((c = fgetc(f)) != EOF) {
        if (n % 16 == 0) fputs("\n   ", stdout);
        printf(" 0x%02x,", (unsigned)c);
        n++;
    }
    fclose(f);
    printf("\n    0x00\n};\nconst unsigned long %s_len = %luUL;\n", argv[1], n);
    return 0;
}
