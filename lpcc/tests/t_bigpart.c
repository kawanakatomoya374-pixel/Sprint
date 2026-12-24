#include <stdio.h>
int a[3000000] = {1, 2, 3};
static int b[1000] = {5};
int c[2000000] = {[1999999] = 9};
const char *names[] = {"x", "yy"};
int main(void){ a[2999999] = 4; printf("%d %d %d %d %d %s %d\n", a[0], a[2], a[2999999], b[0], b[999], names[1], c[1999999] + c[5]); return 0; }
