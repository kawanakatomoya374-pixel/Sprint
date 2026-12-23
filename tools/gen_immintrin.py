#!/usr/bin/env python3
"""Writes lpcc/cc/immintrin_head.h: <immintrin.h> for LPCC.  A vector is a 16/32-byte struct in memory; every intrinsic is a
macro around one inline-asm statement (load, operate, store), so there is no call and immediates stay immediates.
LPCC passes these structs the way it passes structs, not in XMM registers: do not share them with gcc-compiled code."""
out = []
w = out.append
w("//# immintrin.h")
w("#ifndef __LPCC_IMMINTRIN")
w("#define __LPCC_IMMINTRIN")
for n, t, c in (("128i", "long long", 2), ("128", "float", 4), ("128d", "double", 2), ("256i", "long long", 4), ("256", "float", 8), ("256d", "double", 4)):
    al = 16          # 32 would make every local an over-aligned one (reached through a pointer); all accesses are unaligned ones
    w("typedef struct __m%s { _Alignas(%d) %s __v[%d]; } __m%s;" % (n, al, t, c, n))
w("typedef __m128i __m128i_u; typedef __m256i __m256i_u;")
w("#define _MM_SHUFFLE(z, y, x, w) (((z) << 6) | ((y) << 4) | ((x) << 2) | (w))")
ASM = '__asm__ volatile(".intel_syntax\\n" %s :: %s : "memory", "xmm0", "xmm1", "xmm2")'
def mac(name, args, decls, body, ins, ret="__r"):
    w("#define %s(%s) ({ %s %s; %s; })" % (name, args, decls, ASM % (body, ins), ret))
R = '"r"(&__r), "r"(&__a), "r"(&__b)'
# ---- 128-bit ----
def bin128(name, op, t="__m128i", swap=False):
    a, b = ("b", "a") if swap else ("a", "b")
    mac(name, "a, b", "%s __r, __a = (%s), __b = (%s);" % (t, a, b), '"movdqu xmm0, [%1]\\n movdqu xmm1, [%2]\\n ' + op + ' xmm0, xmm1\\n movdqu [%0], xmm0"', R)
def un128(name, op, t="__m128i"):
    mac(name, "a", "%s __r, __a = (a);" % t, '"movdqu xmm1, [%1]\\n ' + op + ' xmm0, xmm1\\n movdqu [%0], xmm0"', '"r"(&__r), "r"(&__a)')
def shift128(name, op):
    mac(name, "a, n", "__m128i __r, __a = (a);", '"movdqu xmm0, [%1]\\n ' + op + ' xmm0, %2\\n movdqu [%0], xmm0"', '"r"(&__r), "r"(&__a), "i"(n)')
def imm1(name, op, t="__m128i"):
    mac(name, "a, n", "%s __r, __a = (a);" % t, '"movdqu xmm1, [%1]\\n ' + op + ' xmm0, xmm1, %2\\n movdqu [%0], xmm0"', '"r"(&__r), "r"(&__a), "i"(n)')
def imm2(name, op, t="__m128i"):
    mac(name, "a, b, n", "%s __r, __a = (a), __b = (b);" % t, '"movdqu xmm0, [%1]\\n movdqu xmm1, [%2]\\n ' + op + ' xmm0, xmm1, %3\\n movdqu [%0], xmm0"', R + ', "i"(n)')
INT = {"add_epi8": "paddb", "add_epi16": "paddw", "add_epi32": "paddd", "add_epi64": "paddq", "sub_epi8": "psubb", "sub_epi16": "psubw", "sub_epi32": "psubd", "sub_epi64": "psubq",
       "adds_epu8": "paddusb", "adds_epi16": "paddsw", "subs_epu8": "psubusb", "mullo_epi16": "pmullw", "mullo_epi32": "pmulld", "mulhi_epu16": "pmulhuw", "mul_epu32": "pmuludq", "madd_epi16": "pmaddwd",
       "maddubs_epi16": "pmaddubsw", "sad_epu8": "psadbw", "avg_epu8": "pavgb", "cmpeq_epi8": "pcmpeqb", "cmpeq_epi16": "pcmpeqw", "cmpeq_epi32": "pcmpeqd", "cmpgt_epi8": "pcmpgtb",
       "cmpgt_epi16": "pcmpgtw", "cmpgt_epi32": "pcmpgtd", "min_epu8": "pminub", "max_epu8": "pmaxub", "min_epi16": "pminsw", "max_epi16": "pmaxsw", "min_epi32": "pminsd", "max_epi32": "pmaxsd",
       "min_epu32": "pminud", "max_epu32": "pmaxud", "unpacklo_epi8": "punpcklbw", "unpackhi_epi8": "punpckhbw", "unpacklo_epi16": "punpcklwd", "unpackhi_epi16": "punpckhwd",
       "unpacklo_epi32": "punpckldq", "unpackhi_epi32": "punpckhdq", "unpacklo_epi64": "punpcklqdq", "unpackhi_epi64": "punpckhqdq", "packs_epi16": "packsswb", "packs_epi32": "packssdw",
       "packus_epi16": "packuswb", "packus_epi32": "packusdw", "shuffle_epi8": "pshufb"}
for n, op in INT.items(): bin128("_mm_" + n, op)
bin128("_mm_xor_si128", "pxor"); bin128("_mm_or_si128", "por"); bin128("_mm_and_si128", "pand"); bin128("_mm_andnot_si128", "pandn")
for n, op in (("aesenc", "aesenc"), ("aesenclast", "aesenclast"), ("aesdec", "aesdec"), ("aesdeclast", "aesdeclast")): bin128("_mm_%s_si128" % n, op)
un128("_mm_aesimc_si128", "aesimc"); un128("_mm_abs_epi32", "pabsd")
imm1("_mm_aeskeygenassist_si128", "aeskeygenassist"); imm1("_mm_shuffle_epi32", "pshufd"); imm1("_mm_shufflelo_epi16", "pshuflw"); imm1("_mm_shufflehi_epi16", "pshufhw")
imm2("_mm_clmulepi64_si128", "pclmulqdq"); imm2("_mm_alignr_epi8", "palignr"); imm2("_mm_blend_epi16", "pblendw"); imm2("_mm_sha1rnds4_epu32", "sha1rnds4")
for n, op in (("slli_epi16", "psllw"), ("slli_epi32", "pslld"), ("slli_epi64", "psllq"), ("srli_epi16", "psrlw"), ("srli_epi32", "psrld"), ("srli_epi64", "psrlq"), ("srai_epi16", "psraw"), ("srai_epi32", "psrad"),
              ("slli_si128", "pslldq"), ("srli_si128", "psrldq"), ("bslli_si128", "pslldq"), ("bsrli_si128", "psrldq")):
    shift128("_mm_" + n, op)
for n, op in (("sha256msg1_epu32", "sha256msg1"), ("sha256msg2_epu32", "sha256msg2"), ("sha1msg1_epu32", "sha1msg1"), ("sha1msg2_epu32", "sha1msg2"), ("sha1nexte_epu32", "sha1nexte")):
    bin128("_mm_" + n, op)
mac("_mm_sha256rnds2_epu32", "a, b, k", "__m128i __r, __a = (a), __b = (b), __k = (k);", '"movdqu xmm0, [%3]\\n movdqu xmm1, [%1]\\n movdqu xmm2, [%2]\\n sha256rnds2 xmm1, xmm2\\n movdqu [%0], xmm1"', R + ', "r"(&__k)')
# loads, stores, constants: plain C is enough
w("#define _mm_loadu_si128(p) (*(const __m128i *)(const void *)(p))")
w("#define _mm_load_si128(p) (*(const __m128i *)(const void *)(p))")
w("#define _mm_storeu_si128(p, v) ((void)(*(__m128i *)(void *)(p) = (v)))")
w("#define _mm_store_si128(p, v) ((void)(*(__m128i *)(void *)(p) = (v)))")
def fill(name, t, n, ctype, params, exprs):
    w("static inline %s %s(%s) { %s __r; %s *__e = (%s *)(void *)&__r; %s return __r; }" % (t, name, params, t, ctype, ctype, " ".join("__e[%d] = %s;" % (i, x) for i, x in enumerate(exprs))))
for bits, t in ((128, "__m128i"), (256, "__m256i")):
    pre = "_mm" if bits == 128 else "_mm256"
    w("static inline %s %s_setzero_si%d(void) { %s __r = {{0}}; return __r; }" % (t, pre, bits, t))
    for el, ctype, suf in ((8, "char", "epi8"), (16, "short", "epi16"), (32, "int", "epi32"), (64, "long long", "epi64x")):
        n = bits // el
        ps = ", ".join("%s e%d" % (ctype, i) for i in range(n - 1, -1, -1))
        fill("%s_set_%s" % (pre, suf), t, n, ctype, ps, ["e%d" % i for i in range(n)])
        fill("%s_set1_%s" % (pre, suf), t, n, ctype, "%s x" % ctype, ["x"] * n)
    ps = ", ".join("int e%d" % i for i in range(bits // 32))
    fill("%s_setr_epi32" % pre, t, bits // 32, "int", ps, ["e%d" % i for i in range(bits // 32)])
w("static inline __m128i _mm_cvtsi32_si128(int x) { return _mm_set_epi32(0, 0, 0, x); }")
w("static inline __m128i _mm_cvtsi64_si128(long long x) { return _mm_set_epi64x(0, x); }")
w("static inline int _mm_cvtsi128_si32(__m128i a) { return *(int *)(void *)&a; }")
w("static inline long long _mm_cvtsi128_si64(__m128i a) { return a.__v[0]; }")
w("#define _mm_extract_epi32(a, n) ({ __m128i __a = (a); ((int *)(void *)&__a)[(n) & 3]; })")
w("#define _mm_extract_epi64(a, n) ({ __m128i __a = (a); __a.__v[(n) & 1]; })")
w("#define _mm_insert_epi32(a, x, n) ({ __m128i __a = (a); ((int *)(void *)&__a)[(n) & 3] = (x); __a; })")
w("#define _mm_insert_epi64(a, x, n) ({ __m128i __a = (a); __a.__v[(n) & 1] = (x); __a; })")
mac("_mm_movemask_epi8", "a", "int __r; __m128i __a = (a);", '"movdqu xmm0, [%1]\\n pmovmskb eax, xmm0\\n mov [%0], eax"', '"r"(&__r), "r"(&__a)')
w("#define _mm_testz_si128(a, b) ({ __m128i __t = _mm_and_si128(a, b); (__t.__v[0] | __t.__v[1]) == 0; })")
# float / double
for suf, t in (("ps", "__m128"), ("pd", "__m128d")):
    for n in ("add", "sub", "mul", "div", "min", "max", "and", "or", "xor", "andnot"):
        bin128("_mm_%s_%s" % (n, suf), ("andn" if n == "andnot" else n) + suf, t)
    un128("_mm_sqrt_" + suf, "sqrt" + suf, t)
    c = "float" if suf == "ps" else "double"
    n = 4 if suf == "ps" else 2
    for bits, tt, pre, k in ((128, t, "_mm", n), (256, t.replace("128", "256"), "_mm256", 2 * n)):
        w("#define %s_loadu_%s(p) (*(const %s *)(const void *)(p))" % (pre, suf, tt))
        w("#define %s_load_%s(p) (*(const %s *)(const void *)(p))" % (pre, suf, tt))
        w("#define %s_storeu_%s(p, v) ((void)(*(%s *)(void *)(p) = (v)))" % (pre, suf, tt))
        w("#define %s_store_%s(p, v) ((void)(*(%s *)(void *)(p) = (v)))" % (pre, suf, tt))
        fill("%s_set1_%s" % (pre, suf), tt, k, c, "%s x" % c, ["x"] * k)
        fill("%s_set_%s" % (pre, suf), tt, k, c, ", ".join("%s e%d" % (c, i) for i in range(k - 1, -1, -1)), ["e%d" % i for i in range(k)])
        w("static inline %s %s_setzero_%s(void) { %s __r = {{0}}; return __r; }" % (tt, pre, suf, tt))
# ---- 256-bit (VEX; vzeroupper after each: nothing lives in a ymm register between intrinsics) ----
def bin256(name, op, t="__m256i"):
    mac(name, "a, b", "%s __r, __a = (a), __b = (b);" % t, '"vmovdqu ymm0, [%1]\\n vmovdqu ymm1, [%2]\\n ' + op + ' ymm0, ymm0, ymm1\\n vmovdqu [%0], ymm0\\n vzeroupper"', R)
for n in ("add_epi8", "add_epi16", "add_epi32", "add_epi64", "sub_epi8", "sub_epi16", "sub_epi32", "sub_epi64", "mullo_epi16", "mullo_epi32", "mul_epu32", "cmpeq_epi8", "cmpeq_epi16", "cmpeq_epi32",
          "cmpgt_epi32", "min_epu32", "max_epu32", "min_epi32", "max_epi32", "unpacklo_epi32", "unpackhi_epi32", "unpacklo_epi64", "unpackhi_epi64", "shuffle_epi8"):
    bin256("_mm256_" + n, "v" + INT[n])
bin256("_mm256_xor_si256", "vpxor"); bin256("_mm256_or_si256", "vpor"); bin256("_mm256_and_si256", "vpand"); bin256("_mm256_andnot_si256", "vpandn")
bin256("_mm256_permutevar8x32_epi32_", "vpermd")
w("#define _mm256_permutevar8x32_epi32(a, idx) _mm256_permutevar8x32_epi32_(idx, a)")
for suf, t in (("ps", "__m256"), ("pd", "__m256d")):
    for n in ("add", "sub", "mul", "div", "min", "max", "and", "or", "xor"):
        if not (suf == "pd" and n == "or"): bin256("_mm256_%s_%s" % (n, suf), "v%s%s" % (n, suf), t)
    mac("_mm256_fmadd_" + suf, "a, b, c", "%s __r = (c), __a = (a), __b = (b);" % t, '"vmovdqu ymm0, [%0]\\n vmovdqu ymm1, [%1]\\n vmovdqu ymm2, [%2]\\n vfmadd231' + suf + ' ymm0, ymm1, ymm2\\n vmovdqu [%0], ymm0\\n vzeroupper"', R)
def imm256(name, op, n_ops, t="__m256i"):
    if n_ops == 1:
        mac(name, "a, n", "%s __r, __a = (a);" % t, '"vmovdqu ymm1, [%1]\\n ' + op + ' ymm0, ymm1, %2\\n vmovdqu [%0], ymm0\\n vzeroupper"', '"r"(&__r), "r"(&__a), "i"(n)')
    else:
        mac(name, "a, b, n", "%s __r, __a = (a), __b = (b);" % t, '"vmovdqu ymm0, [%1]\\n vmovdqu ymm1, [%2]\\n ' + op + ' ymm0, ymm0, ymm1, %3\\n vmovdqu [%0], ymm0\\n vzeroupper"', R + ', "i"(n)')
imm256("_mm256_shuffle_epi32", "vpshufd", 1); imm256("_mm256_permute4x64_epi64", "vpermq", 1)
imm256("_mm256_permute2x128_si256", "vperm2i128", 2); imm256("_mm256_blend_epi32", "vpblendd", 2); imm256("_mm256_alignr_epi8", "vpalignr", 2)
for n, op in (("slli_epi16", "vpsllw"), ("slli_epi32", "vpslld"), ("slli_epi64", "vpsllq"), ("srli_epi16", "vpsrlw"), ("srli_epi32", "vpsrld"), ("srli_epi64", "vpsrlq"), ("srai_epi32", "vpsrad")):
    mac("_mm256_" + n, "a, n", "__m256i __r, __a = (a);", '"vmovdqu ymm1, [%1]\\n ' + op + ' ymm0, ymm1, %2\\n vmovdqu [%0], ymm0\\n vzeroupper"', '"r"(&__r), "r"(&__a), "i"(n)')
w("#define _mm256_loadu_si256(p) (*(const __m256i *)(const void *)(p))")
w("#define _mm256_load_si256(p) (*(const __m256i *)(const void *)(p))")
w("#define _mm256_storeu_si256(p, v) ((void)(*(__m256i *)(void *)(p) = (v)))")
w("#define _mm256_store_si256(p, v) ((void)(*(__m256i *)(void *)(p) = (v)))")
w("static inline __m128i _mm256_castsi256_si128(__m256i a) { __m128i __r = {{a.__v[0], a.__v[1]}}; return __r; }")
w("#define _mm256_extracti128_si256(a, n) ({ __m256i __a = (a); __m128i __r = {{__a.__v[2 * ((n) & 1)], __a.__v[2 * ((n) & 1) + 1]}}; __r; })")
w("#define _mm256_inserti128_si256(a, b, n) ({ __m256i __a = (a); __m128i __b = (b); __a.__v[2 * ((n) & 1)] = __b.__v[0]; __a.__v[2 * ((n) & 1) + 1] = __b.__v[1]; __a; })")
w("#define _mm256_zeroupper() ((void)0)")
w("#endif")
# <cpuid.h> lives in gcc's own directory, so a hosted build needs one from here
w("//# cpuid.h")
w("#ifndef __LPCC_CPUID")
w("#define __LPCC_CPUID")
w('#define __cpuid_count(leaf, sub, a, b, c, d) __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(leaf), "c"(sub))')
w("#define __cpuid(leaf, a, b, c, d) __cpuid_count(leaf, 0, a, b, c, d)")
w("static inline unsigned __get_cpuid_max(unsigned ext, unsigned *sig) { unsigned a, b, c, d; __cpuid(ext, a, b, c, d); if (sig) *sig = b; return a; }")
w("static inline int __get_cpuid_count(unsigned leaf, unsigned sub, unsigned *a, unsigned *b, unsigned *c, unsigned *d) { if (__get_cpuid_max(leaf & 0x80000000u, 0) < leaf) return 0; __cpuid_count(leaf, sub, *a, *b, *c, *d); return 1; }")
w("static inline int __get_cpuid(unsigned leaf, unsigned *a, unsigned *b, unsigned *c, unsigned *d) { return __get_cpuid_count(leaf, 0, a, b, c, d); }")
w("#endif")
open("lpcc/cc/immintrin_head.h", "w").write("\n".join(out) + "\n")
