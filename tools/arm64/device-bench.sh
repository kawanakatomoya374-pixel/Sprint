#!/bin/sh
# Runs on the device (Android adb shell / Termux / any aarch64 Linux). Times every benchmark with the JIT on and off, best of REPEAT runs,
# and checks that both outputs are identical (and equal to expected.md5 when that file is next to the benchmarks).
# usage: sh device-bench.sh SPRINT_BINARY BENCH_DIR [REPEAT] [name ...]
S=$1; D=$2; N=${3:-3}
case $N in ""|*[!0-9]*) echo "REPEAT must be a number (got: $N)"; exit 2;; esac
if [ $# -ge 3 ]; then shift 3; else shift $#; fi
[ -x "$S" ] && [ -d "$D" ] || { echo "usage: sh device-bench.sh SPRINT_BINARY BENCH_DIR [REPEAT] [name ...]"; exit 2; }
now() { date +%s%N; }
best() {   # best <ms var> : runs "$@" N times, prints the smallest wall time in ms
    b=999999999
    i=0
    while [ $i -lt "$N" ]; do
        s=$(now); timeout 300 "$@" >/dev/null 2>&1; e=$(now)
        t=$(( (e - s) / 1000000 ))
        [ $t -lt $b ] && b=$t
        i=$((i + 1))
    done
    echo $b
}
if [ $# -eq 0 ]; then set -- $(cd "$D" && ls *.sp | sed 's/\.sp$//'); fi
printf '%-12s %9s %9s %7s  %s\n' bench jit_ms nojit_ms speedup check
for b in "$@"; do
    f="$D/$b.sp"; [ -f "$f" ] || continue
    oj=$(timeout 300 "$S" run "$f" 2>/dev/null | md5sum | cut -d' ' -f1)
    on=$(timeout 300 "$S" run --no-jit "$f" 2>/dev/null | md5sum | cut -d' ' -f1)
    ok=ok
    [ "$oj" = "$on" ] || ok=JIT-MISMATCH
    if [ -f "$D/expected.md5" ]; then
        want=$(grep " $b\$" "$D/expected.md5" | cut -d' ' -f1)
        [ -z "$want" ] || [ "$want" = "$oj" ] || ok=WRONG-OUTPUT
    fi
    tj=$(best "$S" run "$f"); tn=$(best "$S" run --no-jit "$f")
    printf '%-12s %9d %9d %4d.%02dx  %s\n' "$b" "$tj" "$tn" "$(( tj > 0 ? tn / tj : 0 ))" "$(( tj > 0 ? tn * 100 / tj % 100 : 0 ))" "$ok"
done
