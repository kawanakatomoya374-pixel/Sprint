#include <stdio.h>
_Static_assert(sizeof(int) == 4, "int is 4 bytes");
_Static_assert(sizeof(long) >= 8, "long");
#define KIND(x) _Generic((x), int: 1, long: 2, double: 3, char*: 4, default: 0)
_Noreturn void bye(int c) { printf("bye\n"); exit(c); }
struct S { char c; _Alignas(8) int v; };
static _Thread_local int tl = 7;
int main(void) {
    _Static_assert(1, "local");
    int i = 0; long l = 0; double d = 0; char *s = "x"; float f = 0;
    printf("%d %d %d %d %d\n", KIND(i), KIND(l), KIND(d), KIND(s), KIND(f));
    printf("%d %d %d\n", (int)_Alignof(int), (int)_Alignof(double), (int)_Alignof(char));
    printf("%d\n", _Generic(i + 1L, long: 10, default: 20));
    printf("%d\n", tl);
    bye(3);
    return 0;
}
