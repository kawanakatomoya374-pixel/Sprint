#include <stdio.h>
int main(){int s=0;for(int y=0;y<200;y++)for(int x=0;x<200;x++){double cr=x/100.0-1.5,ci=y/100.0-1.0,zr=0,zi=0;int i;for(i=0;i<200;i++){double t=zr*zr-zi*zi+cr;zi=2*zr*zi+ci;zr=t;if(zr*zr+zi*zi>4)break;}s+=i;}printf("%d\n",s);return 0;}
