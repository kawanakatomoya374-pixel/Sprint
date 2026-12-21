#include <stdio.h>
int main(){
  double _Complex a, b, c;
  __real__ a = 3; __imag__ a = 4;
  b = 1.5; __imag__ b = -2;
  c = a + b; printf("%g %g\n", __real__ c, __imag__ c);
  c = a * b; printf("%g %g\n", __real__ c, __imag__ c);
  c = a / b; printf("%g %g\n", __real__ c, __imag__ c);
  c = a - 2; printf("%g %g\n", __real__ c, __imag__ c);
  c = -a;    printf("%g %g\n", __real__ c, __imag__ c);
  c += a;    printf("%g %g\n", __real__ c, __imag__ c);
  printf("%d %d\n", a == a, a != b);
  float _Complex f = (float _Complex)a; f *= 2;
  printf("%g %g %d\n", (double)__real__ f, (double)__imag__ f, (int)sizeof f);
  double d = (double)a; printf("%g\n", d);
  return 0;}
