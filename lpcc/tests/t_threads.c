/* LPCC_NOOBJ: uses the LPCC built-in <threads.h> */
#include <stdio.h>
#include <threads.h>
#include <stdatomic.h>
static mtx_t m; static cnd_t cv; static long counter; static atomic_long ac; static int ready; static once_flag of=ONCE_FLAG_INIT; static int onced;
static void once_fn(void){ onced++; }
static int worker(void *a){ int id=(int)(long)a; for(int i=0;i<20000;i++){ mtx_lock(&m); counter++; mtx_unlock(&m); atomic_fetch_add(&ac,2);} call_once(&of,once_fn); return id*10; }
static int waiter(void *a){ mtx_lock(&m); while(!ready) cnd_wait(&cv,&m); mtx_unlock(&m); return 99; }
int main(){ mtx_init(&m,mtx_plain); cnd_init(&cv); thrd_t t[4]; for(int i=0;i<4;i++) if(thrd_create(&t[i],worker,(void*)(long)(i+1))!=thrd_success) puts("fail");
 int tot=0,r; for(int i=0;i<4;i++){ thrd_join(t[i],&r); tot+=r; }
 printf("%ld %ld %d %d\n",counter,(long)atomic_load(&ac),tot,onced);
 thrd_t w; thrd_create(&w,waiter,0); struct timespec ts={0,50000000}; thrd_sleep(&ts,0); mtx_lock(&m); ready=1; cnd_signal(&cv); mtx_unlock(&m); thrd_join(w,&r); printf("%d\n",r);
 mtx_t rm; mtx_init(&rm,mtx_recursive); mtx_lock(&rm); mtx_lock(&rm); mtx_unlock(&rm); mtx_unlock(&rm); puts("rec ok");
 return 0;}
