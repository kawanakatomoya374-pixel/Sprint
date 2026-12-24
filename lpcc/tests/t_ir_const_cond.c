/* constant loop/if conditions in the IR path */
#include <stdio.h>
__attribute__((noinline)) int f(int n) {
    int s = 0, i;
    for (i = 0; 1; i++) { if (i >= n) break; s += i; }
    while (1) { s++; if (s > 100) break; }
    do { s += 2; } while (0);
    if (0) s = -1;
    if (1) s += 3;
    for (i = 0; 0; i++) s = -5;
    return s;
}
int main(void) { printf("%d %d %d\n", f(0), f(5), f(200)); return 0; }
