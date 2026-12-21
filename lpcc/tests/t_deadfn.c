#include <stdio.h>
static int dead1(int x) { return x * 3; }
static int dead2(int x) { return dead1(x) + 1; }
static int live2(int x) { return x + 100; }
static int live1(int x) { return live2(x) * 2; }
static int viadata(int x) { return x - 1; }
static int (*tab[])(int) = { viadata, live2 };
static int rec(int n) { return n ? n + rec(n - 1) : 0; }
static int deadrec(int n) { return n ? deadrec(n - 1) : 0; }
static int lastdead(int x) { return x; }
int main(void) {
    printf("%d %d %d %d\n", live1(1), tab[0](5), tab[1](5), rec(4));
    return 0;
}
