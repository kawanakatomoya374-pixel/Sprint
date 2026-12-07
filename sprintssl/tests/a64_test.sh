#!/bin/sh
# SprintSSL on AArch64 under qemu-user (apt: gcc-aarch64-linux-gnu qemu-user): cross build, then every sprintssl/tests/*.sp,
# once on the portable code and once with the crypto extensions (QEMU_CPU=max).
set -e
cd "$(dirname "$0")/../.."
make -s CC=aarch64-linux-gnu-gcc HOSTCC=cc BUILD=build/a64 build/a64/sprint
for cpu in base max; do
    for f in sprintssl/tests/*.sp; do
        if [ "$cpu" = max ]; then out=$(QEMU_CPU=max qemu-aarch64 -L /usr/aarch64-linux-gnu build/a64/sprint run --deterministic --allow-read=sprintssl/tests "$f" 2>&1 | tail -n 1)
        else out=$(qemu-aarch64 -L /usr/aarch64-linux-gnu build/a64/sprint run --deterministic --allow-read=sprintssl/tests "$f" 2>&1 | tail -n 1); fi
        [ "$out" = true ] || { echo "FAIL ($cpu) $f"; exit 1; }
    done
done
echo "sprintssl on aarch64: all passed"
