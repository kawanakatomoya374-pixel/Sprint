#include <stdio.h>
#include <string.h>
int zeros[1000];
static long szero[300];
int init4[4] = {1, 2, 3, 4};
int *pz = &zeros[5];
long *ps = &szero[7];
char big[1 << 20];
static int zi[8] = {0};
int fz(void) { static int cnt[16]; return ++cnt[3]; }
int main(void) {
    zeros[5] = 7; szero[7] = 9; big[(1 << 20) - 1] = 3; zi[2] = 4;
    int s = 0;
    for (int i = 0; i < 1000; i++) s += zeros[i];
    for (int i = 0; i < 300; i++) s += (int)szero[i];
    for (int i = 0; i < 8; i++) s += zi[i];
    printf("%d %d %d %d\n", s, *pz, (int)*ps, init4[3]);
    printf("%d %d %d\n", (int)big[(1 << 20) - 1], 0, (int)big[100]);
    fz(); printf("%d\n", fz());
    return 0;
}
