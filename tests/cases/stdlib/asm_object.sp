import asm
# elf_object: ET_REL with .text/.data/.rodata/.bss, a global, an extern and relocations (linked and run with cc / ld when this was written)
let src = "bits 64\ndefault rel\nextern puts\nglobal main:function\nsection .text\nmain:\n sub rsp, 8\n lea rdi, [rel msg]\n call puts\n mov eax, [counter]\n add eax, 1\n mov [counter], eax\n xor eax, eax\n add rsp, 8\n ret\nsection .data\ncounter: dd 5\nptr: dq msg\nsection .rodata\nmsg: db \"hello\", 0\nsection .bss\nbuf: resb 64\n"
let r = asm.elf_object(src)
print(r.sections, r.relocs, r.size)
print(r.bytes.slice(0, 20))
print(r.bytes)
# absolute references (32S / 64 / 32) and same-section branches that need no relocation
let r2 = asm.elf_object("global f\nextern g\nsection .text\nf:\n mov rax, g\n mov ecx, [tbl]\n jmp f\n call g\nsection .data\ntbl: dd f, g\n")
print(r2.relocs, r2.size)
try:
    asm.elf_object("nop\n", {bits: 32})
catch e:
    print(e.message)
try:
    asm.elf_object("global nothere\nsection .text\nnop\n")
catch e:
    print(e.message)
