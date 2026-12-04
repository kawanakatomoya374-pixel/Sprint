import asm
let r = asm.assemble("bits 64\nvaddps ymm1, ymm2, ymm3\nvfmadd231ps xmm1, xmm2, [rax]\nandn rax, rbx, rcx\nfld1\nfadd st1\npshufb xmm1, xmm2\nincbin \"d.bin\"\n", {bits: 64, files: {"d.bin": [1, 2, 3]}})
print(r.bytes)
