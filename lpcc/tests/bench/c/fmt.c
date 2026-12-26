#include <stdio.h>
#include <string.h>
int main(){char b[128];unsigned long s=0;for(int i=0;i<60000;i++){s+=sprintf(b,"%d %s %5.2f %x %-8d|%c",i,"abc",i*.25,i,i%100,'a'+i%26);s+=(unsigned char)b[i%20];}printf("%lu\n",s);return 0;}
