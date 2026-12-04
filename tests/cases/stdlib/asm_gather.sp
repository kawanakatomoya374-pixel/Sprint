import asm
let src = "bits 64\nvpgatherdd xmm1, [rax+xmm2*4], xmm3\nvgatherqpd ymm1, [rax+ymm2*8+16], ymm3\nvpgatherdd zmm1{k1}, [rax+zmm2*4]\nvgatherdpd zmm1{k2}, [rbx+ymm18*8+0x40]\nvpscatterqq [rax+zmm2*8]{k1}, zmm3\nvscatterdps [rdx+zmm20*4]{k3}, zmm9\nvpgatherqd ymm1{k1}, [rax+zmm2*8]"
print(asm.assemble(src, {bits: 64}).bytes)
