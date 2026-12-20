/* bugs found building SQLite: a parameter is defined on entry (constant folding, immediates),
   a value defined in a rotated loop's condition lives around the back edge, elided braces in
   local initializers, constant addresses and float constants in static data, local struct tags */
#include <stdio.h>
#include <string.h>
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned short u16;

__attribute__((noinline)) int ext_param(int o) { if (o == -1) { o = 0; } return (u8)o; }
__attribute__((noinline)) int sink(int x) { return x; }
__attribute__((noinline)) int cond_param(int *a, int n, int mode) {
    int i, c = 0;
    if (mode == 1) { n = 0; }
    for (i = 0; i < n; i++) c += a[i];
    return c;
}
__attribute__((noinline)) void heap_ins(u32 *h, u32 x) {
    u32 j, i;
    i = ++h[0];
    h[i] = x;
    while ((j = i / 2) > 0 && h[j] > h[i]) { x = h[j]; h[j] = h[i]; h[i] = x; i = j; }
}
struct F { int a; int b[2]; };
struct E { void *p; char *z; struct { u8 sf; unsigned e : 2; } fg; union { struct { u32 a; u16 b; } x; int c; } u; };
static const unsigned char tbl[8] = {0, 1, 2, 3, 4, 5, 6, 7};
static const unsigned char *const ptrs[] = { &tbl[3], &tbl[8 - 2] };
static const double secs[] = { 30.0 * 86400.0, (1.0 + 2.0) / 4.0 };
static const char *(names[]) = { "a", "b" };;
int main(void) {
    int arr[3] = {1, 2, 3};
    u32 h[8]; memset(h, 0, sizeof h);
    struct F f[3] = {0};
    struct E e[2] = {0};
    struct F g[2] = {1, 2, 3, 4, 5, 6};
    heap_ins(h, 5); heap_ins(h, 3); heap_ins(h, 9); heap_ins(h, 1);
    struct T1 { int q; } t1 = {7};
    int l[5];
    int (*rp)[1] = 0; (void)rp;
    printf("%d %d %d\n", ext_param(1), ext_param(-1), ext_param(300));
    printf("%d %d\n", cond_param(arr, 3, 0), cond_param(arr, 3, 1));
    printf("%u %u %u %u %u\n", h[0], h[1], h[2], h[3], h[4]);
    printf("%d %d %d %d\n", f[2].b[1], e[1].u.c, g[1].a, g[1].b[1]);
    printf("%d %d %.1f %.2f %s %d\n", *ptrs[0], *ptrs[1], secs[0], secs[1], names[1], t1.q);
    printf("%d\n", (int)(sizeof(l) / sizeof(l[0])));
    return 0;
}
