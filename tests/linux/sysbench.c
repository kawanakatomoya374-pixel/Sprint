#define _GNU_SOURCE
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <sys/syscall.h>
#define FUTEX_WAKE 1
#include <sys/mman.h>
#include <pthread.h>
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static int fx;
static int p1[2],p2[2];
static void*echo(void*a){(void)a;char c;for(;;){if(read(p1[0],&c,1)<=0)return 0;write(p2[1],&c,1);}}
int main(void){
  int N=1000;double t;
  t=now();for(int i=0;i<N;i++)syscall(SYS_getpid);printf("sysbench getpid  %.3f ms/call\n",(now()-t)/N);
  t=now();for(int i=0;i<N;i++)syscall(SYS_futex,&fx,FUTEX_WAKE,1,0,0,0);printf("sysbench futex_wake %.3f ms/call\n",(now()-t)/N);
  t=now();for(int i=0;i<N;i++){void*p=mmap(0,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);munmap(p,8192);}printf("sysbench mmap+munmap %.3f ms/pair\n",(now()-t)/N);
  pipe(p1);pipe(p2);pthread_t th;pthread_create(&th,0,echo,0);char c='x';
  t=now();for(int i=0;i<300;i++){write(p1[1],&c,1);read(p2[0],&c,1);}printf("sysbench pipe ping-pong %.3f ms/rt\n",(now()-t)/300);
  fflush(stdout);return 0;}
