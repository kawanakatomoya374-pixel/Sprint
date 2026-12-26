#include <stdio.h>
typedef unsigned char b;static b S[256];static b x2(b a){return (b)(a<<1^((a>>7)*0x1b));}
static void init(void){b p=1,q=1;do{p=p^x2(p);q^=q<<1;q^=q<<2;q^=q<<4;if(q&0x80)q^=9;b x=q^(b)(q<<1|q>>7)^(b)(q<<2|q>>6)^(b)(q<<3|q>>5)^(b)(q<<4|q>>4);S[p]=x^0x63;}while(p!=1);S[0]=0x63;}
static void rnd(b*s,const b*k){b t[16];for(int c=0;c<4;c++)for(int r=0;r<4;r++)t[4*c+r]=S[s[4*((c+r)&3)+r]];for(int c=0;c<4;c++){b*a=t+4*c,e=a[0]^a[1]^a[2]^a[3],u=a[0];s[4*c]=a[0]^e^x2(a[0]^a[1])^k[4*c];s[4*c+1]=a[1]^e^x2(a[1]^a[2])^k[4*c+1];s[4*c+2]=a[2]^e^x2(a[2]^a[3])^k[4*c+2];s[4*c+3]=a[3]^e^x2(a[3]^u)^k[4*c+3];}}
int main(){init();b s[16]={0},k[16];for(int i=0;i<16;i++)k[i]=i*11;for(int i=0;i<200000;i++)rnd(s,k);for(int i=0;i<16;i++)printf("%02x",s[i]);puts("");return 0;}
