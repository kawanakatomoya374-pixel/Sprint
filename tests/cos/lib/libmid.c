#include "cos.h"
extern long cos_base_value(void);
extern int cos_base_counter;
long cos_mid_wrapper(void) { return cos_base_value() + 1; }
int cos_mid_counter(void) { return cos_base_counter; }
