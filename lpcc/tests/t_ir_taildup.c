#include <stdio.h>
/* every case ends in the same small "advance and loop" block */
static long run(const int *code, int n) {
    long acc = 1, aux = 0;
    const int *pc = code;
    for (;;) {
        switch (*pc) {
        case 0: acc += 3; break;
        case 1: acc *= 2; break;
        case 2: acc -= aux; break;
        case 3: aux += acc & 7; break;
        case 4: acc ^= 0x55; break;
        case 5: if (acc > 1000) acc >>= 3; break;
        case 6: aux = aux * 3 + 1; break;
        case 7: return acc + aux;
        default: acc++; break;
        }
        pc++;
        if (pc - code >= n) return -1;
    }
}
int main(void) {
    int code[40];
    unsigned x = 12345;
    for (int t = 0; t < 5; t++) {
        for (int i = 0; i < 39; i++) { x = x * 1103515245u + 12345u; code[i] = (x >> 16) % 7; }
        code[39] = 7;
        printf("%ld\n", run(code, 40));
    }
    return 0;
}
