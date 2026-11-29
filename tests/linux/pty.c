#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

/* a pseudo terminal pair: the line discipline (echo, ICRNL, ^H / ^U / ^D editing, ^C), raw mode, the window size, the hang-up */
static volatile int got_int, got_winch;
static void on_int(int s) { (void)s; got_int++; }
static void on_winch(int s) { (void)s; got_winch++; }

/* read with a timeout: -2 when nothing arrives */
static long rd_to(int fd, char *buf, size_t n, int ms) {
    struct pollfd p = { fd, POLLIN, 0 };
    if (poll(&p, 1, ms) <= 0) return -2;
    return read(fd, buf, n);
}
static void show(const char *tag, const char *b, long n) {
    printf("%s: %ld [", tag, n);
    for (long i = 0; i < n; i++) {
        unsigned char c = (unsigned char)b[i];
        if (c == '\n') printf("\\n"); else if (c == '\r') printf("\\r"); else if (c == '\b') printf("\\b");
        else if (c < 32 || c > 126) printf("\\x%02x", c); else putchar(c);
    }
    printf("]\n");
}

int main(void) {
    setvbuf(stdout, 0, _IONBF, 0);
    int m = posix_openpt(O_RDWR | O_NOCTTY);
    printf("master fd>=0: %d\n", m >= 0);
    printf("grantpt+unlockpt: %d\n", grantpt(m) == 0 && unlockpt(m) == 0);
    char *name = ptsname(m);
    printf("slave name: %s\n", name ? name : "(null)");
    int s = open(name, O_RDWR | O_NOCTTY);
    printf("slave fd>=0: %d\n", s >= 0);
    char *tn = ttyname(s);
    printf("isatty(slave)=%d isatty(master)=%d ttyname=%s\n", isatty(s), isatty(m), tn ? tn : "(null)");
    struct termios t0, t;
    tcgetattr(s, &t0);
    printf("modes: canon=%d echo=%d isig=%d icrnl=%d onlcr=%d\n", !!(t0.c_lflag & ICANON), !!(t0.c_lflag & ECHO), !!(t0.c_lflag & ISIG), !!(t0.c_iflag & ICRNL), !!(t0.c_oflag & ONLCR));
    struct winsize ws;
    ioctl(s, TIOCGWINSZ, &ws);
    printf("winsize: %dx%d\n", ws.ws_row, ws.ws_col);

    char b[128];
    long n;
    /* canonical mode: CR becomes NL, the program reads a whole line, the master gets the echo */
    write(m, "hello\r", 6);
    n = rd_to(s, b, sizeof b, 2000); show("slave read", b, n);
    n = rd_to(m, b, sizeof b, 2000); show("echo", b, n);
    /* line editing: ^H (DEL) and ^U */
    write(m, "abx\177c\n", 6);
    n = rd_to(s, b, sizeof b, 2000); show("edited", b, n);
    n = rd_to(m, b, sizeof b, 2000); show("echo of editing", b, n);
    write(m, "zzz\025ok\n", 7);
    n = rd_to(s, b, sizeof b, 2000); show("killed", b, n);
    while (rd_to(m, b, sizeof b, 50) > 0) {}
    /* output: NL becomes CR NL */
    write(s, "a\nb", 3);
    n = rd_to(m, b, sizeof b, 2000); show("slave wrote", b, n);
    /* ^D on an empty line is the end of file for the slave */
    write(m, "\004", 1);
    n = rd_to(s, b, sizeof b, 2000); show("eof", b, n);
    while (rd_to(m, b, sizeof b, 50) > 0) {}
    /* the window size and SIGWINCH */
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_winch;
    sigaction(SIGWINCH, &sa, 0);
    struct winsize nw = { 30, 100, 0, 0 };
    ioctl(m, TIOCSWINSZ, &nw);
    ioctl(s, TIOCGWINSZ, &ws);
    for (int i = 0; i < 20 && !got_winch; i++) usleep(50000);
    printf("winsize now: %dx%d sigwinch=%d\n", ws.ws_row, ws.ws_col, got_winch > 0);
    /* ^C goes to the programs that hold the slave */
    sa.sa_handler = on_int;
    sigaction(SIGINT, &sa, 0);
    write(m, "\003", 1);
    for (int i = 0; i < 20 && !got_int; i++) usleep(50000);
    n = rd_to(m, b, sizeof b, 500); show("echo of ^C", b, n);
    printf("sigint=%d\n", got_int > 0);
    /* raw mode: one byte is there at once, nothing is echoed */
    t = t0;
    cfmakeraw(&t);
    tcsetattr(s, TCSANOW, &t);
    write(m, "Q", 1);
    n = rd_to(s, b, 1, 2000); show("raw read", b, n);
    printf("raw echo: %ld\n", rd_to(m, b, sizeof b, 200));
    /* the master hangs up: the slave reads end of file and polls POLLHUP */
    close(m);
    struct pollfd p = { s, POLLIN, 0 };
    int pr = poll(&p, 1, 2000);
    n = read(s, b, sizeof b);
    printf("hangup: poll=%d hup=%d read=%ld\n", pr, !!(p.revents & POLLHUP), n);
    puts("pty ok");
    return 0;
}
