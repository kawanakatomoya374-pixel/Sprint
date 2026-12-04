import asm
let src = "%define N 3\n%macro pushall 2\n  push %1\n  push %2\n%%l:\n  dec %1\n  jnz %%l\n%endmacro\n%if N > 2\n  pushall rax, rbx\n%else\n  nop\n%endif\n%ifdef N\n  inc rcx\n%endif\n%rep 3\n  nop\n%endrep\n%include \"x.inc\"\n"
let r = asm.assemble(src, {bits: 64, includes: {"x.inc": "ret\n"}})
print(r.bytes)
