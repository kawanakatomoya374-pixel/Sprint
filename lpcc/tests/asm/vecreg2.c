/* vector locals in registers (up to twelve), calls with float arguments, nested operands; expected output from gcc intrinsics */
#include <stdio.h>
typedef struct { long long __lpv[2]; } V;
typedef struct { V a; int n; } W;
static long long data[64];
static volatile double sink;
static void noise(void) { double a = 1.5, b = sink + 2; for (int i = 0; i < 3; i++) { a = a * b + i; b = b + a / 3; } sink = a + b; }
static V pass_it(V a, V b) { noise(); V r; r.__lpv[0] = a.__lpv[0] ^ b.__lpv[1]; r.__lpv[1] = a.__lpv[1] + b.__lpv[0]; return r; }
static V pass_f(V a, double p, double q, double r, double s, double t, double u, double v, double w, V b) { V z; z.__lpv[0] = a.__lpv[0] + (long long)(p*3+q*5+r*7+s); z.__lpv[1] = b.__lpv[1] ^ (long long)(t+u*11+v*13+w*17); noise(); return z; }
static void f3000(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  V v8 = __lp_v_load(data + 24);
  V v9 = __lp_v_load(data + 27);
  V v10 = __lp_v_load(data + 30);
  V v11 = __lp_v_load(data + 33);
  V v12 = __lp_v_load(data + 36);
  v1 = __lp_v_punpckldq(v10, __lp_v_pslldq(v8, 11));
  v3 = __lp_v_pslldq(__lp_v_pshufd(__lp_v_pshufd(v12, 186), 196), 4);
  for (int i0 = 0; i0 < 3; i0++) { noise(); v11 = __lp_v_pslldq(__lp_v_pslldq((data[8] & 1 ? v8 : v1), 2), 11); }
  v9 = v8;
  v7 = __lp_v_palignr(__lp_v_pclmulqdq((data[34] & 1 ? v3 : v8), v5, 5), __lp_v_pmuludq(v3, v3), 5);
  v10 = __lp_v_aesenc(v3, __lp_v_psubd(v0, __lp_v_pshufd(v2, 148)));
  v11 = __lp_v_psrld(__lp_v_palignr(__lp_v_palignr(v2, v6, 0), __lp_v_load(data + 20), 1), 2);
  v8 = __lp_v_aesenc(__lp_v_punpckhqdq(v9, v1), __lp_v_por(v12, __lp_v_pand(v2, v1)));
  noise();
  if (data[0] & 2) { { V t = v9; V u = t; v7 = u; } } else { v10 = v12; }
  v4 = __lp_v_punpcklqdq(__lp_v_pshufd(__lp_v_paddb(v5, v4), 29), __lp_v_paddd(__lp_v_pcmpeqd(v2, v0), __lp_v_punpckhdq(v5, v5)));
  for (int i0 = 0; i0 < 3; i0++) { v9 = v6; { W w; w.a = __lp_v_palignr(__lp_v_pshufd(__lp_v_punpckhdq(v3, v4), 133), __lp_v_aesdec(v4, __lp_v_punpckldq(v7, v11)), 16); w.n = 1; v9 = w.a; arr[1] = w.a; v2 = __lp_v_pxor(arr[1], v9); } }
  v8 = __lp_v_punpckhqdq(__lp_v_pshufd(__lp_v_aesdec(v12, v7), 4), v6);
  v5 = __lp_v_pshufb(__lp_v_punpckldq(__lp_v_punpckhqdq(v8, v11), __lp_v_psrld(v2, 14)), __lp_v_psrld(__lp_v_pxor(v1, v12), 13));
  v1 = v7;
  { W w; w.a = __lp_v_aesdec(__lp_v_aesdec(v2, __lp_v_palignr(v12, v12, 1)), __lp_v_pslld(__lp_v_pxor(v0, v11), 5)); w.n = 1; v8 = w.a; arr[1] = w.a; v8 = __lp_v_pxor(arr[1], v6); }
  v8 = __lp_v_por(v2, __lp_v_palignr(v1, __lp_v_pslld(v11, 4), 1));
  v0 = __lp_v_pxor(v9, __lp_v_pclmulqdq(__lp_v_pclmulqdq(v4, v8, 1), v8, 5));
  v6 = v0;
  { V m; m = __lp_v_pclmulqdq(__lp_v_pand(__lp_v_punpckhdq(v6, v7), __lp_v_psrld(v0, 1)), __lp_v_load(data + 32), 0); data[3] += m.__lpv[1]; v1 = m; }
  noise();
  __lp_v_store(data + 6, v8);
  { V m; m = v0; data[3] += m.__lpv[1]; v7 = m; }
  { V t = __lp_v_psubd(__lp_v_pslld(__lp_v_punpcklqdq(v7, v5), 10), __lp_v_psrld(__lp_v_load(data + 16), 2)); V u = t; v5 = u; }
  { V m; m = v9; data[3] += m.__lpv[1]; v5 = m; }
  v4 = (data[2] & 1 ? __lp_v_pand(__lp_v_pmuludq(v5, v0), __lp_v_pslldq(v7, 12)) : __lp_v_psubd(__lp_v_paddb(v1, v12), v4));
  noise();
  noise();
  v9 = __lp_v_paddq(__lp_v_pshufd(__lp_v_load(data + 19), 137), __lp_v_pshufb(__lp_v_pclmulqdq(v5, v3, 5), __lp_v_pand(v9, v6)));
  if (data[25] & 2) { v12 = v5; } else { noise(); }
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
  __lp_v_store(data + 16, v8);
  __lp_v_store(data + 18, v9);
  __lp_v_store(data + 20, v10);
  __lp_v_store(data + 22, v11);
  __lp_v_store(data + 24, v12);
}
static void f3001(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  __lp_v_store(data + 9, __lp_v_pmuludq((data[22] & 1 ? __lp_v_pshufd(v7, 145) : pass_f(v5, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v1)), pass_f(__lp_v_pshufd(v0, 224), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_paddb(v7, v5))));
  { V m; m = __lp_v_punpckhdq(pass_f(__lp_v_punpcklqdq(v2, v1), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_pslldq(v5, 13)), v6); data[3] += m.__lpv[1]; v4 = m; }
  if (data[37] & 2) { for (int i1 = 0; i1 < 3; i1++) { { V t = v4; V u = t; v2 = u; } { W w; w.a = __lp_v_pslld(__lp_v_pshufd(__lp_v_paddb(v0, v3), 108), 2); w.n = 1; v5 = w.a; arr[1] = w.a; v4 = __lp_v_pxor(arr[1], v3); } } } else { if (data[24] & 2) { { V t = __lp_v_pcmpeqd(__lp_v_punpcklqdq(__lp_v_pmuludq(v5, v5), v4), __lp_v_pshufd(__lp_v_paddb(v6, v1), 102)); V u = t; v0 = u; } } else { v5 = v5; } }
  v4 = __lp_v_pxor(__lp_v_psrld(__lp_v_palignr(v1, v0, 1), 10), v1);
  v6 = v5;
  { W w; w.a = pass_it(v4, __lp_v_psubd(__lp_v_psrld(v4, 2), __lp_v_load(data + 35))); w.n = 1; v0 = w.a; arr[1] = w.a; v5 = __lp_v_pxor(arr[1], v3); }
  v7 = (data[31] & 1 ? __lp_v_punpckldq(__lp_v_paddb(v4, v3), __lp_v_pshufd(v2, 51)) : __lp_v_psrld(v0, 10));
  { V m; m = v4; data[3] += m.__lpv[1]; v6 = m; }
  v6 = __lp_v_pshufd(v6, 92);
  { V t = v5; V u = t; v2 = u; }
  __lp_v_store(data + 25, __lp_v_pxor(__lp_v_palignr(v6, v1, 0), __lp_v_pand(pass_f(v0, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v0), (data[38] & 1 ? v6 : v1))));
  v0 = pass_it(__lp_v_pmuludq(__lp_v_pshufd(v7, 134), v5), __lp_v_punpckhqdq(__lp_v_aesenc(v7, v5), __lp_v_pmuludq(v3, v7)));
  v3 = __lp_v_pshufd(v4, 69);
  { V m; m = __lp_v_pslld(__lp_v_por(__lp_v_por(v1, v6), v6), 5); data[3] += m.__lpv[1]; v0 = m; }
  v4 = v2;
  v5 = (data[7] & 1 ? v2 : __lp_v_aesdec(__lp_v_palignr(v2, v4, 1), v1));
  { V m; m = __lp_v_pmuludq(__lp_v_aesdec(__lp_v_punpckldq(v7, v4), v3), v4); data[3] += m.__lpv[1]; v6 = m; }
  v2 = __lp_v_load(data + 35);
  v0 = v2;
  v1 = __lp_v_paddd((data[0] & 1 ? v4 : __lp_v_pclmulqdq(v6, v6, 1)), __lp_v_pslld(__lp_v_pslldq(v7, 12), 13));
  v7 = __lp_v_paddb(__lp_v_pmuludq(__lp_v_pand(v0, v5), pass_f(v3, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v3)), __lp_v_punpckldq(__lp_v_pslldq(v3, 13), __lp_v_pclmulqdq(v0, v6, 17)));
  { V t = (data[26] & 1 ? __lp_v_psrld(__lp_v_pshufb(v0, v4), 10) : v0); V u = t; v2 = u; }
  for (int i0 = 0; i0 < 3; i0++) { v5 = __lp_v_pslldq(v7, 5); v2 = __lp_v_aesdec(__lp_v_pslldq(pass_it(v7, v4), 10), __lp_v_pshufd(__lp_v_aesenc(v2, v1), 122)); }
  if (data[20] & 2) { if (data[3] & 2) { v6 = v3; } else { v4 = v3; } } else { v1 = v1; }
  for (int i0 = 0; i0 < 3; i0++) { v0 = v5; v7 = v4; }
  v5 = v4;
  v0 = __lp_v_pmuludq(__lp_v_pshufd(__lp_v_psrld(v1, 5), 51), v4);
  v4 = __lp_v_pslld(__lp_v_pmuludq((data[32] & 1 ? v6 : v6), v6), 11);
  { V t = __lp_v_pcmpeqd(__lp_v_palignr(v5, __lp_v_pshufb(v6, v6), 17), __lp_v_pshufd(v4, 214)); V u = t; v3 = u; }
  v0 = v7;
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
}
static void f3002(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  for (int i0 = 0; i0 < 3; i0++) { { V t = v3; V u = t; v3 = u; } for (int i1 = 0; i1 < 3; i1++) { { V t = v0; V u = t; v2 = u; } v3 = __lp_v_psubd(v3, __lp_v_aesenc(__lp_v_pslldq(v0, 2), __lp_v_aesenc(v3, v0))); } }
  v0 = __lp_v_paddb(v0, __lp_v_pslld(__lp_v_paddb(v2, v0), 6));
  v2 = v1;
  v1 = __lp_v_pclmulqdq(__lp_v_pclmulqdq(v0, v2, 1), __lp_v_por(v2, __lp_v_pshufd(v0, 55)), 16);
  v1 = __lp_v_aesdec(__lp_v_punpcklqdq(__lp_v_pshufd(v3, 157), __lp_v_por(v1, v1)), v1);
  v2 = __lp_v_load(data + 34);
  v1 = __lp_v_palignr(__lp_v_paddq(__lp_v_pshufd(v3, 0), __lp_v_pshufd(v3, 231)), __lp_v_paddq(__lp_v_pslld(v2, 9), __lp_v_aesdec(v3, v3)), 17);
  v3 = v3;
  v1 = __lp_v_punpckhqdq(__lp_v_aesdec(__lp_v_pxor(v3, v0), v2), __lp_v_punpckhqdq(__lp_v_paddd(v1, v0), __lp_v_paddb(v3, v3)));
  v2 = v3;
  v3 = (data[3] & 1 ? v3 : __lp_v_por(pass_f(v1, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v2), pass_f(v2, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v1)));
  if (data[27] & 2) { v1 = __lp_v_aesdec(__lp_v_load(data + 38), v1); } else { v3 = __lp_v_aesdec(v1, v0); }
  v1 = __lp_v_pshufd(__lp_v_pslld(__lp_v_punpcklqdq(v2, v2), 4), 125);
  v0 = __lp_v_load(data + 13);
  v0 = v0;
  v0 = v2;
  v2 = __lp_v_punpckldq((data[34] & 1 ? v3 : __lp_v_paddb(v2, v3)), __lp_v_psrldq(__lp_v_pshufd(v1, 162), 12));
  { V t = pass_it(__lp_v_pand(__lp_v_por(v2, v1), v0), __lp_v_palignr(__lp_v_aesdec(v1, v1), (data[0] & 1 ? v1 : v1), 1)); V u = t; v0 = u; }
  { W w; w.a = v0; w.n = 1; v3 = w.a; arr[1] = w.a; v1 = __lp_v_pxor(arr[1], v1); }
  v1 = (data[10] & 1 ? __lp_v_load(data + 8) : v1);
  v1 = v2;
  noise();
  v1 = __lp_v_pshufd((data[20] & 1 ? __lp_v_pslld(v0, 10) : __lp_v_aesenc(v2, v0)), 172);
  { V m; m = __lp_v_paddb(__lp_v_pshufd(__lp_v_pshufd(v3, 82), 18), __lp_v_pand(__lp_v_pshufd(v1, 75), __lp_v_paddb(v0, v0))); data[3] += m.__lpv[1]; v3 = m; }
  { V t = __lp_v_pcmpeqd(v3, __lp_v_pshufd(__lp_v_aesenc(v1, v0), 235)); V u = t; v3 = u; }
  v0 = __lp_v_pshufb(__lp_v_load(data + 39), __lp_v_pshufd(v1, 237));
  v1 = __lp_v_pcmpeqd(__lp_v_palignr(__lp_v_paddd(v3, v0), __lp_v_aesdec(v1, v2), 17), v1);
  v2 = __lp_v_pshufd(v1, 184);
  __lp_v_store(data + 22, __lp_v_pand(__lp_v_pshufd((data[18] & 1 ? v1 : v1), 8), __lp_v_pshufd(__lp_v_punpckldq(v2, v0), 184)));
  v3 = __lp_v_pshufd(__lp_v_pslldq(v1, 1), 238);
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
}
static void f3003(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  V v8 = __lp_v_load(data + 24);
  V v9 = __lp_v_load(data + 27);
  V v10 = __lp_v_load(data + 30);
  V v11 = __lp_v_load(data + 33);
  v3 = __lp_v_pshufd(__lp_v_por(__lp_v_punpcklqdq(v3, v2), v11), 68);
  v0 = __lp_v_aesdec(__lp_v_pshufd(__lp_v_punpckhqdq(v0, v3), 247), __lp_v_punpckldq(v3, __lp_v_pmuludq(v9, v4)));
  v0 = v10;
  v0 = __lp_v_pshufd(__lp_v_load(data + 28), 172);
  v2 = v0;
  { V t = v7; V u = t; v0 = u; }
  v7 = pass_it(__lp_v_pand(__lp_v_pcmpeqd(v1, v0), __lp_v_psrld(v10, 4)), (data[23] & 1 ? __lp_v_por(v9, v4) : __lp_v_pshufd(v9, 133)));
  if (data[36] & 2) { v8 = __lp_v_psrld(__lp_v_pmuludq(v3, (data[31] & 1 ? v5 : v7)), 9); } else { v6 = __lp_v_psrld(__lp_v_paddb(v0, pass_f(v7, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v5)), 7); }
  v1 = __lp_v_pclmulqdq(v0, pass_f(__lp_v_psubd(v0, v0), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v10), 0);
  if (data[16] & 2) { v4 = __lp_v_punpckhdq(__lp_v_pcmpeqd(v9, v4), __lp_v_pxor(__lp_v_pxor(v0, v8), pass_it(v4, v10))); } else { v9 = v7; }
  { W w; w.a = __lp_v_paddd(v4, __lp_v_pclmulqdq(__lp_v_aesdec(v5, v0), pass_f(v3, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v2), 1)); w.n = 1; v6 = w.a; arr[1] = w.a; v10 = __lp_v_pxor(arr[1], v6); }
  if (data[0] & 2) { v4 = (data[25] & 1 ? __lp_v_pshufd(__lp_v_pslld(v3, 8), 125) : __lp_v_aesenc(v1, __lp_v_punpckldq(v4, v11))); } else { for (int i1 = 0; i1 < 3; i1++) { v8 = __lp_v_paddd(pass_f(__lp_v_pshufd(v11, 207), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_pslldq(v7, 4)), __lp_v_aesenc((data[11] & 1 ? v2 : v6), __lp_v_aesdec(v11, v8))); { V t = v1; V u = t; v2 = u; } } }
  noise();
  v2 = __lp_v_punpckhqdq(__lp_v_pand(v3, __lp_v_punpckldq(v1, v11)), v5);
  for (int i0 = 0; i0 < 3; i0++) { v2 = __lp_v_aesenc(__lp_v_pslldq(__lp_v_paddd(v11, v1), 8), __lp_v_psrld(__lp_v_pcmpeqd(v0, v10), 9)); v5 = __lp_v_pshufd(__lp_v_aesenc(__lp_v_pslldq(v1, 1), v8), 75); }
  v7 = (data[38] & 1 ? __lp_v_load(data + 10) : __lp_v_pshufd(v3, 246));
  noise();
  v7 = v6;
  { V m; m = pass_it(__lp_v_paddd(v6, __lp_v_pmuludq(v11, v2)), __lp_v_pshufd(__lp_v_palignr(v10, v2, 0), 120)); data[3] += m.__lpv[1]; v4 = m; }
  __lp_v_store(data + 28, __lp_v_palignr(__lp_v_paddq(v0, v1), __lp_v_pand(__lp_v_punpcklqdq(v0, v8), __lp_v_pand(v3, v6)), 1));
  v10 = __lp_v_pslldq(__lp_v_aesenc(__lp_v_paddd(v3, v3), __lp_v_punpckhqdq(v3, v3)), 12);
  v6 = __lp_v_punpcklqdq(__lp_v_pshufd(__lp_v_pshufd(v11, 169), 153), v11);
  v6 = v8;
  v9 = v10;
  noise();
  v7 = v11;
  v6 = __lp_v_paddd(__lp_v_pshufd(__lp_v_pshufd(v1, 58), 75), __lp_v_paddq(v8, __lp_v_paddq(v3, v7)));
  v3 = v3;
  if (data[9] & 2) { if (data[4] & 2) { { V t = (data[26] & 1 ? v0 : v11); V u = t; v9 = u; } } else { v3 = v5; } } else { v2 = __lp_v_pclmulqdq(pass_f(__lp_v_pclmulqdq(v6, v0, 5), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_pslldq(v1, 12)), __lp_v_pshufb(v11, v2), 17); }
  v2 = __lp_v_pshufd(__lp_v_load(data + 35), 206);
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
  __lp_v_store(data + 16, v8);
  __lp_v_store(data + 18, v9);
  __lp_v_store(data + 20, v10);
  __lp_v_store(data + 22, v11);
}
static void f3004(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  V v8 = __lp_v_load(data + 24);
  V v9 = __lp_v_load(data + 27);
  V v10 = __lp_v_load(data + 30);
  v1 = __lp_v_palignr(__lp_v_pslld(v5, 1), __lp_v_pshufd(__lp_v_psrldq(v9, 2), 174), 5);
  v5 = v4;
  __lp_v_store(data + 21, __lp_v_load(data + 17));
  v5 = __lp_v_por(__lp_v_pshufd(__lp_v_pxor(v4, v7), 49), __lp_v_load(data + 38));
  v3 = __lp_v_paddb(__lp_v_punpckldq(__lp_v_load(data + 5), v6), __lp_v_pshufd(__lp_v_punpckhqdq(v8, v7), 144));
  v9 = pass_it(__lp_v_pclmulqdq(__lp_v_pclmulqdq(v4, v9, 0), __lp_v_pslldq(v6, 11), 16), __lp_v_pslldq(__lp_v_pclmulqdq(v7, v0, 0), 14));
  v4 = v5;
  v3 = __lp_v_pshufd(__lp_v_pshufd(__lp_v_pcmpeqd(v4, v2), 183), 121);
  { V t = (data[12] & 1 ? __lp_v_punpcklqdq(__lp_v_palignr(v4, v3, 0), __lp_v_punpckldq(v1, v5)) : __lp_v_pand(v9, __lp_v_psubd(v0, v7))); V u = t; v9 = u; }
  noise();
  v6 = (data[23] & 1 ? __lp_v_paddd(v8, __lp_v_load(data + 17)) : pass_it(pass_it(v2, v0), __lp_v_pmuludq(v9, v4)));
  v10 = __lp_v_punpcklqdq(__lp_v_pclmulqdq((data[21] & 1 ? v7 : v5), __lp_v_pshufb(v3, v2), 1), __lp_v_paddd(pass_it(v9, v4), v8));
  v8 = __lp_v_punpckldq(__lp_v_punpckhdq(__lp_v_pshufd(v9, 78), v8), __lp_v_palignr(v9, __lp_v_paddq(v1, v6), 17));
  noise();
  v6 = v9;
  noise();
  for (int i0 = 0; i0 < 3; i0++) { v6 = __lp_v_pslldq(__lp_v_por(pass_f(v4, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v9), __lp_v_pslld(v5, 13)), 4); v9 = __lp_v_load(data + 16); }
  { W w; w.a = __lp_v_aesdec(__lp_v_pshufb(v4, (data[1] & 1 ? v2 : v0)), (data[33] & 1 ? (data[38] & 1 ? v10 : v10) : v1)); w.n = 1; v0 = w.a; arr[1] = w.a; v8 = __lp_v_pxor(arr[1], v8); }
  v8 = __lp_v_load(data + 22);
  v4 = __lp_v_paddd(v8, v7);
  v3 = __lp_v_pand(__lp_v_por(__lp_v_por(v9, v6), v9), __lp_v_pand(__lp_v_pxor(v8, v7), __lp_v_punpcklqdq(v9, v9)));
  for (int i0 = 0; i0 < 3; i0++) { for (int i1 = 0; i1 < 3; i1++) { v9 = v1; { V t = __lp_v_pshufd((data[38] & 1 ? __lp_v_pshufd(v5, 189) : __lp_v_pclmulqdq(v2, v8, 16)), 33); V u = t; v6 = u; } } __lp_v_store(data + 30, __lp_v_load(data + 1)); }
  if (data[31] & 2) { { V m; m = __lp_v_pand(__lp_v_psrld(v6, 11), v0); data[3] += m.__lpv[1]; v5 = m; } } else { v1 = __lp_v_pshufd(__lp_v_punpckhqdq((data[31] & 1 ? v5 : v3), __lp_v_punpcklqdq(v5, v10)), 39); }
  { V t = v1; V u = t; v10 = u; }
  for (int i0 = 0; i0 < 3; i0++) { noise(); if (data[19] & 2) { v2 = __lp_v_palignr(v0, __lp_v_pclmulqdq(__lp_v_pslld(v0, 12), __lp_v_aesenc(v9, v6), 17), 17); } else { { W w; w.a = __lp_v_pand(v7, __lp_v_load(data + 36)); w.n = 1; v7 = w.a; arr[1] = w.a; v1 = __lp_v_pxor(arr[1], v1); } } }
  v0 = pass_f(__lp_v_pcmpeqd(__lp_v_palignr(v6, v8, 16), __lp_v_pslldq(v9, 14)), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v0);
  v9 = __lp_v_paddb(__lp_v_psrldq(v4, 1), __lp_v_pshufb(v6, __lp_v_pshufd(v3, 202)));
  noise();
  if (data[35] & 2) { v3 = v5; } else { v10 = __lp_v_pxor(pass_it(__lp_v_paddq(v8, v1), __lp_v_pshufd(v7, 68)), (data[27] & 1 ? __lp_v_pslld(v0, 14) : __lp_v_pmuludq(v3, v8))); }
  __lp_v_store(data + 18, __lp_v_psrld(v4, 14));
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
  __lp_v_store(data + 16, v8);
  __lp_v_store(data + 18, v9);
  __lp_v_store(data + 20, v10);
}
static void f3005(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  V v8 = __lp_v_load(data + 24);
  V v9 = __lp_v_load(data + 27);
  V v10 = __lp_v_load(data + 30);
  V v11 = __lp_v_load(data + 33);
  V v12 = __lp_v_load(data + 36);
  v6 = __lp_v_psubd(v11, v8);
  v0 = __lp_v_load(data + 28);
  v8 = __lp_v_pshufd(pass_f(v6, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_aesdec(v10, v5)), 133);
  v12 = __lp_v_pshufd(v5, 224);
  v8 = __lp_v_paddd(__lp_v_punpckldq(__lp_v_pshufb(v9, v9), v11), __lp_v_psrld(v11, 14));
  { W w; w.a = __lp_v_punpckhqdq(__lp_v_load(data + 13), (data[21] & 1 ? v5 : __lp_v_load(data + 11))); w.n = 1; v12 = w.a; arr[1] = w.a; v10 = __lp_v_pxor(arr[1], v4); }
  v9 = __lp_v_pand(__lp_v_pclmulqdq(__lp_v_aesdec(v11, v6), __lp_v_pclmulqdq(v4, v1, 1), 0), v4);
  v7 = __lp_v_pslld(v9, 7);
  v5 = pass_it(__lp_v_pshufb(v6, v11), __lp_v_load(data + 18));
  if (data[3] & 2) { v10 = __lp_v_pmuludq(v12, __lp_v_pmuludq(__lp_v_pshufd(v3, 91), v10)); } else { { V m; m = __lp_v_aesdec(v4, __lp_v_pshufd(v4, 25)); data[3] += m.__lpv[1]; v2 = m; } }
  v7 = (data[12] & 1 ? v2 : v3);
  v2 = v12;
  v7 = __lp_v_paddq(__lp_v_punpckldq(__lp_v_pcmpeqd(v8, v4), v5), __lp_v_punpckldq(v11, __lp_v_pshufd(v2, 164)));
  { W w; w.a = __lp_v_pand(__lp_v_pshufd(__lp_v_aesdec(v11, v6), 185), v2); w.n = 1; v0 = w.a; arr[1] = w.a; v11 = __lp_v_pxor(arr[1], v12); }
  v10 = v2;
  for (int i0 = 0; i0 < 3; i0++) { for (int i1 = 0; i1 < 3; i1++) { v9 = v0; v0 = __lp_v_psubd(__lp_v_punpckldq(v9, __lp_v_por(v6, v8)), __lp_v_pslldq(pass_f(v9, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v9), 11)); } v9 = __lp_v_psubd(__lp_v_palignr(v6, __lp_v_pand(v5, v12), 5), __lp_v_psrldq(v11, 9)); }
  v3 = (data[31] & 1 ? __lp_v_pshufb(__lp_v_punpckhqdq(v4, v9), __lp_v_pcmpeqd(v6, v11)) : __lp_v_pclmulqdq(__lp_v_pmuludq(v9, v2), __lp_v_pshufd(v10, 14), 0));
  v11 = __lp_v_aesdec(__lp_v_por(v4, __lp_v_psrld(v7, 1)), __lp_v_paddq(__lp_v_punpckldq(v10, v9), pass_it(v5, v8)));
  v5 = __lp_v_por(__lp_v_paddb(v5, v10), __lp_v_pmuludq(pass_it(v11, v0), __lp_v_aesdec(v4, v6)));
  v2 = v2;
  { W w; w.a = v8; w.n = 1; v0 = w.a; arr[1] = w.a; v6 = __lp_v_pxor(arr[1], v11); }
  for (int i0 = 0; i0 < 3; i0++) { { W w; w.a = __lp_v_por(__lp_v_pslldq(v7, 13), v12); w.n = 1; v11 = w.a; arr[1] = w.a; v4 = __lp_v_pxor(arr[1], v1); } v6 = __lp_v_aesdec(__lp_v_pxor(__lp_v_psubd(v8, v11), (data[26] & 1 ? v11 : v6)), __lp_v_load(data + 29)); }
  v1 = __lp_v_pshufd(__lp_v_pclmulqdq(__lp_v_punpckldq(v5, v12), __lp_v_punpckhdq(v12, v5), 5), 223);
  v1 = v12;
  v12 = __lp_v_pslld(__lp_v_paddb(__lp_v_paddd(v1, v6), v1), 4);
  v3 = __lp_v_pshufd(__lp_v_psubd(__lp_v_pshufd(v9, 177), __lp_v_pshufd(v1, 231)), 246);
  __lp_v_store(data + 17, pass_it(v5, v6));
  __lp_v_store(data + 13, __lp_v_aesdec(__lp_v_punpckhdq(__lp_v_psubd(v2, v4), v11), __lp_v_pxor(v7, __lp_v_punpckhdq(v11, v2))));
  v3 = (data[26] & 1 ? __lp_v_pslld(v0, 10) : __lp_v_pshufb(__lp_v_pxor(v12, v5), pass_f(v1, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v2)));
  v11 = __lp_v_paddb(v1, v4);
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
  __lp_v_store(data + 16, v8);
  __lp_v_store(data + 18, v9);
  __lp_v_store(data + 20, v10);
  __lp_v_store(data + 22, v11);
  __lp_v_store(data + 24, v12);
}
static void f3006(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  V v8 = __lp_v_load(data + 24);
  V v9 = __lp_v_load(data + 27);
  V v10 = __lp_v_load(data + 30);
  V v11 = __lp_v_load(data + 33);
  V v12 = __lp_v_load(data + 36);
  __lp_v_store(data + 33, pass_f(__lp_v_punpckhdq(__lp_v_psrld(v12, 12), __lp_v_punpcklqdq(v1, v4)), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_pshufd(__lp_v_aesdec(v10, v12), 170)));
  if (data[8] & 2) { if (data[23] & 2) { v0 = (data[28] & 1 ? __lp_v_load(data + 22) : __lp_v_aesdec(v3, __lp_v_pshufd(v7, 132))); } else { v4 = __lp_v_load(data + 7); } } else { v11 = __lp_v_palignr(v4, __lp_v_psrld(v2, 10), 0); }
  v6 = __lp_v_pslldq(__lp_v_punpcklqdq(v4, __lp_v_psubd(v9, v6)), 11);
  __lp_v_store(data + 9, __lp_v_pclmulqdq(__lp_v_pxor(__lp_v_pmuludq(v1, v0), __lp_v_punpckhdq(v9, v8)), __lp_v_paddq(pass_it(v8, v1), __lp_v_psubd(v0, v2)), 5));
  v1 = __lp_v_aesenc(__lp_v_aesenc(__lp_v_pslldq(v8, 8), __lp_v_punpckldq(v9, v7)), v10);
  v2 = v9;
  if (data[20] & 2) { v11 = __lp_v_pmuludq(__lp_v_pshufb(__lp_v_pcmpeqd(v3, v11), __lp_v_aesenc(v2, v7)), __lp_v_paddb(__lp_v_load(data + 5), pass_it(v11, v10))); } else { for (int i1 = 0; i1 < 3; i1++) { v1 = __lp_v_psrld(v6, 14); noise(); } }
  __lp_v_store(data + 5, __lp_v_load(data + 7));
  v8 = v5;
  v1 = v12;
  { W w; w.a = (data[26] & 1 ? __lp_v_load(data + 34) : __lp_v_psrld(v12, 11)); w.n = 1; v1 = w.a; arr[1] = w.a; v2 = __lp_v_pxor(arr[1], v1); }
  for (int i0 = 0; i0 < 3; i0++) { v6 = __lp_v_pmuludq(__lp_v_psrldq(__lp_v_psubd(v3, v0), 2), v12); for (int i1 = 0; i1 < 3; i1++) { v1 = v3; { V t = __lp_v_pand(v1, __lp_v_paddq(__lp_v_pcmpeqd(v1, v1), __lp_v_load(data + 30))); V u = t; v3 = u; } } }
  for (int i0 = 0; i0 < 3; i0++) { v8 = __lp_v_psrld(__lp_v_load(data + 39), 11); v12 = __lp_v_pslld(v7, 5); }
  v8 = __lp_v_paddq(__lp_v_aesdec(__lp_v_psrld(v8, 14), v12), __lp_v_pshufd(__lp_v_pcmpeqd(v11, v5), 86));
  v12 = __lp_v_psrld(__lp_v_pslldq(__lp_v_pclmulqdq(v0, v11, 0), 4), 11);
  v5 = v4;
  v4 = v5;
  v5 = v4;
  if (data[15] & 2) { v9 = __lp_v_punpckldq(v3, __lp_v_punpckhqdq(__lp_v_pslldq(v8, 5), __lp_v_psrld(v10, 4))); } else { for (int i1 = 0; i1 < 3; i1++) { v5 = v6; v9 = v5; } }
  v9 = __lp_v_psrld(v8, 11);
  if (data[18] & 2) { v10 = v8; } else { v0 = v6; }
  noise();
  noise();
  { V m; m = v11; data[3] += m.__lpv[1]; v11 = m; }
  v11 = pass_f(__lp_v_pslldq(pass_f(v4, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v5), 6), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_psubd(v7, __lp_v_pclmulqdq(v12, v7, 1)));
  v10 = v4;
  v7 = v0;
  v0 = v0;
  v5 = v9;
  if (data[12] & 2) { { W w; w.a = v1; w.n = 1; v12 = w.a; arr[1] = w.a; v1 = __lp_v_pxor(arr[1], v9); } } else { for (int i1 = 0; i1 < 3; i1++) { v3 = __lp_v_pshufd(__lp_v_load(data + 27), 36); __lp_v_store(data + 37, __lp_v_punpcklqdq(v0, __lp_v_aesdec((data[2] & 1 ? v3 : v12), (data[5] & 1 ? v2 : v2)))); } }
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
  __lp_v_store(data + 16, v8);
  __lp_v_store(data + 18, v9);
  __lp_v_store(data + 20, v10);
  __lp_v_store(data + 22, v11);
  __lp_v_store(data + 24, v12);
}
static void f3007(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  V v8 = __lp_v_load(data + 24);
  V v9 = __lp_v_load(data + 27);
  V v10 = __lp_v_load(data + 30);
  V v11 = __lp_v_load(data + 33);
  V v12 = __lp_v_load(data + 36);
  v8 = (data[27] & 1 ? v1 : __lp_v_aesdec(__lp_v_punpckhdq(v3, v5), __lp_v_paddq(v11, v9)));
  v0 = __lp_v_psrld(__lp_v_pand(__lp_v_punpckhqdq(v0, v9), __lp_v_paddq(v8, v1)), 3);
  for (int i0 = 0; i0 < 3; i0++) { v2 = pass_f(v5, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_pshufb(__lp_v_psubd(v9, v5), __lp_v_paddd(v6, v7))); v8 = v11; }
  v3 = __lp_v_aesenc(__lp_v_psrld(__lp_v_palignr(v4, v5, 0), 5), __lp_v_punpcklqdq(v11, __lp_v_pshufd(v5, 245)));
  v4 = __lp_v_pslldq(__lp_v_paddd(v4, v5), 13);
  __lp_v_store(data + 19, __lp_v_palignr((data[23] & 1 ? v11 : __lp_v_pxor(v4, v9)), __lp_v_pshufd((data[4] & 1 ? v8 : v12), 46), 17));
  v6 = __lp_v_paddq(__lp_v_pslldq(v6, 8), (data[36] & 1 ? __lp_v_pshufd(v6, 236) : __lp_v_pshufd(v11, 156)));
  __lp_v_store(data + 21, __lp_v_punpcklqdq(__lp_v_pclmulqdq(__lp_v_pclmulqdq(v10, v0, 0), __lp_v_punpckhqdq(v5, v3), 16), __lp_v_pclmulqdq(__lp_v_pclmulqdq(v12, v1, 17), __lp_v_psrld(v11, 12), 5)));
  v5 = __lp_v_pclmulqdq(v1, __lp_v_pslldq(v7, 13), 16);
  v5 = __lp_v_pslldq(__lp_v_pand(v8, __lp_v_pxor(v10, v4)), 10);
  v4 = v0;
  v4 = v2;
  for (int i0 = 0; i0 < 3; i0++) { for (int i1 = 0; i1 < 3; i1++) { noise(); { V t = __lp_v_pcmpeqd(__lp_v_pshufd(__lp_v_aesenc(v9, v5), 80), __lp_v_pxor(v5, __lp_v_pshufd(v9, 127))); V u = t; v7 = u; } } if (data[27] & 2) { v2 = __lp_v_palignr(v8, __lp_v_paddq(pass_it(v0, v9), v1), 16); } else { v6 = __lp_v_pslld(__lp_v_pslld(v4, 12), 7); } }
  noise();
  { V t = pass_it(v7, v9); V u = t; v7 = u; }
  for (int i0 = 0; i0 < 3; i0++) { v4 = __lp_v_palignr(__lp_v_aesenc(__lp_v_punpckhdq(v9, v2), v5), __lp_v_load(data + 23), 16); { V m; m = __lp_v_pand(__lp_v_psrld(__lp_v_punpckldq(v9, v3), 11), __lp_v_pshufd(__lp_v_pshufd(v4, 18), 163)); data[3] += m.__lpv[1]; v2 = m; } }
  v4 = pass_it((data[23] & 1 ? v2 : (data[26] & 1 ? v5 : v7)), __lp_v_pand(__lp_v_paddd(v1, v11), __lp_v_pcmpeqd(v11, v9)));
  v9 = __lp_v_load(data + 19);
  v1 = v3;
  v2 = __lp_v_palignr(__lp_v_pshufb(__lp_v_pand(v11, v6), __lp_v_pshufd(v9, 229)), pass_it(__lp_v_paddb(v1, v4), v6), 5);
  v11 = __lp_v_pshufd(__lp_v_pshufd(__lp_v_psrldq(v2, 10), 5), 37);
  v4 = __lp_v_pclmulqdq(pass_it(v12, __lp_v_punpcklqdq(v0, v10)), __lp_v_punpckldq(v11, v2), 1);
  v7 = v6;
  { V m; m = v11; data[3] += m.__lpv[1]; v11 = m; }
  v6 = v6;
  noise();
  { W w; w.a = __lp_v_pmuludq(__lp_v_punpckhqdq(__lp_v_punpckldq(v1, v11), __lp_v_palignr(v2, v9, 1)), __lp_v_pmuludq(__lp_v_aesdec(v7, v1), v7)); w.n = 1; v0 = w.a; arr[1] = w.a; v3 = __lp_v_pxor(arr[1], v2); }
  v7 = v8;
  noise();
  v3 = __lp_v_pslldq(__lp_v_punpcklqdq(v3, __lp_v_load(data + 1)), 7);
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
  __lp_v_store(data + 16, v8);
  __lp_v_store(data + 18, v9);
  __lp_v_store(data + 20, v10);
  __lp_v_store(data + 22, v11);
  __lp_v_store(data + 24, v12);
}
static void f3008(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  v2 = __lp_v_pand(__lp_v_punpcklqdq(v5, __lp_v_palignr(v7, v7, 0)), (data[36] & 1 ? __lp_v_pslld(v6, 11) : v5));
  { V m; m = __lp_v_pshufd(v5, 65); data[3] += m.__lpv[1]; v5 = m; }
  __lp_v_store(data + 38, v7);
  v5 = __lp_v_por(__lp_v_pcmpeqd(__lp_v_psrld(v7, 3), __lp_v_psrld(v6, 5)), v3);
  { W w; w.a = v3; w.n = 1; v7 = w.a; arr[1] = w.a; v1 = __lp_v_pxor(arr[1], v7); }
  noise();
  if (data[10] & 2) { v1 = __lp_v_load(data + 4); } else { v1 = __lp_v_pslldq(v1, 12); }
  v6 = __lp_v_pxor(__lp_v_pshufd(v2, 220), pass_f(__lp_v_pshufd(v1, 170), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, __lp_v_pshufb(v6, v4)));
  v4 = __lp_v_pshufd(__lp_v_pshufd(__lp_v_punpckldq(v4, v3), 219), 152);
  v7 = v4;
  v1 = __lp_v_paddb(__lp_v_aesenc(__lp_v_por(v1, v1), (data[25] & 1 ? v0 : v7)), __lp_v_aesdec(__lp_v_palignr(v7, v1, 16), pass_f(v0, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v2)));
  v5 = __lp_v_pmuludq(pass_it(__lp_v_paddq(v6, v1), __lp_v_pshufd(v7, 149)), __lp_v_psubd(__lp_v_aesenc(v4, v2), __lp_v_paddd(v5, v5)));
  for (int i0 = 0; i0 < 3; i0++) { v3 = __lp_v_pclmulqdq(pass_it(__lp_v_aesdec(v7, v1), v2), v4, 1); v5 = pass_it(v1, v5); }
  for (int i0 = 0; i0 < 3; i0++) { { V m; m = __lp_v_pand(__lp_v_psubd(__lp_v_por(v5, v5), __lp_v_pshufd(v1, 203)), __lp_v_por(__lp_v_psrld(v3, 11), __lp_v_pshufd(v5, 220))); data[3] += m.__lpv[1]; v2 = m; } __lp_v_store(data + 26, __lp_v_pslldq((data[9] & 1 ? __lp_v_pshufd(v6, 30) : __lp_v_palignr(v2, v4, 0)), 6)); }
  v7 = __lp_v_pmuludq(v1, __lp_v_psrldq(v0, 1));
  noise();
  v1 = __lp_v_paddq(__lp_v_paddq(__lp_v_punpcklqdq(v3, v2), __lp_v_pclmulqdq(v2, v4, 5)), __lp_v_paddb(__lp_v_pshufd(v0, 204), v5));
  { V t = __lp_v_punpcklqdq(__lp_v_punpckldq(pass_f(v0, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v5), pass_it(v5, v0)), __lp_v_pclmulqdq(__lp_v_psubd(v7, v5), v6, 5)); V u = t; v1 = u; }
  if (data[21] & 2) { v1 = v2; } else { v4 = pass_it(__lp_v_pand(v0, __lp_v_psrld(v2, 5)), v6); }
  v3 = __lp_v_palignr(__lp_v_aesdec(__lp_v_punpckldq(v0, v7), __lp_v_psrldq(v0, 8)), __lp_v_punpckhdq(__lp_v_pclmulqdq(v4, v1, 17), __lp_v_punpckhqdq(v3, v2)), 17);
  v1 = __lp_v_pxor(__lp_v_pslld(__lp_v_pslldq(v0, 2), 7), __lp_v_pclmulqdq(v7, __lp_v_psrld(v5, 2), 1));
  v2 = (data[32] & 1 ? __lp_v_pshufd(__lp_v_por(v1, v3), 7) : __lp_v_psrldq(v2, 5));
  v7 = __lp_v_pshufd(v6, 207);
  noise();
  v5 = pass_it(__lp_v_pshufb(v5, v1), __lp_v_aesdec(__lp_v_pslld(v0, 5), __lp_v_pshufb(v7, v4)));
  v3 = __lp_v_pshufd(__lp_v_pmuludq(v2, __lp_v_punpcklqdq(v3, v3)), 82);
  v5 = v3;
  noise();
  v7 = __lp_v_load(data + 7);
  v3 = v5;
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
}
static void f3009(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  V v8 = __lp_v_load(data + 24);
  V v9 = __lp_v_load(data + 27);
  V v10 = __lp_v_load(data + 30);
  v10 = __lp_v_pshufd((data[18] & 1 ? __lp_v_palignr(v4, v0, 17) : __lp_v_pshufd(v10, 4)), 106);
  __lp_v_store(data + 39, __lp_v_aesenc(v6, __lp_v_punpckhqdq(v3, v5)));
  for (int i0 = 0; i0 < 3; i0++) { v1 = pass_it(v7, v9); v5 = pass_it(__lp_v_paddd(__lp_v_pxor(v9, v9), __lp_v_paddb(v10, v5)), __lp_v_pmuludq(__lp_v_pclmulqdq(v8, v8, 1), v4)); }
  { W w; w.a = v4; w.n = 1; v8 = w.a; arr[1] = w.a; v9 = __lp_v_pxor(arr[1], v3); }
  __lp_v_store(data + 24, __lp_v_pshufb(__lp_v_paddd(__lp_v_psrldq(v4, 11), __lp_v_aesenc(v3, v7)), v0));
  { V t = __lp_v_punpcklqdq(__lp_v_paddb(__lp_v_pslldq(v1, 1), pass_it(v8, v5)), __lp_v_punpckhqdq(v5, __lp_v_por(v6, v5))); V u = t; v4 = u; }
  v4 = v1;
  { V m; m = v0; data[3] += m.__lpv[1]; v6 = m; }
  { W w; w.a = __lp_v_punpckldq(__lp_v_punpckhqdq(__lp_v_load(data + 2), __lp_v_pcmpeqd(v1, v6)), __lp_v_aesenc(pass_f(v0, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v6), __lp_v_paddq(v6, v0))); w.n = 1; v4 = w.a; arr[1] = w.a; v7 = __lp_v_pxor(arr[1], v9); }
  v5 = __lp_v_pshufd(v5, 35);
  v8 = __lp_v_pshufd(__lp_v_por(__lp_v_pcmpeqd(v3, v3), v1), 178);
  v8 = v10;
  { V t = v6; V u = t; v2 = u; }
  v6 = __lp_v_load(data + 30);
  v10 = __lp_v_load(data + 32);
  { W w; w.a = v7; w.n = 1; v3 = w.a; arr[1] = w.a; v10 = __lp_v_pxor(arr[1], v6); }
  v1 = __lp_v_psrld(__lp_v_palignr(v9, __lp_v_pmuludq(v4, v1), 17), 7);
  v9 = v2;
  v0 = __lp_v_pshufd(__lp_v_paddd(__lp_v_palignr(v0, v8, 5), v3), 59);
  v5 = __lp_v_pclmulqdq(__lp_v_punpcklqdq(v2, __lp_v_psrldq(v2, 13)), v2, 0);
  v3 = __lp_v_por(v2, v6);
  for (int i0 = 0; i0 < 3; i0++) { v10 = v5; { V m; m = __lp_v_pclmulqdq(__lp_v_psubd(__lp_v_pclmulqdq(v1, v9, 17), __lp_v_paddd(v7, v9)), v0, 5); data[3] += m.__lpv[1]; v1 = m; } }
  { V m; m = __lp_v_pshufd(__lp_v_punpckldq(v9, v8), 76); data[3] += m.__lpv[1]; v4 = m; }
  { V t = __lp_v_paddd(v1, __lp_v_pslld(__lp_v_load(data + 8), 6)); V u = t; v4 = u; }
  v4 = __lp_v_psrldq(v7, 11);
  for (int i0 = 0; i0 < 3; i0++) { v0 = __lp_v_pand(__lp_v_palignr(__lp_v_palignr(v7, v1, 1), v8, 17), __lp_v_punpckhqdq(__lp_v_pshufd(v9, 16), v0)); __lp_v_store(data + 27, __lp_v_pshufd(__lp_v_por(v0, v6), 74)); }
  noise();
  v0 = v7;
  v6 = __lp_v_pshufd(__lp_v_pand(__lp_v_pxor(v0, v8), __lp_v_punpckldq(v5, v0)), 54);
  for (int i0 = 0; i0 < 3; i0++) { v1 = v3; for (int i1 = 0; i1 < 3; i1++) { { V t = v2; V u = t; v0 = u; } { V t = pass_it(__lp_v_pshufd(__lp_v_aesdec(v3, v9), 63), __lp_v_palignr(v3, __lp_v_pslldq(v3, 5), 5)); V u = t; v1 = u; } } }
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
  __lp_v_store(data + 16, v8);
  __lp_v_store(data + 18, v9);
  __lp_v_store(data + 20, v10);
}
static void f3010(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  V v4 = __lp_v_load(data + 12);
  V v5 = __lp_v_load(data + 15);
  V v6 = __lp_v_load(data + 18);
  V v7 = __lp_v_load(data + 21);
  V v8 = __lp_v_load(data + 24);
  V v9 = __lp_v_load(data + 27);
  V v10 = __lp_v_load(data + 30);
  V v11 = __lp_v_load(data + 33);
  V v12 = __lp_v_load(data + 36);
  { W w; w.a = __lp_v_punpcklqdq(__lp_v_load(data + 36), v6); w.n = 1; v6 = w.a; arr[1] = w.a; v6 = __lp_v_pxor(arr[1], v11); }
  { W w; w.a = __lp_v_pshufd(v3, 117); w.n = 1; v1 = w.a; arr[1] = w.a; v7 = __lp_v_pxor(arr[1], v6); }
  v9 = __lp_v_paddb(v12, (data[2] & 1 ? __lp_v_pshufd(v3, 69) : __lp_v_paddb(v6, v1)));
  v3 = v7;
  v11 = v9;
  v7 = __lp_v_aesdec((data[15] & 1 ? v2 : __lp_v_pcmpeqd(v3, v4)), v7);
  v7 = __lp_v_pmuludq(__lp_v_por(__lp_v_pshufb(v8, v5), __lp_v_pshufd(v4, 184)), __lp_v_pmuludq(__lp_v_pcmpeqd(v0, v7), __lp_v_punpckhdq(v6, v5)));
  v4 = __lp_v_pslldq(v12, 3);
  v6 = v7;
  v3 = v0;
  { V t = v2; V u = t; v5 = u; }
  v12 = __lp_v_por(__lp_v_psubd(__lp_v_palignr(v6, v8, 0), __lp_v_palignr(v1, v1, 16)), v11);
  v7 = v9;
  v0 = __lp_v_punpckhdq(__lp_v_punpckldq(v9, __lp_v_punpcklqdq(v6, v11)), __lp_v_psrldq(__lp_v_pshufd(v0, 1), 4));
  v12 = v3;
  v12 = __lp_v_paddb(__lp_v_pmuludq(__lp_v_load(data + 11), __lp_v_por(v11, v2)), v4);
  v5 = __lp_v_pshufd(__lp_v_pmuludq(__lp_v_psubd(v6, v7), __lp_v_punpcklqdq(v0, v6)), 11);
  v7 = v12;
  v6 = __lp_v_pshufd(__lp_v_paddd(__lp_v_pslld(v1, 10), v11), 70);
  __lp_v_store(data + 38, __lp_v_paddq(__lp_v_aesenc(__lp_v_pslldq(v5, 2), __lp_v_paddd(v9, v1)), v12));
  if (data[29] & 2) { v8 = __lp_v_pand(__lp_v_paddd(__lp_v_punpckhdq(v7, v9), __lp_v_palignr(v11, v7, 1)), __lp_v_pslldq(__lp_v_pand(v6, v0), 14)); } else { v2 = (data[22] & 1 ? __lp_v_punpckldq(v6, __lp_v_psrld(v6, 3)) : v9); }
  v2 = __lp_v_pshufd(__lp_v_psrld(v8, 3), 157);
  v12 = __lp_v_pshufd(v5, 88);
  v8 = v7;
  v0 = v10;
  noise();
  v4 = __lp_v_psubd(__lp_v_pshufd(__lp_v_paddq(v12, v2), 138), v11);
  v7 = __lp_v_pshufd(__lp_v_paddq(v4, __lp_v_pshufd(v10, 29)), 122);
  __lp_v_store(data + 24, __lp_v_pshufd(__lp_v_paddb(__lp_v_punpckldq(v5, v7), __lp_v_punpckhqdq(v3, v2)), 117));
  if (data[19] & 2) { v9 = __lp_v_palignr(pass_it(__lp_v_load(data + 2), __lp_v_aesdec(v8, v4)), __lp_v_pshufd(v0, 2), 0); } else { v4 = __lp_v_load(data + 16); }
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
  __lp_v_store(data + 8, v4);
  __lp_v_store(data + 10, v5);
  __lp_v_store(data + 12, v6);
  __lp_v_store(data + 14, v7);
  __lp_v_store(data + 16, v8);
  __lp_v_store(data + 18, v9);
  __lp_v_store(data + 20, v10);
  __lp_v_store(data + 22, v11);
  __lp_v_store(data + 24, v12);
}
static void f3011(void) { V arr[2];
  V v0 = __lp_v_load(data + 0);
  V v1 = __lp_v_load(data + 3);
  V v2 = __lp_v_load(data + 6);
  V v3 = __lp_v_load(data + 9);
  v1 = __lp_v_load(data + 38);
  v2 = __lp_v_punpckldq((data[4] & 1 ? __lp_v_pslldq(v3, 4) : v2), __lp_v_aesenc(pass_f(v3, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v3), __lp_v_pslld(v1, 1)));
  v1 = __lp_v_paddb(__lp_v_psrldq(v2, 4), __lp_v_pmuludq(__lp_v_pclmulqdq(v2, v0, 16), __lp_v_punpckhqdq(v0, v1)));
  v3 = __lp_v_por(__lp_v_pshufd(__lp_v_load(data + 23), 60), __lp_v_punpckldq(__lp_v_pshufd(v1, 200), v1));
  v3 = (data[33] & 1 ? __lp_v_punpcklqdq(__lp_v_pshufd(v3, 213), __lp_v_paddd(v1, v0)) : __lp_v_por(__lp_v_psrld(v0, 6), __lp_v_paddd(v2, v2)));
  v3 = v0;
  { V m; m = __lp_v_punpcklqdq(__lp_v_paddd(pass_it(v1, v0), __lp_v_punpckhdq(v1, v0)), __lp_v_punpckhqdq(v1, __lp_v_por(v0, v2))); data[3] += m.__lpv[1]; v3 = m; }
  v0 = __lp_v_pxor(__lp_v_pshufd(pass_it(v1, v1), 20), __lp_v_paddb(__lp_v_pslld(v0, 10), v2));
  v2 = (data[39] & 1 ? __lp_v_punpckhdq(__lp_v_paddq(v2, v3), v0) : v1);
  v2 = __lp_v_pslldq(__lp_v_pshufd(__lp_v_palignr(v1, v1, 1), 54), 13);
  { V m; m = __lp_v_punpcklqdq(__lp_v_pslldq(__lp_v_aesenc(v3, v1), 12), (data[31] & 1 ? v3 : __lp_v_paddq(v2, v2))); data[3] += m.__lpv[1]; v0 = m; }
  v3 = __lp_v_paddq(__lp_v_punpckhdq(pass_it(v1, v3), __lp_v_paddb(v3, v3)), __lp_v_aesenc(__lp_v_pmuludq(v1, v3), v3));
  v2 = __lp_v_palignr((data[5] & 1 ? __lp_v_punpckhdq(v1, v2) : __lp_v_paddq(v3, v2)), __lp_v_pshufb(v2, __lp_v_pshufd(v2, 4)), 0);
  if (data[18] & 2) { noise(); } else { { V t = __lp_v_paddd(pass_it(__lp_v_paddb(v3, v3), __lp_v_pclmulqdq(v0, v1, 16)), __lp_v_punpckhqdq(__lp_v_punpckldq(v0, v1), pass_it(v0, v3))); V u = t; v3 = u; } }
  { W w; w.a = __lp_v_psubd(pass_it(__lp_v_palignr(v3, v1, 1), __lp_v_punpckhqdq(v1, v1)), __lp_v_pcmpeqd(__lp_v_pand(v1, v3), __lp_v_aesdec(v0, v1))); w.n = 1; v3 = w.a; arr[1] = w.a; v0 = __lp_v_pxor(arr[1], v1); }
  v3 = v0;
  v2 = __lp_v_pclmulqdq(v0, pass_it(__lp_v_psubd(v0, v1), __lp_v_por(v0, v1)), 16);
  v1 = v2;
  v0 = v0;
  v1 = __lp_v_pshufd(v0, 145);
  v2 = __lp_v_psrld((data[13] & 1 ? __lp_v_pslld(v3, 12) : v1), 8);
  { V t = v2; V u = t; v2 = u; }
  __lp_v_store(data + 16, __lp_v_psrldq(__lp_v_punpckhqdq(v1, __lp_v_paddd(v0, v0)), 12));
  __lp_v_store(data + 30, __lp_v_pclmulqdq(pass_f(__lp_v_palignr(v0, v2, 16), data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v0), v3, 17));
  { W w; w.a = __lp_v_por(v0, __lp_v_pcmpeqd(pass_f(v1, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v3), v0)); w.n = 1; v2 = w.a; arr[1] = w.a; v0 = __lp_v_pxor(arr[1], v1); }
  v3 = v3;
  v1 = __lp_v_pshufd(__lp_v_aesdec(pass_f(v2, data[1] & 255, 2.0, data[2] & 7, 4.0, 5.0, 6.0, 7.0, 8.0, v3), __lp_v_por(v1, v0)), 87);
  v0 = __lp_v_punpckhdq(v3, __lp_v_punpckldq(__lp_v_punpcklqdq(v2, v0), v0));
  v2 = __lp_v_palignr(__lp_v_pshufd(__lp_v_pclmulqdq(v0, v3, 1), 213), __lp_v_paddb((data[32] & 1 ? v0 : v0), __lp_v_pshufd(v3, 101)), 1);
  if (data[25] & 2) { v0 = v0; } else { noise(); }
  __lp_v_store(data + 0, v0);
  __lp_v_store(data + 2, v1);
  __lp_v_store(data + 4, v2);
  __lp_v_store(data + 6, v3);
}
int main(void) {
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3000; f3000(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3000 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3001; f3001(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3001 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3002; f3002(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3002 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3003; f3003(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3003 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3004; f3004(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3004 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3005; f3005(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3005 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3006; f3006(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3006 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3007; f3007(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3007 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3008; f3008(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3008 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3009; f3009(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3009 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3010; f3010(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3010 %llx\n", h); }
 for (int i = 0; i < 64; i++) data[i] = i * 0x9e3779b97f4a7c15ull + 3011; f3011(); { unsigned long long h = 0; for (int i = 0; i < 64; i++) h = h * 31 + data[i]; printf("3011 %llx\n", h); }
 return 0; }
