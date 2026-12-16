#!/bin/sh
# Compiles every lpcc/tests/*.c with LPCC (run by build/sprint) and with the system gcc, and compares what the two programs print.
cd "$(dirname "$0")/../.."
SP=${SPRINT:-build/sprint}
T=${TMPDIR:-/tmp}/lpcc-test.$$
mkdir -p "$T"
pass=0; fail=0
# LPCC_NATIVE=build/lpcc tests the native compiler, otherwise the Sprint version runs
lpcc_run() { if [ -n "$LPCC_NATIVE" ]; then "$LPCC_NATIVE" "$@"; else "$SP" run --allow-read=. --allow-write="$T" lpcc/tools/lpcc.sp "$@"; fi; }
for f in lpcc/tests/*.c; do
    b=$(basename "$f" .c)
    if ! lpcc_run "$f" -o "$T/$b.lp" 2> "$T/$b.err"; then
        echo "FAIL $b: compile: $(head -c 300 "$T/$b.err")"; fail=$((fail+1)); continue
    fi
    chmod +x "$T/$b.lp"
    "$T/$b.lp" > "$T/$b.out.lp" 2>&1; rc1=$?
    if command -v gcc >/dev/null 2>&1; then
        gcc -w -std=gnu99 -o "$T/$b.gcc" "$f" 2>/dev/null && "$T/$b.gcc" > "$T/$b.out.gcc" 2>&1; rc2=$?
        if [ "$rc1" = "$rc2" ] && cmp -s "$T/$b.out.lp" "$T/$b.out.gcc"; then pass=$((pass+1)); else echo "FAIL $b (rc $rc1 vs $rc2)"; diff "$T/$b.out.lp" "$T/$b.out.gcc" | head -5; fail=$((fail+1)); fi
    else
        pass=$((pass+1))
    fi
    # the same program as a relocatable object, linked by gcc against the system libc
    if command -v gcc >/dev/null 2>&1; then
        if lpcc_run "$f" -c -o "$T/$b.o" 2> "$T/$b.err" && gcc -o "$T/$b.ol" "$T/$b.o" 2>> "$T/$b.err"; then
            "$T/$b.ol" > "$T/$b.out.ol" 2>&1; rc3=$?
            if [ "$rc3" = "$rc2" ] && cmp -s "$T/$b.out.ol" "$T/$b.out.gcc"; then pass=$((pass+1)); else echo "FAIL $b as object (rc $rc3 vs $rc2)"; diff "$T/$b.out.ol" "$T/$b.out.gcc" | head -5; fail=$((fail+1)); fi
        else
            echo "FAIL $b as object: $(head -c 300 "$T/$b.err")"; fail=$((fail+1))
        fi
    fi
done
# inline assembly (Intel syntax, so gcc cannot be the reference): compare with the stored expected output
for f in lpcc/tests/asm/*.c; do
    [ -n "$LPCC_NATIVE" ] && continue
    b=$(basename "$f" .c)
    if "$SP" run --allow-read=. --allow-write="$T" lpcc/tools/lpcc_asm.sp "$f" -o "$T/$b.lp" 2> "$T/$b.err" && chmod +x "$T/$b.lp" && "$T/$b.lp" 2>&1 | cmp -s - "lpcc/tests/asm/$b.expect"; then pass=$((pass+1)); else echo "FAIL asm/$b: $(head -c 300 "$T/$b.err")"; fail=$((fail+1)); fi
done
rm -rf "$T"
echo "lpcc: $pass passed, $fail failed"
[ "$fail" = 0 ]
