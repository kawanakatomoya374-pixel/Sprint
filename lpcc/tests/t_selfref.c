#include <stdio.h>
struct s { struct { int addr; } u; };
#define addr u.addr
#define ID(x) (x)
#define LOG(...) do { printf(__VA_ARGS__); } while (0)
int main(void) {
    int foo = 1;
#define foo (4 + foo)
    struct s v;
    v.addr = 7;
    LOG("%d %d %d\n", ID(v.addr), ID(ID(foo)), foo);
    return 0;
}
