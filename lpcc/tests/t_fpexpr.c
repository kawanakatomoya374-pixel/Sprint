#include <stdio.h>
struct P { double x, y; float f; };
static double g[8]; static float gf[8]; static struct P sp[4];
double add3(double a, double b, double c){ return a*b+c; }
int main(){ double a=1.5,b=2.25,c=-0.5; float f=1.25f,h=3.5f; int i=3; long L=7; unsigned u=9; double r[8]; float rf[8];
 r[0]=a*b+c; r[1]=a*(b+c)-f; r[2]=(a+b)*(c+h)/f; r[3]=a/b/c; r[4]=i*a+L*b-u*c; r[5]=a*2+3*b; r[6]=-a*b+(f*h); r[7]=add3(a,b,c)*b+a*add3(c,b,a);
 for(int k=0;k<8;k++) printf("%.10g ",r[k]); puts("");
 rf[0]=f*h+f; rf[1]=f/h-i; rf[2]=f*a; rf[3]=(f+h)*(f-h); rf[4]=h*h*h*h/f; rf[5]=f*2; rf[6]=f+i*L; rf[7]=(float)(a*b)*h;
 for(int k=0;k<8;k++) printf("%.6g ",rf[k]); puts("");
 double s=0; for(int k=0;k<8;k++){ s+=r[k]*k; s-=rf[k]/(k+1); s*=1.0001; s/=1.00005; } printf("%.12g\n",s);
 for(int k=0;k<8;k++){ g[k]=k*0.5; gf[k]=k*0.25f; g[k]+=gf[k]*2; g[k]*=g[k]-1; gf[k]-=g[k]; gf[k]/=3; }
 for(int k=0;k<8;k++) printf("%.8g %.6g ",g[k],gf[k]); puts("");
 for(int k=0;k<4;k++){ sp[k].x=k+0.5; sp[k].y=sp[k].x*sp[k].x; sp[k].f=sp[k].y-sp[k].x; sp[k].x+=sp[k].f; sp[k].y*=2; sp[k].f/=2;} 
 for(int k=0;k<4;k++) printf("%.8g %.8g %.6g ",sp[k].x,sp[k].y,sp[k].f); puts("");
 double *p=g; float *q=gf; double t=0; for(int k=0;k<8;k++){ t+=p[k]*q[k]; p[k]=p[k]*0.5+q[k]; *q++ += p[k]; } printf("%.10g %.10g\n",t,gf[3]);
 double w=(s+=1.5)*2; double z; z=w; z+=w*=2; printf("%.10g %.10g %.10g\n",s,w,z);
 double m=a>b? a*b:b*c; int ok=(a*b>c*c); printf("%g %d %d\n",m,ok,a*b==2.25*1.5); 
 long double ld=a*b; unsigned long big=1ul<<63; double dd=a*big; printf("%g %g\n",(double)ld,dd);
 return 0;}
