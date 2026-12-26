#include <stdio.h>
typedef int(*F)(int,int);static int a(int x,int y){return x+y;}static int b(int x,int y){return x-y;}static int c(int x,int y){return x^y;}static int d(int x,int y){return x*3+y;}
static F t[4]={a,b,c,d};typedef struct O O;struct O{const struct V*v;int x;};struct V{int(*get)(O*);void(*add)(O*,int);};static int g(O*o){return o->x;}static void ad(O*o,int n){o->x+=n;}static const struct V v={g,ad};
int main(){int s=1;O o={&v,1};for(int i=0;i<5000000;i++){s=t[i&3](s,i);o.v->add(&o,s&7);s+=o.v->get(&o);}printf("%d\n",s);return 0;}
