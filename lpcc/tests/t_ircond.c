#include <stdio.h>
static int t(int a,int b,int c,int d){
  int r=0;
  if (a && b) r|=1;
  if (a || b) r|=2;
  if (a && b || c) r|=4;
  if (a || b && c) r|=8;
  if ((a || b) && (c || d)) r|=16;
  if (!(a && b)) r|=32;
  if (!(a || b) || c && d) r|=64;
  while (a && !b && c) { r|=128; break; }
  for (int i=0; i<3 && (a||c); i++) r+=256;
  if (a == 1 && b > 0 || c < 1 && d) r|=512;
  if ((a && b) || (c && d)) r|=1024;
  if (a && (b || c) && d) r|=2048;
  int q = a && b; r += q*4096;
  int z; if ((z = a) && b) r|=8192;
  if (a ? b : c && d) r|=16384;
  return r; }
int main(){ int s=0; for(int m=0;m<16;m++) s=s*31+t(m&1,(m>>1)&1,(m>>2)&1,(m>>3)&1); printf("%d\n", s); return 0; }
