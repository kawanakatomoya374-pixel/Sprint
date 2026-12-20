/* strtod of fractions with leading zeros after the point */
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    const char *t[] = {"0.002", "0.05", "0.0004", "1.002", "0.2", "12.5", "0.000123", "100.0025", "0.0e0", "5e-3"};
    for (int i = 0; i < 10; i++) printf("%s -> %.9g\n", t[i], strtod(t[i], 0));
    return 0;
}
