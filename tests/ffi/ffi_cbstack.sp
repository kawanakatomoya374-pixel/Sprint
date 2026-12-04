# callbacks receive the arguments that C passed on the stack (beyond six integer / eight floating-point registers)
import ffi
import asm
# calls fn(1..9) : pushes 9 integer arguments (7, 8, 9 on the stack) and returns fn's result
let call9 = asm.function("push rbp\nmov rbp, rsp\nmov rax, rdi\nmov edi, 1\nmov esi, 2\nmov edx, 3\nmov ecx, 4\nmov r8d, 5\nmov r9d, 6\nsub rsp, 8\npush 9\npush 8\npush 7\ncall rax\nleave\nret", "long(long)")
let cb = ffi.callback("long(long, long, long, long, long, long, long, long, long)", (a, b, c, d, e, f, g, h, i) => a + b + c + d + e + f + g * 100 + h * 1000 + i * 10000)
print(call9(cb.addr()))
cb.release()
