#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
int main(void){unsigned long x=1;for(int i=0;i<64;i++,x=x*2+(i%3==0)){if(x)printf("%d %d %d %d %d %d|",__builtin_ctzl(x),__builtin_clzl(x),(unsigned)x?__builtin_ctz(x):-1,(unsigned)x?__builtin_clz(x):-1,__builtin_popcountl(x),__builtin_popcount(x));printf("%lx %x %d\n",__builtin_bswap64(x),__builtin_bswap32(x),__builtin_ffsl(x));}
for(int c=-1;c<256;c++)printf("%d%d%d%d%d%d%d%d %d %d ",!!isdigit(c),!!isalpha(c),!!isalnum(c),!!isspace(c),!!isupper(c),!!islower(c),!!isxdigit(c),!!isprint(c),toupper(c),tolower(c));puts("");
double d[]={-1.5,-0.0,0,2.5,1e300,-3.49,INFINITY};for(int i=0;i<7;i++)printf("%g %g %g %g %g %g %g\n",fabs(d[i]),floor(d[i]),ceil(d[i]),trunc(d[i]),rint(d[i]),sqrt(fabs(d[i])),(double)fabsf((float)d[i]));
char b[9000];for(int o=0;o<20;o++)for(int n=0;n<40;n++){memset(b,0,200);for(int i=0;i<n;i++)b[o+i]='a'+i%5;char e[100];strcpy(e+o%8,b+o);printf("%zu %d %d %d %d ",strlen(b+o),strcmp(b+o,e+o%8),strcmp(b+o,"abcdeabcdeabcdeabcdeabcdeabcdeabcdeabcdeabcdeabcde")<0,strncmp(b+o,"abcdeabcdeabx",13)>0,memcmp(b+o,"abcdeabcdeabcdeaacdeabcdeabcdeabcdeabcdeabcde",n)>0);char*q=strchr(b+o,'d'),*r=strstr(b+o,"dea"),*m=memchr(b+o,'e',n);printf("%ld %ld %ld %d\n",q?q-b:-1,r?r-b:-1,m?m-b:-1,strchr(b+o,0)==b+o+n);}
for(int n=0;n<300;n+=7)for(int k=0;k<40;k+=3){for(int i=0;i<700;i++)b[i]=i*7;memmove(b+k,b+20,n);unsigned h=0;for(int i=0;i<700;i++)h=h*31+(unsigned char)b[i];memset(b+k,n,n);memcpy(b+400,b+k/2,n);for(int i=0;i<700;i++)h=h*31+(unsigned char)b[i];printf("%x ",h);}puts("");return 0;}
