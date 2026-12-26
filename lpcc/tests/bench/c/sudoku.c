#include <stdio.h>
#include <string.h>
static int g[81],R[9],C[9],B[9];static long nodes;static int go(int i){while(i<81&&g[i])i++;if(i==81)return 1;nodes++;int r=i/9,c=i%9,b=r/3*3+c/3;for(int v=1;v<=9;v++){int m=1<<v;if((R[r]|C[c]|B[b])&m)continue;g[i]=v;R[r]|=m;C[c]|=m;B[b]|=m;if(go(i+1))return 1;g[i]=0;R[r]^=m;C[c]^=m;B[b]^=m;}return 0;}
int main(){const char*s="..............3.85..1.2.......5.7.....4...1...9.......5......73..2.1........4...9";s="8..........36......7..9.2...5...7.......457.....1...3...1....68..85...1..9....4..";for(int k=0;k<20;k++){memset(R,0,36);memset(C,0,36);memset(B,0,36);for(int i=0;i<81;i++){g[i]=s[i]=='.'?0:s[i]-'0';if(g[i]){int m=1<<g[i];R[i/9]|=m;C[i%9]|=m;B[i/27*3+i%9/3]|=m;}}go(0);}printf("%ld %d%d%d\n",nodes,g[0],g[1],g[2]);return 0;}
