#include <stdio.h>
int main(void) {
    static char *argv[] = {0, "lpcc/tests/t_fgetc_deps.c"};
    int argc = 2;
    for (int k = 1; k < argc; k++) {
        FILE *f = fopen(argv[k], "rb"); if (!f) continue;
        unsigned long h = 1469598103934665603UL, n = 0; int c;
        while ((c = fgetc(f)) != EOF) { h = (h ^ c) * 1099511628211UL; n++; }
        fclose(f); printf("sum %s %lu %lx\n", argv[k], n, h);
    }
    return 0;
}
