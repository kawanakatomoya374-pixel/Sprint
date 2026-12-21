#include <stdio.h>
double _Complex mul2(double _Complex x, double _Complex y){ return x*y; }
float _Complex addf(float _Complex x, float _Complex y){ return x+y; }
double _Complex id(double _Complex x){ return x; }
double _Complex fromd(double x){ return x; }
int main(){
  double _Complex a = 1, b = 2;
  double _Complex z = mul2(a+1, b);
  printf("%g %g\n",__real__ z,__imag__ z);
  float _Complex f = addf(1.5f, 2);
  printf("%g %g\n",(double)__real__ f,(double)__imag__ f);
  double _Complex w = id(z) + fromd(5);
  printf("%g %g\n",__real__ w,__imag__ w);
  double _Complex arr[3] = {1, 2, 3};
  double _Complex *p = arr; double _Complex s = 0;
  for (int i=0;i<3;i++) s += p[i]*p[i];
  printf("%g\n",__real__ s);
  struct { double _Complex z; int k; } st = {{1,2}, 3}; printf("%g %g %d\n", __real__ st.z, __imag__ st.z, st.k);
  double _Complex c2 = {3, 4}; printf("%g %g\n", __real__ c2, __imag__ c2);
  return 0;}
