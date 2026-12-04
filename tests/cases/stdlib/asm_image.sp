import asm
let e = asm.elf_exec("_start:\n mov eax, 60\n xor edi, edi\n syscall\n", {})
print(e.bytes.slice(0, 4), e.entry, e.size)
let e32 = asm.elf_exec("bits 32\n_start:\n mov eax, 1\n int 0x80\n", {bits: 32})
print(e32.bytes.slice(0, 5), e32.entry)
let p = asm.pe_exec("_start:\n ret\n", {subsystem: 10})
print(p.bytes.slice(0, 2), p.size, p.entry)
