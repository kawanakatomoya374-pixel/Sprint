#include <stdio.h>
static struct{int a,b,c;long n;int t[64];}G;int cnt;static void step(int i){G.a+=i;G.b^=G.a;G.c=G.b>>3;G.n+=G.c&15;G.t[i&63]+=G.a;cnt++;if(cnt>1000)cnt=0;}
int main(){for(int i=0;i<8000000;i++)step(i);long s=G.n;for(int i=0;i<64;i++)s+=G.t[i];printf("%ld %d\n",s,cnt);return 0;}
