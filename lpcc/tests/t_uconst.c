#include <stdio.h>
unsigned f(unsigned v){ unsigned k = 2654435761U; return (v*k)>>17; }
unsigned g(unsigned v){ return (v*3U)>>17; }
int main(void){ printf("%d %d %d %u %u\n", (int)sizeof(2654435761U), (int)sizeof(0x9E3779B1), (int)sizeof(4000000000u), f(0x12345678), g(0xF2345678)); return 0; }
