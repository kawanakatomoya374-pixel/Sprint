#include <stdio.h>
#include <stdlib.h>
static int a[30000],b[30000];static int cmp(const void*x,const void*y){int p=*(const int*)x,q=*(const int*)y;return p<q?-1:p>q;}
static void ins(int*v,int n){for(int i=1;i<n;i++){int x=v[i],j=i-1;while(j>=0&&v[j]>x){v[j+1]=v[j];j--;}v[j+1]=x;}}
static void shell(int*v,int n){for(int g=n/2;g;g/=2)for(int i=g;i<n;i++){int x=v[i],j=i;for(;j>=g&&v[j-g]>x;j-=g)v[j]=v[j-g];v[j]=x;}}
static void radix(unsigned*v,unsigned*t,int n){for(int s=0;s<32;s+=8){int c[257]={0};for(int i=0;i<n;i++)c[(v[i]>>s&255)+1]++;for(int i=0;i<256;i++)c[i+1]+=c[i];for(int i=0;i<n;i++)t[c[v[i]>>s&255]++]=v[i];unsigned*x=v;v=t;t=x;}}
int main(){unsigned r=1,s=0;for(int k=0;k<6;k++){for(int i=0;i<30000;i++){r=r*1103515245+12345;a[i]=r>>4;}if(k%3==0)qsort(a,30000,4,cmp);else if(k%3==1)shell(a,30000);else radix((unsigned*)a,(unsigned*)b,30000);if(k==0)ins(a,30000);for(int i=0;i<3000;i++)b[i]=a[29999-i*7];ins(b,3000);for(int i=0;i<3000;i++)s=s*31+b[i];for(int i=0;i<30000;i++)s=s*31+a[i];}printf("%u\n",s);return 0;}
