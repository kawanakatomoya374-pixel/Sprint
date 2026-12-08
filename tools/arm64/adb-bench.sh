#!/bin/sh
# Host side: builds the static arm64 binary, pushes it with the benchmarks to an Android device over adb and runs the measurement there.
# usage: tools/arm64/adb-bench.sh [REPEAT] [name ...]       (needs: adb, a connected device with USB debugging, zig; build/sprint for the reference outputs)
set -e
N=${1:-3}; shift 1 2>/dev/null || true
make arm64-static ZIG="${ZIG:-python3 -m ziglang}" >/dev/null
make build/sprint >/dev/null 2>&1 || true
T=/data/local/tmp/sprint-bench
adb shell "mkdir -p $T/bench"
adb push build/sprint-a64-static $T/sprint >/dev/null
adb push tools/bench/. $T/bench >/dev/null
adb push tools/arm64/device-bench.sh $T/ >/dev/null
rm -f /tmp/expected.md5
for f in tools/bench/*.sp; do
    b=$(basename "$f" .sp)
    echo "$(build/sprint run "$f" 2>/dev/null | md5sum | cut -d' ' -f1) $b" >> /tmp/expected.md5
done
adb push /tmp/expected.md5 $T/bench/expected.md5 >/dev/null
adb shell "chmod +x $T/sprint"
echo "== device: $(adb shell getprop ro.product.model) / $(adb shell getprop ro.soc.model 2>/dev/null) / $(adb shell uname -m)"
adb push tools/arm64/device-tests.sh $T/ >/dev/null
adb push tests/cases $T/ >/dev/null
echo "== correctness first (real hardware: icache coherence, W^X)"
adb shell "sh $T/device-tests.sh $T/sprint $T/cases" || { echo "tests failed: the timings below are not trustworthy"; }
echo "== timings"
adb shell "sh $T/device-bench.sh $T/sprint $T/bench $N $*"
