#include "cos.h"
extern long cos_mid_wrapper(void);
extern int cos_mid_counter(void);
extern int base_tls_get(void);
int main(int argc, char **argv) {
    int fails = 0;
    if (cos_mid_wrapper() != 556) { cos_printf("DT_FAIL wrapper=%ld\n", cos_mid_wrapper()); fails++; }
    if (cos_mid_counter() != 107) { cos_printf("DT_FAIL counter=%d\n", cos_mid_counter()); fails++; }
    if (base_tls_get() != 41 || base_tls_get() != 42) { cos_printf("DT_FAIL tls\n"); fails++; }
    int64_t h = cos_dlopen("/lib/libdyn.c-osll");
    if (h <= 0) { cos_printf("DT_FAIL dlopen\n"); fails++; }
    else {
        long (*f)(void) = (long (*)(void))cos_dlsym(h, "dyn_value");
        if (!f || f() != 555 + 1000 + 5) { cos_printf("DT_FAIL dlsym/dyn_value %ld\n", f ? f() : -1); fails++; }
        if (cos_dlopen("/lib/libdyn.c-osll") != h) { cos_printf("DT_FAIL second dlopen handle\n"); fails++; }
    }
    if (!fails) cos_printf("DT_PASS DT_NEEDED, constructors, TLS and dlopen\n");
    return fails;
}
