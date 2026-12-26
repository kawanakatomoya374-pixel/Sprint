#include <stdio.h>
#define N 2000
static int d[N+1][N+1];static char a[N],b[N];
int main(){unsigned r=7;for(int i=0;i<N;i++){r=r*1103515245+12345;a[i]='a'+(r>>16)%4;r=r*1103515245+12345;b[i]='a'+(r>>16)%4;}for(int k=0;k<3;k++)for(int i=1;i<=N;i++)for(int j=1;j<=N;j++)d[i][j]=a[i-1]==b[j-1]?d[i-1][j-1]+1:d[i-1][j]>d[i][j-1]?d[i-1][j]:d[i][j-1];printf("%d\n",d[N][N]);return 0;}
