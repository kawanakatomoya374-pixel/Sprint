#!/bin/sh
# On the device (Termux / aarch64 Linux): builds the interpreter with a few compiler-flag variants and times a fixed set of benchmarks with
# the JIT on and off, so the best A64OPT for the phone can be chosen. Each build takes a few minutes. Outputs are compared with the baseline.
# usage: sh tools/arm64/device-flags.sh [REPEAT]        (in the repository root)
N=${1:-3}
case $N in ""|*[!0-9]*) echo "REPEAT must be a number (got: $N)"; exit 2;; esac
CC=${CC:-clang}
BENCH="fib nbody mandel matmul sieve queens richards sha256 json strcat sort tbl hashint bintrees oop_alloc counters coro"
now() { date +%s%N; }
best() { b=999999999; i=0; while [ $i -lt "$N" ]; do s=$(now); timeout 300 "$@" >/dev/null 2>&1; e=$(now); t=$(( (e - s) / 1000000 )); [ $t -lt $b ] && b=$t; i=$((i + 1)); done; echo $b; }
for v in "O2:-O2" "O3:-O3" "O2lto:-O2 -flto" "O3native:-O3 -mcpu=native" "O3ltonative:-O3 -flto -mcpu=native"; do
    name=${v%%:*}; opt=${v#*:}
    echo "=== $name ($opt)"
    make arm64-native CC="$CC" HOSTCC="$CC" BUILD=build-flags-$name A64OPT="$opt" -j"$(nproc)" >/dev/null 2>&1 || { echo "build failed"; continue; }
    S=$PWD/build-flags-$name/sprint-a64-native
    printf '%-10s %8s %8s  %s\n' bench jit_ms nojit_ms check
    for b in $BENCH; do
        f=tools/bench/$b.sp; [ -f "$f" ] || continue
        o1=$(timeout 300 "$S" run "$f" 2>/dev/null | md5sum | cut -d' ' -f1); o2=$(timeout 300 "$S" run --no-jit "$f" 2>/dev/null | md5sum | cut -d' ' -f1)
        ok=ok; [ "$o1" = "$o2" ] || ok=MISMATCH
        printf '%-10s %8d %8d  %s\n' "$b" "$(best "$S" run "$f")" "$(best "$S" run --no-jit "$f")" "$ok"
    done
done
