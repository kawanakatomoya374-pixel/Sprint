#include <stdio.h>
#include <string.h>
struct P { const char *n; int v; };
int sum(int k) {
    int a[] = {1, 2, 3, k};
    const char *names[] = {"x", "yy", "zzz", NULL};
    char s[] = "hello";
    short h[] = {5, 6, 7};
    int t = 0;
    for (unsigned i = 0; i < sizeof a / sizeof *a; i++) t += a[i];
    for (int i = 0; names[i]; i++) t += (int)strlen(names[i]);
    return t + (int)sizeof s + (int)sizeof h + h[2] + s[1];
}
int main(void) { printf("%d %d\n", sum(4), sum(10)); return 0; }
