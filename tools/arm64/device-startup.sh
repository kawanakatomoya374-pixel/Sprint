#!/bin/sh
# Measures the fixed cost of one process (start + exit) so short benchmarks can be read correctly.
# usage: sh device-startup.sh [SPRINT_BINARY] [N]
S=${1:-build/sprint-a64-native}; N=${2:-20}
[ -x "$S" ] || { echo "binary not found: $S"; exit 2; }
f=${TMPDIR:-$HOME}/sp_empty.sp; echo 'print(1)' > "$f"
best=999999; i=0; tot=0
while [ $i -lt "$N" ]; do
    s=$(date +%s%N); "$S" run "$f" >/dev/null 2>&1; e=$(date +%s%N)
    t=$(( (e - s) / 1000000 )); tot=$((tot + t)); [ $t -lt $best ] && best=$t; i=$((i + 1))
done
echo "startup: best ${best} ms, mean $((tot / N)) ms over $N runs"
