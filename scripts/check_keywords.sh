#!/bin/sh
# Vérifie que la table de compiler/lexer/lexer.c reproduit spec/keywords.txt.
# Statuts : reserved <-> TOM_TK_RESERVED, active / parsed-only <-> KW_* ;
# les mots parsed-only sont des KW_* comme les actifs, la distinction est
# sémantique (rejet par une passe ultérieure) et figure dans la liste
# PARSED_ONLY ci-dessous (DR-12). En 0.3, aucun mot n'est parsed-only :
# for est accepté sur les tableaux (DR-06), enum/struct sont actifs (DR-02).
PARSED_ONLY=""
ROOT=$(cd "$(dirname "$0")/.." && pwd)
spec=$(grep -v '^#' "$ROOT/spec/keywords.txt" | awk 'NF==2 {print $1, $2}' | sort)
code=$(grep -o '{"[A-Za-z]*", TOM_TK_[A-Z_]*}' "$ROOT/compiler/lexer/lexer.c" \
      | sed 's/{"\([A-Za-z]*\)", TOM_TK_\([A-Z_]*\)}/\1 \2/' \
      | awk -v parsed_only="$PARSED_ONLY" '{
            statut = ($2 == "RESERVED" ? "reserved" : "active")
            if (index(" " parsed_only " ", " " $1 " ")) statut = "parsed-only"
            print $1, statut
        }' | sort)
if [ "$spec" = "$code" ]; then
    echo "mots-clés : synchronisés ($(printf '%s\n' "$spec" | wc -l | tr -d ' ') entrées)"
else
    echo "mots-clés : DÉSYNCHRONISÉS"; printf '%s\n' "$spec" > /tmp/kw_spec; printf '%s\n' "$code" > /tmp/kw_code
    diff /tmp/kw_spec /tmp/kw_code; exit 1
fi
