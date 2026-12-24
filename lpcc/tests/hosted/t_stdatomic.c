#include <stdio.h>
#include <stdatomic.h>
#include <pthread.h>
static atomic_int n; static _Atomic unsigned long m; static atomic_flag fl = ATOMIC_FLAG_INIT; static long guarded;
static void *th(void *a) {
    for (int i = 0; i < 10000; i++) {
        atomic_fetch_add(&n, 1);
        atomic_fetch_add_explicit(&m, 2, memory_order_relaxed);
        while (atomic_flag_test_and_set(&fl)) ;
        guarded++;
        atomic_flag_clear(&fl);
    }
    return a;
}
int main(void) {
    pthread_t t[4];
    for (int i = 0; i < 4; i++) pthread_create(&t[i], 0, th, 0);
    for (int i = 0; i < 4; i++) pthread_join(t[i], 0);
    int e = 0;
    int r = atomic_compare_exchange_strong(&n, &e, 5);
    int v = atomic_load(&n);
    printf("%d %d %d %lu %ld\n", r, e, v, atomic_load(&m), guarded);
    return 0;
}
