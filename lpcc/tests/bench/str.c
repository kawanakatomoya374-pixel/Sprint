#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static unsigned h(const char*s){unsigned x=5381;while(*s)x=x*33+(unsigned char)*s++;return x;}
int main(void){ char buf[64]; unsigned t=0; for(int i=0;i<200000;i++){ int n=0; unsigned v=i*2654435761u; while(v){buf[n++]='a'+v%26;v/=26;} buf[n]=0; t+=h(buf)+strlen(buf); } printf("%u\n",t); return 0; }
