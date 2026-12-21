#include <stdio.h>
double cv(unsigned long u) { return (double)u; }
int main(int argc, char **argv) {
    printf("%.1f %.1f %.1f %.1f\n", cv(5), cv(1UL << 63), cv(~0UL), cv(0x8000000000000401UL));
    unsigned long u = 12345 + argc; printf("%.1f %.1f\n", (double)u, (double)(float)u);
    return 0; }
