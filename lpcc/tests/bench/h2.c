#include <stdio.h>
#include <stdlib.h>
typedef struct{int k,v;}E;
int main(void){ int m=1<<18; E*t=calloc(m,sizeof(E)); long s=0; for(int i=1;i<150000;i++){ unsigned k=i*2654435761u; int p=(k>>6)&(m-1); while(t[p].k&&t[p].k!=(int)k)p=(p+1)&(m-1); t[p].k=(int)k;t[p].v=i; } for(int i=1;i<150000;i++){ unsigned k=i*2654435761u; int p=(k>>6)&(m-1); while(t[p].k!=(int)k)p=(p+1)&(m-1); s+=t[p].v; } printf("%ld\n",s); return 0; }
