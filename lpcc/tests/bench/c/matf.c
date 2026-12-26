#include <stdio.h>
typedef struct{float m[4][4];}M;static M mul(const M*a,const M*b){M r;for(int i=0;i<4;i++)for(int j=0;j<4;j++){float s=0;for(int k=0;k<4;k++)s+=a->m[i][k]*b->m[k][j];r.m[i][j]=s;}return r;}
int main(){M a={{{1,.01f,0,0},{-.01f,1,0,0},{0,0,1,.5f},{0,0,0,1}}},b=a;for(int i=0;i<300000;i++){b=mul(&a,&b);if((i&1023)==0)b=a;}printf("%.5f %.5f\n",b.m[0][0],b.m[2][3]);return 0;}
