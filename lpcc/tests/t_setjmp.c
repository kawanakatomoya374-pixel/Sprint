#include <stdio.h>
#include <setjmp.h>
#include <signal.h>
#include <stdlib.h>
static jmp_buf jb; static volatile int got;
static void h(int s){ got=s; }
static void deep(int n){ if(n==0) longjmp(jb,7); deep(n-1); }
int main(){ int r=setjmp(jb); if(r==0){ puts("first"); deep(50); puts("no"); } else printf("back %d\n",r);
 int cnt=0; if(setjmp(jb)==0){ cnt++; longjmp(jb,0);} printf("cnt %d\n",cnt);
 signal(SIGUSR1,h); raise(SIGUSR1); printf("sig %d\n",got);
 signal(SIGINT,SIG_IGN); raise(SIGINT); puts("ignored");
 struct sigaction sa; sigemptyset(&sa.sa_mask); sa.sa_handler=h; sa.sa_flags=0; sigaction(SIGTERM,&sa,0); raise(SIGTERM); printf("sig %d\n",got);
 void (*old)(int)=signal(SIGUSR2,h); printf("%d\n",old==SIG_DFL);
 return 0;}
