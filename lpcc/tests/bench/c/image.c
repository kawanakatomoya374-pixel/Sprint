#include <stdio.h>
#define W 320
#define H 200
static unsigned char a[H][W],b[H][W];
int main(){for(int y=0;y<H;y++)for(int x=0;x<W;x++)a[y][x]=x*y+x;for(int r=0;r<30;r++){for(int y=1;y<H-1;y++)for(int x=1;x<W-1;x++){int s=0;for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)s+=a[y+j][x+i];b[y][x]=s/9;}for(int y=0;y<H;y++)for(int x=0;x<W;x++){int v=b[y][x]*3/2-20;a[y][x]=v<0?0:v>255?255:v;}}unsigned s=0;for(int y=0;y<H;y++)for(int x=0;x<W;x++)s=s*31+a[y][x];printf("%u\n",s);return 0;}
