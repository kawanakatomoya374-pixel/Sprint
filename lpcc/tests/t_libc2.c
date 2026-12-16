#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <locale.h>
#include <inttypes.h>
#include <iso646.h>
#include <float.h>
int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
int main(void) {
    char *e; double dd = strtod("3.14159xyz", &e); printf("%.3f %s\n", dd, e);
    printf("%g %g %g\n", atof("1e10"), atof("-2.5e-3"), strtod("0x1.8p1", 0));
    printf("%ld %lu %lld\n", strtol("-123", 0, 10), strtoul("ff", 0, 16), strtoll("9223372036854775807", 0, 10));
    errno = 0; strtoul("99999999999999999999999", 0, 10); printf("%d\n", errno == ERANGE);
    char s[] = "a,b;;c"; for (char *t = strtok(s, ",;"); t; t = strtok(0, ",;")) printf("[%s]", t); printf("\n");
    int a[] = {5, 1, 9}; qsort(a, 3, sizeof(int), cmp); int k = 9; int *f = bsearch(&k, a, 3, sizeof(int), cmp); printf("%d %d\n", a[0], f == a + 2);
    div_t d = div(17, 5); printf("%d %d %zu %zu\n", d.quot, d.rem, strspn("aabbc", "ab"), strcspn("hello", "l"));
    printf("%s %d %d\n", strerror(2), 1 and 0, 5 xor 1);
    printf("%d %g\n", DBL_DIG, DBL_EPSILON); printf("%s\n", setlocale(LC_ALL, "") );
    printf("%d\n", getenv("HOME") != 0 || 1);
    return 0;
}
