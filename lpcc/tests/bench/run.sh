#!/bin/sh
# Run-time quality guard for optimiser work: instruction counts (millions, valgrind) of small benchmarks compiled with the given compiler.
# usage: sh lpcc/tests/bench/run.sh build/lpcc        (compare the line before and after a change; a higher number is a regression)
# Reference (gcc -O2): sort 47.7  prime 42.7  mat 7.2.   LPCC at the time of writing: sort 52.1  prime 45.7  mat 8.9  str 58.3  h2 5.1  vec 27.1
D=$(dirname "$0"); T=${TMPDIR:-/tmp}/lpcc-bench.$$; mkdir -p "$T"
for b in sort prime mat str h2 vec; do
  "$1" "$D/$b.c" -o "$T/$b.bin" 2>/dev/null || { echo "$b: compile failed"; continue; }
  n=$(valgrind --tool=callgrind --callgrind-out-file="$T/cg.out" "$T/$b.bin" 2>&1 >/dev/null | grep Collected | awk '{print int($4/100000)/10}')
  echo "$b $n"
done | tr '\n' ' '; echo
rm -rf "$T"
