/* TOM — SHA-256 pur C11 (FIPS 180-4), sans dépendance externe.
 * Utilisé pour le manifeste de build (« tomc build --manifest », DR-10) :
 * empreintes du source TOM, du C généré et du binaire produit. */
#ifndef TOM_SHA256_H
#define TOM_SHA256_H

#include <stddef.h>

/* Calcule l'empreinte SHA-256 de data[0..len) et l'écrit en hexadécimal
 * minuscule dans out_hex (64 caractères + '\0'). out_hex doit faire
 * au moins 65 octets. data peut être NULL si len == 0. */
void tom_sha256(const unsigned char *data, size_t len, char out_hex[65]);

#endif
