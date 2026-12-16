#include <stdio.h>
#include <math.h>
int main(){
 double xs[]={0.001,0.5,1,1.5,2.7,10,123.456,-0.7,-3.2,1e-5,1e5};
 for(int i=0;i<11;i++){double x=xs[i];
  printf("%.10g %.10g %.10g %.10g %.10g %.10g\n",sin(x),cos(x),tan(x),atan(x),exp(x/10),sqrt(fabs(x)));
  printf("%.10g %.10g %.10g %.10g %.10g\n",log(fabs(x)),log10(fabs(x)),floor(x),ceil(x),round(x));
  printf("%.10g %.10g %.10g %.10g %.10g\n",sinh(x/10),cosh(x/10),tanh(x),asin(x/200),acos(x/200));
  printf("%.10g %.10g %.10g %.10g %.10g\n",pow(fabs(x),2.5),pow(2,x),cbrt(x),fmod(x,0.3),hypot(x,3));
  printf("%.10g %.10g %.10g %.10g\n",atan2(x,2),trunc(x),expm1(x/100),log1p(fabs(x)/100));
  printf("%.8g %.8g %.8g\n",erf(x/5),tgamma(fabs(x)/10+1),asinh(x));
 }
 printf("%g %g %g %g\n",pow(2,10),pow(-2,3),pow(2,-2),pow(10,15));
 printf("%d %d %d\n",isnan(NAN),isinf(INFINITY),isfinite(1.0));
 printf("%f %f %f\n",sqrtf(2.0f),sinf(1.0f),powf(2.0f,0.5f));
 int e; double m=frexp(48.0,&e); printf("%g %d %g\n",m,e,ldexp(m,e));
 double ip; double fr=modf(3.75,&ip); printf("%g %g\n",fr,ip);
 printf("%g %g %g\n",remainder(7,2),remainder(7,3),M_PI);
 printf("%g %g\n",HUGE_VAL, -HUGE_VAL);
 return 0;}
