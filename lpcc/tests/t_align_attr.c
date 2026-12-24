#include <stdio.h>
char b1[10] __attribute__((aligned(64))) = {1};
char b2[10] __attribute__((aligned(128)));
__attribute__((aligned(256))) int b3[4] = {1,2,3,4};
static long b4 __attribute__((aligned(32)));
char b5[10] __attribute__((aligned(64))) = {0};
struct __attribute__((aligned(64))) S { char c; };
struct S s1;
int t2(void);
int main(void){
 static int ls __attribute__((aligned(64))) = 3;
 printf("%d %d %d %d %d %d %d %d\n",(int)((unsigned long)b1%64),(int)((unsigned long)b2%128),(int)((unsigned long)b3%256),(int)((unsigned long)&b4%32),(int)((unsigned long)b5%64),(int)((unsigned long)&s1%64),(int)((unsigned long)&ls%64),(int)sizeof(struct S));
 t2(); return 0;}
struct M { char c; int x __attribute__((aligned(32))); };
struct T { char c; } __attribute__((aligned(16)));
union U { char c; } __attribute__((aligned(128)));
int t2(void){ struct M m; return printf("%d %d %d %d\n",(int)sizeof(struct M),(int)sizeof(struct T),(int)sizeof(union U),(int)_Alignof(struct S)); }
