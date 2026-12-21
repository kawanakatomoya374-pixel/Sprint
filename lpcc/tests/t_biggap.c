#include <stdio.h>
int a[2000000] = {1, 2, 3, [1999999] = 9};
int b[1000000] = {7, [500000] = 8, [999999] = 6};
const char *n[] = {"p", "qq"};
int *pp = &b[500000];
int main(void){ int s = 0; for (int i = 0; i < 2000000; i++) s += a[i]; for (int i = 0; i < 1000000; i++) s += b[i]; a[1000000] = 5; printf("%d %d %d %s %d\n", s, a[2], a[1999999], n[1], *pp); return 0; }
