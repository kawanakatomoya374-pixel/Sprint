#include <stdio.h>
#define W 128
#define H 128
static char a[H][W],b[H][W];
int main(){unsigned r=9;for(int y=0;y<H;y++)for(int x=0;x<W;x++){r=r*1103515245+12345;a[y][x]=r>>20&1;}for(int t=0;t<60;t++){for(int y=0;y<H;y++)for(int x=0;x<W;x++){int n=0;for(int j=-1;j<2;j++)for(int i=-1;i<2;i++)if(i||j)n+=a[(y+j+H)%H][(x+i+W)%W];b[y][x]=n==3||(a[y][x]&&n==2);}for(int y=0;y<H;y++)for(int x=0;x<W;x++)a[y][x]=b[y][x];}int s=0;for(int y=0;y<H;y++)for(int x=0;x<W;x++)s+=a[y][x];printf("%d\n",s);return 0;}
