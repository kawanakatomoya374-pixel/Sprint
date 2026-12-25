#ifndef SP_BOOT_IMG_H
#define SP_BOOT_IMG_H
#include <stddef.h>
#include <stdint.h>
const uint8_t *sp_boot_image(int love, size_t *len);   /* NULL: this build has none */
#endif
