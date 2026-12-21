#include <stdio.h>
struct S { int a; long b; char c[3]; };
int ia[10]; long la[10]; struct S sa[4]; short sh[8]; char ca[8];
int *p1 = ia + 3;
long *p2 = la + 2;
struct S *p3 = sa + 2;
short *p4 = &sh[1] + 2;
int *p5 = 2 + ia;
int *p6 = ia + 5 - 2;
long *p7 = &la[5] - 3;
char *p8 = ca + 4;
int *p9 = (int *)ca + 1;
int (*pp)[10] = (int(*)[10])ia + 0;
void *vp = (char *)ia + 8;
int *p10 = &ia[1] + 1;
int main(void){
 printf("%ld %ld %ld %ld %ld %ld %ld %ld %ld %ld %ld\n",(long)(p1-ia),(long)(p2-la),(long)(p3-sa),(long)(p4-sh),(long)(p5-ia),(long)(p6-ia),(long)(p7-la),(long)(p8-ca),(long)(p9-(int*)ca),(long)((char*)vp-(char*)ia),(long)(p10-ia));
 return 0;}
