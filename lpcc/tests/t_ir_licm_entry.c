#include <stdio.h>
/* a jump table that enters a loop in the middle (Duff's device): code hoisted out of the loop would be skipped */
struct S { int pad[70]; int cnt; int sum; };
static void duff(struct S *p, const int *from, int n) {
    int k = (n + 7) / 8;
    switch (n % 8) {
    case 0: do { p->sum += *from++; p->cnt++;
    case 7: p->sum += *from++; p->cnt++;
    case 6: p->sum += *from++; p->cnt++;
    case 5: p->sum += *from++; p->cnt++;
    case 4: p->sum += *from++; p->cnt++;
    case 3: p->sum += *from++; p->cnt++;
    case 2: p->sum += *from++; p->cnt++;
    case 1: p->sum += *from++; p->cnt++;
            } while (--k > 0);
    }
}
static const unsigned char tab[256] = {1, 2, 3, 4, 5};
static unsigned hash(const unsigned char *z) {
    unsigned h = 0, c;
    while ((c = *z++) != 0) { h += tab[c]; h *= 0x9e3779b1u; }
    return h;
}
int main(void) {
    int a[64];
    for (int i = 0; i < 64; i++) a[i] = i * 3 + 1;
    for (int n = 1; n < 40; n += 7) {
        struct S s = {{0}, 0, 0};
        duff(&s, a, n);
        printf("%d %d %d\n", n, s.cnt, s.sum);
    }
    printf("%u %u\n", hash((const unsigned char *)"\1\2\3\4\5\2\1"), hash((const unsigned char *)""));
    return 0;
}
