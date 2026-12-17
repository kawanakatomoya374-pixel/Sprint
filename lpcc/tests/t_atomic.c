/* LPCC_NOOBJ: uses the LPCC built-in <stdatomic.h> */
#include <stdio.h>
#include <stdatomic.h>
int main(){ atomic_int a=ATOMIC_VAR_INIT(5); atomic_long b=10; atomic_uchar c=250; atomic_flag fl=ATOMIC_FLAG_INIT;
 int o=atomic_fetch_add(&a,3); printf("%d %d\n",o,atomic_load(&a));
 atomic_fetch_sub(&a,10); printf("%d\n",(int)atomic_load(&a));
 long o2=atomic_exchange(&b,99); printf("%ld %ld\n",o2,atomic_load(&b));
 atomic_fetch_add(&c,10); printf("%d\n",(int)atomic_load(&c));
 int e=3; int r=atomic_compare_exchange_strong(&a,&e,50); printf("%d %d %d\n",r,e,(int)atomic_load(&a));
 e=-2; r=atomic_compare_exchange_strong(&a,&e,60); printf("%d %d %d\n",r,e,(int)atomic_load(&a));
 atomic_fetch_or(&a,1); atomic_fetch_and(&a,~2); atomic_fetch_xor(&a,0xf0); printf("%d\n",(int)atomic_load(&a));
 {int f1=atomic_flag_test_and_set(&fl); int f2=atomic_flag_test_and_set(&fl); printf("%d %d\n",f1,f2);} atomic_flag_clear(&fl); printf("%d\n",atomic_flag_test_and_set(&fl));
 atomic_store(&a,-7); printf("%d\n",(int)atomic_load(&a)); atomic_thread_fence(memory_order_seq_cst);
 return 0;}
