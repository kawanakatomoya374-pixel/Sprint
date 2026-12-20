#include <stdio.h>
#include <stdlib.h>
static void swap(int*a,int*b){int t=*a;*a=*b;*b=t;}
static void qs(int*a,int lo,int hi){ while(lo<hi){ int p=a[(lo+hi)/2],i=lo,j=hi; while(i<=j){ while(a[i]<p)i++; while(a[j]>p)j--; if(i<=j){swap(&a[i],&a[j]);i++;j--;} } if(j-lo<hi-i){qs(a,lo,j);lo=i;}else{qs(a,i,hi);hi=j;} } }
int main(void){ int n=200000; int*a=malloc(n*sizeof(int)); unsigned x=12345; for(int i=0;i<n;i++){x=x*1103515245u+12345u;a[i]=(int)(x>>8);} qs(a,0,n-1); long s=0; for(int i=1;i<n;i++) if(a[i-1]>a[i]) s++; printf("%ld %d\n",s,a[n/2]); return 0; }
