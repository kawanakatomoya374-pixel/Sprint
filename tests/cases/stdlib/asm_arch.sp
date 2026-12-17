# asm.assemble picks the instruction set with {arch: ...}
import asm
func hx(bytes):
    let D = "0123456789abcdef"
    let s = ""
    for b in bytes:
        s = s .. D.slice(b // 16, b // 16 + 1) .. D.slice(b % 16, b % 16 + 1)
    return s
print(hx(asm.assemble("add x0, x1, x2\nret", {arch: "arm64"}).bytes))
print(hx(asm.assemble("add x0, x1, x2\nret", {arch: "aarch64"}).bytes))
print(hx(asm.assemble("add rax, rbx", {arch: "x86_64", bits: 64}).bytes))
try:
    asm.assemble("nop", {arch: "mips"})
catch e:
    print(e.message)
