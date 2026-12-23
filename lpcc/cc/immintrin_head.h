//# immintrin.h
#ifndef __LPCC_IMMINTRIN
#define __LPCC_IMMINTRIN
typedef struct __m128i { _Alignas(16) long long __lpv[2]; } __m128i;
typedef struct __m128 { _Alignas(16) float __lpv[4]; } __m128;
typedef struct __m128d { _Alignas(16) double __lpv[2]; } __m128d;
typedef struct __m256i { _Alignas(16) long long __v[4]; } __m256i;
typedef struct __m256 { _Alignas(16) float __v[8]; } __m256;
typedef struct __m256d { _Alignas(16) double __v[4]; } __m256d;
typedef __m128i __m128i_u; typedef __m256i __m256i_u;
#define _MM_SHUFFLE(z, y, x, w) (((z) << 6) | ((y) << 4) | ((x) << 2) | (w))
#define _mm_add_epi8(a, b) __lp_v_paddb(a, b)
#define _mm_add_epi16(a, b) __lp_v_paddw(a, b)
#define _mm_add_epi32(a, b) __lp_v_paddd(a, b)
#define _mm_add_epi64(a, b) __lp_v_paddq(a, b)
#define _mm_sub_epi8(a, b) __lp_v_psubb(a, b)
#define _mm_sub_epi16(a, b) __lp_v_psubw(a, b)
#define _mm_sub_epi32(a, b) __lp_v_psubd(a, b)
#define _mm_sub_epi64(a, b) __lp_v_psubq(a, b)
#define _mm_adds_epu8(a, b) __lp_v_paddusb(a, b)
#define _mm_adds_epi16(a, b) __lp_v_paddsw(a, b)
#define _mm_subs_epu8(a, b) __lp_v_psubusb(a, b)
#define _mm_mullo_epi16(a, b) __lp_v_pmullw(a, b)
#define _mm_mullo_epi32(a, b) __lp_v_pmulld(a, b)
#define _mm_mulhi_epu16(a, b) __lp_v_pmulhuw(a, b)
#define _mm_mul_epu32(a, b) __lp_v_pmuludq(a, b)
#define _mm_madd_epi16(a, b) __lp_v_pmaddwd(a, b)
#define _mm_maddubs_epi16(a, b) __lp_v_pmaddubsw(a, b)
#define _mm_sad_epu8(a, b) __lp_v_psadbw(a, b)
#define _mm_avg_epu8(a, b) __lp_v_pavgb(a, b)
#define _mm_cmpeq_epi8(a, b) __lp_v_pcmpeqb(a, b)
#define _mm_cmpeq_epi16(a, b) __lp_v_pcmpeqw(a, b)
#define _mm_cmpeq_epi32(a, b) __lp_v_pcmpeqd(a, b)
#define _mm_cmpgt_epi8(a, b) __lp_v_pcmpgtb(a, b)
#define _mm_cmpgt_epi16(a, b) __lp_v_pcmpgtw(a, b)
#define _mm_cmpgt_epi32(a, b) __lp_v_pcmpgtd(a, b)
#define _mm_min_epu8(a, b) __lp_v_pminub(a, b)
#define _mm_max_epu8(a, b) __lp_v_pmaxub(a, b)
#define _mm_min_epi16(a, b) __lp_v_pminsw(a, b)
#define _mm_max_epi16(a, b) __lp_v_pmaxsw(a, b)
#define _mm_min_epi32(a, b) __lp_v_pminsd(a, b)
#define _mm_max_epi32(a, b) __lp_v_pmaxsd(a, b)
#define _mm_min_epu32(a, b) __lp_v_pminud(a, b)
#define _mm_max_epu32(a, b) __lp_v_pmaxud(a, b)
#define _mm_unpacklo_epi8(a, b) __lp_v_punpcklbw(a, b)
#define _mm_unpackhi_epi8(a, b) __lp_v_punpckhbw(a, b)
#define _mm_unpacklo_epi16(a, b) __lp_v_punpcklwd(a, b)
#define _mm_unpackhi_epi16(a, b) __lp_v_punpckhwd(a, b)
#define _mm_unpacklo_epi32(a, b) __lp_v_punpckldq(a, b)
#define _mm_unpackhi_epi32(a, b) __lp_v_punpckhdq(a, b)
#define _mm_unpacklo_epi64(a, b) __lp_v_punpcklqdq(a, b)
#define _mm_unpackhi_epi64(a, b) __lp_v_punpckhqdq(a, b)
#define _mm_packs_epi16(a, b) __lp_v_packsswb(a, b)
#define _mm_packs_epi32(a, b) __lp_v_packssdw(a, b)
#define _mm_packus_epi16(a, b) __lp_v_packuswb(a, b)
#define _mm_packus_epi32(a, b) __lp_v_packusdw(a, b)
#define _mm_shuffle_epi8(a, b) __lp_v_pshufb(a, b)
#define _mm_xor_si128(a, b) __lp_v_pxor(a, b)
#define _mm_or_si128(a, b) __lp_v_por(a, b)
#define _mm_and_si128(a, b) __lp_v_pand(a, b)
#define _mm_andnot_si128(a, b) __lp_v_pandn(a, b)
#define _mm_aesenc_si128(a, b) __lp_v_aesenc(a, b)
#define _mm_aesenclast_si128(a, b) __lp_v_aesenclast(a, b)
#define _mm_aesdec_si128(a, b) __lp_v_aesdec(a, b)
#define _mm_aesdeclast_si128(a, b) __lp_v_aesdeclast(a, b)
#define _mm_aesimc_si128(a) __lp_v_aesimc(a)
#define _mm_abs_epi32(a) __lp_v_pabsd(a)
#define _mm_aeskeygenassist_si128(a, n) __lp_v_aeskeygenassist(a, n)
#define _mm_shuffle_epi32(a, n) __lp_v_pshufd(a, n)
#define _mm_shufflelo_epi16(a, n) __lp_v_pshuflw(a, n)
#define _mm_shufflehi_epi16(a, n) __lp_v_pshufhw(a, n)
#define _mm_clmulepi64_si128(a, b, n) __lp_v_pclmulqdq(a, b, n)
#define _mm_alignr_epi8(a, b, n) __lp_v_palignr(a, b, n)
#define _mm_blend_epi16(a, b, n) __lp_v_pblendw(a, b, n)
#define _mm_sha1rnds4_epu32(a, b, n) __lp_v_sha1rnds4(a, b, n)
#define _mm_slli_epi16(a, n) __lp_v_psllw(a, n)
#define _mm_slli_epi32(a, n) __lp_v_pslld(a, n)
#define _mm_slli_epi64(a, n) __lp_v_psllq(a, n)
#define _mm_srli_epi16(a, n) __lp_v_psrlw(a, n)
#define _mm_srli_epi32(a, n) __lp_v_psrld(a, n)
#define _mm_srli_epi64(a, n) __lp_v_psrlq(a, n)
#define _mm_srai_epi16(a, n) __lp_v_psraw(a, n)
#define _mm_srai_epi32(a, n) __lp_v_psrad(a, n)
#define _mm_slli_si128(a, n) __lp_v_pslldq(a, n)
#define _mm_srli_si128(a, n) __lp_v_psrldq(a, n)
#define _mm_bslli_si128(a, n) __lp_v_pslldq(a, n)
#define _mm_bsrli_si128(a, n) __lp_v_psrldq(a, n)
#define _mm_sha256msg1_epu32(a, b) __lp_v_sha256msg1(a, b)
#define _mm_sha256msg2_epu32(a, b) __lp_v_sha256msg2(a, b)
#define _mm_sha1msg1_epu32(a, b) __lp_v_sha1msg1(a, b)
#define _mm_sha1msg2_epu32(a, b) __lp_v_sha1msg2(a, b)
#define _mm_sha1nexte_epu32(a, b) __lp_v_sha1nexte(a, b)
#define _mm_sha256rnds2_epu32(a, b, k) __lp_v_sha256rnds2(a, b, k)
#define _mm_loadu_si128(p) __lp_v_load((const __m128i *)(const void *)(p))
#define _mm_load_si128(p) __lp_v_load((const __m128i *)(const void *)(p))
#define _mm_storeu_si128(p, v) __lp_v_store((__m128i *)(void *)(p), (v))
#define _mm_store_si128(p, v) __lp_v_store((__m128i *)(void *)(p), (v))
static inline __m128i _mm_setzero_si128(void) { __m128i __r = {{0}}; return __r; }
static inline __m128i _mm_set_epi8(char e15, char e14, char e13, char e12, char e11, char e10, char e9, char e8, char e7, char e6, char e5, char e4, char e3, char e2, char e1, char e0) { __m128i __r; char *__e = (char *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; __e[4] = e4; __e[5] = e5; __e[6] = e6; __e[7] = e7; __e[8] = e8; __e[9] = e9; __e[10] = e10; __e[11] = e11; __e[12] = e12; __e[13] = e13; __e[14] = e14; __e[15] = e15; return __r; }
static inline __m128i _mm_set1_epi8(char x) { __m128i __r; char *__e = (char *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; __e[4] = x; __e[5] = x; __e[6] = x; __e[7] = x; __e[8] = x; __e[9] = x; __e[10] = x; __e[11] = x; __e[12] = x; __e[13] = x; __e[14] = x; __e[15] = x; return __r; }
static inline __m128i _mm_set_epi16(short e7, short e6, short e5, short e4, short e3, short e2, short e1, short e0) { __m128i __r; short *__e = (short *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; __e[4] = e4; __e[5] = e5; __e[6] = e6; __e[7] = e7; return __r; }
static inline __m128i _mm_set1_epi16(short x) { __m128i __r; short *__e = (short *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; __e[4] = x; __e[5] = x; __e[6] = x; __e[7] = x; return __r; }
static inline __m128i _mm_set_epi32(int e3, int e2, int e1, int e0) { __m128i __r; int *__e = (int *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; return __r; }
static inline __m128i _mm_set1_epi32(int x) { __m128i __r; int *__e = (int *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; return __r; }
static inline __m128i _mm_set_epi64x(long long e1, long long e0) { __m128i __r; long long *__e = (long long *)(void *)&__r; __e[0] = e0; __e[1] = e1; return __r; }
static inline __m128i _mm_set1_epi64x(long long x) { __m128i __r; long long *__e = (long long *)(void *)&__r; __e[0] = x; __e[1] = x; return __r; }
static inline __m128i _mm_setr_epi32(int e0, int e1, int e2, int e3) { __m128i __r; int *__e = (int *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; return __r; }
static inline __m256i _mm256_setzero_si256(void) { __m256i __r = {{0}}; return __r; }
static inline __m256i _mm256_set_epi8(char e31, char e30, char e29, char e28, char e27, char e26, char e25, char e24, char e23, char e22, char e21, char e20, char e19, char e18, char e17, char e16, char e15, char e14, char e13, char e12, char e11, char e10, char e9, char e8, char e7, char e6, char e5, char e4, char e3, char e2, char e1, char e0) { __m256i __r; char *__e = (char *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; __e[4] = e4; __e[5] = e5; __e[6] = e6; __e[7] = e7; __e[8] = e8; __e[9] = e9; __e[10] = e10; __e[11] = e11; __e[12] = e12; __e[13] = e13; __e[14] = e14; __e[15] = e15; __e[16] = e16; __e[17] = e17; __e[18] = e18; __e[19] = e19; __e[20] = e20; __e[21] = e21; __e[22] = e22; __e[23] = e23; __e[24] = e24; __e[25] = e25; __e[26] = e26; __e[27] = e27; __e[28] = e28; __e[29] = e29; __e[30] = e30; __e[31] = e31; return __r; }
static inline __m256i _mm256_set1_epi8(char x) { __m256i __r; char *__e = (char *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; __e[4] = x; __e[5] = x; __e[6] = x; __e[7] = x; __e[8] = x; __e[9] = x; __e[10] = x; __e[11] = x; __e[12] = x; __e[13] = x; __e[14] = x; __e[15] = x; __e[16] = x; __e[17] = x; __e[18] = x; __e[19] = x; __e[20] = x; __e[21] = x; __e[22] = x; __e[23] = x; __e[24] = x; __e[25] = x; __e[26] = x; __e[27] = x; __e[28] = x; __e[29] = x; __e[30] = x; __e[31] = x; return __r; }
static inline __m256i _mm256_set_epi16(short e15, short e14, short e13, short e12, short e11, short e10, short e9, short e8, short e7, short e6, short e5, short e4, short e3, short e2, short e1, short e0) { __m256i __r; short *__e = (short *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; __e[4] = e4; __e[5] = e5; __e[6] = e6; __e[7] = e7; __e[8] = e8; __e[9] = e9; __e[10] = e10; __e[11] = e11; __e[12] = e12; __e[13] = e13; __e[14] = e14; __e[15] = e15; return __r; }
static inline __m256i _mm256_set1_epi16(short x) { __m256i __r; short *__e = (short *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; __e[4] = x; __e[5] = x; __e[6] = x; __e[7] = x; __e[8] = x; __e[9] = x; __e[10] = x; __e[11] = x; __e[12] = x; __e[13] = x; __e[14] = x; __e[15] = x; return __r; }
static inline __m256i _mm256_set_epi32(int e7, int e6, int e5, int e4, int e3, int e2, int e1, int e0) { __m256i __r; int *__e = (int *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; __e[4] = e4; __e[5] = e5; __e[6] = e6; __e[7] = e7; return __r; }
static inline __m256i _mm256_set1_epi32(int x) { __m256i __r; int *__e = (int *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; __e[4] = x; __e[5] = x; __e[6] = x; __e[7] = x; return __r; }
static inline __m256i _mm256_set_epi64x(long long e3, long long e2, long long e1, long long e0) { __m256i __r; long long *__e = (long long *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; return __r; }
static inline __m256i _mm256_set1_epi64x(long long x) { __m256i __r; long long *__e = (long long *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; return __r; }
static inline __m256i _mm256_setr_epi32(int e0, int e1, int e2, int e3, int e4, int e5, int e6, int e7) { __m256i __r; int *__e = (int *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; __e[4] = e4; __e[5] = e5; __e[6] = e6; __e[7] = e7; return __r; }
static inline __m128i _mm_cvtsi32_si128(int x) { return _mm_set_epi32(0, 0, 0, x); }
static inline __m128i _mm_cvtsi64_si128(long long x) { return _mm_set_epi64x(0, x); }
static inline int _mm_cvtsi128_si32(__m128i a) { return *(int *)(void *)&a; }
static inline long long _mm_cvtsi128_si64(__m128i a) { return a.__lpv[0]; }
#define _mm_extract_epi32(a, n) ({ __m128i __a = (a); ((int *)(void *)&__a)[(n) & 3]; })
#define _mm_extract_epi64(a, n) ({ __m128i __a = (a); __a.__lpv[(n) & 1]; })
#define _mm_insert_epi32(a, x, n) ({ __m128i __a = (a); ((int *)(void *)&__a)[(n) & 3] = (x); __a; })
#define _mm_insert_epi64(a, x, n) ({ __m128i __a = (a); __a.__lpv[(n) & 1] = (x); __a; })
#define _mm_movemask_epi8(a) ({ int __r; __m128i __a = (a); __asm__ volatile(".intel_syntax\n" "movdqu xmm0, [%1]\n pmovmskb eax, xmm0\n mov [%0], eax" :: "r"(&__r), "r"(&__a) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm_testz_si128(a, b) ({ __m128i __t = _mm_and_si128(a, b); (__t.__lpv[0] | __t.__lpv[1]) == 0; })
#define _mm_add_ps(a, b) __lp_v_addps(a, b)
#define _mm_sub_ps(a, b) __lp_v_subps(a, b)
#define _mm_mul_ps(a, b) __lp_v_mulps(a, b)
#define _mm_div_ps(a, b) __lp_v_divps(a, b)
#define _mm_min_ps(a, b) __lp_v_minps(a, b)
#define _mm_max_ps(a, b) __lp_v_maxps(a, b)
#define _mm_and_ps(a, b) __lp_v_andps(a, b)
#define _mm_or_ps(a, b) __lp_v_orps(a, b)
#define _mm_xor_ps(a, b) __lp_v_xorps(a, b)
#define _mm_andnot_ps(a, b) __lp_v_andnps(a, b)
#define _mm_sqrt_ps(a) __lp_v_sqrtps(a)
#define _mm_loadu_ps(p) __lp_v_load((const __m128 *)(const void *)(p))
#define _mm_load_ps(p) __lp_v_load((const __m128 *)(const void *)(p))
#define _mm_storeu_ps(p, v) __lp_v_store((__m128 *)(void *)(p), (v))
#define _mm_store_ps(p, v) __lp_v_store((__m128 *)(void *)(p), (v))
static inline __m128 _mm_set1_ps(float x) { __m128 __r; float *__e = (float *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; return __r; }
static inline __m128 _mm_set_ps(float e3, float e2, float e1, float e0) { __m128 __r; float *__e = (float *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; return __r; }
static inline __m128 _mm_setzero_ps(void) { __m128 __r = {{0}}; return __r; }
#define _mm256_loadu_ps(p) (*(const __m256 *)(const void *)(p))
#define _mm256_load_ps(p) (*(const __m256 *)(const void *)(p))
#define _mm256_storeu_ps(p, v) ((void)(*(__m256 *)(void *)(p) = (v)))
#define _mm256_store_ps(p, v) ((void)(*(__m256 *)(void *)(p) = (v)))
static inline __m256 _mm256_set1_ps(float x) { __m256 __r; float *__e = (float *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; __e[4] = x; __e[5] = x; __e[6] = x; __e[7] = x; return __r; }
static inline __m256 _mm256_set_ps(float e7, float e6, float e5, float e4, float e3, float e2, float e1, float e0) { __m256 __r; float *__e = (float *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; __e[4] = e4; __e[5] = e5; __e[6] = e6; __e[7] = e7; return __r; }
static inline __m256 _mm256_setzero_ps(void) { __m256 __r = {{0}}; return __r; }
#define _mm_add_pd(a, b) __lp_v_addpd(a, b)
#define _mm_sub_pd(a, b) __lp_v_subpd(a, b)
#define _mm_mul_pd(a, b) __lp_v_mulpd(a, b)
#define _mm_div_pd(a, b) __lp_v_divpd(a, b)
#define _mm_min_pd(a, b) __lp_v_minpd(a, b)
#define _mm_max_pd(a, b) __lp_v_maxpd(a, b)
#define _mm_and_pd(a, b) __lp_v_andpd(a, b)
#define _mm_or_pd(a, b) __lp_v_orpd(a, b)
#define _mm_xor_pd(a, b) __lp_v_xorpd(a, b)
#define _mm_andnot_pd(a, b) __lp_v_andnpd(a, b)
#define _mm_sqrt_pd(a) __lp_v_sqrtpd(a)
#define _mm_loadu_pd(p) __lp_v_load((const __m128d *)(const void *)(p))
#define _mm_load_pd(p) __lp_v_load((const __m128d *)(const void *)(p))
#define _mm_storeu_pd(p, v) __lp_v_store((__m128d *)(void *)(p), (v))
#define _mm_store_pd(p, v) __lp_v_store((__m128d *)(void *)(p), (v))
static inline __m128d _mm_set1_pd(double x) { __m128d __r; double *__e = (double *)(void *)&__r; __e[0] = x; __e[1] = x; return __r; }
static inline __m128d _mm_set_pd(double e1, double e0) { __m128d __r; double *__e = (double *)(void *)&__r; __e[0] = e0; __e[1] = e1; return __r; }
static inline __m128d _mm_setzero_pd(void) { __m128d __r = {{0}}; return __r; }
#define _mm256_loadu_pd(p) (*(const __m256d *)(const void *)(p))
#define _mm256_load_pd(p) (*(const __m256d *)(const void *)(p))
#define _mm256_storeu_pd(p, v) ((void)(*(__m256d *)(void *)(p) = (v)))
#define _mm256_store_pd(p, v) ((void)(*(__m256d *)(void *)(p) = (v)))
static inline __m256d _mm256_set1_pd(double x) { __m256d __r; double *__e = (double *)(void *)&__r; __e[0] = x; __e[1] = x; __e[2] = x; __e[3] = x; return __r; }
static inline __m256d _mm256_set_pd(double e3, double e2, double e1, double e0) { __m256d __r; double *__e = (double *)(void *)&__r; __e[0] = e0; __e[1] = e1; __e[2] = e2; __e[3] = e3; return __r; }
static inline __m256d _mm256_setzero_pd(void) { __m256d __r = {{0}}; return __r; }
#define _mm256_add_epi8(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpaddb ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_add_epi16(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpaddw ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_add_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpaddd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_add_epi64(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpaddq ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_sub_epi8(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpsubb ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_sub_epi16(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpsubw ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_sub_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpsubd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_sub_epi64(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpsubq ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_mullo_epi16(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpmullw ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_mullo_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpmulld ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_mul_epu32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpmuludq ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_cmpeq_epi8(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpcmpeqb ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_cmpeq_epi16(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpcmpeqw ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_cmpeq_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpcmpeqd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_cmpgt_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpcmpgtd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_min_epu32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpminud ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_max_epu32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpmaxud ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_min_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpminsd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_max_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpmaxsd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_unpacklo_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpunpckldq ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_unpackhi_epi32(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpunpckhdq ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_unpacklo_epi64(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpunpcklqdq ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_unpackhi_epi64(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpunpckhqdq ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_shuffle_epi8(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpshufb ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_xor_si256(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpxor ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_or_si256(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpor ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_and_si256(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpand ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_andnot_si256(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpandn ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_permutevar8x32_epi32_(a, b) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpermd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_permutevar8x32_epi32(a, idx) _mm256_permutevar8x32_epi32_(idx, a)
#define _mm256_add_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vaddps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_sub_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vsubps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_mul_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vmulps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_div_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vdivps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_min_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vminps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_max_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vmaxps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_and_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vandps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_or_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vorps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_xor_ps(a, b) ({ __m256 __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vxorps ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_fmadd_ps(a, b, c) ({ __m256 __r = (c), __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%0]\n vmovdqu ymm1, [%1]\n vmovdqu ymm2, [%2]\n vfmadd231ps ymm0, ymm1, ymm2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_add_pd(a, b) ({ __m256d __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vaddpd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_sub_pd(a, b) ({ __m256d __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vsubpd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_mul_pd(a, b) ({ __m256d __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vmulpd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_div_pd(a, b) ({ __m256d __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vdivpd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_min_pd(a, b) ({ __m256d __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vminpd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_max_pd(a, b) ({ __m256d __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vmaxpd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_and_pd(a, b) ({ __m256d __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vandpd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_xor_pd(a, b) ({ __m256d __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vxorpd ymm0, ymm0, ymm1\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_fmadd_pd(a, b, c) ({ __m256d __r = (c), __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%0]\n vmovdqu ymm1, [%1]\n vmovdqu ymm2, [%2]\n vfmadd231pd ymm0, ymm1, ymm2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_shuffle_epi32(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpshufd ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_permute4x64_epi64(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpermq ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_permute2x128_si256(a, b, n) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vperm2i128 ymm0, ymm0, ymm1, %3\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_blend_epi32(a, b, n) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpblendd ymm0, ymm0, ymm1, %3\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_alignr_epi8(a, b, n) ({ __m256i __r, __a = (a), __b = (b); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm0, [%1]\n vmovdqu ymm1, [%2]\n vpalignr ymm0, ymm0, ymm1, %3\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "r"(&__b), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_slli_epi16(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpsllw ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_slli_epi32(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpslld ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_slli_epi64(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpsllq ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_srli_epi16(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpsrlw ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_srli_epi32(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpsrld ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_srli_epi64(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpsrlq ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_srai_epi32(a, n) ({ __m256i __r, __a = (a); __asm__ volatile(".intel_syntax\n" "vmovdqu ymm1, [%1]\n vpsrad ymm0, ymm1, %2\n vmovdqu [%0], ymm0\n vzeroupper" :: "r"(&__r), "r"(&__a), "i"(n) : "memory", "xmm0", "xmm1", "xmm2"); __r; })
#define _mm256_loadu_si256(p) (*(const __m256i *)(const void *)(p))
#define _mm256_load_si256(p) (*(const __m256i *)(const void *)(p))
#define _mm256_storeu_si256(p, v) ((void)(*(__m256i *)(void *)(p) = (v)))
#define _mm256_store_si256(p, v) ((void)(*(__m256i *)(void *)(p) = (v)))
static inline __m128i _mm256_castsi256_si128(__m256i a) { __m128i __r = {{a.__v[0], a.__v[1]}}; return __r; }
#define _mm256_extracti128_si256(a, n) ({ __m256i __a = (a); __m128i __r = {{__a.__v[2 * ((n) & 1)], __a.__v[2 * ((n) & 1) + 1]}}; __r; })
#define _mm256_inserti128_si256(a, b, n) ({ __m256i __a = (a); __m128i __b = (b); __a.__v[2 * ((n) & 1)] = __b.__lpv[0]; __a.__v[2 * ((n) & 1) + 1] = __b.__lpv[1]; __a; })
#define _mm256_zeroupper() ((void)0)
#endif
//# cpuid.h
#ifndef __LPCC_CPUID
#define __LPCC_CPUID
#define __cpuid_count(leaf, sub, a, b, c, d) __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(leaf), "c"(sub))
#define __cpuid(leaf, a, b, c, d) __cpuid_count(leaf, 0, a, b, c, d)
static inline unsigned __get_cpuid_max(unsigned ext, unsigned *sig) { unsigned a, b, c, d; __cpuid(ext, a, b, c, d); if (sig) *sig = b; return a; }
static inline int __get_cpuid_count(unsigned leaf, unsigned sub, unsigned *a, unsigned *b, unsigned *c, unsigned *d) { if (__get_cpuid_max(leaf & 0x80000000u, 0) < leaf) return 0; __cpuid_count(leaf, sub, *a, *b, *c, *d); return 1; }
static inline int __get_cpuid(unsigned leaf, unsigned *a, unsigned *b, unsigned *c, unsigned *d) { return __get_cpuid_count(leaf, 0, a, b, c, d); }
#endif
