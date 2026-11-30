#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* POSIX timers (timer_create / timer_settime / timer_gettime / timer_delete): a one-shot, a periodic one, SIGEV_NONE, a stopped one */
static volatile int got;
static void on_sig(int s) { (void)s; got++; }

static long ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000L + t.tv_nsec / 1000000L; }
static void wait_ms(long n) { long t0 = ms(); while (ms() - t0 < n) usleep(5000); }

int main(void) {
    setvbuf(stdout, 0, _IONBF, 0);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sig;
    sigaction(SIGRTMIN, &sa, 0);
    struct sigevent ev;
    memset(&ev, 0, sizeof ev);
    ev.sigev_notify = SIGEV_SIGNAL;
    ev.sigev_signo = SIGRTMIN;
    timer_t t;
    int r = timer_create(CLOCK_MONOTONIC, &ev, &t);
    printf("create: %d\n", r);
    struct itimerspec its = { {0, 0}, {0, 100 * 1000000} };
    printf("settime: %d\n", timer_settime(t, 0, &its, 0));
    struct itimerspec left;
    timer_gettime(t, &left);
    printf("gettime: pending %d\n", left.it_value.tv_sec == 0 && left.it_value.tv_nsec > 0 && left.it_value.tv_nsec <= 100 * 1000000L);
    wait_ms(400);
    printf("one-shot: signals=%d\n", got);
    timer_gettime(t, &left);
    printf("one-shot done: off=%d\n", left.it_value.tv_sec == 0 && left.it_value.tv_nsec == 0);
    got = 0;
    struct itimerspec per = { {0, 100 * 1000000}, {0, 100 * 1000000} };
    timer_settime(t, 0, &per, 0);
    wait_ms(1000);
    printf("periodic: signals>=3: %d\n", got >= 3);
    struct itimerspec off = { {0, 0}, {0, 0} };
    timer_settime(t, 0, &off, 0);
    got = 0;
    wait_ms(400);
    printf("stopped: signals=%d\n", got);
    printf("delete: %d\n", timer_delete(t));
    /* SIGEV_NONE: nothing is sent */
    ev.sigev_notify = SIGEV_NONE;
    timer_t n;
    printf("create none: %d\n", timer_create(CLOCK_MONOTONIC, &ev, &n));
    timer_settime(n, 0, &its, 0);
    got = 0;
    wait_ms(300);
    printf("none: signals=%d\n", got);
    timer_delete(n);
    puts("ptimer ok");
    return 0;
}
