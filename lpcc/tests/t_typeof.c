#include <stdio.h>
#define MAX(a,b) ({ typeof(a) _a=(a); typeof(b) _b=(b); _a>_b?_a:_b; })
int main(){ int i=3; double d=2.5; typeof(i) j=7; __typeof__(d*2) e=1.5; typeof(int*) p=&i; _Atomic(long) y=5; _Atomic int z=2;
 printf("%d %g %d %d %ld %d %d\n",j,e,*p,(int)sizeof(e),y,z,(int)sizeof(typeof(y))); return 0;}
