/* chatia_terminal.c — la plateforme « terminal » de ChatIA, hors TOM.
 *
 * TOM 1.6 n'a pas d'accès au terminal (pas de termios, pas de taille de
 * fenêtre, pas de lecture touche par touche) : ce fichier le fournit, avec
 * le réseau dans chatia_reseau.c. Le reste — écran, disposition, saisie,
 * markdown — est en TOM.
 *
 * Choix :
 *  - mode brut, sans écho, curseur masqué pendant la session ;
 *  - lecture d'une touche avec attente BORNÉE (100 ms), sans bloquer la
 *    boucle : elle doit aussi faire avancer un flux réseau ;
 *  - les séquences d'échappement (flèches, début/fin, page) sont traduites
 *    en codes stables côté TOM ;
 *  - un caractère non ASCII est rendu BRUT (ses octets UTF-8) : taper
 *    « é » ou « € » fonctionne, TOM ne manipule que des chaînes UTF-8.
 *
 * Codes rendus par chatia_term_lire (au-delà de 255) :
 *   1000 haut, 1001 bas, 1002 gauche, 1003 droite, 1004 début, 1005 fin,
 *   1006 page précédente, 1007 page suivante, 1008 entrée, 1009 tabulation,
 *   1010 effacement arrière, 1011 suppression, 1012 échap, 1013 ctrl-c,
 *   1014 ctrl-d, 1015 ctrl-l, 1016 ctrl-n, 1017 ctrl-p, 1018 ctrl-u,
 *   1019 ctrl-h, 1020 inconnu.
 *   0 = rien dans le délai imparti, 1030 = fin de l'entrée standard.
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

static struct termios g_avant;
static int g_brut_actif;
static char g_texte[16]; /* dernier caractère lu (UTF-8, terminé par NUL) */

int64_t chatia_term_largeur(void) {
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_col > 0) return (int64_t)w.ws_col;
    const char *c = getenv("COLUMNS");
    if (c != NULL) {
        long v = strtol(c, NULL, 10);
        if (v > 0) return (int64_t)v;
    }
    return 80;
}

int64_t chatia_term_hauteur(void) {
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == 0 && w.ws_row > 0) return (int64_t)w.ws_row;
    const char *l = getenv("LINES");
    if (l != NULL) {
        long v = strtol(l, NULL, 10);
        if (v > 0) return (int64_t)v;
    }
    return 24;
}

/* Dossier personnel de l'utilisateur (« HOME »), ou "/tmp" : TOM n'a pas
 * d'accès aux variables d'environnement. */
const char *chatia_term_maison(void) {
    const char *h = getenv("HOME");
    if (h == NULL || h[0] == '\0') return "/tmp";
    return h;
}

/* Passe le terminal en mode brut : pas d'écho, pas de traitement de ligne,
 * lecture caractère par caractère. Idempotent. */
void chatia_term_brut(void) {
    if (g_brut_actif) return;
    if (tcgetattr(STDIN_FILENO, &g_avant) != 0) return;
    struct termios brut = g_avant;
    brut.c_lflag &= (tcflag_t)~(ECHO | ICANON | ISIG | IEXTEN);
    brut.c_iflag &= (tcflag_t)~(IXON | ICRNL | INLCR);
    brut.c_cc[VMIN] = 0;
    brut.c_cc[VTIME] = 1; /* 100 ms au plus */
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &brut) != 0) return;
    g_brut_actif = 1;
    /* Curseur masqué : le rendu le replace lui-même. */
    fputs("\x1b[?25l", stdout);
    fflush(stdout);
}

/* Rend le terminal à son état d'origine. */
void chatia_term_normal(void) {
    if (!g_brut_actif) return;
    fputs("\x1b[?25h\x1b[0m", stdout);
    fflush(stdout);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_avant);
    g_brut_actif = 0;
}

/* Lit un octet avec attente bornée ; -1 si le délai expire, -2 si l'entrée
 * est close (tube, redirection) : l'appelant peut alors terminer au lieu de
 * tourner à vide. */
static int lire_octet(void) {
    unsigned char b = 0;
    ssize_t n = read(STDIN_FILENO, &b, 1);
    if (n == 1) return (int)b;
    if (n == 0 && !isatty(STDIN_FILENO)) return -2;
    return -1;
}

/* Lit la suite d'une séquence CSI (« ESC [ ... lettre »). */
static int64_t suite_csi(void) {
    int c = lire_octet();
    if (c < 0) return 1012; /* échap seul */
    if (c == 'A') return 1000;
    if (c == 'B') return 1001;
    if (c == 'C') return 1003;
    if (c == 'D') return 1002;
    if (c == 'H') return 1004;
    if (c == 'F') return 1005;
    if (c == 'Z') return 1020; /* majuscule-tabulation */
    /* « ESC [ 5 ~ », « ESC [ 6 ~ », « ESC [ 1 ~ », « ESC [ 4 ~ »… */
    int chiffre = 0;
    while (c >= '0' && c <= '9') {
        chiffre = chiffre * 10 + (c - '0');
        c = lire_octet();
        if (c < 0) return 1020;
    }
    if (c == '~') {
        if (chiffre == 1 || chiffre == 7) return 1004;
        if (chiffre == 4 || chiffre == 8) return 1005;
        if (chiffre == 5) return 1006;
        if (chiffre == 6) return 1007;
        if (chiffre == 3) return 1011;
    }
    return 1020;
}

/* Lit une touche (attente maximale : 100 ms). 0 = rien. */
int64_t chatia_term_lire(void) {
    g_texte[0] = '\0';
    int c = lire_octet();
    if (c == -2) return 1030; /* fin d'entrée */
    if (c < 0) return 0;
    if (c == 27) {
        int suivant = lire_octet();
        if (suivant < 0) return 1012;
        if (suivant == '[') return suite_csi();
        if (suivant == 'O') {
            int t = lire_octet();
            if (t == 'A') return 1000;
            if (t == 'B') return 1001;
            if (t == 'C') return 1003;
            if (t == 'D') return 1002;
            if (t == 'H') return 1004;
            if (t == 'F') return 1005;
            return 1020;
        }
        return 1012;
    }
    if (c == 13 || c == 10) return 1008;
    if (c == 9) return 1009;
    if (c == 127) return 1010;
    if (c == 8) return 1019;
    if (c == 3) return 1013;
    if (c == 4) return 1014;
    if (c == 12) return 1015;
    if (c == 14) return 1016;
    if (c == 16) return 1017;
    if (c == 21) return 1018;
    if (c < 32) return 1020;
    /* Caractère : on garde la séquence UTF-8 complète. */
    size_t n = 1;
    g_texte[0] = (char)c;
    int besoin = 1;
    if (c >= 194 && c <= 223) besoin = 2;
    else if (c >= 224 && c <= 239) besoin = 3;
    else if (c >= 240 && c <= 244) besoin = 4;
    while ((int)n < besoin && n + 1 < sizeof g_texte) {
        int suivant = lire_octet();
        if (suivant < 0) break;
        g_texte[n++] = (char)suivant;
    }
    g_texte[n] = '\0';
    return 1;
}

/* Octets UTF-8 du dernier caractère lu (valide jusqu'au prochain appel). */
const char *chatia_term_texte(void) { return g_texte; }

/* Écrit du texte brut sur la sortie standard (sans passer par TOM). */
void chatia_term_ecrire(const char *texte, int64_t longueur) {
    if (longueur > 0) fwrite(texte, 1, (size_t)longueur, stdout);
    fflush(stdout);
}

/* Efface l'écran et replace le curseur en haut à gauche. */
void chatia_term_effacer(void) {
    fputs("\x1b[H\x1b[2J", stdout);
    fflush(stdout);
}

/* Place le curseur (1, 1 = coin supérieur gauche). */
void chatia_term_curseur(int64_t colonne, int64_t ligne) {
    if (colonne < 1) colonne = 1;
    if (ligne < 1) ligne = 1;
    fprintf(stdout, "\x1b[%lld;%lldH", (long long)ligne, (long long)colonne);
    fflush(stdout);
}

/* Affiche ou cache le curseur matériel. */
void chatia_term_curseur_visible(int64_t visible) {
    fputs(visible != 0 ? "\x1b[?25h" : "\x1b[?25l", stdout);
    fflush(stdout);
}
