#include <stdio.h>
#include <string.h>
#include "pic_gen.h"
static const unsigned char raw[] = {
#embed "pic.bin"
};
int main(void) {
    printf("%lu %lu %d\n", pic_bin_len, (unsigned long)sizeof raw, memcmp(pic_bin, raw, sizeof raw) == 0);
    printf("%d %d\n", raw[1], raw[sizeof raw - 1]);
    return 0;
}
