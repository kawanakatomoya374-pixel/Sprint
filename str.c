#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef struct { int key; int val; } E;
static unsigned h(const char*s){unsigned x=5381;while(*s)x=x*33+(unsigned char)*s++;return x;}
int main(void){ enum{M=1<<16}; E*t=calloc(M,sizeof(E)); char buf[32]; long tot=0;
 for(int r=0;r<30;r++) for(int i=0;i<200000;i++){ sprintf(buf,"k%d",i%50000); unsigned k=h(buf)&(M-1); while(t[k].key&&t[k].key!=(int)(h(buf)|1))k=(k+1)&(M-1); t[k].key=(int)(h(buf)|1); t[k].val++; tot+=t[k].val; }
 printf("%ld\n",tot); return 0; }
