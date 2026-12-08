#!/bin/sh
# On the device: builds the interpreter with a few compiler-option variants and reports, for each, how many traces compile over the
# jit/lang cases and whether the oop_alloc loop gets its trace. Finds out whether the recorder difference comes from the compiler (UB) or the OS.
# usage: sh tools/arm64/device-variants.sh        (in the repository root; each build takes a few minutes)
for v in "O1:-O1" "O0:-O0" "O2nostrict:-O2 -fno-strict-aliasing -fwrapv"; do
    name=${v%%:*}; opt=${v#*:}
    echo "=== variant $name ($opt)"
    make arm64-native CC="${CC:-clang}" HOSTCC="${CC:-clang}" BUILD=build-$name A64OPT="$opt" -j"$(nproc)" >/dev/null 2>&1 || { echo "build failed"; continue; }
    S=$PWD/build-$name/sprint-a64-native
    SPRINT_TRACE_JIT_DEBUG=1 "$S" run tools/bench/oop_alloc.sp 2>&1 | grep -E "compiled run|rejected run" | sed 's/ code=.*//' | sort | uniq -c | head -3
done
