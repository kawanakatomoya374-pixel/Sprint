#include <stdio.h>
#include <string.h>
int main(){ unsigned long s=88172645463325252UL; 
 for(int i=0;i<3000;i++){ s^=s<<13; s^=s>>7; s^=s<<17; union{double d;unsigned long u;}x; x.u=s; if(i%3==0) x.u=(x.u&0x800fffffffffffffUL)|((unsigned long)(1023+(int)(s%80)-40)<<52);
  if(x.d!=x.d||x.d-x.d!=0) continue;
  printf("%f|%.3f|%e|%.10e|%g|%.12g|%10.4f|%-12.2e|%G\n",x.d,x.d,x.d,x.d,x.d,x.d,x.d,x.d,x.d);}
 double t[]={0,0.5,1.5,2.5,0.125,1e22,1e23,123456789012345678.0,5e-324,1.7976931348623157e308,100000,1000000,0.0001,0.00001,9.9999995,0.95,99.5};
 for(int i=0;i<17;i++) printf("%g %.0f %.1f %e %.0e\n",t[i],t[i],t[i],t[i],t[i]);
 return 0;}
