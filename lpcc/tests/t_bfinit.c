#include <stdio.h>
struct A { unsigned a:3, b:5; } s1 = {5, 17};
struct B { int c:4; } s2 = {-3};
struct C { long d:40; } s3 = {123456789012};
struct D { unsigned a:3, b:5; int c:4; };
int main(void){ struct D l = {5,17,-3}; printf("%d %d %d %d %d %d %d\n", s1.a, s1.b, s2.c, (int)(s3.d>>8), l.a, l.b, l.c); s1.a += 2; printf("%d\n", s1.a); return 0; }
