#include "cos.h"
int cos_base_counter = 7;
static int ctor_ran;
static void __attribute__((constructor)) base_init(void) { ctor_ran = 1; cos_base_counter += 100; }
long cos_base_value(void) { return 555 + (ctor_ran ? 0 : 1000); }
__thread int base_tls = 41;
int base_tls_get(void) { return base_tls++; }
