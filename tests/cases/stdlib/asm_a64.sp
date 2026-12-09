# the Sprint AArch64 assembler (encodings verified against llvm-mc by tools/asm/check_a64.py)
import asm_a64

let D = "0123456789abcdef"
func hx(bytes):
    let s = ""
    for b in bytes:
        s = s .. D.slice(b // 16, b // 16 + 1) .. D.slice(b % 16, b % 16 + 1)
    return s

print(hx(asm_a64.assemble("add x0, x1, x2\nret\n").bytes))
print(hx(asm_a64.assemble("mov x0, #0x1234\nsub sp, sp, #16\nldr x3, [x0, x1, lsl #3]\nfadd d0, d1, d2\n").bytes))
let r = asm_a64.assemble("top:\n    subs x0, x0, #1\n    b.ne top\n    cbz x1, end\n    nop\nend:\n    ret\n")
print(hx(r.bytes), r.symbols.end)
try:
    asm_a64.assemble("add x0, x1, #99999\n")
catch e:
    print("error", e.message)
