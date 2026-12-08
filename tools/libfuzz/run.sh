#!/bin/sh
# build and run every libFuzzer target for SECONDS (default 60) each; corpora live in $CORPUS (default build/libfuzz-corpus); exits non-zero on a finding
cd "$(dirname "$0")/../.." || exit 1
SECS=${1:-60}
OUT=${OUT:-build/libfuzz}
CORPUS=${CORPUS:-build/libfuzz-corpus}
mkdir -p "$OUT" "$CORPUS"
SRC=$(ls sprintssl/c/*.c | grep -v sslcore_sp.c)
rc=0
for t in brotli_dec zstd_dec zlib_dec brotli_rt zstd_rt cbc_record aead_open mlkem ec ed_rsa_x; do
  clang -g -O1 -fno-omit-frame-pointer -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined -DTARGET_$t -DSSL_NO_ADX -Isprintssl/c tools/libfuzz/targets.c $SRC -lm -o "$OUT/fuzz_$t" || exit 1
  mkdir -p "$CORPUS/$t"
  case $t in brotli_dec) cp sprintssl/tests/data/compress/*.br "$CORPUS/$t/" 2>/dev/null;; zstd_dec) cp sprintssl/tests/data/compress/*.zst "$CORPUS/$t/" 2>/dev/null;; *_rt) cp sprintssl/tests/data/compress/*.raw "$CORPUS/$t/" 2>/dev/null;; esac
  echo "== $t"
  ASAN_OPTIONS=detect_leaks=1 "$OUT/fuzz_$t" "$CORPUS/$t" -max_total_time="$SECS" -max_len=70000 -timeout=20 -print_final_stats=0 2>&1 | grep -E "ERROR|SUMMARY|runtime error|Test unit|DONE|crash-|leak-" | head -5
  if ls crash-* leak-* timeout-* oom-* 2>/dev/null | head -1 | grep -q .; then rc=1; fi
done
exit $rc
