/* sp-xinput: puts input into an X server through the XTEST extension (raw X11 protocol, no Xlib). It reads one command per line from its standard input:
 *   m X Y        move the pointer to X, Y (screen pixels)
 *   b N 1|0      press (1) / release (0) pointer button N (1 left, 2 middle, 3 right, 4/5 wheel up/down)
 *   q            print the pointer position ('pointer X Y')
 *   t CODEPOINT  type one Unicode character (any language): one of the last 16 keycodes (in turn) is given the keysym 0x1000000+CODEPOINT and tapped, so no input method protocol is needed
 *   k KEYSYM 1|0 press / release a key given by its X keysym (a shifted one gets Shift around it)
 * `sp-xinput -w` prints the pointer motion events the root window receives (a test aid). The program must be linked -static-pie (linuxd cannot load fixed-address executables).
 * It retries the connection to the display ($DISPLAY, default :1) for a few minutes, so it can start before the X server is up. */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

static int fd = -1;
static uint8_t xtest_major;
static uint32_t root;
static int minkc, maxkc, per;
static uint32_t *syms;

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
static int wr(const void *buf, size_t n) {
    const uint8_t *p = buf;
    while (n > 0) {
        ssize_t r = write(fd, p, n);
        if (r <= 0) return -1;
        p += (size_t)r;
        n -= (size_t)r;
    }
    return 0;
}
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int connect_x(const char *disp) {
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof a.sun_path, "/tmp/.X11-unix/X%d", atoi(disp[0] == ':' ? disp + 1 : disp));
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) { close(fd); fd = -1; return -1; }
    uint8_t h[12] = {'l', 0, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    if (wr(h, 12) != 0) return -1;
    uint8_t r[8];
    if (rd(r, 8) != 0 || r[0] != 1) return -1;
    size_t n = (size_t)(r[6] | r[7] << 8) * 4;
    uint8_t *d = malloc(n);
    if (!d || rd(d, n) != 0) return -1;
    unsigned vlen = (unsigned)(d[16] | d[17] << 8), nfmt = d[21];
    minkc = d[26];
    maxkc = d[27];
    size_t off = 32 + ((vlen + 3) & ~3u) + nfmt * 8;
    if (off + 4 > n) return -1;
    root = get32(d + off);
    free(d);
    return 0;
}
/* a reply: skips the 32-byte events and errors in between; returns the extra data's length */
static int reply(uint8_t *head, uint8_t **extra) {
    for (;;) {
        if (rd(head, 32) != 0) return -1;
        if (head[0] == 1) break;
    }
    size_t n = (size_t)get32(head + 4) * 4;
    *extra = NULL;
    if (n > 0) {
        *extra = malloc(n);
        if (!*extra || rd(*extra, n) != 0) return -1;
    }
    return 0;
}
static int setup(void) {
    uint8_t q[16] = {98, 0, 0, 0};
    put16(q + 2, 2 + 2);
    put16(q + 4, 5);
    memcpy(q + 8, "XTEST", 5);
    if (wr(q, 16) != 0) return -1;
    uint8_t h[32], *e;
    if (reply(h, &e) != 0 || !h[8]) return -1;
    xtest_major = h[9];
    free(e);
    uint8_t g[8] = {101, 0, 2, 0, (uint8_t)minkc, (uint8_t)(maxkc - minkc + 1), 0, 0};
    if (wr(g, 8) != 0) return -1;
    if (reply(h, &e) != 0) return -1;
    per = h[1];
    size_t cnt = (size_t)(maxkc - minkc + 1) * (size_t)per;
    syms = malloc(cnt * 4 + 4);
    for (size_t i = 0; i < cnt && e; i++) syms[i] = get32(e + i * 4);
    free(e);
    return 0;
}
static void fake(int type, int detail, int x, int y) {
    uint8_t m[36];
    memset(m, 0, sizeof m);
    m[0] = xtest_major;
    m[1] = 2;
    put16(m + 2, 9);
    m[4] = (uint8_t)type;
    m[5] = (uint8_t)detail;
    m[12] = (uint8_t)root; m[13] = (uint8_t)(root >> 8); m[14] = (uint8_t)(root >> 16); m[15] = (uint8_t)(root >> 24);
    put16(m + 24, (unsigned)x);
    put16(m + 26, (unsigned)y);
    (void)wr(m, sizeof m);
}
static int keycode_of(uint32_t sym, int *shift) {
    *shift = 0;
    for (int col = 0; col < 2 && col < per; col++)
        for (int k = 0; k <= maxkc - minkc; k++)
            if (syms[k * per + col] == sym) { *shift = col; return k + minkc; }
    return 0;
}
/* type one Unicode character: map the highest keycode to its keysym, wait until the server has done it (a round trip), tap the key */
static void type_cp(unsigned cp) {
    static unsigned rot;                                   /* a different keycode per character: a slow client reads the keysym when it handles the event, so a shared keycode would turn every pending character into the last one */
    int kc = maxkc - (int)(rot++ % 16);
    uint8_t m[8 + 4 * 8] = {100, 1};
    uint32_t sym = cp < 0x100 ? cp : 0x1000000u + cp;
    if (per < 1 || per > 8) return;
    put16(m + 2, (unsigned)(2 + per));
    m[4] = (uint8_t)kc;
    m[5] = (uint8_t)per;
    for (int i = 0; i < per; i++) { m[8 + 4 * i] = (uint8_t)sym; m[9 + 4 * i] = (uint8_t)(sym >> 8); m[10 + 4 * i] = (uint8_t)(sym >> 16); m[11 + 4 * i] = (uint8_t)(sym >> 24); }
    if (wr(m, 8 + 4 * (size_t)per) != 0) return;
    uint8_t g[4] = {43, 0, 1, 0}, h[32], *e;                 /* GetInputFocus: its reply comes after the mapping is in place */
    if (wr(g, 4) == 0 && reply(h, &e) == 0) free(e);
    fake(2, kc, 0, 0);
    fake(3, kc, 0, 0);
}
int main(int argc, char **argv) {
    struct termios t;
    if (tcgetattr(0, &t) == 0) { cfmakeraw(&t); (void)tcsetattr(0, TCSANOW, &t); }
    const char *disp = getenv("DISPLAY");
    int ok = 0;
    for (int i = 0; i < 400 && !ok; i++) {
        if (connect_x(disp ? disp : ":1") == 0 && setup() == 0) ok = 1;
        else { if (fd >= 0) close(fd); fd = -1; sleep(1); }
    }
    if (!ok) return 1;
    if (argc > 1 && strcmp(argv[1], "-w") == 0) { /* -w: a test aid, prints the pointer motion events the root window gets */
        uint8_t cw[16] = {2, 0, 4, 0, (uint8_t)root, (uint8_t)(root >> 8), (uint8_t)(root >> 16), (uint8_t)(root >> 24), 0, 8, 0, 0, 0x40, 0, 0, 0};
        if (wr(cw, 16) != 0) return 1;
        uint8_t ev[32];
        printf("sp-xinput: waiting for motion\r\n");
        fflush(stdout);
        for (int i = 0; i < 20 && rd(ev, 32) == 0; i++) {
            printf("event %d at %d %d\r\n", ev[0], (int16_t)(ev[20] | ev[21] << 8), (int16_t)(ev[22] | ev[23] << 8));
            fflush(stdout);
        }
        return 0;
    }
    printf("sp-xinput: ready\r\n");
    fflush(stdout);
    char line[128];
    int shiftkc = 0, dummy;
    shiftkc = keycode_of(0xffe1, &dummy);
    while (fgets(line, sizeof line, stdin)) {
        int a, b, c;
        unsigned s;
        if (line[0] == 'q') { /* q: print where the X server thinks the pointer is */
            uint8_t qp[8] = {38, 0, 2, 0, (uint8_t)root, (uint8_t)(root >> 8), (uint8_t)(root >> 16), (uint8_t)(root >> 24)}, h[32], *e;
            if (wr(qp, 8) == 0 && reply(h, &e) == 0) printf("pointer %d %d\r\n", (int16_t)(h[16] | h[17] << 8), (int16_t)(h[18] | h[19] << 8));
            free(e);
            fflush(stdout);
        } else if (sscanf(line, "m %d %d", &a, &b) == 2) fake(6, 0, a, b);
        else if (sscanf(line, "b %d %d", &a, &b) == 2) fake(b ? 4 : 5, a, 0, 0);
        else if (sscanf(line, "t %u", &s) == 1) type_cp(s);
        else if (sscanf(line, "k %u %d", &s, &c) == 2) {
            int sh, kc = keycode_of(s, &sh);
            if (kc == 0) continue;
            if (sh && c && shiftkc) fake(2, shiftkc, 0, 0);
            fake(c ? 2 : 3, kc, 0, 0);
            if (sh && !c && shiftkc) fake(3, shiftkc, 0, 0);
        }
    }
    return 0;
}
