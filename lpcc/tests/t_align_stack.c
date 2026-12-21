#include <stdio.h>
#include <stdalign.h>
typedef struct { char c; } __attribute__((aligned(64))) A64;
int f(int n){
  alignas(64) char a[10]; char pad; alignas(32) int b = n; _Alignas(128) long c[3];
  char d[5] __attribute__((aligned(64)));
  A64 e;
  a[0]=n; c[0]=n; d[0]=n; e.c=n;
  return (int)(((unsigned long)a%64)+((unsigned long)&b%32)+((unsigned long)c%128)+((unsigned long)d%64)+((unsigned long)&e%64))+a[0]+pad*0+b+c[0];
}
int g(int n){ char buf[n]; alignas(64) char z[4]; z[0]=n; buf[0]=1; return (int)((unsigned long)z%64)+z[0]+buf[0]; }
int main2(void);
int main(void){ main2(); printf("%d %d %d\n", f(1), f(7), g(3)); return 0; }
struct Q { int a, b; };
int h(int n){
  alignas(64) struct Q q = {n, 2}; alignas(64) int arr[4] = {1,2,3}; alignas(32) char s[8] = "hey";
  int r = (int)((unsigned long)&q%64 + (unsigned long)arr%64 + (unsigned long)s%32);
  if (n > 0) r += h(n-1);
  for (int i = 0; i < 2; i++) { alignas(128) long t = i + n; r += (int)((unsigned long)&t % 128) + (int)t; }
  return r + q.a + q.b + arr[1] + arr[3] + s[0] + s[3];
}
int main2(void){ printf("%d %d\n", h(0), h(3)); return 0; }
