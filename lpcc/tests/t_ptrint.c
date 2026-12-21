#include <stdio.h>
struct S { int a; long b; };
long a1 = (long)((int *)0 + 3);
long a2 = (long)((struct S *)16 + 2);
long a3 = (long)(2 + (long *)8);
long a4 = (long)((short *)100 - 5);
long a5 = (long)((int *)40 - (int *)16);
long a6 = (long)((char *)100 + 7);
long a7 = (long)&((struct S *)0)->b;
long a8 = (long)(int *)(8 + 4);
enum { E = (int)((int *)0 + 4) };
int arr[E];
int main(void){ printf("%ld %ld %ld %ld %ld %ld %ld %ld %d\n",a1,a2,a3,a4,a5,a6,a7,a8,(int)sizeof arr); return 0; }
