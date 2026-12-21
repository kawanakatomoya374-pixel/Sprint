#include <stdio.h>
#include <complex.h>
static double complex g = 1.0 + 2.0*I;
static const double complex tbl[2] = {3 - I, 0.5*I};
int main(){
  double complex z = 3.0 + 4.0*I, w = 1.0 - 2.0*I;
  printf("%g %g\n", creal(z), cimag(z));
  printf("%g\n", cabs(z));
  double complex p = z * w; printf("%g %g\n", creal(p), cimag(p));
  double complex q = z / w; printf("%.4f %.4f\n", creal(q), cimag(q));
  double complex c = conj(z); printf("%g %g\n", creal(c), cimag(c));
  double complex e = cexp(I * 3.141592653589793); printf("%.4f %.4f\n", creal(e), cimag(e));
  double complex s = csqrt(-4.0 + 0*I); printf("%.4f %.4f\n", creal(s), cimag(s));
  double complex s2 = csqrt(z); printf("%.4f %.4f\n", creal(s2), cimag(s2));
  printf("%g %g | %g %g %g %g\n", creal(g), cimag(g), creal(tbl[0]), cimag(tbl[0]), creal(tbl[1]), cimag(tbl[1]));
  float complex f = 1.5f + 2.5f*I; printf("%g %g %g\n", crealf(f), cimagf(f), (double)cabsf(f));
  double complex pw = cpow(z, 2.0); printf("%.3f %.3f\n", creal(pw), cimag(pw));
  printf("%.4f %.4f\n", creal(csin(z)), cimag(csin(z)));
  printf("%.4f %.4f\n", creal(clog(z)), cimag(clog(z)));
  double complex t = 2 * I; printf("%g %g %g\n", creal(t), cimag(t), carg(t));
  if (z == z && z != w) puts("cmp ok");
  return 0;}
