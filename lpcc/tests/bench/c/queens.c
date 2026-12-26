#include <stdio.h>
static int solve(int n,unsigned c,unsigned l,unsigned r){unsigned all=(1u<<n)-1;if(c==all)return 1;int s=0;unsigned f=all&~(c|l|r);while(f){unsigned b=f&-f;f^=b;s+=solve(n,c|b,(l|b)<<1,(r|b)>>1);}return s;}
static int col[12];static int ok(int r,int c){for(int i=0;i<r;i++){int d=col[i]-c;if(d==0||d==r-i||d==i-r)return 0;}return 1;}
static int s2(int n,int r){if(r==n)return 1;int s=0;for(int c=0;c<n;c++)if(ok(r,c)){col[r]=c;s+=s2(n,r+1);}return s;}
int main(){printf("%d %d\n",solve(11,0,0,0),s2(9,0));return 0;}
