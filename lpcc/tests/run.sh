#!/bin/sh
# Compiles every lpcc/tests/*.c with LPCC (run by build/sprint) and with the system gcc, and compares what the two programs print.
cd "$(dirname "$0")/../.."
SP=${SPRINT:-build/sprint}
# LPCC's own library knows only the "C" locale and UTC (lpcc/README.md, known gaps): gcc's programs must run under the same
export LC_ALL=C TZ=UTC0
T=${TMPDIR:-/tmp}/lpcc-test.$$
mkdir -p "$T"
pass=0; fail=0
# LPCC_NATIVE=build/lpcc tests the command line binary, otherwise the Sprint module runs (lpcc/tools/lpcc.sp)
lpcc_run() { if [ -n "$LPCC_NATIVE" ]; then "$LPCC_NATIVE" "$@"; else "$SP" run --allow-read=. --allow-read="$T" --allow-write="$T" lpcc/tools/lpcc.sp "$@"; fi; }
for f in lpcc/tests/*.c; do
    b=$(basename "$f" .c)
    if ! lpcc_run "$f" -o "$T/$b.lp" 2> "$T/$b.err"; then
        echo "FAIL $b: compile: $(head -c 300 "$T/$b.err")"; fail=$((fail+1)); continue
    fi
    chmod +x "$T/$b.lp"
    "$T/$b.lp" > "$T/$b.out.lp" 2>&1; rc1=$?
    if command -v gcc >/dev/null 2>&1; then
        gcc -w -std=gnu11 -o "$T/$b.gcc" "$f" -lm 2>/dev/null && "$T/$b.gcc" > "$T/$b.out.gcc" 2>&1; rc2=$?
        if [ "$rc1" = "$rc2" ] && cmp -s "$T/$b.out.lp" "$T/$b.out.gcc"; then pass=$((pass+1)); else echo "FAIL $b (rc $rc1 vs $rc2)"; diff "$T/$b.out.lp" "$T/$b.out.gcc" | head -5; fail=$((fail+1)); fi
    else
        pass=$((pass+1))
    fi
    # the same program as a relocatable object, linked by gcc against the system libc (skipped for programs marked LPCC_NOOBJ: they need LPCC's own library)
    if grep -q LPCC_NOOBJ "$f"; then :
    elif command -v gcc >/dev/null 2>&1; then
        if lpcc_run "$f" -c -o "$T/$b.o" 2> "$T/$b.err" && gcc -o "$T/$b.ol" "$T/$b.o" -lm 2>> "$T/$b.err"; then
            "$T/$b.ol" > "$T/$b.out.ol" 2>&1; rc3=$?
            if [ "$rc3" = "$rc2" ] && cmp -s "$T/$b.out.ol" "$T/$b.out.gcc"; then pass=$((pass+1)); else echo "FAIL $b as object (rc $rc3 vs $rc2)"; diff "$T/$b.out.ol" "$T/$b.out.gcc" | head -5; fail=$((fail+1)); fi
        else
            echo "FAIL $b as object: $(head -c 300 "$T/$b.err")"; fail=$((fail+1))
        fi
    fi
done
# inline assembly (Intel syntax, so gcc cannot be the reference): compare with the stored expected output
for f in lpcc/tests/asm/*.c; do
    b=$(basename "$f" .c)
    if lpcc_run "$f" -o "$T/$b.lp" 2> "$T/$b.err" && chmod +x "$T/$b.lp" && "$T/$b.lp" 2>&1 | cmp -s - "lpcc/tests/asm/$b.expect"; then pass=$((pass+1)); else echo "FAIL asm/$b: $(head -c 300 "$T/$b.err")"; fail=$((fail+1)); fi
done
# #embed and lpcc --embed: a binary file as a C array, both ways must give the same bytes
if [ -n "$LPCC_NATIVE" ]; then if "$LPCC_NATIVE" --embed lpcc/tests/embed/pic.bin -o "$T/pic_gen.h" 2> "$T/embed.err" && lpcc_run lpcc/tests/embed/embed.c -I"$T" -Ilpcc/tests/embed -o "$T/embed.lp" 2>> "$T/embed.err" && chmod +x "$T/embed.lp" && "$T/embed.lp" 2>&1 | cmp -s - lpcc/tests/embed/embed.expect; then pass=$((pass+1)); else echo "FAIL embed: $(head -c 300 "$T/embed.err")"; fail=$((fail+1)); fi; fi
# auto-vectorisation (-mavx2): same output as gcc, only if the CPU has AVX2
if grep -q avx2 /proc/cpuinfo 2>/dev/null && command -v gcc >/dev/null 2>&1; then
    gcc -w -std=gnu11 -o "$T/vec.gcc" lpcc/tests/vec/vec_loops.c && "$T/vec.gcc" > "$T/vec.out.gcc"
    if lpcc_run lpcc/tests/vec/vec_loops.c -mavx2 -o "$T/vec.lp" 2> "$T/vec.err" && chmod +x "$T/vec.lp" && "$T/vec.lp" 2>&1 | cmp -s - "$T/vec.out.gcc"; then pass=$((pass+1)); else echo "FAIL vectorised loops: $(head -c 300 "$T/vec.err")"; fail=$((fail+1)); fi
fi
# <immintrin.h>: same output as gcc, only if the CPU has what the intrinsics need
if grep -qw aes /proc/cpuinfo 2>/dev/null && grep -qw pclmulqdq /proc/cpuinfo && grep -qw sha_ni /proc/cpuinfo && grep -qw avx2 /proc/cpuinfo && grep -qw fma /proc/cpuinfo && command -v gcc >/dev/null 2>&1; then
    gcc -w -maes -mpclmul -msha -msse4.2 -mavx2 -mfma -o "$T/in.gcc" lpcc/tests/intrin/t_intrin.c && "$T/in.gcc" > "$T/in.out.gcc"
    if lpcc_run lpcc/tests/intrin/t_intrin.c -o "$T/in.lp" 2> "$T/in.err" && chmod +x "$T/in.lp" && "$T/in.lp" 2>&1 | cmp -s - "$T/in.out.gcc"; then pass=$((pass+1)); else echo "FAIL intrinsics: $(head -c 300 "$T/in.err")"; fail=$((fail+1)); fi
fi
# the sanitizer: every case must stop with its message (and the same program without -fsanitize must run)
for kind in "int x = 2147483647; x += k;|signed integer overflow" "int z = k - 1; k = 10 / z;|division by zero" "int s = 31 + k; k = 1 << s;|shift exponent out of range" "int *p = 0; k = *p;|null pointer dereference" "int a[4]; a[k + 3] = 5;|array index out of bounds"; do
    body=${kind%%|*}; want=${kind##*|}
    printf 'int main(int argc, char **argv) { int k = argc; %s return 0; }\n' "$body" > "$T/san.c"
    if lpcc_run "$T/san.c" -fsanitize=undefined -o "$T/san.lp" 2> "$T/san.err" && chmod +x "$T/san.lp" && ! "$T/san.lp" > /dev/null 2> "$T/san.out" && grep -q "$want" "$T/san.out"; then pass=$((pass+1)); else echo "FAIL sanitizer: $want"; fail=$((fail+1)); fi
done
# lpcc.run (the Sprint module only): compile and run in one step, with and without --allow-asm
if [ -z "$LPCC_NATIVE" ]; then
    out=$("$SP" run --allow-asm lpcc/tests/run_mod.sp 2>&1)
    if [ "$out" = "42 7 ok" ]; then pass=$((pass+1)); else echo "FAIL lpcc.run: $out"; fail=$((fail+1)); fi
    if "$SP" run lpcc/tests/run_mod.sp 2>&1 | grep -q "needs --allow-asm"; then pass=$((pass+1)); else echo "FAIL lpcc.run without --allow-asm was not refused"; fail=$((fail+1)); fi
    out=$("$SP" run --allow-asm lpcc/tests/live_mod.sp 2>&1 | tr '\n' '|')
    if [ "$out" = "v1 tick 1|v1 tick 2|v1 tick 3|kept v1 running after a compile error: true|v2 tick 103|running: true|stopped|" ]; then pass=$((pass+1)); else echo "FAIL hot reload: $out"; fail=$((fail+1)); fi
fi
rm -rf "$T"
echo "lpcc: $pass passed, $fail failed"
[ "$fail" = 0 ]
