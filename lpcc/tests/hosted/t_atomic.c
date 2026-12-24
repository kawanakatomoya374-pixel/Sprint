#include <stdio.h>
#include <pthread.h>
static int ci; static long cl; static unsigned long bits; static int lockw; static long prot;
static void *th(void *a) {
    long id = (long)a;
    for (int i = 0; i < 20000; i++) {
        __atomic_add_fetch(&ci, 1, __ATOMIC_SEQ_CST);
        __sync_fetch_and_add(&cl, 3);
        __atomic_fetch_or(&bits, 1UL << id, __ATOMIC_RELAXED);
        while (__sync_lock_test_and_set(&lockw, 1)) ;
        prot++;
        __sync_lock_release(&lockw);
    }
    return 0;
}
int main(void) {
    pthread_t t[4];
    for (long i = 0; i < 4; i++) pthread_create(&t[i], 0, th, (void *)i);
    for (int i = 0; i < 4; i++) pthread_join(t[i], 0);
    int e = 0, r1 = __atomic_compare_exchange_n(&ci, &e, 1, 0, 5, 5), r2 = __atomic_compare_exchange_n(&ci, &e, 1, 0, 5, 5);
    int v = __atomic_load_n(&ci, 5);
    int r3 = __sync_bool_compare_and_swap(&ci, 1, 9);
    printf("%ld %ld %lu %ld %d %d %d %d %d\n", (long)e, cl, bits, prot, r1, r2, v, r3, ci);
    unsigned char c = 200; short s = -3;
    __atomic_add_fetch(&c, 100, 5); __atomic_fetch_sub(&s, 4, 5);
    int old = __atomic_exchange_n(&ci, 7, 5);
    unsigned long m = __atomic_and_fetch(&bits, 6UL, 5);
    printf("%d %d %d %d %lu\n", c, s, old, ci, m);
    return 0;
}
