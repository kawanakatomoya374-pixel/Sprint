#include <stdio.h>
static int add3(int a, int b, int c) { return a * 100 + b * 10 + c; }
static int id(int x) { return x; }
int main(void) {
    int i = 0, n = 0;
    printf("%d\n", add3(1, ({ int t = id(2); t; }), 3));
    printf("%d\n", id(5) + ({ int t = id(6); t + id(1); }) * id(2));
    while (({ int k = i; k < 4; })) { n += ({ int u = i * 2; u; }); i++; }
    printf("%d %d\n", n, i);
    __typeof__(({ double q = 2.5; q; })) dv = 4;
    printf("%f %d\n", dv, (int)sizeof(({ long l = 1; l; })));
    int r = ({ int a = ({ int b = 3; b * 2; }); a + 1; });
    printf("%d\n", r);
    switch (({ int w = 2; w; })) { case 2: printf("two\n"); break; default: printf("other\n"); }
    return ({ int z = 0; z; });
}
