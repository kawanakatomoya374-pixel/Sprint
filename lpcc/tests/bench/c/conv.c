#include <stdio.h>
int main(){double s=0;long t=0;float f=0;for(int i=0;i<3000000;i++){double d=i*.37;int k=(int)d;long l=(long)(d*3);unsigned u=(unsigned)d;s+=k+(double)l+u;f=(float)s*.5f;t+=(short)i+(signed char)(i>>2)+(unsigned char)k;s-=f*1e-3;}printf("%.3f %ld\n",s,t);return 0;}
