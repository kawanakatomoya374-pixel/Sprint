/* needs -lm for gcc */
#include <stdio.h>
#include <math.h>
static double sq(double x){ return x*x; }
static float halve(float x){ return x*0.5f; }
int main(){
 double s=0, t=1, u=0; float f=0, g=1; int n=0;
 for(int i=1;i<=1000;i++){ s+=i*0.5; t*=1.0001; t/=1.00005; u-=sq(i*0.01); f+=halve(i); g=g*1.001f+0.5f; s-=t*0.1; if(s>1e9) s=0; n+=(int)(s>t); }
 printf("%.10g %.10g %.10g %.6g %.6g %d\n",s,t,u,f,g,n);
 double a=0,b=0; for(int i=0;i<100;i++){ a++; b--; ++a; --b; a+=b; a=a*0.5; b=-a+i; } printf("%g %g\n",a,b);
 double acc=0; for(int i=0;i<50;i++){ double v=i*1.5; double w=v*v; acc+=w; acc+=sqrt(w); if(v>20) acc-=1; } printf("%.8g\n",acc);
 float fa=1, fb=2; double da=3; for(int i=0;i<20;i++){ fa=fa*fb+da; fb=fb/1.5f; da=da+fa*0.25; fa=(float)da; } printf("%.6g %.6g %.8g\n",fa,fb,da);
 double x=0; for(int i=0;i<10;i++){ x = x + i; x = (x > 20) ? x/2 : x*2; } printf("%g\n",x);
 double p=2; for(int i=0;i<10;i++){ p = p*p; if(p>1e100) p=sqrt(p); long q=(long)p; p+=q%3; } printf("%.12g\n",p);
 double m=1,k=0; for(int i=0;i<10;i++){ k=(m+=1.5)*2; } printf("%g %g\n",m,k);
 double r1=0,r2=0; for(int i=0;i<10;i++){ r1+=i; r2+=r1; printf("%g ",r2); } puts("");
 return 0;}
