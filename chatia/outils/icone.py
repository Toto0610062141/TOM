#!/usr/bin/env python3
# icone.py — dessine l'icône de ChatIA en PNG 1024×1024, sans bibliothèque.
#
#   python3 outils/icone.py chemin/icone.png
#
# Un carré arrondi bleu nuit, une bulle de conversation ambre, trois points
# sombres. Les bords sont lissés par distance signée, donc le résultat ne
# dépend ni de Pillow ni d'un rendu de police : une seule dépendance, zlib.
import struct
import sys
import zlib

TAILLE = 1024
HAUT = (34, 47, 79)
BAS = (11, 16, 29)
BULLE = (229, 161, 58)
POINT = (13, 18, 32)


def arrondi(u, v, gx, gy, demi_l, demi_h, r):
    """Distance signée à un carré arrondi, en pixels (0 sur le bord)."""
    dx = abs(u - gx) - (demi_l - r)
    dy = abs(v - gy) - (demi_h - r)
    dx = max(dx, 0.0)
    dy = max(dy, 0.0)
    return ((dx * dx + dy * dy) ** 0.5 - r) * TAILLE


def couverture(d):
    """Couverture d'un pixel traversé par un bord (lissage)."""
    if d >= 0.5:
        return 0.0
    if d <= -0.5:
        return 1.0
    return 0.5 - d


def melange(fond, dessus, a):
    if a <= 0.0:
        return fond
    if a >= 1.0:
        return dessus
    return (int(fond[0] + (dessus[0] - fond[0]) * a),
            int(fond[1] + (dessus[1] - fond[1]) * a),
            int(fond[2] + (dessus[2] - fond[2]) * a))


def dans_queue(px, py):
    """Queue de la bulle : le triangle qui pointe vers le bas à gauche."""
    def cote(a, b):
        return (px - a[0]) * (b[1] - a[1]) - (b[0] - a[0]) * (py - a[1])

    d1 = cote((0.295, 0.58), (0.345, 0.775))
    d2 = cote((0.345, 0.775), (0.475, 0.58))
    d3 = cote((0.475, 0.58), (0.295, 0.58))
    negatif = d1 < 0 or d2 < 0 or d3 < 0
    positif = d1 > 0 or d2 > 0 or d3 > 0
    return not (negatif and positif)


def dessiner():
    brut = bytearray()
    for y in range(TAILLE):
        brut += b'\x00'  # filtre PNG « aucun »
        v = (y + 0.5) / TAILLE
        for x in range(TAILLE):
            u = (x + 0.5) / TAILLE
            a_fond = couverture(arrondi(u, v, 0.5, 0.5, 0.5, 0.5, 0.225))
            if a_fond <= 0.0:
                brut += b'\x00\x00\x00\x00'
                continue
            couleur = (int(HAUT[0] + (BAS[0] - HAUT[0]) * v),
                       int(HAUT[1] + (BAS[1] - HAUT[1]) * v),
                       int(HAUT[2] + (BAS[2] - HAUT[2]) * v))
            a_bulle = couverture(arrondi(u, v, 0.5, 0.42, 0.32, 0.22, 0.12))
            if a_bulle < 1.0 and 0.28 <= u <= 0.49 and 0.56 <= v <= 0.79:
                # Quatre échantillons par pixel, seulement dans la queue.
                dedans = 0
                for su in (-0.25, 0.25):
                    for sv in (-0.25, 0.25):
                        if dans_queue(u + su / TAILLE, v + sv / TAILLE):
                            dedans += 1
                a_bulle = max(a_bulle, dedans / 4.0)
            couleur = melange(couleur, BULLE, a_bulle)
            a_point = 0.0
            for cx in (0.36, 0.5, 0.64):
                dx = u - cx
                dy = v - 0.42
                d = ((dx * dx + dy * dy) ** 0.5 - 0.05) * TAILLE
                a_point = max(a_point, couverture(d))
            couleur = melange(couleur, POINT, a_point)
            brut += bytes((couleur[0], couleur[1], couleur[2],
                           int(round(255 * a_fond))))
    return bytes(brut)


def bloc(nom, donnees):
    charge = nom + donnees
    return (struct.pack('>I', len(donnees)) + charge
            + struct.pack('>I', zlib.crc32(charge) & 0xffffffff))


def main() -> int:
    if len(sys.argv) != 2:
        print("usage : icone.py <fichier.png>", file=sys.stderr)
        return 2
    brut = dessiner()
    entete = struct.pack('>IIBBBBB', TAILLE, TAILLE, 8, 6, 0, 0, 0)
    png = (b'\x89PNG\r\n\x1a\n' + bloc(b'IHDR', entete)
           + bloc(b'IDAT', zlib.compress(brut, 9)) + bloc(b'IEND', b''))
    with open(sys.argv[1], 'wb') as sortie:
        sortie.write(png)
    return 0


if __name__ == "__main__":
    sys.exit(main())
