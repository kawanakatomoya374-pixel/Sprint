/* The programs behind `sprint lua` and `sprint love`, compiled when the executable was built (the Makefile runs sprint-boot, the same executable
 * without them): starting does not compile 300 KB of library source. A build without SP_BOOT_DIR has none and compiles them as it starts. */
#include "boot_img.h"

#ifdef SP_BOOT_DIR
__asm__(".pushsection .rodata\n"
        ".balign 16\n"
        ".globl sp_boot_lua, sp_boot_lua_end, sp_boot_love, sp_boot_love_end\n"
        ".hidden sp_boot_lua, sp_boot_lua_end, sp_boot_love, sp_boot_love_end\n"
        "sp_boot_lua: .incbin \"" SP_BOOT_DIR "/lua.spc\"\n"
        "sp_boot_lua_end:\n"
        ".balign 16\n"
        "sp_boot_love: .incbin \"" SP_BOOT_DIR "/love.spc\"\n"
        "sp_boot_love_end:\n"
        ".popsection\n");
extern const uint8_t sp_boot_lua[], sp_boot_lua_end[], sp_boot_love[], sp_boot_love_end[];
const uint8_t *sp_boot_image(int love, size_t *len) {
    *len = (size_t)(love ? sp_boot_love_end - sp_boot_love : sp_boot_lua_end - sp_boot_lua);
    return love ? sp_boot_love : sp_boot_lua;
}
#else
const uint8_t *sp_boot_image(int love, size_t *len) {
    (void)love;
    *len = 0;
    return NULL;
}
#endif
