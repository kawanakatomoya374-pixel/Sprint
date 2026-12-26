#include <stdio.h>
#include <math.h>
#define N 1024
static double re[N],im[N],cs[N/2],sn[N/2];
static void fft(void){for(int i=1,j=0;i<N;i++){int b=N>>1;for(;j&b;b>>=1)j^=b;j^=b;if(i<j){double t=re[i];re[i]=re[j];re[j]=t;t=im[i];im[i]=im[j];im[j]=t;}}for(int l=2;l<=N;l<<=1){int h=l>>1,st=N/l;for(int i=0;i<N;i+=l)for(int k=0;k<h;k++){double wr=cs[k*st],wi=sn[k*st];double xr=re[i+k+h]*wr-im[i+k+h]*wi,xi=re[i+k+h]*wi+im[i+k+h]*wr;re[i+k+h]=re[i+k]-xr;im[i+k+h]=im[i+k]-xi;re[i+k]+=xr;im[i+k]+=xi;}}}
int main(){for(int i=0;i<N/2;i++){cs[i]=cos(6.283185307179586*i/N);sn[i]=-sin(6.283185307179586*i/N);}for(int i=0;i<N;i++){re[i]=i%17;im[i]=0;}for(int r=0;r<300;r++){fft();for(int i=0;i<N;i++){re[i]/=32;im[i]/=32;}}double s=0;for(int i=0;i<N;i++)s+=re[i]*re[i];printf("%.6f\n",s);return 0;}
