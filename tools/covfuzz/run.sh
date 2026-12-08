#!/bin/sh
# Coverage-guided fuzzing of Sprint code: sh tools/covfuzz/run.sh [SECONDS]   (env TARGET=x509, JOBS=1, CORPUS=dir)
set -e
cd "$(dirname "$0")/../.."
SECS=${1:-60}; TARGET=${TARGET:-x509}; JOBS=${JOBS:-1}
B=build/covfuzz; mkdir -p $B/obj $B/corpus/$TARGET $B/artifacts
SRCS="$(ls src/front/*.c) src/runtime/value.c src/runtime/table.c src/runtime/format.c src/runtime/gc.c src/runtime/vm_core.c src/runtime/vm.c src/runtime/vm/*.c src/runtime/image.c src/runtime/sha256.c src/runtime/verify.c src/runtime/embed.c src/runtime/trace_ir.c src/runtime/jit/*.c src/runtime/jit.c src/runtime/jit_trace.c src/runtime/jit_pure.c src/runtime/jit_pure_a64.c $(ls src/lib/*.c) $(ls sprintssl/c/*.c) build/gen/bundled.c"
for f in $SRCS; do
  o=$B/obj/$(echo $f | tr / _).o
  if [ ! -f $o ] || [ $f -nt $o ] || [ src/runtime/vm_loop.inc -nt $o ]; then
    echo "cc $f"; clang-18 -std=gnu11 -O2 -g0 -w -Isrc -DNDEBUG_SP -DSP_COVSTEP -DSSL_NO_ADX -c $f -o $o &
    [ $(jobs -p | wc -l) -ge 4 ] && wait -n 2>/dev/null || true
  fi
done
wait
clang-18 -std=gnu11 -O1 -g -Isrc -c tools/covfuzz/covfuzz.c -o $B/covfuzz.o
clang-18 -fsanitize=fuzzer $B/covfuzz.o $B/obj/*.o -lm -ldl -lpthread -o $B/covfuzz
CORPUS=${CORPUS:-$B/corpus/$TARGET}
TARGET=$TARGET $B/covfuzz -max_total_time=$SECS -jobs=$JOBS -workers=$JOBS -artifact_prefix=$B/artifacts/$TARGET- -print_final_stats=1 $CORPUS
