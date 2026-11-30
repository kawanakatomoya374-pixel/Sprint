/* sp-xdemo: a tiny X client for testing the Linux display (raw X11, no Xlib). A 600x400 window; the pointer leaves red squares, a click a blue one,
 * every key press adds a green square along the top. Link -static-pie (linuxd cannot load fixed-address executables). */
#define _DEFAULT_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int fd;
static uint32_t base, root;

static int rd(void *buf, size_t n) {
    uint8_t *p = buf;
    while (n > 0) {
        ssize_t r = read(fd, p, n);
        if (r <= 0) return -1;
        p += r;
        n -= (size_t)r;
    }
    return 0;
}
static void wr(const void *buf, size_t n) { if (write(fd, buf, n) != (ssize_t)n) exit(1); }
static void p16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, v & 0xFFFFu); p16(p + 2, v >> 16); }
static uint32_t g32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static void rect(uint32_t win, uint32_t gc, uint32_t color, int x, int y, int w, int h) {
    uint8_t c[16] = {56, 0, 4, 0}; /* ChangeGC */
    p32(c + 4, gc); p32(c + 8, 0x4); p32(c + 12, color);
    wr(c, 16);
    uint8_t r[20] = {70, 0, 5, 0}; /* PolyFillRectangle */
    p32(r + 4, win); p32(r + 8, gc); p16(r + 12, (unsigned)x); p16(r + 14, (unsigned)y); p16(r + 16, (unsigned)w); p16(r + 18, (unsigned)h);
    wr(r, 20);
}

int main(void) {
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    const char *d = getenv("DISPLAY");
    snprintf(a.sun_path, sizeof a.sun_path, "/tmp/.X11-unix/X%d", atoi(d && d[0] == ':' ? d + 1 : "1"));
    for (int i = 0; i < 400; i++) {
        fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) break;
        close(fd);
        fd = -1;
        sleep(1);
    }
    if (fd < 0) return 1;
    uint8_t h[12] = {'l', 0, 11, 0};
    wr(h, 12);
    uint8_t r8[8];
    if (rd(r8, 8) != 0 || r8[0] != 1) return 1;
    size_t n = (size_t)(r8[6] | r8[7] << 8) * 4;
    uint8_t *s = malloc(n);
    if (!s || rd(s, n) != 0) return 1;
    base = g32(s + 4);
    unsigned vlen = (unsigned)(s[16] | s[17] << 8), nfmt = s[21];
    root = g32(s + 32 + ((vlen + 3) & ~3u) + nfmt * 8);
    uint32_t win = base | 1, gc = base | 2;
    uint8_t cw[40] = {1, 0, 10, 0}; /* CreateWindow */
    p32(cw + 4, win); p32(cw + 8, root); p16(cw + 12, 20); p16(cw + 14, 20); p16(cw + 16, 600); p16(cw + 18, 400); p16(cw + 20, 0); p16(cw + 22, 1);
    p32(cw + 28, 0x2 | 0x800); p32(cw + 32, 0x202020);
    p32(cw + 36, 0x4 | 0x1 | 0x40 | 0x8000); /* KeyPress, ButtonPress, PointerMotion, Exposure */
    wr(cw, 40);
    uint8_t cg[20] = {55, 0, 5, 0}; /* CreateGC */
    p32(cg + 4, gc); p32(cg + 8, win); p32(cg + 12, 0x4); p32(cg + 16, 0xffffff);
    wr(cg, 20);
    uint8_t mw[8] = {8, 0, 2, 0};
    p32(mw + 4, win);
    wr(mw, 8);
    printf("sp-xdemo: ready\n");
    fflush(stdout);
    int keys = 0;
    uint8_t ev[32];
    while (rd(ev, 32) == 0) {
        int t = ev[0] & 127;
        int x = (int16_t)(ev[24] | ev[25] << 8), y = (int16_t)(ev[26] | ev[27] << 8);
        if (t == 6) rect(win, gc, 0xff0000, x - 3, y - 3, 6, 6);
        else if (t == 4) rect(win, gc, 0x0040ff, x - 15, y - 15, 30, 30);
        else if (t == 2) { rect(win, gc, 0x00c000, 8 + 14 * keys, 8, 10, 10); keys++; printf("key %d\n", ev[1]); fflush(stdout); }
    }
    return 0;
}
