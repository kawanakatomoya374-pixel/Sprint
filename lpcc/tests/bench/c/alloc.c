#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct T{struct T*l,*r;}T;static T*mk(int d){T*t=malloc(sizeof*t);if(d){t->l=mk(d-1);t->r=mk(d-1);}else t->l=t->r=0;return t;}static int ck(T*t){int n=1;if(t->l)n+=ck(t->l)+ck(t->r);free(t);return n;}
int main(){int s=0;for(int i=0;i<60;i++)s+=ck(mk(12));char*b=0;size_t n=0,c=0;for(int i=0;i<300000;i++){if(n==c){c=c?c*2:16;b=realloc(b,c);}b[n++]=i;}s+=b[1234];free(b);printf("%d\n",s);return 0;}
