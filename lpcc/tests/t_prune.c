#include <stdio.h>
static int unused_a[5000] = {1, 2, 3};
static const char *unused_s = "never referenced";
static int chain_b[4] = {5, 6, 7, 8};
static int *chain_a[2] = {chain_b, chain_b + 0};
static int *chain_unused[2] = {unused_a, chain_b};
static char tail1[100];
static const char *names[] = {"alpha", "beta", "gamma"};
static double dd[3] = {1.5, 2.5, 3.5};
int exported[3] = {9, 8, 7};
int f(int i) { static int cnt = 10; static int dead[64] = {4}; (void)dead; return cnt += i; }
int main(void) {
    tail1[99] = 'x';
    for (int i = 0; i < 3; i++) printf("%s %g\n", names[i], dd[i]);
    printf("%d %d %d %d\n", *chain_a[0], *chain_a[1], exported[2], tail1[99]);
    printf("%d\n", f(1));
    printf("%d\n", f(2));
    return 0;
}
