#include <stdio.h>
#include <stdint.h>
static uint32_t a[400],b[400],c[800];
static void mul(int n){for(int i=0;i<2*n;i++)c[i]=0;for(int i=0;i<n;i++){uint64_t k=0;for(int j=0;j<n;j++){uint64_t t=(uint64_t)a[i]*b[j]+c[i+j]+k;c[i+j]=(uint32_t)t;k=t>>32;}c[i+n]=(uint32_t)k;}}
int main(){for(int i=0;i<400;i++){a[i]=i*2654435761u;b[i]=~a[i]*7;}for(int r=0;r<50;r++){mul(400);a[r]^=c[r+100];}unsigned s=0;for(int i=0;i<800;i++)s=s*31+c[i];printf("%u\n",s);return 0;}
