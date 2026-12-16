#include <stdio.h>
#define STR(x) #x
#define XSTR(x) STR(x)
#define CAT(a, b) a ## b
#define VAR(n) int CAT(v, n) = n * 2
#define LOG(fmt, ...) printf("[log] " fmt "\n", ## __VA_ARGS__)
#define VER 42
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define FIELD(n) struct { int CAT(f_, n); }
VAR(1);
VAR(2);
int CAT(x, y) = 7;
int main(void) {
    printf("%s %s\n", STR(hello world), XSTR(VER));
    printf("%d %d %d\n", v1, v2, xy);
    LOG("plain");
    LOG("n=%d s=%s", 5, "ok");
    printf("%d %s\n", MAX(3, 9), STR(a + b));
    FIELD(q) s;
    s.f_q = 3;
    printf("%d\n", s.f_q);
    printf("%d\n", __LINE__);
    return 0;
}
