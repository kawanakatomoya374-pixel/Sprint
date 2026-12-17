#include <stdio.h>
#include <stdlib.h>
int main(void){ int n=50000000; char*s=calloc(n+1,1); long c=0; for(int i=2;i<=n;i++){ if(!s[i]){c++; for(long j=(long)i*i;j<=n;j+=i)s[j]=1;} } printf("%ld\n",c); return 0; }
