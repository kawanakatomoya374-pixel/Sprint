#include <stdio.h>
/* AVX/AVX2 through the built-in assembler (VEX encoding). Skips quietly if the CPU lacks AVX2. */
static int has_avx2(void) {
    int a = 7, b, c = 0, d;
    asm("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    return (b >> 5) & 1;
}
static float fa[8] = {1, 2, 3, 4, 5, 6, 7, 8}, fb[8] = {10, 20, 30, 40, 50, 60, 70, 80}, fo[8];
static int ia[8] = {1, 2, 3, 4, 5, 6, 7, 8}, ib[8] = {100, 200, 300, 400, 500, 600, 700, 800}, io[8];
int main(void) {
    if (!has_avx2()) { puts("ok"); return 0; }
    float *pa = fa, *pb = fb, *po = fo;
    int *qa = ia, *qb = ib, *qo = io, bad = 0;
    asm volatile("vmovups ymm0, [%0]; vmovups ymm1, [%1]; vaddps ymm2, ymm0, ymm1; vmulps ymm2, ymm2, [%0]; vmovups [%2], ymm2; vzeroupper"
                 :: "r"(pa), "r"(pb), "r"(po) : "memory");
    for (int i = 0; i < 8; i++) if (fo[i] != (fa[i] + fb[i]) * fa[i]) bad++;
    asm volatile("vmovdqu ymm3, [%0]; vpaddd ymm3, ymm3, [%1]; vpmulld ymm3, ymm3, ymm3; vpxor ymm4, ymm4, ymm4; vpsubd ymm3, ymm3, ymm4; vmovdqu [%2], ymm3; vzeroupper"
                 :: "r"(qa), "r"(qb), "r"(qo) : "memory");
    for (int i = 0; i < 8; i++) if (io[i] != (ia[i] + ib[i]) * (ia[i] + ib[i])) bad++;
    /* high registers, broadcast, fma, extract/insert, scalar */
    float k = 2.0f, *pk = &k;
    asm volatile("vbroadcastss ymm9, [%3]; vmovups ymm10, [%0]; vmovups ymm11, [%1]; vfmadd231ps ymm11, ymm10, ymm9; vmovups [%2], ymm11; vzeroupper"
                 :: "r"(pa), "r"(pb), "r"(po), "r"(pk) : "memory");
    for (int i = 0; i < 8; i++) if (fo[i] != fb[i] + fa[i] * 2.0f) bad++;
    asm volatile("vmovups ymm0, [%0]; vextractf128 xmm1, ymm0, 1; vaddps xmm1, xmm1, xmm0; vmovups [%1], xmm1; vzeroupper" :: "r"(pa), "r"(po) : "memory");
    for (int i = 0; i < 4; i++) if (fo[i] != fa[i] + fa[i + 4]) bad++;
    asm volatile("vmovdqu ymm0, [%0]; vpermq ymm1, ymm0, 0x1b; vmovdqu [%1], ymm1; vzeroupper" :: "r"(qa), "r"(qo) : "memory");
    if (io[0] != 7 || io[1] != 8 || io[2] != 5 || io[3] != 6 || io[4] != 3 || io[7] != 2) bad++;
    printf("%s\n", bad ? "FAIL" : "ok");
    return 0;
}
