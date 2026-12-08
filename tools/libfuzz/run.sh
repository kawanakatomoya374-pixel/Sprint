#!/bin/sh
# build and run every libFuzzer target for SECONDS (default 60) each, JOBS at a time (default 4); corpora in $CORPUS (default build/libfuzz-corpus),
# crashing inputs in $OUT/artifacts/<target>/ (kept, so a finding can be replayed: build/libfuzz/fuzz_<target> <file>), full logs in $OUT/<target>.log.
# Exit status 1 when any target failed.
cd "$(dirname "$0")/../.." || exit 1
SECS=${1:-60}
JOBS=${JOBS:-4}
OUT=${OUT:-build/libfuzz}
CORPUS=${CORPUS:-build/libfuzz-corpus}
TARGETS=${TARGETS:-brotli_dec zstd_dec zlib_dec brotli_rt zstd_rt cbc_record aead_open mlkem ec ed_rsa_x}
mkdir -p "$OUT/artifacts" "$CORPUS"
SRC=$(ls sprintssl/c/*.c | grep -v sslcore_sp.c)
one() {
  t=$1
  clang -g -O1 -fno-omit-frame-pointer -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined -DTARGET_$t -DSSL_NO_ADX -Isprintssl/c tools/libfuzz/targets.c $SRC -lm -o "$OUT/fuzz_$t" || { echo "$t: BUILD FAILED"; return 1; }
  mkdir -p "$CORPUS/$t" "$OUT/artifacts/$t"
  case $t in brotli_dec) cp sprintssl/tests/data/compress/*.br "$CORPUS/$t/" 2>/dev/null;; zstd_dec) cp sprintssl/tests/data/compress/*.zst "$CORPUS/$t/" 2>/dev/null;; *_rt) cp sprintssl/tests/data/compress/*.raw "$CORPUS/$t/" 2>/dev/null;; esac
  ASAN_OPTIONS=detect_leaks=1 "$OUT/fuzz_$t" "$CORPUS/$t" -max_total_time="$SECS" -max_len=70000 -timeout=20 -rss_limit_mb=2048 -artifact_prefix="$OUT/artifacts/$t/" > "$OUT/$t.log" 2>&1
  st=$?
  last=$(grep -E "DONE|cov:" "$OUT/$t.log" | tail -1 | cut -c1-110)
  if [ $st -ne 0 ]; then echo "$t: FINDING (exit $st) -> $OUT/artifacts/$t/ $(grep -m1 -E 'SUMMARY|ERROR' "$OUT/$t.log")"; return 1; fi
  echo "$t: ok  $last"
}
rc=0
running=0
for t in $TARGETS; do
  one "$t" &
  running=$((running + 1))
  if [ "$running" -ge "$JOBS" ]; then wait -n 2>/dev/null || wait; running=$((running - 1)); fi
done
wait
for t in $TARGETS; do ls "$OUT/artifacts/$t"/* >/dev/null 2>&1 && { echo "artifacts present for $t"; rc=1; }; done
exit $rc
