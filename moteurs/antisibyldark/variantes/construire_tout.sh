#!/bin/bash
# Construit les 5 variantes en natif statique (Git Bash Windows).
# Chaque variante produit son propre exécutable autonome.
set -e
BASE="$(cd "$(dirname "$0")" && pwd)"
for v in capital bulwark falcon position predator; do
    cd "$BASE/$v"
    TOM_CC='gcc -O3 -static' tomc build main.tom -o "antisibyl-$v.exe" --link bitops.c
    echo "OK antisibyl-$v.exe"
done
