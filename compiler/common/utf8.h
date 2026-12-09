/* TOM — décodage UTF-8 strict (RFC 3629), partagé par le lexer et les sorties. */
#ifndef TOM_UTF8_H
#define TOM_UTF8_H

#include <stddef.h>
#include <stdint.h>

/* Décode un scalaire : rejette surlongueurs, substituts et valeurs
 * > U+10FFFF. Renvoie la longueur (1..4) ou 0 si invalide. avail >= 1. */
int tom_utf8_decode(const unsigned char *s, size_t avail, uint32_t *cp);

#endif
