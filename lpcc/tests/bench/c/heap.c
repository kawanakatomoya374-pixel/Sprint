#include <stdio.h>
static int h[100001],n;static void push(int v){int i=++n;while(i>1&&h[i/2]>v){h[i]=h[i/2];i/=2;}h[i]=v;}
static int pop(void){int r=h[1],v=h[n--],i=1;while(i*2<=n){int c=i*2;if(c<n&&h[c+1]<h[c])c++;if(h[c]>=v)break;h[i]=h[c];i=c;}h[i]=v;return r;}
int main(){unsigned r=1,s=0;for(int k=0;k<3;k++){for(int i=0;i<100000;i++){r=r*1103515245+12345;push(r>>8);}for(int i=0;i<100000;i++)s=s*31+pop();}printf("%u\n",s);return 0;}
