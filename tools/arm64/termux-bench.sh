#!/bin/sh
# All on the phone, no PC: run this inside Termux in the repository root.
#   pkg install clang make git     (once)
#   sh tools/arm64/termux-bench.sh [REPEAT]
# Builds the arm64 interpreter + JIT natively, runs the JIT tests, then the benchmarks (JIT on / off).
set -e
N=${1:-3}
case $N in ""|*[!0-9]*) echo "REPEAT must be a number (got: $N)"; exit 2;; esac
[ "$(uname -m)" = aarch64 ] || { echo "this is for an aarch64 device (uname -m = $(uname -m))"; exit 2; }
make arm64-native CC="${CC:-clang}" HOSTCC="${CC:-clang}" -j"$(nproc)"
S=$PWD/build/sprint-a64-native
echo "== device: $(getprop ro.product.model 2>/dev/null) $(getprop ro.soc.model 2>/dev/null)"
echo "== correctness first"
sh tools/arm64/device-tests.sh "$S" tests/cases || echo "tests failed: the timings below are not trustworthy"
echo "== timings"
sh tools/arm64/device-bench.sh "$S" tools/bench "$N"
