#include <stdio.h>
int f(int s, int n) {
    int r = 0;
    for (int k = 0; k < 6 && s < 9; k++) {
        switch (s) {
        case 0:
            if (n > 3) { r += 1; s = 2; } else { s = 1; }
            if (s == 1)
        case 1:
            { r += 10; if (n > 100) break; }
        case 2:
            r += 100; s = 3; break;
        case 3:
            r += 1000; s = 9; break;
        }
    }
    return r;
}
int main(void) { printf("%d %d %d %d\n", f(0, 1), f(0, 5), f(1, 5), f(0, 200)); return 0; }
