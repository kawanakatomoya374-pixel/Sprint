# AArch64 NEON: assembled with asm.function and run (float add / dot product / integer sum / byte shuffle)
import ffi
import asm
# out[i] = a[i] + b[i] for 8 floats (two q registers)
let vadd = asm.function("ld1 {v0.4s, v1.4s}, [x1]\nld1 {v2.4s, v3.4s}, [x2]\nfadd v0.4s, v0.4s, v2.4s\nfadd v1.4s, v1.4s, v3.4s\nst1 {v0.4s, v1.4s}, [x0]\nret", "void(void*, void*, void*)")
let a = ffi.new("float[8]", [1, 2, 3, 4, 5, 6, 7, 8])
let b = ffi.new("float[8]", [10, 20, 30, 40, 50, 60, 70, 80])
let o = ffi.new("float[8]")
vadd(ffi.addr(o), ffi.addr(a), ffi.addr(b))
print(o[0], o[3], o[4], o[7])
# dot product of 4 floats: fmul + faddp + faddp
let dot = asm.function("ld1 {v0.4s}, [x0]\nld1 {v1.4s}, [x1]\nfmul v0.4s, v0.4s, v1.4s\nfaddp v0.4s, v0.4s, v0.4s\nfaddp s0, v0.2s\nret", "float(void*, void*)")
print(dot(ffi.addr(a), ffi.addr(b)))
# sum of 16 bytes: uaddlv
let bsum = asm.function("ld1 {v0.16b}, [x0]\nuaddlv h0, v0.16b\numov w0, v0.h[0]\nret", "int32_t(void*)")
let bytes = ffi.new("uint8_t[16]", [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 200])
print(bsum(ffi.addr(bytes)))
# reverse the bytes of a 32-bit lane vector and add a splat
let rev = asm.function("ld1 {v0.4s}, [x0]\nrev32 v0.16b, v0.16b\nmovi v1.4s, #1\nadd v0.4s, v0.4s, v1.4s\nst1 {v0.4s}, [x0]\nret", "void(void*)")
let w = ffi.new("uint32_t[4]", [0x01020304, 0, 0xff, 0x11223344])
rev(ffi.addr(w))
print(w[0], w[1], w[2], w[3])
# integer dup / insert / extract
let lanes = asm.function("dup v0.4s, w0\nmov v0.s[2], w1\nmov w0, v0.s[2]\nmov w2, v0.s[1]\nadd w0, w0, w2\nret", "int32_t(int32_t, int32_t)")
print(lanes(5, 100))
