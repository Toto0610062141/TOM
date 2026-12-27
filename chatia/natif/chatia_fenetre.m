// chatia_fenetre.m — la fenêtre de ChatIA : hôte Cocoa de la liste d'affichage.
//
// TOM ne connaît ni Cocoa ni CoreText. Ce fichier est l'autre moitié du
// rendu : il ouvre une fenêtre, mesure la grille de texte (une police à
// chasse fixe, pour que la géométrie calculée par ZeroKit en colonnes tombe
// exactement), exécute les ordres de peinture que TOM lui envoie, et rend les
// événements clavier/souris sous forme de codes entiers — les mêmes codes que
// affichage/terminal.tom, si bien que main.tom traite les deux écrans avec le
// même code.
//
// Le rendu peut aussi se faire hors écran (chatia_fen_png) : c'est ainsi que
// la peinture se vérifie sans moniteur, et c'est la preuve qu'un autre hôte
// (Win32, GDI) produirait la même image à partir des mêmes ordres.

#import <Cocoa/Cocoa.h>
#include <stdlib.h>
#include <string.h>

// ---- Codes d'événement (miroir de affichage/fenetre.tom) ----
enum {
    EV_RIEN = 0,
    EV_CARACTERE = 1,
    EV_HAUT = 1000, EV_BAS = 1001, EV_GAUCHE = 1002, EV_DROITE = 1003,
    EV_DEBUT = 1004, EV_FIN = 1005, EV_PAGE_HAUT = 1006, EV_PAGE_BAS = 1007,
    EV_ENTREE = 1008, EV_TABULATION = 1009, EV_EFFACER = 1010,
    EV_SUPPRIMER = 1011, EV_ECHAP = 1012, EV_CTRL_C = 1013, EV_CTRL_D = 1014,
    EV_CTRL_L = 1015, EV_CTRL_N = 1016, EV_CTRL_P = 1017, EV_CTRL_U = 1018,
    EV_CTRL_H = 1019,
    EV_REDIMENSION = 2000, EV_CLIC = 2001, EV_MOLETTE = 2002,
    EV_FERMETURE = 2003, EV_QUITTER = 2004
};

// ---- Ordres de peinture (miroir de affichage/ordre.tom) ----
enum { ORDRE_RECTANGLE = 0, ORDRE_TEXTE = 1, ORDRE_CURSEUR = 2 };

typedef struct {
    int genre;
    double x, y, largeur, hauteur;
    int64_t couleur;
    double rayon;
    double taille;
    int style;
    char *texte;
} ordre_t;

static ordre_t *g_ordres = NULL;
static size_t g_ordres_n = 0;
static size_t g_ordres_cap = 0;

// ---- État de la fenêtre ----
static NSWindow *g_fenetre = NULL;
static NSView *g_vue = NULL;
static NSFont *g_police = nil;
static double g_largeur_caractere = 8.0;
static double g_hauteur_ligne = 16.0;
static int64_t g_colonnes = 80;
static int64_t g_lignes = 24;
static int64_t g_evenement = EV_RIEN;
static char g_texte[512] = {0};
static int64_t g_molette = 0;
static int64_t g_clic_x = 0;
static int64_t g_clic_y = 0;
static int g_curseur_visible_phase = 1;

// Styles de rendu (miroir de affichage/rendu.tom)
enum {
    STYLE_GRAS = 1, STYLE_ITALIQUE = 2, STYLE_CODE = 4,
    STYLE_BARRE = 8, STYLE_ACCENT = 16, STYLE_DISCRET = 32
};

static const int64_t COULEUR_AUCUNE = 2147483647;

// ---------- Liste d'affichage ----------

static void liste_vider(void) {
    for (size_t i = 0; i < g_ordres_n; i++) {
        free(g_ordres[i].texte);
        g_ordres[i].texte = NULL;
    }
    g_ordres_n = 0;
}

static ordre_t *liste_ajouter(void) {
    if (g_ordres_n == g_ordres_cap) {
        size_t cap = g_ordres_cap == 0 ? 256 : g_ordres_cap * 2;
        ordre_t *nouveaux = realloc(g_ordres, cap * sizeof(ordre_t));
        if (nouveaux == NULL) return NULL;
        g_ordres = nouveaux;
        g_ordres_cap = cap;
    }
    ordre_t *o = &g_ordres[g_ordres_n++];
    memset(o, 0, sizeof(*o));
    return o;
}

// ---------- Couleurs et polices ----------

static NSColor *couleur_de(int64_t valeur) {
    if (valeur == COULEUR_AUCUNE) return nil;
    double r = ((valeur >> 16) & 0xFF) / 255.0;
    double v = ((valeur >> 8) & 0xFF) / 255.0;
    double b = (valeur & 0xFF) / 255.0;
    return [NSColor colorWithSRGBRed:r green:v blue:b alpha:1.0];
}

// Pour les ors/ambres et les fonds, on veut la même teinte à l'écran qu'en
// PNG : couleur calibrée sRGB dans les deux cas.

static NSFont *police_pour(int style, double taille) {
    double points = 13.0 * (taille <= 0.0 ? 1.0 : taille);
    NSFont *base = [NSFont monospacedSystemFontOfSize:points
                                               weight:NSFontWeightRegular];
    if ((style & STYLE_GRAS) != 0) {
        base = [NSFont monospacedSystemFontOfSize:points weight:NSFontWeightSemibold];
    }
    if ((style & STYLE_ITALIQUE) != 0) {
        NSFontManager *gestion = [NSFontManager sharedFontManager];
        NSFont *italique = [gestion convertFont:base toHaveTrait:NSItalicFontMask];
        if (italique != nil) base = italique;
    }
    return base;
}

static void mesurer_police(void) {
    NSFont *corps = [NSFont monospacedSystemFontOfSize:13.0
                                                weight:NSFontWeightRegular];
    g_police = corps;
    NSDictionary *attributs = @{NSFontAttributeName: corps};
    g_largeur_caractere = [@"0" sizeWithAttributes:attributs].width;
    if (g_largeur_caractere < 1.0) g_largeur_caractere = 7.8;
    g_hauteur_ligne = ceil(corps.ascender - corps.descender + corps.leading);
    if (g_hauteur_ligne < 8.0) g_hauteur_ligne = 16.0;
}

// ---------- Peinture d'une liste d'ordres ----------

// La vue est retournée (y descend, comme les lignes) ; un contexte bitmap,
// lui, a son origine en bas. Cette conversion donne le même dessin dans les
// deux cas : y est le haut de la cellule, en points.
static double ordonnee(double y, double hauteur, NSRect cadre, BOOL retourne) {
    if (retourne) return cadre.size.height - (y + hauteur) * g_hauteur_ligne;
    return y * g_hauteur_ligne;
}

static void peindre_liste(NSRect cadre, BOOL retourne) {
    [[couleur_de(0x0B101D) copy] setFill];
    NSRectFill(cadre);
    for (size_t i = 0; i < g_ordres_n; i++) {
        ordre_t *o = &g_ordres[i];
        if (o->genre == ORDRE_RECTANGLE) {
            NSColor *c = couleur_de(o->couleur);
            if (c == nil) continue;
            NSRect r = NSMakeRect(o->x * g_largeur_caractere,
                                  ordonnee(o->y, o->hauteur, cadre, retourne),
                                  o->largeur * g_largeur_caractere,
                                  o->hauteur * g_hauteur_ligne);
            [c setFill];
            if (o->rayon > 0.0) {
                double rayon = o->rayon * g_hauteur_ligne;
                NSBezierPath *chemin = [NSBezierPath bezierPathWithRoundedRect:r
                                                                      xRadius:rayon
                                                                      yRadius:rayon];
                [chemin fill];
            } else {
                NSRectFill(r);
            }
            continue;
        }
        if (o->genre == ORDRE_CURSEUR) {
            if (!g_curseur_visible_phase) continue;
            NSColor *c = couleur_de(o->couleur);
            if (c == nil) continue;
            NSRect r = NSMakeRect(o->x * g_largeur_caractere,
                                  ordonnee(o->y, o->hauteur, cadre, retourne) + 1.0,
                                  fmax(g_largeur_caractere * 0.15, 1.5),
                                  o->hauteur * g_hauteur_ligne - 2.0);
            [c setFill];
            NSRectFill(r);
            continue;
        }
        if (o->genre != ORDRE_TEXTE || o->texte == NULL) continue;
        NSFont *police = police_pour(o->style, o->taille);
        NSColor *c = couleur_de(o->couleur);
        if (c == nil) c = [NSColor whiteColor];
        NSMutableParagraphStyle *paragraphe = [[NSMutableParagraphStyle alloc] init];
        paragraphe.lineBreakMode = NSLineBreakByClipping;
        NSMutableDictionary *attributs = [@{
            NSFontAttributeName: police,
            NSForegroundColorAttributeName: c,
            NSParagraphStyleAttributeName: paragraphe
        } mutableCopy];
        if ((o->style & STYLE_BARRE) != 0) {
            [attributs setObject:@(NSUnderlineStyleSingle | NSUnderlineStylePatternSolid)
                          forKey:NSUnderlineStyleAttributeName];
        }
        NSString *texte = [NSString stringWithUTF8String:o->texte];
        if (texte == nil) texte = @"?";
        NSPoint point = NSMakePoint(o->x * g_largeur_caractere,
                                    ordonnee(o->y, 1.0, cadre, retourne));
        [texte drawAtPoint:point withAttributes:attributs];
    }
}

// ---------- Vue ----------

@interface VueChatia : NSView
@end

@implementation VueChatia

- (BOOL)isFlipped { return YES; }  // y descend : même sens que les lignes
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)becomeFirstResponder { return YES; }

- (void)drawRect:(NSRect)dirty { peindre_liste(self.bounds, NO); }

- (void)basculerCurseur {
    g_curseur_visible_phase = g_curseur_visible_phase ? 0 : 1;
    [self setNeedsDisplay:YES];
}

// Retrouve le caractère de contrôle éventuel d'un événement.
static int64_t evenement_pour_caractere(unichar c) {
    switch (c) {
        case 3: return EV_CTRL_C;
        case 4: return EV_CTRL_D;
        case 8: return EV_CTRL_H;
        case 12: return EV_CTRL_L;
        case 13: return EV_ENTREE;
        case 14: return EV_CTRL_N;
        case 16: return EV_CTRL_P;
        case 21: return EV_CTRL_U;
        case 127: return EV_EFFACER;
        default: return 0;
    }
}

- (void)keyDown:(NSEvent *)e {
    NSString *frappe = [e charactersIgnoringModifiers];
    NSEventModifierFlags drapeaux = [e modifierFlags];
    if ((drapeaux & NSEventModifierFlagCommand) != 0) {
        NSString *minuscule = [frappe lowercaseString];
        if ([minuscule isEqualToString:@"q"]) { g_evenement = EV_QUITTER; return; }
        if ([minuscule isEqualToString:@"v"]) {
            // Coller : le texte va dans g_texte comme une frappe.
            NSString *colle = [[NSPasteboard generalPasteboard]
                stringForType:NSPasteboardTypeString];
            if (colle != nil) {
                const char *utf8 = [colle UTF8String];
                if (utf8 != NULL) {
                    strncpy(g_texte, utf8, sizeof(g_texte) - 1);
                    g_texte[sizeof(g_texte) - 1] = '\0';
                    g_evenement = EV_CARACTERE;
                }
            }
            return;
        }
        return;
    }
    if ([frappe length] == 0) { g_evenement = EV_CARACTERE; return; }
    unichar c = [frappe characterAtIndex:0];
    if (c == NSUpArrowFunctionKey) { g_evenement = EV_HAUT; return; }
    if (c == NSDownArrowFunctionKey) { g_evenement = EV_BAS; return; }
    if (c == NSLeftArrowFunctionKey) { g_evenement = EV_GAUCHE; return; }
    if (c == NSRightArrowFunctionKey) { g_evenement = EV_DROITE; return; }
    if (c == NSHomeFunctionKey) { g_evenement = EV_DEBUT; return; }
    if (c == NSEndFunctionKey) { g_evenement = EV_FIN; return; }
    if (c == NSPageUpFunctionKey) { g_evenement = EV_PAGE_HAUT; return; }
    if (c == NSPageDownFunctionKey) { g_evenement = EV_PAGE_BAS; return; }
    if (c == NSTabCharacter) { g_evenement = EV_TABULATION; return; }
    if (c == 27) { g_evenement = EV_ECHAP; return; }
    if (c == NSDeleteFunctionKey) { g_evenement = EV_SUPPRIMER; return; }
    int64_t special = evenement_pour_caractere(c);
    if (special != 0) { g_evenement = special; return; }
    const char *utf8 = [frappe UTF8String];
    if (utf8 != NULL) {
        strncpy(g_texte, utf8, sizeof(g_texte) - 1);
        g_texte[sizeof(g_texte) - 1] = '\0';
    }
    g_evenement = EV_CARACTERE;
}

- (void)scrollWheel:(NSEvent *)e {
    double dy = [e scrollingDeltaY];
    int64_t lignes = (int64_t)(dy / 12.0);
    if (lignes == 0) lignes = dy > 0 ? 1 : (dy < 0 ? -1 : 0);
    g_molette = lignes;
    if (lignes != 0) g_evenement = EV_MOLETTE;
}

- (void)mouseDown:(NSEvent *)e {
    NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];
    g_clic_x = (int64_t)(p.x / g_largeur_caractere);
    g_clic_y = (int64_t)(p.y / g_hauteur_ligne);
    g_evenement = EV_CLIC;
}

@end

@interface DelegateChatia : NSObject <NSWindowDelegate>
@end

@implementation DelegateChatia

- (BOOL)windowShouldClose:(NSWindow *)fenetre {
    g_evenement = EV_FERMETURE;
    return NO;  // TOM décide : il enregistre puis ferme.
}

- (void)windowDidResize:(NSNotification *)note {
    NSSize taille = ((NSWindow *)note.object).contentView.bounds.size;
    g_colonnes = (int64_t)floor(taille.width / g_largeur_caractere);
    g_lignes = (int64_t)floor(taille.height / g_hauteur_ligne);
    if (g_colonnes < 20) g_colonnes = 20;
    if (g_lignes < 8) g_lignes = 8;
    g_evenement = EV_REDIMENSION;
}

@end

static DelegateChatia *g_delegate = nil;

// ---------- API appelée depuis TOM ----------

int64_t chatia_fen_ouvrir(const char *titre_ptr, int64_t titre_len,
                          int64_t colonnes, int64_t lignes) {
    @autoreleasepool {
        mesurer_police();
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        g_delegate = [[DelegateChatia alloc] init];

        double largeur = (double)colonnes * g_largeur_caractere;
        double hauteur = (double)lignes * g_hauteur_ligne;
        NSRect cadre = NSMakeRect(0, 0, largeur, hauteur);
        NSWindowStyleMask style = NSWindowStyleMaskTitled
                                | NSWindowStyleMaskClosable
                                | NSWindowStyleMaskMiniaturizable
                                | NSWindowStyleMaskResizable;
        g_fenetre = [[NSWindow alloc] initWithContentRect:cadre
                                                styleMask:style
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
        NSString *titre = [[NSString alloc] initWithBytes:titre_ptr
                                                   length:(NSUInteger)titre_len
                                                 encoding:NSUTF8StringEncoding];
        [g_fenetre setTitle:titre == nil ? @"ChatIA" : titre];
        [g_fenetre setMinSize:NSMakeSize(30 * g_largeur_caractere,
                                         10 * g_hauteur_ligne)];
        g_vue = [[VueChatia alloc] initWithFrame:cadre];
        [g_fenetre setContentView:g_vue];
        [g_fenetre setDelegate:g_delegate];
        [g_fenetre makeFirstResponder:g_vue];
        [g_fenetre center];
        [g_fenetre makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        [NSApp finishLaunching];

        NSTimer *minuteur = [NSTimer scheduledTimerWithTimeInterval:0.53
                                                            target:g_vue
                                                          selector:@selector(basculerCurseur)
                                                          userInfo:nil
                                                           repeats:YES];
        (void)minuteur;

        g_colonnes = colonnes;
        g_lignes = lignes;
    }
    return 1;
}

int64_t chatia_fen_colonnes(void) { return g_colonnes; }
int64_t chatia_fen_lignes(void) { return g_lignes; }

int64_t chatia_fen_sonder(void) {
    @autoreleasepool {
        g_evenement = EV_RIEN;
        NSDate *jusqu = [NSDate dateWithTimeIntervalSinceNow:0.10];
        NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny
                                        untilDate:jusqu
                                           inMode:NSDefaultRunLoopMode
                                          dequeue:YES];
        if (e != nil) [NSApp sendEvent:e];
        return g_evenement;
    }
}

// Fabrique un événement clavier et le fait passer par le même chemin qu'une
// vraie frappe (keyDown:). Sert à contrôler les correspondances de touches
// sans pilote graphique.
int64_t chatia_fen_simuler(int64_t point, int64_t drapeaux) {
    @autoreleasepool {
        if (g_vue == nil) return -1;
        unichar unite = (unichar)point;
        NSString *caracteres = [NSString stringWithCharacters:&unite length:1];
        NSEvent *e = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                      location:NSZeroPoint
                                 modifierFlags:(NSEventModifierFlags)drapeaux
                                     timestamp:0
                                  windowNumber:g_fenetre.windowNumber
                                       context:nil
                                    characters:caracteres
                   charactersIgnoringModifiers:caracteres
                                     isARepeat:NO
                                       keyCode:0];
        g_evenement = EV_RIEN;
        [g_vue keyDown:e];
        return g_evenement;
    }
}

const char *chatia_fen_texte(void) { return g_texte; }
int64_t chatia_fen_molette(void) { return g_molette; }
int64_t chatia_fen_clic_x(void) { return g_clic_x; }
int64_t chatia_fen_clic_y(void) { return g_clic_y; }

void chatia_fen_debut(void) { liste_vider(); }

void chatia_fen_rectangle(double x, double y, double largeur, double hauteur,
                          double rayon, int64_t couleur) {
    ordre_t *o = liste_ajouter();
    if (o == NULL) return;
    o->genre = ORDRE_RECTANGLE;
    o->x = x;
    o->y = y;
    o->largeur = largeur;
    o->hauteur = hauteur;
    o->rayon = rayon;
    o->couleur = couleur;
}

void chatia_fen_peindre_texte(double x, double y, double taille, int64_t style,
                              int64_t couleur, const char *texte, int64_t longueur) {
    ordre_t *o = liste_ajouter();
    if (o == NULL) return;
    o->genre = ORDRE_TEXTE;
    o->x = x;
    o->y = y;
    o->taille = taille;
    o->style = (int)style;
    o->couleur = couleur;
    o->texte = malloc((size_t)longueur + 1);
    if (o->texte == NULL) return;
    if (longueur > 0) memcpy(o->texte, texte, (size_t)longueur);
    o->texte[longueur] = '\0';
}

void chatia_fen_curseur(double x, double y, double hauteur, int64_t couleur) {
    ordre_t *o = liste_ajouter();
    if (o == NULL) return;
    o->genre = ORDRE_CURSEUR;
    o->x = x;
    o->y = y;
    o->hauteur = hauteur;
    o->couleur = couleur;
}

void chatia_fen_fin(void) {
    if (g_vue != nil) {
        [g_vue setNeedsDisplay:YES];
        [g_vue display];
    }
}

void chatia_fen_fermer(void) {
    if (g_fenetre != nil) {
        [g_fenetre orderOut:nil];
        g_fenetre = nil;
    }
    g_vue = nil;
    liste_vider();
}

// Capture de la vraie fenêtre : la vue se dessine elle-même dans un bitmap,
// ce qui prouve le chemin d'affichage réel (vue retournée, échelle Retina)
// sans dépendre d'une permission de capture d'écran.
int64_t chatia_fen_capture(const char *chemin, int64_t longueur) {
    @autoreleasepool {
        if (g_vue == nil) return 0;
        NSRect cadre = g_vue.bounds;
        NSBitmapImageRep *image = [g_vue bitmapImageRepForCachingDisplayInRect:cadre];
        if (image == nil) return 0;
        [g_vue cacheDisplayInRect:cadre toBitmapImageRep:image];
        NSData *donnees = [image representationUsingType:NSBitmapImageFileTypePNG
                                              properties:@{}];
        if (donnees == nil) return 0;
        NSString *chemin_ns = [[NSString alloc] initWithBytes:chemin
                                                       length:(NSUInteger)longueur
                                                     encoding:NSUTF8StringEncoding];
        if (chemin_ns == nil) return 0;
        return [donnees writeToFile:chemin_ns atomically:YES] ? 1 : 0;
    }
}

// Rendu hors écran : la même liste d'ordres, dans une image PNG. Sert aux
// vérifications (et prouve que la peinture ne dépend pas de l'affichage).
int64_t chatia_fen_png(const char *chemin, int64_t longueur,
                       int64_t colonnes, int64_t lignes, int64_t echelle) {
    @autoreleasepool {
        mesurer_police();
        if (colonnes < 1) colonnes = 80;
        if (lignes < 1) lignes = 24;
        if (echelle < 1) echelle = 2;
        int64_t largeur_pt = (int64_t)ceil((double)colonnes * g_largeur_caractere);
        int64_t hauteur_pt = (int64_t)ceil((double)lignes * g_hauteur_ligne);
        NSBitmapImageRep *image = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL
                          pixelsWide:largeur_pt * echelle
                          pixelsHigh:hauteur_pt * echelle
                       bitsPerSample:8
                     samplesPerPixel:4
                            hasAlpha:YES
                            isPlanar:NO
                      colorSpaceName:NSDeviceRGBColorSpace
                         bytesPerRow:0
                        bitsPerPixel:0];
        if (image == nil) return 0;
        image.size = NSMakeSize((CGFloat)largeur_pt, (CGFloat)hauteur_pt);
        NSGraphicsContext *contexte = [NSGraphicsContext
            graphicsContextWithBitmapImageRep:image];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:contexte];
        peindre_liste(NSMakeRect(0, 0, (CGFloat)largeur_pt, (CGFloat)hauteur_pt), YES);
        [NSGraphicsContext restoreGraphicsState];
        NSData *donnees = [image representationUsingType:NSBitmapImageFileTypePNG
                                              properties:@{}];
        if (donnees == nil) return 0;
        NSData *chemin_data = [NSData dataWithBytes:chemin length:(NSUInteger)longueur];
        NSString *chemin_ns = [[NSString alloc] initWithData:chemin_data
                                                    encoding:NSUTF8StringEncoding];
        if (chemin_ns == nil) return 0;
        return [donnees writeToFile:chemin_ns atomically:YES] ? 1 : 0;
    }
}
