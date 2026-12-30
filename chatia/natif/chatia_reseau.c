/* chatia_reseau.c — la partie réseau de ChatIA, hors TOM.
 *
 * TOM 1.6 n'a pas encore de zêta « Network » : ce fichier tient le rôle,
 * en C11, et parle à TOM par la FFI (extern def, blocs unsafe:). Tout le
 * reste de ChatIA — conversations, markdown, interface — est en TOM pur.
 *
 * Choix expliqués :
 *  - libcurl est chargé à l'exécution (dlopen), pas à l'édition de liens :
 *    « tomc build » ne sait pas passer -lcurl. chemin : la bibliothèque
 *    système de macOS (SecureTransport), listée dans plusieurs noms pour
 *    rester portable sur Linux (libcurl.so.4).
 *  - le transfert tourne dans un fil : TOM n'a ni coroutine ni thread, et
 *    l'interface ne doit pas se figer pendant qu'un modèle réfléchit.
 *  - l'API est en TIRAGE (pull) : TOM demande « des octets ? » quand il
 *    veut, avec attente bornée. Aucun rappel C -> TOM, donc aucune
 *    question de contexte ni de réentrance à trancher.
 *  - les octets sont rendus BRUTS (Array[Byte]) : une séquence UTF-8 peut
 *    être coupée entre deux lectures. C'est à TOM de ne décoder qu'aux
 *    frontières sûres (fin de ligne SSE).
 *
 * Threads : un fil par transfert, créé à l'ouverture, joint à la
 * fermeture. Le tampon est protégé par un verrou et une condition
 * (réveil du lecteur dès l'arrivée d'octets).
 */

#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* --- Chargement paresseux de libcurl -------------------------------- */

typedef void CURL;
typedef void CURLM;
struct curl_slist;

typedef struct {
    void *poignee;
    CURL *(*easy_init)(void);
    void (*easy_cleanup)(CURL *);
    int (*easy_setopt)(CURL *, int, ...);
    int (*easy_getinfo)(CURL *, int, ...);
    int (*easy_perform)(CURL *);
    const char *(*easy_strerror)(int);
    int (*global_init)(long);
    struct curl_slist *(*slist_append)(struct curl_slist *, const char *);
    void (*slist_free_all)(struct curl_slist *);
} CurlApi;

/* Valeurs publiées par curl/curl.h ; recopiées ici pour ne pas dépendre
 * de l'en-tête au moment de la compilation (il n'est pas garanti hors
 * SDK). Elles font partie de l'ABI stable de libcurl (7.x et 8.x). */
enum {
    CURLOPT_WRITEDATA = 10001,
    CURLOPT_URL = 10002,
    CURLOPT_WRITEFUNCTION = 20011,
    CURLOPT_HEADERFUNCTION = 20079,
    CURLOPT_HEADERDATA = 10029,
    CURLOPT_HTTPHEADER = 10023,
    CURLOPT_POSTFIELDS = 10015,
    CURLOPT_POSTFIELDSIZE_LARGE = 30120,
    CURLOPT_USERAGENT = 10018,
    CURLOPT_FOLLOWLOCATION = 52,
    CURLOPT_CONNECTTIMEOUT = 78,
    CURLOPT_LOW_SPEED_LIMIT = 19,
    CURLOPT_LOW_SPEED_TIME = 20,
    CURLOPT_NOSIGNAL = 99,
    CURLOPT_ACCEPT_ENCODING = 10102,
    CURLOPT_CUSTOMREQUEST = 10036,
    CURLINFO_RESPONSE_CODE = 2097154
};

static CurlApi g_curl;
static pthread_once_t g_curl_once = PTHREAD_ONCE_INIT;
static int g_curl_etat; /* 0 : pas tenté, 1 : prêt, -1 : absent */

static void charger_curl(void) {
    static const char *noms[] = {
        "libcurl.4.dylib", "libcurl.dylib", "/usr/lib/libcurl.4.dylib",
        "libcurl.so.4", "libcurl.so", NULL
    };
    void *h = NULL;
    for (int i = 0; noms[i] != NULL && h == NULL; i++) h = dlopen(noms[i], RTLD_NOW | RTLD_LOCAL);
    if (h == NULL) {
        g_curl_etat = -1;
        return;
    }
#define SYM(champ, nom)                                                   \
    *(void **)(&g_curl.champ) = dlsym(h, nom);                            \
    if (g_curl.champ == NULL) {                                           \
        g_curl_etat = -1;                                                 \
        return;                                                           \
    }
    SYM(easy_init, "curl_easy_init");
    SYM(easy_cleanup, "curl_easy_cleanup");
    SYM(easy_setopt, "curl_easy_setopt");
    SYM(easy_getinfo, "curl_easy_getinfo");
    SYM(easy_perform, "curl_easy_perform");
    SYM(easy_strerror, "curl_easy_strerror");
    SYM(global_init, "curl_global_init");
    SYM(slist_append, "curl_slist_append");
    SYM(slist_free_all, "curl_slist_free_all");
#undef SYM
    g_curl.poignee = h;
    g_curl.global_init(3 /* CURL_GLOBAL_ALL */);
    g_curl_etat = 1;
}

/* --- Une connexion -------------------------------------------------- */

#define ETAT_EN_COURS 0
#define ETAT_FINI 1
#define ETAT_ERREUR 2

struct impl_connexion {
    pthread_t fil;
    pthread_mutex_t verrou;
    pthread_cond_t signal;
    int fil_vivant;
    int etat;          /* ETAT_* */
    int code_http;
    int abandon;
    char erreur[512];
    unsigned char *tampon; /* octets reçus, pas encore rendus à TOM */
    size_t taille;
    size_t capacite;
    char *ligne;           /* dernière ligne rendue (valide jusqu'au prochain appel) */
    size_t ligne_capacite;
    char *url;
    char *cle;
    char *corps;
};

static int tampon_ajoute(struct impl_connexion *c, const unsigned char *octets, size_t n) {
    if (c->taille + n > c->capacite) {
        size_t neuve = c->capacite == 0 ? 65536 : c->capacite;
        while (neuve < c->taille + n) neuve *= 2;
        unsigned char *p = realloc(c->tampon, neuve);
        if (p == NULL) return 0;
        c->tampon = p;
        c->capacite = neuve;
    }
    memcpy(c->tampon + c->taille, octets, n);
    c->taille += n;
    return 1;
}

/* Rappel d'écriture de libcurl : on accumule sous verrou et on réveille
 * le lecteur. Rendre 0 annule le transfert (bouton « Arrêter »). */
/* Entêtes : le code HTTP est noté dès la première ligne de réponse. Sans
 * cela il n'était connu qu'à la fin du transfert, et un flux terminé par
 * « data: [DONE] » pouvait encore annoncer le code 0. */
static size_t sur_entete(char *donnees, size_t taille, size_t nmemb, void *ctx) {
    struct impl_connexion *c = (struct impl_connexion *)ctx;
    size_t n = taille * nmemb;
    if (c == NULL) return n;
    if (n > 5 && strncmp(donnees, "HTTP/", 5) == 0) {
        size_t i = 0;
        while (i < n && donnees[i] != ' ') i++;
        if (i + 3 < n) {
            int code = (donnees[i + 1] - '0') * 100 + (donnees[i + 2] - '0') * 10
                     + (donnees[i + 3] - '0');
            if (code >= 100 && code <= 599) {
                pthread_mutex_lock(&c->verrou);
                c->code_http = code;
                pthread_mutex_unlock(&c->verrou);
            }
        }
    }
    return n;
}

static size_t sur_octets(char *donnees, size_t taille, size_t nmemb, void *ctx) {
    struct impl_connexion *c = ctx;
    size_t n = taille * nmemb;
    pthread_mutex_lock(&c->verrou);
    if (c->abandon) {
        pthread_mutex_unlock(&c->verrou);
        return 0;
    }
    int ok = tampon_ajoute(c, (const unsigned char *)donnees, n);
    pthread_cond_broadcast(&c->signal);
    pthread_mutex_unlock(&c->verrou);
    return ok ? n : 0;
}

static void fixer_erreur(struct impl_connexion *c, const char *msg) {
    snprintf(c->erreur, sizeof c->erreur, "%s", msg);
}

static void *transfert(void *arg) {
    struct impl_connexion *c = arg;
    CURL *e = g_curl.easy_init();
    if (e == NULL) {
        pthread_mutex_lock(&c->verrou);
        c->etat = ETAT_ERREUR;
        fixer_erreur(c, "mémoire insuffisante pour la connexion");
        pthread_cond_broadcast(&c->signal);
        pthread_mutex_unlock(&c->verrou);
        return NULL;
    }
    struct curl_slist *entetes = NULL;
    entetes = g_curl.slist_append(entetes, "Accept: text/event-stream");
    entetes = g_curl.slist_append(entetes, "Accept-Encoding: identity");
    if (c->corps != NULL && c->corps[0] != '\0') {
        entetes = g_curl.slist_append(entetes, "Content-Type: application/json; charset=utf-8");
    }
    if (c->cle != NULL && c->cle[0] != '\0') {
        size_t n = strlen(c->cle) + 32;
        char *ligne = malloc(n);
        if (ligne != NULL) {
            snprintf(ligne, n, "Authorization: Bearer %s", c->cle);
            entetes = g_curl.slist_append(entetes, ligne);
            free(ligne);
        }
    }
    g_curl.easy_setopt(e, CURLOPT_URL, c->url);
    g_curl.easy_setopt(e, CURLOPT_HTTPHEADER, entetes);
    g_curl.easy_setopt(e, CURLOPT_WRITEFUNCTION, sur_octets);
    g_curl.easy_setopt(e, CURLOPT_WRITEDATA, c);
    g_curl.easy_setopt(e, CURLOPT_HEADERFUNCTION, sur_entete);
    g_curl.easy_setopt(e, CURLOPT_HEADERDATA, c);
    g_curl.easy_setopt(e, CURLOPT_NOSIGNAL, 1L);
    g_curl.easy_setopt(e, CURLOPT_FOLLOWLOCATION, 0L); /* la clé ne suit pas une redirection */
    g_curl.easy_setopt(e, CURLOPT_CONNECTTIMEOUT, 20L);
    /* Un flux qui n'avance plus (moins d'un octet par seconde pendant
     * deux minutes) est coupé : le temps total, lui, n'est pas borné, une
     * longue génération restant légitime. */
    g_curl.easy_setopt(e, CURLOPT_LOW_SPEED_LIMIT, 1L);
    g_curl.easy_setopt(e, CURLOPT_LOW_SPEED_TIME, 120L);
    g_curl.easy_setopt(e, CURLOPT_USERAGENT, "ChatIA-TOM/3.0");
    if (c->corps != NULL && c->corps[0] != '\0') {
        g_curl.easy_setopt(e, CURLOPT_POSTFIELDS, c->corps);
        g_curl.easy_setopt(e, CURLOPT_POSTFIELDSIZE_LARGE, (long long)strlen(c->corps));
    } else {
        g_curl.easy_setopt(e, CURLOPT_CUSTOMREQUEST, "GET");
    }
    int rc = g_curl.easy_perform(e);
    long code = 0;
    g_curl.easy_getinfo(e, CURLINFO_RESPONSE_CODE, &code);
    g_curl.easy_cleanup(e);
    g_curl.slist_free_all(entetes);

    pthread_mutex_lock(&c->verrou);
    c->code_http = (int)code;
    /* 18 = CURLE_PARTIAL_FILE : le corps s'est arrêté avant sa fin annoncée
     * (serveur qui ferme sans terminer le flux). Ce n'est pas une panne de
     * transport : les octets déjà reçus sont bons, c'est au-dessus de
     * décider qu'une réponse est incomplète. TOM lit donc une fin de flux
     * et marque le message « interrompu » au lieu d'afficher une erreur. */
    if (rc != 0 && rc != 18 && !c->abandon) {
        c->etat = ETAT_ERREUR;
        fixer_erreur(c, g_curl.easy_strerror(rc));
    } else {
        c->etat = ETAT_FINI;
    }
    pthread_cond_broadcast(&c->signal);
    pthread_mutex_unlock(&c->verrou);
    return NULL;
}

/* --- API exportée (appelée depuis TOM dans un bloc unsafe:) --------- */

static char *duplique(const char *p, int64_t n) {
    char *s = malloc((size_t)n + 1);
    if (s == NULL) return NULL;
    if (n > 0 && p != NULL) memcpy(s, p, (size_t)n);
    s[n] = '\0';
    return s;
}

/* La poignée est OPAQUE côté TOM (extern type Connexion) : le nom du
 * type C est celui que le backend C11 émet pour un externe. */
#define CONNEXION(c) ((struct impl_connexion *)(c))

/* Ouvre toujours une poignée : un échec d'allocation laisse un état
 * d'erreur lisible plutôt qu'un pointeur nul que TOM ne saurait pas
 * constater sans déréférencer. */
struct tom_opaque_Connexion *chatia_net_ouvrir(const char *url, int64_t url_len, const char *cle,
                                               int64_t cle_len, const char *corps, int64_t corps_len) {
    pthread_once(&g_curl_once, charger_curl);
    struct impl_connexion *c = calloc(1, sizeof *c);
    if (c == NULL) return NULL;
    pthread_mutex_init(&c->verrou, NULL);
    pthread_cond_init(&c->signal, NULL);
    if (g_curl_etat != 1) {
        c->etat = ETAT_ERREUR;
        fixer_erreur(c, "libcurl introuvable sur ce système");
        return (struct tom_opaque_Connexion *)c;
    }
    c->url = duplique(url, url_len);
    c->cle = duplique(cle, cle_len);
    c->corps = duplique(corps, corps_len);
    if (c->url == NULL || c->cle == NULL || c->corps == NULL) {
        c->etat = ETAT_ERREUR;
        fixer_erreur(c, "mémoire insuffisante pour la requête");
        return (struct tom_opaque_Connexion *)c;
    }
    if (pthread_create(&c->fil, NULL, transfert, c) != 0) {
        c->etat = ETAT_ERREUR;
        fixer_erreur(c, "impossible de lancer le fil de transfert");
        return (struct tom_opaque_Connexion *)c;
    }
    c->fil_vivant = 1;
    return (struct tom_opaque_Connexion *)c;
}

/* Rend la prochaine LIGNE complète (sans le « \n », sans le « \r » qui
 * précède), ou "" s'il n'y a pas encore de ligne entière. Quand le
 * transfert est terminé, la dernière ligne peut n'avoir aucune fin de
 * ligne : elle est rendue telle quelle au dernier appel, puis "".
 *
 * Le découpage aux fins de ligne est ce qui rend la lecture sûre : une
 * séquence UTF-8 peut être coupée entre deux paquets réseau, jamais au
 * milieu d'une ligne logique, puisque 0x0A n'apparaît jamais dans une
 * séquence multi-octets. TOM ne décode donc que des lignes entières.
 *
 * Le tampon rendu appartient à la connexion : il est valide jusqu'au
 * prochain appel et libéré par chatia_net_fermer. */
const char *chatia_net_ligne(struct tom_opaque_Connexion *poignee) {
    struct impl_connexion *c = CONNEXION(poignee);
    if (c == NULL) return "";
    pthread_mutex_lock(&c->verrou);
    size_t fin = c->taille; /* longueur de la ligne à rendre */
    int complete = 0;
    /* Les lignes vides (séparateurs SSE « \n\n ») sont consommées sans
     * être rendues : sinon TOM les prendrait pour « rien à lire » et
     * s'arrêterait au milieu d'un flux. */
    while (1) {
        fin = c->taille;
        complete = 0;
        for (size_t i = 0; i < c->taille; i++) {
            if (c->tampon[i] == '\n') {
                fin = i;
                complete = 1;
                break;
            }
        }
        if (!complete) break;
        size_t utile = fin;
        if (utile > 0 && c->tampon[utile - 1] == '\r') utile--;
        if (utile > 0) break;
        memmove(c->tampon, c->tampon + fin + 1, c->taille - (fin + 1));
        c->taille -= fin + 1;
    }
    if (!complete && c->etat == ETAT_EN_COURS) {
        /* Rien de complet pour l'instant : on ne rend rien. Une ligne
         * démesurée est tout de même rendue par tranches pour ne pas
         * faire grossir le tampon sans fin. */
        if (c->taille < 262144) {
            pthread_mutex_unlock(&c->verrou);
            return "";
        }
        fin = c->taille;
    }
    if (fin == 0 && !complete) {
        pthread_mutex_unlock(&c->verrou);
        return "";
    }
    size_t a_rendre = fin;
    if (a_rendre > 0 && c->tampon[a_rendre - 1] == '\r') a_rendre--;
    if (a_rendre + 1 > c->ligne_capacite) {
        size_t neuve = a_rendre + 1;
        char *l = realloc(c->ligne, neuve);
        if (l == NULL) {
            pthread_mutex_unlock(&c->verrou);
            return "";
        }
        c->ligne = l;
        c->ligne_capacite = neuve;
    }
    if (a_rendre > 0) memcpy(c->ligne, c->tampon, a_rendre);
    c->ligne[a_rendre] = '\0';
    size_t consommes = complete ? fin + 1 : fin;
    memmove(c->tampon, c->tampon + consommes, c->taille - consommes);
    c->taille -= consommes;
    pthread_mutex_unlock(&c->verrou);
    return c->ligne;
}

/* Attend des octets, la fin du transfert, ou l'expiration du délai (ms).
 * Rend 1 s'il y a de quoi lire, 0 si le délai a expiré, -1 si c'est fini. */
int64_t chatia_net_attendre(struct tom_opaque_Connexion *poignee, int64_t millisecondes) {
    struct impl_connexion *c = CONNEXION(poignee);
    if (c == NULL) return -1;
    struct timespec echeance;
    clock_gettime(CLOCK_REALTIME, &echeance);
    echeance.tv_sec += (time_t)(millisecondes / 1000);
    echeance.tv_nsec += (long)((millisecondes % 1000) * 1000000L);
    if (echeance.tv_nsec >= 1000000000L) {
        echeance.tv_sec += 1;
        echeance.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&c->verrou);
    while (c->taille == 0 && c->etat == ETAT_EN_COURS && !c->abandon)
        if (pthread_cond_timedwait(&c->signal, &c->verrou, &echeance) != 0) break;
    int64_t r = c->taille > 0 ? 1 : (c->etat == ETAT_EN_COURS && !c->abandon ? 0 : -1);
    pthread_mutex_unlock(&c->verrou);
    return r;
}

int64_t chatia_net_etat(struct tom_opaque_Connexion *poignee) {
    struct impl_connexion *c = CONNEXION(poignee);
    if (c == NULL) return -3;
    pthread_mutex_lock(&c->verrou);
    int e = c->etat;
    pthread_mutex_unlock(&c->verrou);
    return (int64_t)e;
}

int64_t chatia_net_code(struct tom_opaque_Connexion *poignee) {
    struct impl_connexion *c = CONNEXION(poignee);
    if (c == NULL) return 0;
    pthread_mutex_lock(&c->verrou);
    int code = c->code_http;
    pthread_mutex_unlock(&c->verrou);
    return (int64_t)code;
}

const char *chatia_net_erreur(struct tom_opaque_Connexion *poignee) {
    struct impl_connexion *c = CONNEXION(poignee);
    if (c == NULL) return "réseau indisponible (libcurl introuvable)";
    return c->erreur;
}

/* Demande l'arrêt ; le rappel d'écriture rend 0 et libcurl abandonne. */
void chatia_net_arreter(struct tom_opaque_Connexion *poignee) {
    struct impl_connexion *c = CONNEXION(poignee);
    if (c == NULL) return;
    pthread_mutex_lock(&c->verrou);
    c->abandon = 1;
    pthread_cond_broadcast(&c->signal);
    pthread_mutex_unlock(&c->verrou);
}

void chatia_net_fermer(struct tom_opaque_Connexion *poignee) {
    struct impl_connexion *c = CONNEXION(poignee);
    if (c == NULL) return;
    chatia_net_arreter(poignee);
    if (c->fil_vivant) pthread_join(c->fil, NULL);
    pthread_mutex_destroy(&c->verrou);
    pthread_cond_destroy(&c->signal);
    free(c->tampon);
    free(c->ligne);
    free(c->url);
    free(c->cle);
    free(c->corps);
    free(c);
}
