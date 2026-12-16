#include <stdio.h>
enum color { RED, GREEN = 5, BLUE };
#define SQ(x) ((x) * (x))
#define MAXN 10
typedef unsigned long ulong_t;
static int counter;
int next(void) { static int n = 100; return n++; }
int classify(int x) {
    switch (x) {
    case 0: return 10;
    case 1:
    case 2: return 20;
    case 5: { int t = x * 2; return t; }
    default: break;
    }
    return -1;
}
int main(void) {
    int i, j, k = 0;
    ulong_t big = 1;
    for (i = 0; i < MAXN; i++) { if (i == 3) continue; if (i == 8) break; k += i; }
    printf("k=%d\n", k);
    i = 0; while (i < 5) i++;
    do { i--; } while (i > 2);
    printf("i=%d\n", i);
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) counter += i * j;
    printf("counter=%d\n", counter);
    printf("%d %d %d\n", classify(0), classify(1), classify(2));
    printf("%d %d\n", classify(5), classify(9));
    printf("%d %d %d\n", RED, GREEN, BLUE);
    printf("%d\n", SQ(3 + 1));
    { int n1 = next(); int n2 = next(); printf("%d %d\n", n1, n2); }
    for (i = 0; i < 20; i++) big *= 3;
    printf("%lu\n", big);
    i = 0;
loop:
    i++;
    if (i < 4) goto loop;
    printf("%d\n", i);
#ifdef MAXN
    printf("defined\n");
#else
    printf("undefined\n");
#endif
#if MAXN > 5 && !defined(FOO)
    printf("big\n");
#endif
    for (int z = 0; z < 2; z++) printf("z%d ", z);
    printf("\n");
    return 0;
}
