#include <stdio.h>
#define N 4096
static double x[N],y[N]; static int u[N],w[N]; static float f[N];
static void axpy(double*a,double*b,double k,int n){for(int i=0;i<n;i++)a[i]+=k*b[i];}
static long dot(int*a,int*b,int n){long s=0;for(int i=0;i<n;i++)s+=(long)a[i]*b[i];return s;}
static void scale(float*a,float k,int n){for(int i=0;i<n;i++)a[i]*=k;}
int main(void){ for(int i=0;i<N;i++){x[i]=i;y[i]=1;u[i]=i;w[i]=2;f[i]=i;} long s=0; for(int r=0;r<300;r++){axpy(x,y,0.5,N);s+=dot(u,w,N);scale(f,1.0001f,N);} printf("%f %ld %f\n",x[N-1],s,f[7]); return 0; }
