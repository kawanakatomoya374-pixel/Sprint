#include <stdio.h>
static unsigned T[256];static unsigned char d[65536];
int main(){for(unsigned i=0;i<256;i++){unsigned c=i;for(int k=0;k<8;k++)c=c&1?0xEDB88320u^(c>>1):c>>1;T[i]=c;}for(int i=0;i<65536;i++)d[i]=(unsigned char)(i*7+(i>>8));unsigned c=~0u;for(int r=0;r<200;r++)for(int i=0;i<65536;i++)c=T[(c^d[i])&255]^(c>>8);printf("%08x\n",~c);return 0;}
