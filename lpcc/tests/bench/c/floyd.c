#include <stdio.h>
#define N 150
static int d[N][N];
int main(){unsigned r=3;for(int i=0;i<N;i++)for(int j=0;j<N;j++){r=r*1103515245+12345;d[i][j]=i==j?0:(r>>16)%1000+1;}for(int t=0;t<3;t++)for(int k=0;k<N;k++)for(int i=0;i<N;i++)for(int j=0;j<N;j++)if(d[i][k]+d[k][j]<d[i][j])d[i][j]=d[i][k]+d[k][j];int s=0;for(int i=0;i<N;i++)for(int j=0;j<N;j++)s+=d[i][j];printf("%d\n",s);return 0;}
