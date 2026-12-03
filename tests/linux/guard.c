/* guard pages: a PROT_NONE page must raise SIGSEGV (the JVM's stack banging and its stack overflow detection rest on it), also on a thread's own stack */
#define _GNU_SOURCE
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static sigjmp_buf jb;
static volatile long hits;
static volatile void *last_addr;
static void on_segv(int sig, siginfo_t *si, void *ctx) {
    (void)sig;
    (void)ctx;
    hits++;
    last_addr = si->si_addr;
    siglongjmp(jb, 1);
}

static int deep(int n, char *p) {
    volatile char pad[512];
    pad[0] = (char)n;
    pad[511] = (char)n;
    return p ? pad[0] + deep(n + 1, (char *)pad) : 0;
}

static void *thread_main(void *arg) {
    (void)arg;
    static char talt[65536];
    stack_t ts = {.ss_sp = talt, .ss_size = sizeof talt, .ss_flags = 0};
    sigaltstack(&ts, 0);          /* (a signal is delivered on the faulting stack unless the thread has an alternate one: the JVM gives each thread one) */
    if (sigsetjmp(jb, 1) == 0) deep(0, "x");
    printf("guard: stack overflow on a thread stack raised SIGSEGV hits=%ld\n", hits);
    fflush(stdout);
    return 0;
}

int main(void) {
    setvbuf(stdout, 0, _IONBF, 0);
    static char altstack[65536];
    stack_t ss = {.ss_sp = altstack, .ss_size = sizeof altstack, .ss_flags = 0};
    sigaltstack(&ss, 0);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_segv;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigaction(SIGSEGV, &sa, 0);

    char *m = mmap(0, 4 * 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    m[0] = 1;
    mprotect(m + 4096, 4096, PROT_NONE);
    if (sigsetjmp(jb, 1) == 0) m[4096] = 1;
    printf("guard: write to a PROT_NONE page raised SIGSEGV hits=%ld addr_ok=%d\n", hits, last_addr == (void *)(m + 4096));
    if (sigsetjmp(jb, 1) == 0) { volatile char c = m[4096 + 8]; (void)c; }
    printf("guard: read of a PROT_NONE page raised SIGSEGV hits=%ld\n", hits);
    mprotect(m + 4096, 4096, PROT_READ | PROT_WRITE);
    m[4096] = 2;
    printf("guard: after mprotect back to RW the page works: %d\n", m[4096]);
    /* a reserve (PROT_NONE) made by mmap, committed with mprotect later (the JVM heap) */
    char *r = mmap(0, 1 << 24, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (sigsetjmp(jb, 1) == 0) r[100] = 1;
    printf("guard: reserved PROT_NONE range raised SIGSEGV hits=%ld\n", hits);
    mprotect(r, 1 << 20, PROT_READ | PROT_WRITE);
    r[100] = 7;
    printf("guard: committed part of the reserve works: %d\n", r[100]);
    /* a thread with its own stack and a guard at the bottom */
    size_t sz = 256 * 1024;
    char *stk = mmap(0, sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
    mprotect(stk, 8192, PROT_NONE);
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstack(&at, stk + 8192, sz - 8192);
    pthread_t t;
    pthread_create(&t, &at, thread_main, 0);
    pthread_join(t, 0);
    printf("guard: done\n");
    return 0;
}
