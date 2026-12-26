#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef struct E{struct E*n;int c;char k[16];}E;static E*t[4096],pool[20000];static int np;
static unsigned h(const char*s){unsigned v=5381;while(*s)v=v*33^(unsigned char)*s++;return v;}
static int inc(const char*k){unsigned i=h(k)&4095;for(E*e=t[i];e;e=e->n)if(!strcmp(e->k,k))return ++e->c;E*e=&pool[np++];strcpy(e->k,k);e->c=1;e->n=t[i];t[i]=e;return 1;}
static void num(char*o,unsigned v){char b[12];int n=0;do b[n++]='0'+v%10;while(v/=10);while(n)*o++=b[--n];*o=0;}
int main(){unsigned r=1;long s=0;char b[16];for(int i=0;i<800000;i++){r=r*1103515245+12345;b[0]='k';num(b+1,(r>>16)%15000);s+=inc(b);}printf("%ld %d\n",s,np);return 0;}
