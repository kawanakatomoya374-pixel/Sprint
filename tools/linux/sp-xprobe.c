/* sp-xprobe: a test aid. Opens a 300x300 window at the top left of the X screen and prints the events it receives (key, button, enter/leave, focus), so that
 * the input path (sp-xinput -> XTEST -> X server) can be checked without a big program like Firefox. `sp-xprobe focus` also takes the keyboard focus.
 * Raw X11 protocol, no Xlib. Link -static-pie (linuxd cannot load fixed-address executables). */
#define _DEFAULT_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int fd = -1;
static int rd(void *buf, size_t n) {
    uint8_t *p = buf;
    while (n > 0) { ssize_t r = read(fd, p, n); if (r <= 0) return -1; p += r; n -= (size_t)r; }
    return 0;
}
static int wr(const void *buf, size_t n) {
    const uint8_t *p = buf;
    while (n > 0) { ssize_t r = write(fd, p, n); if (r <= 0) return -1; p += (size_t)r; n -= (size_t)r; }
    return 0;
}
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

int main(int argc, char **argv) {
    int focus = argc > 1 && strcmp(argv[1], "focus") == 0;
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    strcpy(a.sun_path, "/tmp/.X11-unix/X1");
    for (int i = 0; i < 300; i++) {
        fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) break;
        close(fd); fd = -1; sleep(1);
    }
    if (fd < 0) return 1;
    uint8_t h[12] = {'l', 0, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    uint8_t r[8];
    if (wr(h, 12) || rd(r, 8) || r[0] != 1) return 1;
    size_t n = (size_t)(r[6] | r[7] << 8) * 4;
    uint8_t *d = malloc(n);
    if (!d || rd(d, n)) return 1;
    uint32_t base = get32(d + 4);
    unsigned vlen = (unsigned)(d[16] | d[17] << 8), nfmt = d[21];
    size_t off = 32 + ((vlen + 3) & ~3u) + nfmt * 8;
    uint32_t root = get32(d + off);
    uint32_t win = base | 1;
    uint8_t cw[36];
    memset(cw, 0, sizeof cw);
    cw[0] = 1; cw[1] = 0; put16(cw + 2, 9);
    put32(cw + 4, win); put32(cw + 8, root);
    put16(cw + 12, 0); put16(cw + 14, 0); put16(cw + 16, 300); put16(cw + 18, 300);
    put16(cw + 22, 1);                      /* InputOutput */
    put32(cw + 28, 0x800);                  /* value mask: event-mask */
    put32(cw + 32, 1 | 2 | 4 | 8 | 16 | 32 | 0x200000);   /* key, button, enter, leave, focus change */
    uint8_t mw[8] = {8, 0, 2, 0};
    put32(mw + 4, win);
    if (wr(cw, 36) || wr(mw, 8)) return 1;
    if (focus) { uint8_t f[12] = {42, 1, 3, 0}; put32(f + 4, win); if (wr(f, 12)) return 1; }
    printf("probe: window 0x%x ready%s\r\n", win, focus ? " (with focus)" : "");
    fflush(stdout);
    uint8_t ev[32];
    while (rd(ev, 32) == 0) {
        printf("probe: event %d detail %d\r\n", ev[0] & 127, ev[1]);
        fflush(stdout);
    }
    return 0;
}
