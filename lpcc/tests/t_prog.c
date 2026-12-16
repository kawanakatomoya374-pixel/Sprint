#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef struct { int x, y; } Point;
typedef struct Rect { Point a, b; const char *name; } Rect;
typedef enum { OP_ADD, OP_SUB, OP_MUL } Op;
static Rect rects[3] = {{{0, 0}, {2, 3}, "r0"}, {{1, 1}, {5, 5}, "r1"}, {{2, 2}, {3, 9}, "r2"}};
static int sieve[100];
long long fibs[50];
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))
int area(Rect *r) { return (r->b.x - r->a.x) * (r->b.y - r->a.y); }
int calc(Op op, int a, int b) {
    switch (op) { case OP_ADD: return a + b; case OP_SUB: return a - b; case OP_MUL: return a * b; }
    return 0;
}
void qsort_int(int *a, int lo, int hi) {
    int i = lo, j = hi, p = a[(lo + hi) / 2], t;
    while (i <= j) {
        while (a[i] < p) i++;
        while (a[j] > p) j--;
        if (i <= j) { t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; }
    }
    if (lo < j) qsort_int(a, lo, j);
    if (i < hi) qsort_int(a, i, hi);
}
void reverse(char *s) {
    int i = 0, j = (int)strlen(s) - 1;
    while (i < j) { char t = s[i]; s[i++] = s[j]; s[j--] = t; }
}
int main(void) {
    int i, j, count = 0, data[10] = {9, 4, 7, 1, 8, 2, 6, 3, 5, 0};
    char str[32];
    Point p = {3, 4}, q;
    int **pp;
    int *pi = &i;
    q = p;
    q.x += 10;
    printf("%d %d %d %d\n", p.x, p.y, q.x, q.y);
    for (i = 0; i < 3; i++) printf("%s:%d ", rects[i].name, area(&rects[i]));
    printf("\n");
    for (i = 2; i < 100; i++) sieve[i] = 1;
    for (i = 2; i * i < 100; i++) if (sieve[i]) for (j = i * i; j < 100; j += i) sieve[j] = 0;
    for (i = 2; i < 100; i++) count += sieve[i];
    printf("primes<100: %d\n", count);
    fibs[0] = 0; fibs[1] = 1;
    for (i = 2; i < 50; i++) fibs[i] = fibs[i - 1] + fibs[i - 2];
    printf("fib49=%lld\n", fibs[49]);
    qsort_int(data, 0, LEN(data) - 1);
    for (i = 0; i < LEN(data); i++) printf("%d", data[i]);
    printf("\n");
    strcpy(str, "Low Power C");
    reverse(str);
    printf("%s|%d|%d\n", str, MIN(3, 9), MAX(3, 9));
    printf("%d %d %d\n", calc(OP_ADD, 6, 3), calc(OP_SUB, 6, 3), calc(OP_MUL, 6, 3));
    pp = &pi;
    *pi = 77;
    printf("%d %d\n", **pp, i);
    printf("%s\n", "tab\there \"q\" \\ \x41\101");
    printf("%d %d\n", (int)sizeof(Rect), (int)sizeof(long long));
    { unsigned long h = 5381; const char *s = "hash me"; while (*s) h = h * 33 + (unsigned char)*s++; printf("%lu\n", h); }
    i = 3, j = 4;
    printf("%d\n", (i, j));
    return 0;
}
