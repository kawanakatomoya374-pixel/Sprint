#include <stdio.h>
__attribute__((weak)) extern int missing_fn(void);
extern int missing_var __attribute__((__weak__));
__attribute__((weak)) int twice(int x) { return 2 * x; }
int main(void) { printf("%d %d %d\n", missing_fn != 0, &missing_var != 0, twice(21)); return 0; }
