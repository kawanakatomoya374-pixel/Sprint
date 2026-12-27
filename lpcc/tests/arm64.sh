#!/bin/sh
# The programs of lpcc/tests as AArch64 objects (-target aarch64), linked by the NDK's clang, run under qemu and compared with what
# clang's own build prints.  ANDROID_NDK=... sh lpcc/tests/arm64.sh   (LPCC=build/lpcc)
cd "$(dirname "$0")/../.."
LPCC=${LPCC:-build/lpcc}
TC=${ANDROID_NDK:?set ANDROID_NDK}/toolchains/llvm/prebuilt/linux-x86_64
CC="$TC/bin/aarch64-linux-android28-clang -static -w -fsigned-char"
export LC_ALL=C TZ=UTC0
T=${TMPDIR:-/tmp}/lpcc-arm64.$$
mkdir -p "$T"
pass=0; fail=0; skip=0
for f in lpcc/tests/*.c; do
    b=$(basename "$f" .c)
    if grep -q LPCC_NOOBJ "$f" || ! $CC -std=gnu11 -o "$T/$b.ref" "$f" -lm 2>/dev/null; then skip=$((skip+1)); continue; fi
    timeout 20 qemu-aarch64 "$T/$b.ref" > "$T/$b.out.ref" 2>&1; rc1=$?
    if "$LPCC" -target aarch64 -c -hosted --sysroot="$TC/sysroot" "$f" -o "$T/$b.o" 2> "$T/$b.err" && $CC -o "$T/$b" "$T/$b.o" -lm 2>> "$T/$b.err"; then
        timeout 20 qemu-aarch64 "$T/$b" > "$T/$b.out" 2>&1; rc2=$?
        if [ "$rc1" = "$rc2" ] && cmp -s "$T/$b.out" "$T/$b.out.ref"; then pass=$((pass+1)); else echo "WRONG $b (rc $rc2, clang $rc1)"; fail=$((fail+1)); fi
    else
        echo "REFUSED $b: $(grep -m1 -E 'lpcc:|error|undefined' "$T/$b.err" | cut -c1-150)"; fail=$((fail+1))
    fi
done
echo "arm64: $pass passed, $fail failed, $skip skipped"
rm -rf "${T:?}"
