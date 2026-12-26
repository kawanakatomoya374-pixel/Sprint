#include <stdio.h>
#include <string.h>
static const char A[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";static unsigned char in[30000],back[30003];static char out[40004];static signed char D[256];
int main(){for(int i=0;i<30000;i++)in[i]=i*i>>3;memset(D,-1,256);for(int i=0;i<64;i++)D[(int)A[i]]=i;unsigned s=0;for(int r=0;r<100;r++){char*o=out;for(int i=0;i<30000;i+=3){unsigned v=in[i]<<16|in[i+1]<<8|in[i+2];*o++=A[v>>18];*o++=A[v>>12&63];*o++=A[v>>6&63];*o++=A[v&63];}unsigned char*b=back;for(int i=0;i<40000;i+=4){int v=D[(int)out[i]]<<18|D[(int)out[i+1]]<<12|D[(int)out[i+2]]<<6|D[(int)out[i+3]];*b++=v>>16;*b++=v>>8;*b++=v;}s+=back[r*7]+memcmp(in,back,30000);in[r]++;}printf("%u\n",s);return 0;}
