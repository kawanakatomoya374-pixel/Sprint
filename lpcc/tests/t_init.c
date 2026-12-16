#include <stdio.h>
struct P { int x, y; };
struct R { struct P a; int arr[4]; const char *name; };
int g[6] = { [4] = 9, [1] = 3, 5 };
struct P gp = { .y = 7, .x = 2 };
struct R gr = { .name = "rr", .a.y = 11, .arr[2] = 6 };
struct P tab[] = { [1] = {3, 4}, [0] = {.y = 8} };
int sized[] = { 1, 2, [5] = 6, 7 };
int sum(struct P p) { return p.x * 10 + p.y; }
int total(int *a, int n) { int t = 0, i; for (i = 0; i < n; i++) t += a[i]; return t; }
int main(void) {
    int i;
    for (i = 0; i < 6; i++) printf("%d ", g[i]);
    printf("\n%d %d\n", gp.x, gp.y);
    printf("%d %d %d %s\n", gr.a.x, gr.a.y, gr.arr[2], gr.name);
    printf("%d %d %d %d\n", tab[0].x, tab[0].y, tab[1].x, tab[1].y);
    printf("%d %d\n", (int)(sizeof sized / sizeof sized[0]), sized[6]);
    int l[5] = { [2] = 5, 1, [0] = 4 };
    printf("%d %d %d %d %d\n", l[0], l[1], l[2], l[3], l[4]);
    struct R r = { .arr = {1, 2}, .a = {.y = 5}, .name = "loc" };
    printf("%d %d %d %d %s\n", r.arr[0], r.arr[1], r.a.x, r.a.y, r.name);
    printf("%d\n", sum((struct P){ .y = 4, .x = 3 }));
    printf("%d\n", total((int[]){ 1, 2, 3, 4 }, 4));
    struct P *pp = &(struct P){ 5, 6 };
    printf("%d\n", pp->x + pp->y);
    printf("%d\n", (struct P){ 7, 8 }.y);
    return 0;
}
