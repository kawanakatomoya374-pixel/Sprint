#include <stdio.h>
int f(int n){ int s=0; int i=0; top: if(i>=n) goto done; s+=i; i++; goto top; done: return s; }
int g(int x){ switch(x){ case 1 ... 3: return 10; case 5: return 5; case 10 ... 20: return 20; default: return -1; } }
int h(int n){ for(int i=0;i<n;i++){ for(int j=0;j<n;j++){ if(i*j>20) goto out; } } return 0; out: return 1; }
int test2(void);
int main(){ test2(); printf("%d %d %d %d %d %d %d\n", f(10), g(2), g(4), g(15), g(21), h(3), h(9)); return 0; }
union U { int i; float f; char c[4]; };
static union U gu;
int cnt(void){ static int n; static const int t[4]={1,2,3,4}; return n++ + t[n&3]; }
int uu(int x){ union U u; u.i = x; return u.c[0] + u.c[1]; }
int test2(void){ int s=0; for(int i=0;i<5;i++) s+=cnt(); gu.i=7; printf("%d %d %d\n", s, uu(0x0102), gu.i); return 0; }
