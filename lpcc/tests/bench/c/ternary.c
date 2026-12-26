#include <stdio.h>
static int clamp(int v,int a,int b){return v<a?a:v>b?b:v;}static int sgn(int x){return (x>0)-(x<0);}static int mx(int a,int b){return a>b?a:b;}static int ab(int x){return x<0?-x:x;}
int main(){unsigned r=1;int s=0;for(int i=0;i<6000000;i++){r=r*1103515245+12345;int v=(int)(r>>16)-32768;s+=clamp(v,-1000,1000)+sgn(v)+mx(v,i&1023)+ab(v);if(v&1)s^=v;}printf("%d\n",s);return 0;}
