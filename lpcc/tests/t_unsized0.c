/* `T a[] = { 0 };` takes its length from the initializer, also when it is all zero */
int printf(const char *, ...);
static unsigned char a[] = { 0x00 };
long b[] = { 0 };
static int c[] = { 0, };
struct s { int x, y; } d[] = { 0 };
int main(void) {
    static short e[] = { 0 };
    int f[] = { 0 };
    printf("%zu %zu %zu %zu %zu %zu %d\n", sizeof a, sizeof b, sizeof c, sizeof d, sizeof e, sizeof f, a[0] + (int)b[0] + c[0] + d[0].x + e[0] + f[0]);
    return 0;
}
