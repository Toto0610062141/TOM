#!/bin/bash
# Vérifications statiques de tous les modules du moteur.
cd /mnt/c/Users/drazi/tomc-perf/moteurs/antisibyldark || exit 1
TOMC=/mnt/c/Users/drazi/tomc-perf/build/tomc
code=0
for f in tables planche reseau voir exploration livre main; do
    out=$("$TOMC" check "$f.tom" 2>&1)
    if [ $? -eq 0 ] && [ -z "$out" ]; then
        echo "== $f : OK"
    else
        echo "== $f :"
        echo "$out" | tail -4
        code=1
    fi
done
exit $code
