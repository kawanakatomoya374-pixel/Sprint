/* a long double after arguments that are already in registers must not disturb them; a program may redeclare a built-in */
#include <stdio.h>
char labs();
static void b(char *buf, unsigned long len, long double v, int mode) { int l = snprintf(buf, len, "%.17Lg", v); printf("%d [%s] %lu %d\n", l, buf, len, mode); }
int main(void) {
    char buf[64];
    long double one = 1.5L;
    int i = 7;
    b(buf, sizeof buf, one, 2);
    printf("%d %d %Lg %d\n", i, i + 1, one * 2, i + 2);
    snprintf(buf, sizeof buf, "%d %d %d %Lg %d", 1, 2, 3, one, 4);
    puts(buf);
    return 0;
}
