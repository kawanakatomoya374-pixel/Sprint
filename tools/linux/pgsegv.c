/* pgsegv: an LD_PRELOAD library for the Piglit runs on SprintOS. On SIGSEGV/SIGBUS/SIGFPE/SIGABRT/SIGILL it prints the signal, the fault address, the instruction pointer and a backtrace
   (with the library each frame is in) to stderr, then dies with the signal. Build: gcc -shared -fPIC -O1 -o libpgsegv.so pgsegv.c */
#define _GNU_SOURCE
#include <execinfo.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ucontext.h>
#include <dlfcn.h>

static void say(const char *s) { write(2, s, strlen(s)); }
static void hex(const char *label, unsigned long v) {
    char b[64]; int n = 0; b[n++] = '0'; b[n++] = 'x';
    int started = 0; for (int sh = 60; sh >= 0; sh -= 4) { int d = (v >> sh) & 15; if (d || started || sh == 0) { b[n++] = "0123456789abcdef"[d]; started = 1; } }
    b[n++] = '\n'; say(label); write(2, b, n);
}
static void handler(int sig, siginfo_t *si, void *uc_) {
    ucontext_t *uc = uc_;
    char m[48]; snprintf(m, sizeof m, "PGSEGV signal %d\n", sig); say(m);
    hex("PGSEGV fault address ", (unsigned long)si->si_addr);
#ifdef __x86_64__
    unsigned long rip = uc->uc_mcontext.gregs[REG_RIP];
    hex("PGSEGV rip ", rip);
    Dl_info di;
    if (dladdr((void *)rip, &di)) {
        say("PGSEGV in "); say(di.dli_fname ? di.dli_fname : "?"); say(" ");
        say(di.dli_sname ? di.dli_sname : "(no symbol)");
        hex(" offset ", rip - (unsigned long)(di.dli_saddr ? di.dli_saddr : di.dli_fbase));
    }
#endif
    void *bt[24]; int n = backtrace(bt, 24);
    say("PGSEGV backtrace:\n");
    backtrace_symbols_fd(bt, n, 2);
    signal(sig, SIG_DFL); raise(sig);
}
__attribute__((constructor)) static void init(void) {
    static char stack[65536];
    stack_t ss = { .ss_sp = stack, .ss_size = sizeof stack }; sigaltstack(&ss, NULL);
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_sigaction = handler; sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND; sigemptyset(&sa.sa_mask);
    int sigs[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT };
    for (unsigned i = 0; i < sizeof sigs / sizeof *sigs; i++) sigaction(sigs[i], &sa, NULL);
    void *warm[2]; backtrace(warm, 2);          /* loads libgcc now, not inside the handler */
}
