#!/bin/sh
# constant-time EC: differential test against OpenSSL (python cryptography) and a ctgrind run (secret scalar marked undefined)
set -e
cd "$(dirname "$0")"
sh curve_test.sh
python3 -I ec_ct_test.py
python3 -I ecdsa_sign_test.py
python3 -I rsa_test.py
if command -v valgrind >/dev/null 2>&1; then
  T=$(mktemp -d)
  cc -g -O1 -DSSL_CTGRIND -I../c -I../../src -o "$T/ct_ec" ct_ec.c ../c/bn.c ../c/curve25519.c ../c/hash.c ../c/legacy.c ../c/aead.c ../c/accel.c
  valgrind -q --error-exitcode=9 "$T/ct_ec"
  rm -rf "$T"
fi
if command -v valgrind >/dev/null 2>&1; then
  T=$(mktemp -d)
  cc -g -O1 -DSSL_NO_ACCEL -DSSL_CTGRIND -I../c -I../../src -o "$T/ct_aes" ct_aes.c ../c/aead.c ../c/accel.c ../c/hash.c ../c/legacy.c
  valgrind -q --error-exitcode=9 "$T/ct_aes"
  rm -rf "$T"
fi
if command -v valgrind >/dev/null 2>&1 && python3 -c "import cryptography" 2>/dev/null; then
  T=$(mktemp -d)
  python3 -I gen_ct_rsa.py "$T/ct_rsa_key.h"
  cc -g -O1 -DSSL_CTGRIND -I../c -I"$T" -o "$T/ct_more" ct_more.c ../c/bn.c ../c/curve25519.c ../c/hash.c ../c/legacy.c ../c/aead.c ../c/accel.c ../c/mlkem.c ../c/random.c
  valgrind -q --error-exitcode=9 "$T/ct_more"
  rm -rf "$T"
fi
# Wycheproof vectors: use $WYCHEPROOF (a directory), else try to download them; skipped when neither works
W=${WYCHEPROOF:-}
if [ -z "$W" ] && command -v curl >/dev/null 2>&1; then
  W=$(mktemp -d)
  for f in ecdh_secp256r1_test ecdh_secp384r1_test aes_gcm_test x25519_test ed25519_test ecdsa_secp256r1_sha256_test ecdsa_secp384r1_sha384_test; do
    curl -sfL -o "$W/$f.json" "https://raw.githubusercontent.com/C2SP/wycheproof/main/testvectors_v1/$f.json" || { W=; break; }
  done
fi
python3 -I wycheproof_test.py "$W"
