#include <stdio.h>
static int num(int c){ return c>='0'&&c<='9'; }
int main(void){ int (*f)(int) = &num; int (*g)(int) = num; int (**h)(int) = &f; printf("%d %d %d\n", f('5'), g('x'), (*h)('7')); return 0; }
