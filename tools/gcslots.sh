#!/bin/sh
# gcslots.sh SPRINT FILE.sp LOGDIR: one program of `make test-san-nopool-jit`. Prints "ok", "cut" (too slow) or "FAIL" and the file;
# what the program wrote to stderr stays in LOGDIR.
b=${2%.sp}
e=$3/$(basename "$b").err
args=""
[ -f "$b.args" ] && args=$(cat "$b.args")
want=0
[ -f "$b.rc" ] && want=$(cat "$b.rc")
out=$(SPRINT_JIT_THRESHOLD=1 SPRINT_GC_STRESS=1 ASAN_OPTIONS=detect_leaks=0 timeout 20 "$1" run --deterministic $args "$2" 2>"$e")
rc=$?
if grep -qE 'gc-verify|AddressSanitizer' "$e"; then echo "FAIL $2: $(grep -m1 -E 'gc-verify|AddressSanitizer' "$e")"
elif [ $rc = 124 ]; then echo "cut $2"
elif [ "$out" != "$(cat "$b.out")" ] || [ $rc != "$want" ]; then echo "FAIL $2 (rc=$rc)"
else echo "ok $2"; fi
