#include <stdio.h>
int main(void) {
    int v = 5, r, n = 9, e = 9;
    __atomic_load(&v, &r, __ATOMIC_SEQ_CST);
    __atomic_store(&v, &n, __ATOMIC_SEQ_CST);
    int d = 11, old;
    int ok = __atomic_compare_exchange(&v, &e, &d, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    __atomic_exchange(&v, &r, &old, __ATOMIC_SEQ_CST);
    printf("%d %d %d %d %d\n", r, ok, old, v, __atomic_is_lock_free(sizeof v, &v));
    return 0;
}
