import asm
# AVX-512 down-converts, BF16 and FP16 (encodings cross-checked with nasm / GNU as by tools/asm/check.py)
let src = "bits 64\nvpmovdb xmm1{k1}{z}, zmm2\nvpmovusqw [rax+16]{k1}, zmm2\nvpmovswb ymm3, zmm4\nvcvtneps2bf16 ymm1, zmm2\nvdpbf16ps zmm1, zmm2, zmm3\nvcvtne2ps2bf16 zmm1{k1}, zmm2, [rax]{1to16}\nvaddph zmm1, zmm2, zmm3\nvfmadd231ph zmm1{k1}{z}, zmm2, [rax]{1to32}\nvmovsh xmm1, [rax+4]\nvmovw xmm1, eax\nvmovw [rax+2], xmm1\nvcvtdq2ph ymm1, zmm2\nvcvtph2pd zmm1, xmm2\nvcvtsi2sh xmm1, xmm2, rax\nvcmpph k1, zmm2, zmm3, 5\nvfmaddcph zmm1, zmm2, zmm3"
print(asm.assemble(src, {bits: 64}).bytes)
