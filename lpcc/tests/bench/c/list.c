#include <stdio.h>
typedef struct L{struct L*n;int v;}L;static L p[100000];
static L*merge(L*a,L*b){L h,*t=&h;while(a&&b){if(a->v<=b->v){t->n=a;a=a->n;}else{t->n=b;b=b->n;}t=t->n;}t->n=a?a:b;return h.n;}
static L*sort(L*l){if(!l||!l->n)return l;L*s=l,*f=l->n;while(f&&f->n){s=s->n;f=f->n->n;}L*r=s->n;s->n=0;return merge(sort(l),sort(r));}
int main(){unsigned r=1,s=0;for(int k=0;k<4;k++){for(int i=0;i<100000;i++){r=r*1103515245+12345;p[i].v=r>>8;p[i].n=i<99999?&p[i+1]:0;}L*l=sort(p);for(;l;l=l->n)s=s*31+l->v;}printf("%u\n",s);return 0;}
