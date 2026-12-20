/* an object-like macro naming a function-like macro is rescanned with the following (args);
   a function name may be written in parentheses in its declarator */
#include <stdio.h>
#define setobj(L, a, b) { int *io1 = (a); int io2 = (b); *io1 = io2 + (L); }
#define setobj2t setobj
#define cast(t, e) ((t)(e))
int (twice)(int x);
int (twice)(int x) { return x * 2; }
int main(void) {
    int v = 0, w = 0;
    if (v) w = 1; else setobj2t(1, cast(int *, &v), 41);
    setobj2t(2, &w, twice(5));
    printf("%d %d\n", v, w);
    return 0;
}
