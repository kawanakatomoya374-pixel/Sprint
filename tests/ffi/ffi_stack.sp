# arguments beyond the registers: a struct larger than 16 bytes, more than 6 integer and 8 floating-point arguments, copy / fill / errno
import ffi
import asm
ffi.cdef("struct Big { long a; long b; long c; long d; };")
let sum4 = asm.function("mov rax, [rsp+8]\nadd rax, [rsp+16]\nadd rax, [rsp+24]\nadd rax, [rsp+32]\nret", "long(struct Big)")
let b = ffi.new("struct Big", {a: 1, b: 20, c: 300, d: 4000})
print(sum4(ffi.addr(b)))
let many = asm.function("lea rax, [rdi+rsi]\nadd rax, rdx\nadd rax, rcx\nadd rax, r8\nadd rax, r9\nadd rax, [rsp+8]\nadd rax, [rsp+16]\nadd rax, [rsp+24]\nret", "long(long, long, long, long, long, long, long, long, long)")
print(many(1, 2, 3, 4, 5, 6, 700, 8000, 90000))
let dmany = asm.function("addsd xmm0, xmm1\naddsd xmm0, xmm2\naddsd xmm0, xmm3\naddsd xmm0, xmm4\naddsd xmm0, xmm5\naddsd xmm0, xmm6\naddsd xmm0, xmm7\naddsd xmm0, [rsp+8]\naddsd xmm0, [rsp+16]\nret", "double(double, double, double, double, double, double, double, double, double, double)")
print(dmany(1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 0.5, 0.25))
let x = ffi.array("u8", 8, [1, 2, 3, 4, 5, 6, 7, 8])
let y = ffi.array("u8", 8)
ffi.copy(y, x, 8)
print(y.to_array())
ffi.fill(y, 255, 4)
print(y.to_array())
ffi.set_errno(7)
print(ffi.errno())
