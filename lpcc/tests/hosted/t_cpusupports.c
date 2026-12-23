#include <stdio.h>
int main(void) {
    __builtin_cpu_init();
    printf("%d%d%d%d%d\n", !!__builtin_cpu_supports("sse2"), !!__builtin_cpu_supports("avx2"), !!__builtin_cpu_supports("adx"), !!__builtin_cpu_supports("bmi2"), !!__builtin_cpu_supports("popcnt"));
    return 0;
}
