#include <stdio.h>
#include <stdbool.h>
/* _Bool conversion, binary literals, case ranges, predefined macros */
int main(void) {
    bool b = 5, c = 0, d = 0.5, e = (int *)0;
    int v = 256; bool f = v; _Bool g = (_Bool)3.0;
    printf("%d %d %d %d %d %d\n", b, c, d, e, f, g);
    printf("%d %d\n", 0b1011, 0B11110000);
    for (int i = 0; i < 9; i++) {
        switch (i) { case 1 ... 3: printf("r"); break; case 5: printf("f"); break; case 7 ... 8: printf("z"); break; default: printf("d"); }
    }
    printf("\n%d %d %d\n", __STDC_VERSION__ >= 201112L, __STDC__, __STDC_HOSTED__);
    return 0;
}
