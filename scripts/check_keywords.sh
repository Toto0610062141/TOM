#!/bin/sh
# Vérifie que la table de compiler/lexer/lexer.c reproduit spec/keywords.txt.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
spec=$(grep -v '^#' "$ROOT/spec/keywords.txt" | awk 'NF==2 {print $1, $2}' | sort)
code=$(grep -o '{"[A-Za-z]*", TOM_TK_[A-Z_]*}' "$ROOT/compiler/lexer/lexer.c" \
      | sed 's/{"\([A-Za-z]*\)", TOM_TK_\([A-Z_]*\)}/\1 \2/' \
      | awk '{print $1, ($2=="RESERVED" ? "reserved" : "active")}' | sort)
if [ "$spec" = "$code" ]; then
    echo "mots-clés : synchronisés ($(printf '%s\n' "$spec" | wc -l | tr -d ' ') entrées)"
else
    echo "mots-clés : DÉSYNCHRONISÉS"; printf '%s\n' "$spec" > /tmp/kw_spec; printf '%s\n' "$code" > /tmp/kw_code
    diff /tmp/kw_spec /tmp/kw_code; exit 1
fi
