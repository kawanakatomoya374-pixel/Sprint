#include <stdio.h>
#include <stdint.h>
static int pc(uint64_t x){x-=x>>1&0x5555555555555555ull;x=(x&0x3333333333333333ull)+(x>>2&0x3333333333333333ull);x=(x+(x>>4))&0x0f0f0f0f0f0f0f0full;return x*0x0101010101010101ull>>56;}
static uint32_t rev(uint32_t x){x=(x>>1&0x55555555)|(x&0x55555555)<<1;x=(x>>2&0x33333333)|(x&0x33333333)<<2;x=(x>>4&0x0f0f0f0f)|(x&0x0f0f0f0f)<<4;return x>>24|(x>>8&0xff00)|(x<<8&0xff0000)|x<<24;}
int main(){uint64_t x=88172645463325252ull;unsigned long s=0;for(int i=0;i<3000000;i++){x^=x<<13;x^=x>>7;x^=x<<17;s+=pc(x)+(rev((uint32_t)x)&15);}printf("%lu\n",s);return 0;}
