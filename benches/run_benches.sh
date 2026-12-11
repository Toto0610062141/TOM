#!/bin/sh
# Usage: sh run_benches.sh [c11|llvm|all]  — médiane de 5 runs par bench.
# Machine : voir RESULTATS.md. Commande exacte par bench :
#   tomc build <bench>.tom --backend <b> -o <bin> ; temps = time.monotonic, 5 runs, médiane.
set -u
TOMC=${TOMC:-../build/tomc}
BACKENDS=${1:-all}
[ "$BACKENDS" = all ] && BACKENDS="c11 llvm"
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
for b in a_push b_cow c1_concat_court c2_concat_long d_struct e_appels f_zeta g_dense detach_repro; do
  for be in $BACKENDS; do
    if "$TOMC" build "$b.tom" --backend "$be" -o "$TMP/$b-$be" 2>"$TMP/err"; then
      python3 - "$TMP/$b-$be" "$b" "$be" <<'PY'
import subprocess, statistics, sys, time
bin_, name, be = sys.argv[1], sys.argv[2], sys.argv[3]
ts=[]
for _ in range(5):
    t=time.monotonic(); subprocess.run([bin_], stdout=subprocess.DEVNULL, check=True); ts.append(time.monotonic()-t)
print(f"{name} {be} median={statistics.median(ts):.4f}s runs={[round(x,4) for x in ts]}")
PY
    else echo "$b $be BUILD_FAIL $(head -1 $TMP/err)"; fi
  done
done
