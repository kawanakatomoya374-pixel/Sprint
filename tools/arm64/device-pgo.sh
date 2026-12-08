#!/bin/sh
# Profile-guided build of the AArch64 interpreter on the device (Termux / aarch64 Linux, clang): instrument, train on the benchmarks and the
# language tests, rebuild with the profile, and compare with the plain -O2 build. The result is build-pgo/use/sprint-a64-native.
# usage: sh tools/arm64/device-pgo.sh [quick|full]      (in the repository root; quick = about 25 benchmarks, full = all of them)
#   needs: clang, llvm-profdata and the clang profile runtime  (Termux: pkg install clang llvm libcompiler-rt)
MODE=${1:-quick}
CC=${CC:-clang}
PROFDATA=${LLVM_PROFDATA:-llvm-profdata}
command -v "$CC" >/dev/null 2>&1 || { echo "$CC not found (pkg install clang)"; exit 2; }
command -v "$PROFDATA" >/dev/null 2>&1 || { echo "$PROFDATA not found (Termux: pkg install llvm)"; exit 2; }
ROOT=$PWD
OUT=$ROOT/build-pgo
rm -rf "$OUT"; mkdir -p "$OUT/raw"
QUICK="fib tak nbody mandel matmul sieve queens richards sha256 json strcat sort tbl hashint bintrees oop_alloc counters coro blur fft lu splay sudoku life dijkstra"

echo "== 1/4 instrumented build"
make arm64-native CC="$CC" HOSTCC="$CC" BUILD="$OUT/gen" A64OPT="-O2 -fprofile-instr-generate" -j"$(nproc)" >"$OUT/gen.log" 2>&1 \
    || { echo "instrumented build failed (see $OUT/gen.log; if libclang_rt.profile is missing in Termux: pkg install libcompiler-rt)"; exit 1; }
GEN=$OUT/gen/sprint-a64-native

echo "== 2/4 training ($MODE)"
if [ "$MODE" = full ]; then LIST=$(cd tools/bench && ls *.sp | sed 's/\.sp$//'); else LIST=$QUICK; fi
for b in $LIST; do
    f=tools/bench/$b.sp; [ -f "$f" ] || continue
    case $b in ffi_*|gui*|natcall|gc_long) continue;; esac
    for j in 0 1; do
        LLVM_PROFILE_FILE="$OUT/raw/%p.profraw" SPRINT_JIT=$j timeout 600 "$GEN" run "$f" >/dev/null 2>&1
    done
done
for f in tests/cases/lang/*.sp tests/cases/class/class.sp tests/cases/stdlib/json.sp; do
    LLVM_PROFILE_FILE="$OUT/raw/%p.profraw" timeout 60 "$GEN" run --deterministic "$f" >/dev/null 2>&1
    LLVM_PROFILE_FILE="$OUT/raw/%p.profraw" SPRINT_JIT=0 timeout 60 "$GEN" run --deterministic "$f" >/dev/null 2>&1
done
ls "$OUT"/raw/*.profraw >/dev/null 2>&1 || { echo "no profile data was written"; exit 1; }

echo "== 3/4 merge and rebuild with the profile"
"$PROFDATA" merge -output="$OUT/merged.profdata" "$OUT"/raw/*.profraw || { echo "profile merge failed"; exit 1; }
make arm64-native CC="$CC" HOSTCC="$CC" BUILD="$OUT/use" \
    A64OPT="-O2 -fprofile-instr-use=$OUT/merged.profdata -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date" -j"$(nproc)" >"$OUT/use.log" 2>&1 \
    || { echo "profile-use build failed (see $OUT/use.log)"; exit 1; }
make arm64-native CC="$CC" HOSTCC="$CC" BUILD="$OUT/base" A64OPT="-O2" -j"$(nproc)" >"$OUT/base.log" 2>&1 || { echo "baseline build failed"; exit 1; }
USE=$OUT/use/sprint-a64-native; BASE=$OUT/base/sprint-a64-native

echo "== 4/4 comparison (best of 3, ms; lower is better)"
now() { date +%s%N; }
best() { b=999999999; i=0; while [ $i -lt 3 ]; do s=$(now); timeout 300 "$@" >/dev/null 2>&1; e=$(now); t=$(( (e - s) / 1000000 )); [ $t -lt $b ] && b=$t; i=$((i + 1)); done; echo $b; }
printf '%-10s %8s %8s %8s %8s  %s\n' bench base_jit pgo_jit base_nojit pgo_nojit check
for b in $QUICK; do
    f=tools/bench/$b.sp; [ -f "$f" ] || continue
    o1=$(timeout 300 "$BASE" run "$f" 2>/dev/null | md5sum | cut -d' ' -f1); o2=$(timeout 300 "$USE" run "$f" 2>/dev/null | md5sum | cut -d' ' -f1)
    ok=ok; [ "$o1" = "$o2" ] || ok=MISMATCH
    printf '%-10s %8d %8d %8d %8d  %s\n' "$b" "$(best "$BASE" run "$f")" "$(best "$USE" run "$f")" "$(best "$BASE" run --no-jit "$f")" "$(best "$USE" run --no-jit "$f")" "$ok"
done
echo "profile build: $USE"
