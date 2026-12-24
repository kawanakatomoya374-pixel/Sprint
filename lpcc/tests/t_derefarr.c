#include <stdio.h>
struct L { int n; int props[1]; };
struct M { int a; char name[8]; int m[2][3]; };
static const unsigned char map[] = {5, 6, 7, 8};
int f(struct L *l, struct M *q) {
    int s = (int)sizeof(*l->props) + (int)(sizeof(map) / sizeof(*map)) + (int)sizeof(*q->m) + (int)sizeof(**q->m);
    s += *l->props + *q->name + **q->m + *map;
    return s;
}
int g(void) { int m[2][3] = {{1, 2, 3}, {4, 5, 6}}; int (*pa)[3] = m; return (int)sizeof(*pa) * 100 + (*pa)[1] + (*(pa + 1))[2]; }
int main(void) { struct L l = {1, {40}}; struct M q = {0, "z", {{7, 8, 9}, {1, 2, 3}}}; printf("%d %d\n", f(&l, &q), g()); return 0; }
