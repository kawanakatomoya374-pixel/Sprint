/* sp-cosrun: runs a C-OS ELF program (.c-os) in ring 3 as an ordinary Linux-ABI process: no kernel support.
   It maps the image, applies the relocations, rewrites every `int $0x80` (cd 80) in executable segments to `ud2` (0f 0b), starts
   the program on a System V stack, and emulates its C-OS system calls from the SIGILL handler.
   usage: sp-cosrun PROGRAM.c-os [ARGS...]      COS_TRACE=1 logs every system call. */
#define _GNU_SOURCE
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <ucontext.h>
#include <pthread.h>
#define FUTEX_WAIT 0
#define FUTEX_WAKE 1
#include <sched.h>
#include <time.h>
#include <unistd.h>

static int trace;
static uint64_t sys_count;

/* ---- loading ---- */
static uint64_t load_elf(const char *path, uint64_t *phdr_va, int *phnum, uint64_t *base_out) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) { perror(path); exit(127); }
    struct stat st; fstat(fd, &st);
    uint8_t *f = mmap(0, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (f == MAP_FAILED) { perror("mmap"); exit(127); }
    Elf64_Ehdr *eh = (Elf64_Ehdr *)f;
    if (memcmp(eh->e_ident, ELFMAG, 4) || eh->e_ident[EI_CLASS] != ELFCLASS64 || eh->e_machine != EM_X86_64) { fprintf(stderr, "%s: not an x86-64 ELF\n", path); exit(126); }
    Elf64_Phdr *ph = (Elf64_Phdr *)(f + eh->e_phoff);
    uint64_t lo = ~0ull, hi = 0;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == PT_INTERP) { fprintf(stderr, "%s: PT_INTERP (a C-OS program has none)\n", path); exit(126); }
        if (ph[i].p_type != PT_LOAD) continue;
        if (ph[i].p_vaddr < lo) lo = ph[i].p_vaddr & ~4095ull;
        if (ph[i].p_vaddr + ph[i].p_memsz > hi) hi = ph[i].p_vaddr + ph[i].p_memsz;
    }
    hi = (hi + 4095) & ~4095ull;
    uint8_t *base = mmap(eh->e_type == ET_EXEC ? (void *)lo : 0, hi - lo, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | (eh->e_type == ET_EXEC ? MAP_FIXED : 0), -1, 0);
    if (base == MAP_FAILED) { perror("mmap image"); exit(127); }
    uint64_t bias = eh->e_type == ET_EXEC ? 0 : (uint64_t)base - lo;
    Elf64_Dyn *dyn = 0;
    int patched = 0;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == PT_DYNAMIC) dyn = (Elf64_Dyn *)(bias + ph[i].p_vaddr);
        if (ph[i].p_type != PT_LOAD) continue;
        memcpy((void *)(bias + ph[i].p_vaddr), f + ph[i].p_offset, ph[i].p_filesz);
        if (ph[i].p_flags & PF_X) {
            uint8_t *c = (uint8_t *)(bias + ph[i].p_vaddr);
            for (uint64_t k = 0; k + 1 < ph[i].p_filesz; k++)
                if (c[k] == 0xcd && c[k + 1] == 0x80) { c[k] = 0x0f; c[k + 1] = 0x0b; patched++; k++; }
        }
    }
    if (trace) fprintf(stderr, "[cosrun] %s: bias %#lx, %d int-0x80 sites patched\n", path, (unsigned long)bias, patched);
    if (dyn) {
        Elf64_Rela *rela = 0; uint64_t relasz = 0, jmprel = 0, pltrelsz = 0; Elf64_Sym *symtab = 0;
        for (Elf64_Dyn *d = dyn; d->d_tag != DT_NULL; d++) switch (d->d_tag) {
            case DT_RELA: rela = (Elf64_Rela *)(bias + d->d_un.d_ptr); break;
            case DT_RELASZ: relasz = d->d_un.d_val; break;
            case DT_JMPREL: jmprel = bias + d->d_un.d_ptr; break;
            case DT_PLTRELSZ: pltrelsz = d->d_un.d_val; break;
            case DT_SYMTAB: symtab = (Elf64_Sym *)(bias + d->d_un.d_ptr); break;
            case DT_NEEDED: fprintf(stderr, "%s: DT_NEEDED libraries are not supported yet\n", path); exit(126);
        }
        for (int pass = 0; pass < 2; pass++) {
            Elf64_Rela *r = pass ? (Elf64_Rela *)jmprel : rela; uint64_t n = (pass ? pltrelsz : relasz) / sizeof *r;
            for (uint64_t i = 0; i < n; i++) {
                uint64_t *where = (uint64_t *)(bias + r[i].r_offset);
                uint32_t type = ELF64_R_TYPE(r[i].r_info), sym = ELF64_R_SYM(r[i].r_info);
                if (type == R_X86_64_RELATIVE) *where = bias + r[i].r_addend;
                else if (type == R_X86_64_64 || type == R_X86_64_GLOB_DAT || type == R_X86_64_JUMP_SLOT) {
                    if (!symtab || symtab[sym].st_shndx == SHN_UNDEF) { if (ELF64_ST_BIND(symtab[sym].st_info) != STB_WEAK) { fprintf(stderr, "%s: unresolved symbol %u\n", path, sym); exit(126); } *where = 0; }
                    else *where = bias + symtab[sym].st_value + (type == R_X86_64_64 ? r[i].r_addend : 0);
                } else if (type != R_X86_64_NONE) { fprintf(stderr, "%s: unsupported relocation type %u\n", path, type); exit(126); }
            }
        }
    }
    *phdr_va = bias + eh->e_phoff + lo;     /* the headers are inside the first segment when it starts at offset 0 */
    *phnum = eh->e_phnum; *base_out = bias;
    return bias + eh->e_entry;
}

/* ---- the C-OS system calls (src/kernel/syscall.c: the native numbers; not the Linux-style table in src/include/syscall.h) ---- */
enum { C_THREAD_CREATE = 30, C_THREAD_EXIT = 31, C_THREAD_JOIN = 32, C_MKDIR = 35, C_UNLINK = 36, C_RENAME = 37, C_STAT = 38, C_FUTEX_WAIT = 47, C_FUTEX_WAKE = 48, C_WRITE = 0, C_EXIT = 1, C_BRK = 5, C_SBRK = 6, C_READ_FILE = 7, C_WRITE_FILE = 8, C_YIELD = 9, C_SLEEP_MS = 10, C_GETPID = 11,
       C_FD_OPEN = 16, C_FD_READ = 18, C_FD_WRITE = 19, C_FD_LSEEK = 20, C_FD_CLOSE = 22, C_MMAP = 26, C_MUNMAP = 27,
       C_TIME_MS = 33, C_TIME_UNIX = 34, C_SET_TLS = 42, C_GET_TLS = 43, C_GETTID = 49, C_MPROTECT = 57, C_TIME_US = 261 };
#define FAIL ((long)-1)
#include <sys/syscall.h>
#define MAXTH 64
static struct { long tid; uint64_t own_fs, prog_fs; pthread_t th; volatile int done; } thr[MAXTH];
static uint64_t self_fs(void) { uint64_t v; __asm__ volatile("mov %%fs:0, %0" : "=r"(v)); return v; }   /* musl: the thread pointer points at itself (ARCH_GET_FS is not available on every kernel) */
static __attribute__((noinline)) int th_slot(long tid) { for (int i = 0; i < MAXTH; i++) if (thr[i].tid == tid) return i; return -1; }
static int th_new(long tid) { for (int i = 0; i < MAXTH; i++) if (!thr[i].tid) { memset(&thr[i], 0, sizeof thr[i]); thr[i].tid = tid; return i; } return -1; }
static uint8_t *heap_lo, *heap_end; static size_t heap_max = 256u << 20;
#define MAXFD 256
static int fdmap[MAXFD];               /* C-OS descriptor (slot+1) -> host descriptor, -1 = free */

static const char *cpath(long p) { static char b[4096]; strncpy(b, (const char *)p, sizeof b - 1); b[sizeof b - 1] = 0; return b; }
static int cprot(long p) { return PROT_READ | ((p & 2) ? PROT_WRITE : 0) | ((p & 4) ? PROT_EXEC : 0); }

struct thstart { long fn, arg, stack; };
static void *thread_main(void *p) {
    struct thstart st = *(struct thstart *)p; free(p);
    long tid = syscall(SYS_gettid); int i = th_new(tid);
    thr[i].own_fs = self_fs(); thr[i].th = pthread_self();
    long top = (st.stack & ~15l) - 8;                              /* a `call` leaves rsp == 8 mod 16 */
    __asm__ volatile("mov %%rsp, %%r12\n mov %0, %%rsp\n call *%1\n mov %%r12, %%rsp" : : "r"(top + 8), "r"(st.fn), "D"(st.arg) : "r12", "memory", "rax", "rcx", "rdx", "rsi", "r8", "r9", "r10", "r11");
    thr[i].done = 1; return 0;
}

static long b2s(long ms) { return ms / 1000; }
static long futex_wait(uint32_t *addr, uint32_t expect, long ms) {
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000 };
    long r = syscall(SYS_futex, addr, FUTEX_WAIT, expect, ms > 0 ? &ts : 0, 0, 0);
    return r == 0 ? 0 : FAIL;
}
static long cos_syscall(long n, long a, long b, long c) {
    switch (n) {
    case C_WRITE: { long r = write(1, (void *)a, (size_t)b); return r < 0 ? FAIL : r; }
    case C_EXIT: exit((int)a);
    case C_BRK:
        if (!heap_lo) return FAIL;
        if (a == 0) return (long)heap_end;
        if ((uint8_t *)a < heap_lo || (uint8_t *)a > heap_lo + heap_max) return FAIL;
        heap_end = (uint8_t *)a; return (long)heap_end;
    case C_SBRK: {
        if (!heap_lo) return FAIL;
        uint8_t *old = heap_end, *t = heap_end + a;
        if (t < heap_lo || t > heap_lo + heap_max) return FAIL;
        if (a < 0) madvise((void *)(((uintptr_t)t + 4095) & ~4095ul), (size_t)(old - t), MADV_DONTNEED);
        heap_end = t; return (long)old;
    }
    case C_READ_FILE: { int fd = open(cpath(a), O_RDONLY); if (fd < 0) return FAIL; long r = read(fd, (void *)b, (size_t)c); close(fd); return r; }
    case C_WRITE_FILE: { int fd = open(cpath(a), O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd < 0) return FAIL; long r = write(fd, (void *)b, (size_t)c); close(fd); return r; }
    case C_YIELD: sched_yield(); return 0;
    case C_SLEEP_MS: usleep((useconds_t)a * 1000); return 0;
    case C_GETPID: return getpid();
    case C_GETTID: return syscall(SYS_gettid);
    case C_FD_OPEN: {                  /* flags: 1 read, 2 write+truncate/create, 3 append/create, 4 read+write/create */
        int fl = a == 0 ? 0 : 0; (void)fl;
        int of = b == 1 ? O_RDONLY : b == 2 ? O_WRONLY | O_CREAT | O_TRUNC : b == 3 ? O_WRONLY | O_CREAT | O_APPEND : b == 4 ? O_RDWR | O_CREAT : -1;
        if (of < 0) return FAIL;
        int h = open(cpath(a), of, 0644); if (h < 0) return FAIL;
        for (int i = 1; i < MAXFD; i++) if (fdmap[i] < 0) { fdmap[i] = h; return i; }
        close(h); return FAIL;
    }
    case C_FD_READ: if (a <= 0 || a >= MAXFD || fdmap[a] < 0) return FAIL; { long r = read(fdmap[a], (void *)b, (size_t)c); return r; }
    case C_FD_WRITE: if (a <= 0 || a >= MAXFD || fdmap[a] < 0) return FAIL; { long r = write(fdmap[a], (void *)b, (size_t)c); return r; }
    case C_FD_LSEEK: if (a <= 0 || a >= MAXFD || fdmap[a] < 0) return FAIL; { off_t r = lseek(fdmap[a], b, SEEK_SET); return r; }
    case C_FD_CLOSE: if (a <= 0 || a >= MAXFD || fdmap[a] < 0) return FAIL; close(fdmap[a]); fdmap[a] = -1; return 0;
    case C_MMAP: { if (a <= 0) return FAIL; void *p = mmap(0, (size_t)a, cprot(b), MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return p == MAP_FAILED ? FAIL : (long)p; }
    case C_MUNMAP: return munmap((void *)a, (size_t)b) ? FAIL : 0;
    case C_MPROTECT: if ((c & 2) && (c & 4)) return FAIL; return mprotect((void *)a, (size_t)b, cprot(c)) ? FAIL : 0;
    case C_TIME_MS: case C_TIME_US: { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return n == C_TIME_MS ? t.tv_sec * 1000 + t.tv_nsec / 1000000 : t.tv_sec * 1000000 + t.tv_nsec / 1000; }
    case C_TIME_UNIX: return time(0);
    case C_SET_TLS: { int i = th_slot(syscall(SYS_gettid)); if (i >= 0) thr[i].prog_fs = (uint64_t)a; return 0; }
    case C_GET_TLS: { int i = th_slot(syscall(SYS_gettid)); return i >= 0 ? (long)thr[i].prog_fs : 0; }
    case C_MKDIR: return mkdir(cpath(a), 0755) ? FAIL : 0;
    case C_UNLINK: return (unlink(cpath(a)) && rmdir(cpath(a))) ? FAIL : 0;
    case C_RENAME: { char o[4096]; strncpy(o, cpath(a), sizeof o - 1); o[sizeof o - 1] = 0; return rename(o, cpath(b)) ? FAIL : 0; }
    case C_STAT: { struct stat st; if (stat(cpath(a), &st)) return FAIL; *(uint64_t *)b = st.st_size; ((uint8_t *)b)[8] = S_ISDIR(st.st_mode) ? 1 : 0; return 0; }
    case C_THREAD_CREATE: {
        struct thstart *st = malloc(sizeof *st); st->fn = a; st->arg = b; st->stack = c;
        pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 64 * 1024);
        if (pthread_create(&t, &at, thread_main, st)) { free(st); return FAIL; }
        for (int w = 0; w < 100000; w++) { for (int i = 0; i < MAXTH; i++) if (thr[i].tid && pthread_equal(thr[i].th, t)) return thr[i].tid; sched_yield(); }
        return FAIL;
    }
    case C_THREAD_EXIT: { int i = th_slot(syscall(SYS_gettid)); if (i >= 0) { thr[i].done = 1; } pthread_exit(0); }
    case C_THREAD_JOIN: {
        int i = th_slot(a); if (i < 0) return FAIL;
        for (long ms = 0;; ms++) { if (thr[i].done) { pthread_join(thr[i].th, 0); thr[i].tid = 0; return 0; } if (ms >= b) return FAIL; usleep(1000); }
    }
    case C_FUTEX_WAIT: { struct timespec ts = { b2s(c), 0 }; (void)ts; return futex_wait((uint32_t *)a, (uint32_t)b, c); }
    case C_FUTEX_WAKE: return syscall(SYS_futex, (uint32_t *)a, FUTEX_WAKE, (int)b, 0, 0, 0);
    default:
        fprintf(stderr, "[cosrun] unimplemented C-OS syscall %ld (%#lx, %#lx, %#lx)\n", n, a, b, c);
        return FAIL;
    }
}

static void on_ill(int sig, siginfo_t *si, void *uc_) {
    ucontext_t *uc = uc_; greg_t *g = uc->uc_mcontext.gregs;
    uint8_t *ip = (uint8_t *)g[REG_RIP];
    if (ip[0] != 0x0f || ip[1] != 0x0b) { fprintf(stderr, "[cosrun] SIGILL at %p\n", (void *)ip); _exit(132); }
    long n = g[REG_RAX];
    sys_count++;
    long me = syscall(SYS_gettid); int ti = th_slot(me);
    uint64_t pf = ti >= 0 ? thr[ti].prog_fs : 0;
    if (ti >= 0) syscall(SYS_arch_prctl, 0x1002, thr[ti].own_fs);   /* the program's FS points at its own TLS: use the runner's while emulating */
    long r = cos_syscall(n, g[REG_RDI], g[REG_RSI], g[REG_RDX]);
    if (trace) fprintf(stderr, "[cosrun] syscall %ld(%#lx,%#lx,%#lx) = %ld\n", n, (long)g[REG_RDI], (long)g[REG_RSI], (long)g[REG_RDX], r);
    g[REG_RAX] = r; g[REG_RIP] += 2;
    ti = th_slot(me); if (ti >= 0) { pf = thr[ti].prog_fs; if (pf) syscall(SYS_arch_prctl, 0x1002, pf); }   /* ARCH_SET_FS back to the program's TLS */
    (void)sig; (void)si;
}

int main(int argc, char **argv, char **envp) {
    if (argc < 2) { fprintf(stderr, "usage: sp-cosrun PROGRAM.c-os [ARGS...]\n"); return 2; }
    trace = getenv("COS_TRACE") != NULL;
    for (int i = 0; i < MAXFD; i++) fdmap[i] = -1;
    { int i = th_new(syscall(SYS_gettid)); thr[i].own_fs = self_fs(); thr[i].th = pthread_self(); }
    heap_lo = mmap(0, heap_max, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); heap_end = heap_lo;
    uint64_t phdr, base; int phnum;
    uint64_t entry = load_elf(argv[1], &phdr, &phnum, &base);
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_ill; sa.sa_flags = SA_SIGINFO | SA_NODEFER; sigaction(SIGILL, &sa, 0);
    /* the program's stack: argc, argv, NULL, envp, NULL, auxv */
    size_t ssz = 8 << 20;
    uint8_t *stk = mmap(0, ssz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_GROWSDOWN, -1, 0);
    if (stk == MAP_FAILED) { perror("stack"); return 127; }
    int ac = argc - 1, ec = 0; while (envp[ec]) ec++;
    uint64_t *sp = (uint64_t *)(stk + ssz - 4096), *top = sp;
    char *strs = (char *)stk + ssz - 4096 + 2048; (void)top;
    uint64_t *w = (uint64_t *)(stk + ssz - 2048); *w = 0; /* scratch: not used */
    sp = (uint64_t *)(stk + ssz - 8192);
    uint64_t *p = sp; char *sc = (char *)(stk + ssz - 4096);
    *p++ = ac;
    for (int i = 0; i < ac; i++) { size_t l = strlen(argv[1 + i]) + 1; memcpy(sc, argv[1 + i], l); *p++ = (uint64_t)sc; sc += l; }
    *p++ = 0;
    for (int i = 0; i < ec; i++) { size_t l = strlen(envp[i]) + 1; if (sc + l > (char *)stk + ssz - 16) break; memcpy(sc, envp[i], l); *p++ = (uint64_t)sc; sc += l; }
    *p++ = 0;
    uint64_t aux[][2] = {{AT_PHDR, phdr}, {AT_PHENT, sizeof(Elf64_Phdr)}, {AT_PHNUM, (uint64_t)phnum}, {AT_PAGESZ, 4096}, {AT_BASE, 0}, {AT_ENTRY, entry}, {AT_NULL, 0}};
    for (unsigned i = 0; i < sizeof aux / sizeof *aux; i++) { *p++ = aux[i][0]; *p++ = aux[i][1]; }
    (void)strs;
    __asm__ volatile("mov %0, %%rsp\n xor %%ebp, %%ebp\n xor %%edx, %%edx\n jmp *%%rax" : : "r"(sp), "a"(entry) : "memory");
    __builtin_unreachable();
}
