#!/bin/sh
# compares the current curve25519.c with the previous implementation kept in tests/curve25519_ref.c
set -e
cd "$(dirname "$0")"
T=$(mktemp -d)
cc -O2 -I../c -c ../c/curve25519.c -o "$T/new.o"
cc -O2 -I../c -Dssl_x25519=old_x25519 -Dssl_x25519_base=old_x25519_base -Dssl_ed25519_pub=old_ed_pub -Dssl_ed25519_sign=old_ed_sign -Dssl_ed25519_verify=old_ed_verify \
   -c curve25519_ref.c -o "$T/old.o"
cc -O2 -I../c -o "$T/cmp" curve_cmp.c "$T/new.o" "$T/old.o" ../c/hash.c ../c/legacy.c ../c/aead.c ../c/accel.c
"$T/cmp"
rm -rf "$T"
