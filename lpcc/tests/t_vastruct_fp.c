#include <stdarg.h>
#include <stdio.h>
typedef struct{double x,y;}D2; typedef struct{float a,b;}F2; typedef struct{long n;double d;}M; typedef struct{double d;long n;}M2; typedef struct{double a,b,c;}Big;
double f(int k,...){va_list ap;va_start(ap,k);double s=0;
for(int i=0;i<k;i++){ D2 a=va_arg(ap,D2); s+=a.x+a.y; F2 b=va_arg(ap,F2); s+=b.a*b.b; M m=va_arg(ap,M); s+=m.n+m.d; M2 n=va_arg(ap,M2); s+=n.d*n.n; Big g=va_arg(ap,Big); s+=g.a+g.b+g.c; int q=va_arg(ap,int); s+=q;}
va_end(ap);return s;}
int main(){D2 a={1,2};F2 b={3,4};M m={5,6};M2 n={7,8};Big g={1,2,3};
printf("%g\n",f(1,a,b,m,n,g,9));
printf("%g\n",f(3,a,b,m,n,g,1,a,b,m,n,g,2,a,b,m,n,g,3));}
