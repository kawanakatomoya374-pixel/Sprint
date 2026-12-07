#!/bin/sh
# constant-time EC: differential test against OpenSSL (python cryptography) and a ctgrind run (secret scalar marked undefined)
set -e
cd "$(dirname "$0")"
python3 -I ec_ct_test.py
if command -v valgrind >/dev/null 2>&1; then
  T=$(mktemp -d)
  cc -g -O1 -DSSL_CTGRIND -I../c -I../../src -o "$T/ct_ec" ct_ec.c ../c/bn.c
  valgrind -q --error-exitcode=9 "$T/ct_ec"
  rm -rf "$T"
fi
