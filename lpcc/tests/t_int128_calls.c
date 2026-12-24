#include <stdio.h>
typedef unsigned __int128 u128; typedef __int128 i128; typedef unsigned long u64;
static void show(const char *s, u128 x) { printf("%s %016lx%016lx\n", s, (u64)(x >> 64), (u64)x); }
static u128 mk(u64 h, u64 l) { return ((u128)h << 64) | l; }
static i128 smk(long h, u64 l) { return (i128)(((u128)(u64)h << 64) | l); }
struct S { int a; u128 v; u128 w[2]; };
static u128 id(u128 x, int k) { return x + k; }
static u128 gv = 77;
int main(int argc, char **argv) {
    u128 a = mk(0x123456789abcdefUL, 0xfedcba9876543210UL), b = mk(0, 1000003), c = mk(0x10, 5);
    show("div", a / b); show("mod", a % b); show("div2", a / c); show("mod2", a % c); show("div3", b / c);
    i128 s = smk(-5, 12345), t = smk(0, 77);
    show("sdiv", (u128)(s / t)); show("smod", (u128)(s % t)); show("sdiv2", (u128)(-s / (i128)(-7)));
    int n = argc * 17;
    show("shl", a << n); show("shr", a >> n); show("sar", (u128)(s >> (n + 50))); show("shl90", a << (argc * 90));
    struct S st; st.a = 1; st.v = a; st.w[0] = b; st.w[1] = st.v * 3 + st.w[0];
    show("st", st.w[1]); show("id", id(a, 5)); show("gv", gv + argc);
    u128 *p = &st.w[1]; *p += 1; show("p", *p);
    u128 arr[4]; for (int i = 0; i < 4; i++) arr[i] = (u128)i * a;
    u128 sum = 0; for (int i = 0; i < 4; i++) sum += arr[i]; show("sum", sum);
    double d = (double)(long)(a >> 70); printf("%.0f\n", d);
    unsigned long long big = (u64)(a >> 3); printf("%llx %d\n", big, (int)(a >> 120));
    return 0;
}
