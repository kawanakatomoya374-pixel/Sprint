#include <stdio.h>
int main(){unsigned r=1;long s=0;for(int i=0;i<4000000;i++){r=r*1103515245+12345;int v=(int)r;s+=v/10+v%7+(int)(r/100u)+(int)(r%1000u)+v/8+v%16;long q=(long)r*r;s+=q/1000003+(unsigned long)q%97;}printf("%ld\n",s);return 0;}
