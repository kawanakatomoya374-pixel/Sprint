#include <stdio.h>
int f(int n, int a[n][n]) { return a[1][1] + a[n-1][n-1]; }
int g(int n, int m, int a[][m]) { int s = 0; for (int i = 0; i < n; i++) for (int j = 0; j < m; j++) s += a[i][j]; return s; }
int main(void) {
    int n = 3, m = 4;
    int a[n][m];
    for (int i = 0; i < n; i++) for (int j = 0; j < m; j++) a[i][j] = i * 10 + j;
    printf("%d %d %d %d\n", a[1][2], a[2][3], (int)sizeof(a), (int)sizeof(a[0]));
    int x[2][2] = {{1, 2}, {3, 4}};
    printf("%d %d\n", f(2, x), g(3, 4, a));
    int c[2][m]; c[1][m-1] = 9; printf("%d %d\n", c[1][3], (int)sizeof c);
    int d[n][2][m]; d[2][1][3] = 77; printf("%d %d\n", d[2][1][3], (int)sizeof d);
    return 0;
}
