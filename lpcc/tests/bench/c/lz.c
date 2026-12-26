#include <stdio.h>
#include <string.h>
#define N 200000
static unsigned char in[N],out[N*2],back[N+16];static int H[1<<14];
static int comp(int n){int o=0,i=0;memset(H,-1,sizeof H);while(i<n){int best=0,d=0;if(i+4<n){unsigned h=(in[i]|in[i+1]<<8|in[i+2]<<16)*2654435761u>>18;int c=H[h];H[h]=i;if(c>=0&&i-c<65535){int l=0;while(l<255&&i+l<n&&in[c+l]==in[i+l])l++;if(l>=4){best=l;d=i-c;}}}if(best){out[o++]=1;out[o++]=best;out[o++]=d;out[o++]=d>>8;i+=best;}else{out[o++]=0;out[o++]=in[i++];}}return o;}
static int dec(int o){int i=0,k=0;while(i<o){if(out[i]){int l=out[i+1],d=out[i+2]|out[i+3]<<8;i+=4;while(l--){back[k]=back[k-d];k++;}}else{back[k++]=out[i+1];i+=2;}}return k;}
int main(){unsigned r=1;for(int i=0;i<N;i++){r=r*1103515245+12345;in[i]=(r>>16&7)?in[i>50?i-50:0]:'a'+(r>>20)%26;}int s=0;for(int k=0;k<20;k++){int o=comp(N);s+=o+dec(o);}printf("%d %d\n",s,memcmp(in,back,N));return 0;}
