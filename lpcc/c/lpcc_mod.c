/* lpcc_mod.c: the Sprint module `lpcc` -- the native C compiler (lpcc/cc/lpcc.c) for Sprint programs.
 *   import lpcc
 *   let r = lpcc.compile(source, "prog.c", false, "dir1:dir2")     # obj = true: relocatable object
 *   fs.write_bytes("prog", r.elf)                                    # r.size, r.code_size
 * The compiler keeps its state in static variables, so every compilation runs in a forked child (also: a crash cannot take the interpreter down). #include "file"
 * reads follow the --allow-read directories of the program. */
#if defined(_WIN32) || defined(__wasi__)
/* no fork / exec: the module is there, its functions say so */
#include "lib/lib_int.h"
static int lp_none(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv; (void)ret;
    return vm_set_error(vm, E_RUNTIME, "the C compiler is not available on this platform");
}
const NativeDesc lib_lpcc_fns[] = {{"compile", 2, 5, lp_none}, {"run", 2, 4, lp_none}, {"live_start", 2, 3, lp_none}, {"live_reload", 3, 4, lp_none},
                                   {"live_wait", 1, 1, lp_none}, {"live_stop", 1, 1, lp_none}, {NULL, 0, 0, NULL}};
#else
#define _DEFAULT_SOURCE
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include "lib/lib_int.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
extern int lpcc_opt, lpcc_san, lpcc_vec;
int lpcc_compile_buf(const char *src, size_t n, const char *name, int obj, const char *dirs, unsigned char **out, size_t *outn, int *code_size, char *errbuf, size_t errcap);
extern int (*lpcc_read_hook)(const char *path);

static VM *hook_vm;
static int allowed(const char *path) {
    char rp[PATH_MAX];
    if (!realpath(path, rp)) return 1;          /* a missing file simply fails to open */
    for (int i = 0; i < hook_vm->n_allow_read; i++) {
        const char *d = hook_vm->allow_read[i];
        size_t l = strlen(d);
        if (strncmp(rp, d, l) == 0 && (rp[l] == '/' || rp[l] == 0 || (l > 0 && d[l - 1] == '/'))) return 1;
    }
    return 0;
}

static int wr_all(int fd, const void *p, size_t n) {
    const char *c = p;
    while (n) { ssize_t k = write(fd, c, n); if (k <= 0) return 1; c += k; n -= (size_t)k; }
    return 0;
}
static int rd_all(int fd, void *p, size_t n) {
    char *c = p;
    while (n) { ssize_t k = read(fd, c, n); if (k <= 0) return 1; c += k; n -= (size_t)k; }
    return 0;
}

static int lp_compile(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (need_str(vm, argv[0], "source") || need_str(vm, argv[1], "name")) return 1;
    int64_t obj = 0;
    if (argc > 2 && argv[2].type != T_NIL) {
        if (argv[2].type == T_BOOL) obj = argv[2].as.b; else if (need_int(vm, argv[2], "obj", &obj)) return 1;
    }
    const char *dirs = NULL;
    if (argc > 3 && IS_STR(argv[3])) dirs = AS_STR(argv[3])->dp;
    int64_t optl = 1;
    if (argc > 4 && need_int(vm, argv[4], "opt", &optl)) return 1;
    SString *src = AS_STR(argv[0]);
    int fds[2];
    if (pipe(fds)) return vm_set_error(vm, E_VALUE, "lpcc: pipe failed");
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return vm_set_error(vm, E_VALUE, "lpcc: fork failed"); }
    if (pid == 0) {
        close(fds[0]);
        hook_vm = vm;
        lpcc_opt = optl < 0 || optl >= 2 ? 1 : (int)optl;
        lpcc_vec = optl >= 2;                /* level 2: vectorise simple loops with AVX2 */
        lpcc_san = optl < 0;                 /* a negative level turns the sanitizer on */
        lpcc_read_hook = allowed;
        unsigned char *out = NULL;
        size_t outn = 0;
        int csize = 0;
        char err[512];
        int bad = lpcc_compile_buf(src->dp, src->len, AS_STR(argv[1])->dp, (int)obj, dirs, &out, &outn, &csize, err, sizeof err);
        if (bad) {
            size_t el = strlen(err);
            unsigned char tag = 1;
            wr_all(fds[1], &tag, 1); wr_all(fds[1], &el, sizeof el); wr_all(fds[1], err, el);
        } else {
            unsigned char tag = 0;
            wr_all(fds[1], &tag, 1); wr_all(fds[1], &outn, sizeof outn); wr_all(fds[1], &csize, sizeof csize); wr_all(fds[1], out, outn);
        }
        close(fds[1]);
        _exit(0);
    }
    close(fds[1]);
    unsigned char tag;
    int ok = !rd_all(fds[0], &tag, 1);
    SpValue res = v_nil();
    char err[600] = "compiler process failed";
    if (ok && tag == 1) {
        size_t el;
        if (!rd_all(fds[0], &el, sizeof el) && el < sizeof err) { if (!rd_all(fds[0], err, el)) err[el] = 0; else strcpy(err, "compiler process failed"); }
        ok = 0;
    } else if (ok) {
        size_t n;
        int csize;
        if (rd_all(fds[0], &n, sizeof n) || rd_all(fds[0], &csize, sizeof csize)) ok = 0;
        else {
            SpValue buf = typed_u8_new_nz(vm, n);
            if (rd_all(fds[0], typed_u8_data(buf), n)) ok = 0;
            else {
                STable *t = vm_new_table(vm, 4);
                table_set_str(vm, t, "elf", 3, buf);
                table_set_str(vm, t, "size", 4, v_int((int64_t)n));
                table_set_str(vm, t, "code_size", 9, v_int(csize));
                res = v_obj(T_TABLE, t);
            }
        }
    }
    close(fds[0]);
    int st;
    waitpid(pid, &st, 0);
    if (!ok) return vm_set_error(vm, E_VALUE, "%s", err);
    *ret = res;
    return 0;
}

/* lpcc.run(source, name, dirs, capture): compiles and runs the program without writing a file (the image goes through a memfd and is exec'ed
 * in a child process). It needs the same grant as running machine code (--allow-asm). Returns the exit status, or a table {code, out} when capture is true. */
static int lp_run(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (!(vm->caps & CAP_ASM) || vm->deterministic) return vm_set_error(vm, E_VALUE, "lpcc.run needs --allow-asm (running machine code)");
    if (need_str(vm, argv[0], "source") || need_str(vm, argv[1], "name")) return 1;
    SpValue a[4] = {argv[0], argv[1], v_nil(), argc > 2 ? argv[2] : v_nil()};
    SpValue t;
    if (lp_compile(vm, 4, a, &t)) return 1;
    SpValue elf;
    if (!table_get_str(AS_TABLE(t), "elf", 3, &elf)) return vm_set_error(vm, E_VALUE, "lpcc.run: no image");
    int capture = argc > 3 && argv[3].type == T_BOOL && argv[3].as.b;
    size_t n = (size_t)typed_len(elf);
    int mfd = (int)syscall(SYS_memfd_create, "lpcc", 0);
    if (mfd < 0) return vm_set_error(vm, E_VALUE, "lpcc.run: memfd_create failed");
    if (wr_all(mfd, typed_u8_data(elf), n)) { close(mfd); return vm_set_error(vm, E_VALUE, "lpcc.run: cannot write the image"); }
    int pp[2] = {-1, -1};
    if (capture && pipe(pp)) { close(mfd); return vm_set_error(vm, E_VALUE, "lpcc.run: pipe failed"); }
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) { close(mfd); return vm_set_error(vm, E_VALUE, "lpcc.run: fork failed"); }
    if (pid == 0) {
        if (capture) { dup2(pp[1], 1); dup2(pp[1], 2); close(pp[0]); close(pp[1]); }
        char name_[] = "lpcc-program"; char *av[2] = {name_, NULL};
        char *ev[1] = {NULL};
        fexecve(mfd, av, ev);
        _exit(127);
    }
    close(mfd);
    char *outb = NULL;
    size_t outn = 0, cap = 0;
    if (capture) {
        close(pp[1]);
        for (;;) {
            if (outn + 4096 > cap) { cap = cap ? cap * 2 : 8192; outb = realloc(outb, cap); if (!outb) return vm_set_error(vm, E_VALUE, "lpcc.run: out of memory"); }
            ssize_t k = read(pp[0], outb + outn, 4096);
            if (k <= 0) break;
            outn += (size_t)k;
        }
        close(pp[0]);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    int code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    if (!capture) { *ret = v_int(code); return 0; }
    STable *rt = vm_new_table(vm, 2);
    table_set_str(vm, rt, "code", 4, v_int(code));
    SString *so = vm_new_string(vm, outb ? outb : "", outn);
    free(outb);
    table_set_str(vm, rt, "out", 3, v_obj(T_STRING, so));
    *ret = v_obj(T_TABLE, rt);
    return 0;
}

/* hot reload: a program runs in a child process; lpcc.live_reload compiles a new version and, only if that works, replaces the child. The state the
 * program keeps with live_state() lives in a memfd shared by all versions (file 3 of the child), so it survives the swap. */
#include <signal.h>
typedef struct { pid_t pid; int state_fd; int used; } Live;
static Live lives[8];

static int live_spawn(VM *vm, SpValue tbl, Live *lv) {
    SpValue elf;
    if (!table_get_str(AS_TABLE(tbl), "elf", 3, &elf)) return vm_set_error(vm, E_VALUE, "lpcc.live: no image");
    int mfd = (int)syscall(SYS_memfd_create, "lpcc", 0);
    if (mfd < 0 || wr_all(mfd, typed_u8_data(elf), (size_t)typed_len(elf))) { if (mfd >= 0) close(mfd); return vm_set_error(vm, E_VALUE, "lpcc.live: cannot write the image"); }
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) { close(mfd); return vm_set_error(vm, E_VALUE, "lpcc.live: fork failed"); }
    if (pid == 0) {
        if (lv->state_fd != 3) dup2(lv->state_fd, 3);
        char name_[] = "lpcc-program";
        char *av[2] = {name_, NULL};
        char *ev[1] = {NULL};
        fexecve(mfd, av, ev);
        _exit(127);
    }
    close(mfd);
    lv->pid = pid;
    return 0;
}
static int live_check(VM *vm) {
    if (!(vm->caps & CAP_ASM) || vm->deterministic) return vm_set_error(vm, E_VALUE, "lpcc.live needs --allow-asm (running machine code)");
    return 0;
}
static int live_get(VM *vm, SpValue v, Live **out) {
    int64_t h;
    if (need_int(vm, v, "handle", &h)) return 1;
    if (h < 0 || h >= 8 || !lives[h].used) return vm_set_error(vm, E_VALUE, "lpcc.live: bad handle");
    *out = &lives[h];
    return 0;
}
static void live_kill(Live *lv) {
    if (lv->pid > 0) { kill(lv->pid, SIGTERM); int st; waitpid(lv->pid, &st, 0); lv->pid = 0; }
}
/* lpcc.live_start(source, name, dirs) -> handle */
static int lp_live_start(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (live_check(vm)) return 1;
    int h = 0;
    while (h < 8 && lives[h].used) h++;
    if (h == 8) return vm_set_error(vm, E_VALUE, "lpcc.live: too many programs");
    SpValue a[4] = {argv[0], argv[1], v_nil(), argc > 2 ? argv[2] : v_nil()}, t;
    if (lp_compile(vm, 4, a, &t)) return 1;
    int sfd = (int)syscall(SYS_memfd_create, "lpcc-state", 0);
    if (sfd < 0) return vm_set_error(vm, E_VALUE, "lpcc.live: memfd_create failed");
    lives[h].state_fd = sfd;
    if (live_spawn(vm, t, &lives[h])) { close(sfd); return 1; }
    lives[h].used = 1;
    *ret = v_int(h);
    return 0;
}
/* lpcc.live_reload(handle, source, name, dirs): a compile error leaves the running version alone */
static int lp_live_reload(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (live_check(vm)) return 1;
    Live *lv;
    if (live_get(vm, argv[0], &lv)) return 1;
    SpValue a[4] = {argv[1], argv[2], v_nil(), argc > 3 ? argv[3] : v_nil()}, t;
    if (lp_compile(vm, 4, a, &t)) return 1;
    live_kill(lv);
    if (live_spawn(vm, t, lv)) return 1;
    *ret = v_nil();
    return 0;
}
/* lpcc.live_wait(handle): -1 while the program runs, else its exit status */
static int lp_live_wait(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Live *lv;
    if (live_get(vm, argv[0], &lv)) return 1;
    int st;
    if (lv->pid <= 0) { *ret = v_int(0); return 0; }
    pid_t r = waitpid(lv->pid, &st, WNOHANG);
    if (r == 0) { *ret = v_int(-1); return 0; }
    lv->pid = 0;
    *ret = v_int(WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0));
    return 0;
}
static int lp_live_stop(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Live *lv;
    if (live_get(vm, argv[0], &lv)) return 1;
    live_kill(lv);
    close(lv->state_fd);
    lv->used = 0;
    *ret = v_nil();
    return 0;
}

const NativeDesc lib_lpcc_fns[] = {{"compile", 2, 5, lp_compile}, {"run", 2, 4, lp_run}, {"live_start", 2, 3, lp_live_start}, {"live_reload", 3, 4, lp_live_reload},
                                   {"live_wait", 1, 1, lp_live_wait}, {"live_stop", 1, 1, lp_live_stop}, {NULL, 0, 0, NULL}};
#endif
