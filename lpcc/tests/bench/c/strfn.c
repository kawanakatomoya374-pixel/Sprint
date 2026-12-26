#include <stdio.h>
#include <string.h>
static char b[4096],c[4096];
int main(){unsigned long s=0;for(int i=0;i<4000;i++)b[i]='a'+i%26;for(int r=0;r<20000;r++){b[r%4000]^=1;s+=strlen(b+r%100);strcpy(c,b+r%3000);s+=strcmp(c,b+r%3000);char*q=strchr(b,'z');s+=q?q-b:0;memcpy(c+1,b,1000);memmove(c,c+3,900);memset(c+500,r,300);s+=c[700];q=strstr(b+r%500,"xyza");s+=q?q-b:1;}printf("%lu\n",s);return 0;}
