#include <stdio.h>
static int fib(int n){return n<2?n:fib(n-1)+fib(n-2);}static int ack(int m,int n){return m==0?n+1:n==0?ack(m-1,1):ack(m-1,ack(m,n-1));}static int tak(int x,int y,int z){return y<x?tak(tak(x-1,y,z),tak(y-1,z,x),tak(z-1,x,y)):z;}
static void hanoi(int n,int a,int b,int c,long*m){if(!n)return;hanoi(n-1,a,c,b,m);++*m;hanoi(n-1,c,b,a,m);}
int main(){long m=0;hanoi(18,1,2,3,&m);printf("%d %d %d %ld\n",fib(30),ack(2,300),tak(16,10,4),m);return 0;}
