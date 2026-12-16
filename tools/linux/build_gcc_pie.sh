#!/bin/sh
# GCC 14.3.0 as static-PIE programs for SprintOS. The Ubuntu GCC pack of the C-OS app store links the driver (gcc), cc1, cc1plus and collect2 at a fixed address
# (ET_EXEC, 0x400000), which the Linux layer cannot load (user memory starts at 512 GiB); this builds the same GCC version with --enable-host-pie, linked -static-pie,
# with the pack's paths (/usr/libexec/gcc/x86_64-linux-gnu/14), so they replace those programs and the pack's crt files, libgcc, headers and binutils (PIE) are used as they are.
# usage: build_gcc_pie.sh WORKDIR     (result: WORKDIR/out/{gcc,g++,cpp,cc1,cc1plus,collect2}; takes ~25 minutes on 4 cores, needs g++, bison, m4)
set -e
W=${1:-/tmp/gccb}; V=14.3.0
mkdir -p "$W"; cd "$W"
[ -f gcc.tar.xz ] || curl -sSLo gcc.tar.xz https://ftp.gnu.org/gnu/gcc/gcc-$V/gcc-$V.tar.xz
for u in gmp/gmp-6.3.0.tar.xz mpfr/mpfr-4.2.1.tar.xz mpc/mpc-1.3.1.tar.gz; do [ -f $(basename $u) ] || curl -sSLO https://ftp.gnu.org/gnu/$u; done
if [ ! -d gcc-$V ]; then
  tar xf gcc.tar.xz; cd gcc-$V
  tar xf ../gmp-6.3.0.tar.xz; mv gmp-6.3.0 gmp; tar xf ../mpfr-4.2.1.tar.xz; mv mpfr-4.2.1 mpfr; tar xf ../mpc-1.3.1.tar.gz; mv mpc-1.3.1 mpc; cd ..
fi
mkdir -p obj; cd obj
CC="gcc -fPIE" CXX="g++ -fPIE" CFLAGS="-O2 -fPIE" CXXFLAGS="-O2 -fPIE" LDFLAGS="-static-pie" ../gcc-$V/configure --build=x86_64-linux-gnu --host=x86_64-linux-gnu --target=x86_64-linux-gnu --prefix=/usr --libexecdir=/usr/libexec \
  --with-gcc-major-version-only --enable-languages=c,c++ --disable-multilib --disable-bootstrap --disable-nls --disable-lto --disable-libsanitizer --enable-default-pie \
  --enable-multiarch --enable-threads=posix --disable-werror --enable-host-pie --with-stage1-ldflags=-static-pie --with-boot-ldflags=-static-pie
make -j"$(nproc)" all-gcc
mkdir -p "$W/out"
for f in gcc/xgcc:gcc gcc/xg++:g++ gcc/cpp:cpp gcc/cc1:cc1 gcc/cc1plus:cc1plus gcc/collect2:collect2; do cp "${f%%:*}" "$W/out/${f##*:}"; done
strip "$W/out"/* 2>/dev/null || true
ls -l "$W/out"
