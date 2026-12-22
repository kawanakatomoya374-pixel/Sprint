#!/bin/sh
# -hosted: the system's headers, compiled by LPCC and linked by gcc against glibc; the output must match gcc's build
cd "$(dirname "$0")/../.."
L=${LPCC_NATIVE:-build/lpcc}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
for f in lpcc/tests/hosted/*.c; do
    b=$(basename "$f" .c)
    "$L" -hosted -c "$f" -o "$T/$b.o" && gcc "$T/$b.o" -o "$T/$b.lp" -pthread -lm || { echo "hosted FAIL $b (build)"; exit 1; }
    gcc -w "$f" -o "$T/$b.gcc" -pthread -lm || exit 1
    "$T/$b.lp" > "$T/$b.out"; "$T/$b.gcc" > "$T/$b.ref"
    cmp -s "$T/$b.out" "$T/$b.ref" || { echo "hosted FAIL $b (output)"; exit 1; }
    echo "hosted: $b ok"
done
