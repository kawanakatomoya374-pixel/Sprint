#include <stdio.h>
int main(){int o;long l;unsigned u;unsigned long ul;
{int r=__builtin_add_overflow(2147483647,1,&o);printf("%d %d\n",r,o);}
{int r=__builtin_add_overflow(5,1,&o);printf("%d %d\n",r,o);}
{int r=__builtin_mul_overflow(65536,65536,&o);printf("%d %d\n",r,o);}
printf("%d\n",__builtin_sub_overflow(0u,1u,&u));
long m=9223372036854775807L;
printf("%d %d %d\n",__builtin_add_overflow(m,1L,&l),__builtin_mul_overflow(m,2L,&l),__builtin_mul_overflow(3L,4L,&l));
unsigned long big=~0UL;
printf("%d %d %d\n",__builtin_add_overflow(big,1UL,&ul),__builtin_mul_overflow(big,2UL,&ul),__builtin_sub_overflow(1UL,2UL,&ul));
printf("%d %d %d %d\n",__builtin_popcount(7),__builtin_popcountll(0xF0F0UL),__builtin_parity(7),__builtin_ffsll(8));
printf("%d %d %lu\n",__builtin_clzl(0xF0F0UL),__builtin_ctzl(0xF0F0UL),__builtin_bswap64(1UL));
printf("%d %g\n",__builtin_abs(-3),__builtin_fabs(-2.5)+__builtin_sqrt(4.0));
}
