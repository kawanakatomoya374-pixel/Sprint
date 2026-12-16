/* lpcc_mod.c: the Sprint module `lpcc` -- the native C compiler (lpcc/cc/lpcc.c) for Sprint programs.
 *   import lpcc
 *   let r = lpcc.compile(source, "prog.c", false, "dir1:dir2")     # obj = true: relocatable object
 *   fs.write_bytes("prog", r.elf)                                    # r.size, r.code_size
 * The compiler keeps its state in static variables, so every compilation runs in a forked child (also: a crash cannot take the interpreter down). #include "file"
 * reads follow the --allow-read directories of the program. */
#define _DEFAULT_SOURCE
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include <sys/wait.h>
#include "lib/lib_int.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
extern int lpcc_opt;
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
        lpcc_opt = (int)optl;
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

const NativeDesc lib_lpcc_fns[] = {{"compile", 2, 4, lp_compile}, {NULL, 0, 0, NULL}};
