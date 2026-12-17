#!/bin/sh
# Runs the JIT and language tests with the AArch64 build under qemu-user (SPRINT_A64=path). libm differs slightly between targets, so
# tests/cases/lang/mathfast.sp is skipped.
pass=0; fail=0
for f in tests/cases/jit/*.sp tests/cases/lang/*.sp tests/cases/syntax/*.sp tests/cases/class/*.sp; do
    o=${f%.sp}.out; [ -f "$o" ] || continue
    case $f in *mathfast*) continue ;; esac
    rc_exp=0; [ -f "${f%.sp}.rc" ] && rc_exp=$(cat "${f%.sp}.rc")
    args=""; [ -f "${f%.sp}.args" ] && args=$(cat "${f%.sp}.args")
    for t in 1 40; do
        out=$(SPRINT_JIT_THRESHOLD=$t timeout 300 tools/arm64/sprint-a64 run --deterministic $args "$f" 2>/dev/null); rc=$?
        if [ "$out" = "$(cat "$o")" ] && [ "$rc" = "$rc_exp" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL $f (threshold $t, rc=$rc)"; fi
    done
done
# ffi tests that need only libc (not the x86-64 build/libctest.so)
for f in tests/ffi/ffi_union_bits tests/ffi/ffi_global tests/ffi/ffi_callback_libc tests/cases/stdlib/asm_basic tests/cases/stdlib/asm_arch; do
    out=$(timeout 300 tools/arm64/sprint-a64 run --allow-ffi "$f.sp" 2>/dev/null)
    if [ "$out" = "$(cat "$f.out")" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL $f"; fi
done
out=$(timeout 300 tools/arm64/sprint-a64 run --allow-ffi --allow-asm tests/arm64/ffi_asm.sp 2>/dev/null)
if [ "$out" = "$(cat tests/arm64/ffi_asm.out)" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL tests/arm64/ffi_asm"; fi
out=$(timeout 300 tools/arm64/sprint-a64 run --allow-ffi --allow-asm tests/arm64/neon_asm.sp 2>/dev/null)
if [ "$out" = "$(cat tests/arm64/neon_asm.out)" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL tests/arm64/neon_asm"; fi
# ffi tests against the cross-built libctest (needs build/libctest_a64.so: zig cc -target aarch64-linux-gnu -shared -fPIC tests/ffi/ctest.c);
# the x86-64 machine-code tests do not apply
if [ -f build/libctest_a64.so ]; then
    mkdir -p build/ffi-a64
    for f in tests/ffi/ffi_basic tests/ffi/ffi_byvalue tests/ffi/ffi_callback tests/ffi/ffi_callback_many tests/ffi/ffi_cbstruct tests/ffi/ffi_ldouble tests/ffi/ffi_spill tests/ffi/ffi_spill2 tests/ffi/ffi_spill3 tests/ffi/ffi_spill4 tests/ffi/ffi_newsyntax tests/ffi/ffi_gc tests/ffi/ffi_jit tests/ffi/ffi_luajit tests/ffi/ffi_views tests/ffi/ffi_prep tests/ffi/ffi_regs tests/ffi/ffi_sqrt_tofloat tests/ffi/ffi_struct; do
        sed 's#build/libctest.so#build/libctest_a64.so#g' "$f.sp" > build/ffi-a64/$(basename "$f").sp
        out=$(timeout 300 tools/arm64/sprint-a64 run --allow-ffi build/ffi-a64/$(basename "$f").sp 2>/dev/null)
        if [ "$out" = "$(cat "$f.out")" ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL $f"; fi
    done
fi
echo "arm64: passed $pass, failed $fail"
[ "$fail" = 0 ]
