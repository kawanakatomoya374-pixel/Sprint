#!/bin/sh
# Runs on the device: the JIT test corpus (tests/cases/jit and lang) at threshold 1 and the default, compared with the expected .out files.
# This is the first thing to run on real hardware: qemu does not model instruction-cache coherence or W^X policy, a real core and kernel do.
# usage: sh device-tests.sh SPRINT_BINARY CASES_DIR      (CASES_DIR = a copy of tests/cases)
S=$1; C=$2
[ -x "$S" ] && [ -d "$C" ] || { echo "usage: sh device-tests.sh SPRINT_BINARY CASES_DIR"; exit 2; }
pass=0; fail=0
for f in "$C"/jit/*.sp "$C"/lang/*.sp; do
    o=${f%.sp}.out; [ -f "$o" ] || continue
    for th in 1 40; do
        if SPRINT_JIT_THRESHOLD=$th timeout 120 "$S" run "$f" 2>/dev/null | cmp -s - "$o"; then pass=$((pass + 1)); else fail=$((fail + 1)); echo "FAIL $f (threshold $th)"; fi
    done
done
echo "device: passed $pass, failed $fail"
[ $fail -eq 0 ]
