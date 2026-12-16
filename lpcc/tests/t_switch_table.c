#include <stdio.h>
static int f(int x){ switch(x){ case 0: return 10; case 1: return 11; case 2: return 12; case 4: return 14; case 5: return 15; case 7: return 17; default: return -1; } }
static int g(unsigned c){ int n=0; switch(c){ case 'a': n+=1; case 'b': n+=2; break; case 'c': n+=3; case 'd': case 'e': n+=4; break; case 'f': n+=5; break; case 'h': n+=7; } return n; }
static int neg(int x){ switch(x){ case -3: return 1; case -2: return 2; case -1: return 3; case 0: return 4; case 1: return 5; case 3: return 6; } return 0; }
static int nodef(long x){ int r=0; switch(x){ case 100: r=1; break; case 101: r=2; break; case 102: r=3; break; case 103: r=4; break; case 104: r=5; break; } return r; }
int main(){ int t=0; for(int i=-5;i<12;i++) t=t*3+f(i)+g('a'+i+5)*7+neg(i-1)+nodef(97+i+5); printf("%d\n",t); for(int i=-2;i<10;i++) printf("%d,%d,%d,%d ",f(i),g('a'+i),neg(i),nodef(98+i)); puts(""); return 0;}
