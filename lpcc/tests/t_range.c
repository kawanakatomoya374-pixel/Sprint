/* GNU range designators `[a ... b] = v`, also with computed goto labels */
int puts(const char *); int printf(const char *, ...);
struct p { int x, y; };
static const int g[] = { [0 ... 3] = 7, [2] = 1, [5 ... 6] = 9 };
static const struct p gp[4] = { [0 ... 3].y = 5, [1 ... 2] = { 3, 4 } };
static int run(int k) {
    static const void *const tab[8] = { [0 ... 7] = &&other, [3] = &&three };
    goto *tab[k];
three: return 3;
other: return -1;
}
int main(void) {
    int l[6] = { [1 ... 4] = 2, [3] = 8 };
    int s = 0;
    for (int i = 0; i < (int)(sizeof g / sizeof *g); i++) s = s * 10 + g[i];
    printf("%d %d\n", s, (int)(sizeof g / sizeof *g));
    for (int i = 0; i < 4; i++) printf("%d,%d ", gp[i].x, gp[i].y);
    for (int i = 0; i < 6; i++) printf("%d", l[i]);
    printf(" %d %d\n", run(3), run(5));
    return 0;
}
