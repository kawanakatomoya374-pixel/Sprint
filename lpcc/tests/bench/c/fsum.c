#include <stdio.h>
#define N 4096
static double x[N],y[N];static float f[N],g[N];
static double dot(const double*a,const double*b,int n){double s=0;for(int i=0;i<n;i++)s+=a[i]*b[i];return s;}
static double var(const double*a,int n){double m=0,v=0;for(int i=0;i<n;i++)m+=a[i];m/=n;for(int i=0;i<n;i++)v+=(a[i]-m)*(a[i]-m);return v/n;}
static float maxf(const float*a,int n){float m=a[0];for(int i=1;i<n;i++)if(a[i]>m)m=a[i];return m;}
int main(){for(int i=0;i<N;i++){x[i]=i*.5;y[i]=1.0/(i+1);f[i]=i%77*.25f;}double s=0;for(int r=0;r<700;r++){s+=dot(x,y,N)+var(x,N)+maxf(f,N);for(int i=0;i<N;i++)g[i]=f[i]*1.5f+(float)i;x[r]+=g[r];}printf("%.6f\n",s);return 0;}
