#include <stdio.h>
#include <stdalign.h>
_Alignas(64) char a1[10] = {1};
_Alignas(64) char a2[10];
alignas(256) int a3[4] = {1,2,3,4};
alignas(128) static long a4;
alignas(4096) char a5[100];
_Alignas(64) char z1[10] = {0};
char x1;
int main(void) {
    static alignas(64) int ls = 5;
    printf("%d %d %d %d %d %d %d\n", (int)((unsigned long)a1 % 64), (int)((unsigned long)a2 % 64), (int)((unsigned long)a3 % 256), (int)((unsigned long)&a4 % 128), (int)((unsigned long)a5 % 4096), (int)((unsigned long)z1 % 64), (int)((unsigned long)&ls % 64));
    return a3[3] + ls + x1 + a1[0];
}
