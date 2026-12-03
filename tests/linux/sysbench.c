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
static void*echo2(void*a){(void)a;return 0;}
int main(void){
  int N=1000;double t;
  t=now();for(int i=0;i<N;i++)syscall(SYS_getpid);printf("sysbench getpid  %.3f ms/call\n",(now()-t)/N);
  t=now();for(int i=0;i<N;i++)syscall(SYS_futex,&fx,FUTEX_WAKE,1,0,0,0);printf("sysbench futex_wake %.3f ms/call\n",(now()-t)/N);
  t=now();for(int i=0;i<N;i++){void*p=mmap(0,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);munmap(p,8192);}printf("sysbench mmap+munmap %.3f ms/pair\n",(now()-t)/N);
  t=now();for(int i=0;i<200;i++){void*p=mmap(0,1<<20,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);mprotect(p,65536,PROT_READ|PROT_WRITE);munmap(p,1<<20);}printf("sysbench mmap(PROT_NONE)+mprotect+munmap %.3f ms/triple\n",(now()-t)/200);
  t=now();for(int i=0;i<2000;i++){volatile char c=*(volatile char*)"x";(void)c;}printf("sysbench user loop %.3f ms/2000\n",now()-t);
  { char*m=mmap(0,64<<20,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);t=now();for(int i=0;i<16384;i++)m[(long)i*4096]=1;printf("sysbench page faults %.4f ms/fault (16384 pages)\n",(now()-t)/16384);munmap(m,64<<20);}
  { t=now();for(int i=0;i<100;i++){pthread_t th2;pthread_create(&th2,0,echo2,0);pthread_join(th2,0);}printf("sysbench thread create+join %.3f ms/thread\n",(now()-t)/100);}
  t=now();for(int i=0;i<500;i++)syscall(SYS_umask,022);printf("sysbench umask (linuxd round trip) %.3f ms/call\n",(now()-t)/500);
  t=now();for(int i=0;i<500;i++)syscall(SYS_mprotect,(void*)0x1000,0,0);printf("sysbench mprotect(len 0) %.3f ms/call\n",(now()-t)/500);
  pipe(p1);pipe(p2);pthread_t th;pthread_create(&th,0,echo,0);char c='x';
  t=now();for(int i=0;i<300;i++){write(p1[1],&c,1);read(p2[0],&c,1);}printf("sysbench pipe ping-pong %.3f ms/rt\n",(now()-t)/300);
  fflush(stdout);return 0;}
