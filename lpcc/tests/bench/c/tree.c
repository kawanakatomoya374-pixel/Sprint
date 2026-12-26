#include <stdio.h>
#include <stdlib.h>
typedef struct N{struct N*l,*r;int k,p;}N;static N pool[60000];static int np;
static N*rot(N*t,int left){if(left){N*r=t->r;t->r=r->l;r->l=t;return r;}N*l=t->l;t->l=l->r;l->r=t;return l;}
static N*ins(N*t,int k,int p){if(!t){N*n=&pool[np++];n->k=k;n->p=p;n->l=n->r=0;return n;}if(k<t->k){t->l=ins(t->l,k,p);if(t->l->p>t->p)t=rot(t,0);}else if(k>t->k){t->r=ins(t->r,k,p);if(t->r->p>t->p)t=rot(t,1);}return t;}
static int find(N*t,int k){while(t){if(t->k==k)return 1;t=k<t->k?t->l:t->r;}return 0;}static int depth(N*t){if(!t)return 0;int a=depth(t->l),b=depth(t->r);return 1+(a>b?a:b);}
int main(){N*t=0;unsigned r=5;for(int i=0;i<50000;i++){r=r*1103515245+12345;int k=r>>12;r=r*1103515245+12345;t=ins(t,k,r>>1);}int s=0;for(int i=0;i<1000000;i++){r=r*1103515245+12345;s+=find(t,r>>12);}printf("%d %d\n",s,depth(t));return 0;}
