/* sprint CLI: run / check / disasm / version / features */
#define _POSIX_C_SOURCE 200809L
#include <sys/stat.h>
#include "sp.h"
#include "boot_img.h"
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include "tools.h"

#define SPRINT_VERSION "2.72.0 Alpha"

static int usage(FILE *f) {
    (void)fputs("usage: sprint run [--json] [--deterministic] [--max-heap N] [--max-instr N]\n"
                "                  [--max-runtime-ms N] [--no-quicken] [--no-jit] [--allow-read=DIR] [--allow-write=DIR] [--allow-random] [--allow-ffi] [--allow-asm] [--allow-window] [--allow-all] [--deny-clock]\n"
                "                  FILE [ARGS...]\n"
                "       sprint love [options] DIR | GAME.love [ARGS...]      (play a LÖVE game)\n"
                "       sprint lua [options] FILE.lua [ARGS...]\n"
                "       sprint check [--json] FILE\n"
                "       sprint compile [-o OUT.spc] FILE\n"
                "       sprint exec [options] FILE.spc [ARGS...]\n"
                "       sprint disasm FILE\n"
                "       sprint fmt [--check] [-w] FILE...      (FILE '-' = stdin)\n"
                "       sprint lint [--json] FILE...\n"
                "       sprint repl [--deterministic] [--allow-*] [--max-heap N] [--max-instr N]\n"
                "       sprint version | features\n", f);
    return f == stderr ? 2 : 0;
}

static void json_str(FILE *f, const char *s) {
    (void)fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') (void)fprintf(f, "\\%c", c);
        else if (c == '\n') (void)fputs("\\n", f);
        else if (c < 0x20) (void)fprintf(f, "\\u%04x", (unsigned)c);
        else (void)fputc((int)c, f);
    }
    (void)fputc('"', f);
}

static void print_diag(const Diag *d, int json) {
    if (json) {
        (void)fputs("{\"kind\":", stderr); json_str(stderr, d->kind);
        (void)fprintf(stderr, ",\"code\":%d,\"file\":", d->code); json_str(stderr, d->file);
        (void)fprintf(stderr, ",\"line\":%d,\"col\":%d,\"message\":", d->line, d->col); json_str(stderr, d->msg);
        (void)fputs("}\n", stderr);
    } else {
        (void)fprintf(stderr, "%s:%d:%d: %s: %s\n", d->file, d->line, d->col, d->kind, d->msg);
    }
}

static int lua_program;   /* sprint lua, sprint love: room for calls as deep as LuaJIT takes them */

#define MAX_ALLOW 16
typedef struct Opts {
    int json, deterministic;
    uint64_t max_heap, max_instr, max_ms;
    const char *allow_r[MAX_ALLOW], *allow_w[MAX_ALLOW];
    int nr, nw;
    int allow_random, allow_ffi, allow_window, allow_asm, deny_clock, allow_all, no_quicken, no_jit;
    const char *out;
} Opts;

/* Front end: returns program or NULL (diag filled). Kept small for setjmp safety. */
static Program *frontend(Front *F, VM *vm, const char *path, char *src, size_t len) {
    Program *volatile prog = NULL;
    if (setjmp(F->jb) == 0) prog = load_program(F, vm, path, src, len);
    return prog;
}

static int diag_exit(const Diag *d) { return d->code == E_IMPORT ? 4 : 12; }

static int parse_u64(const char *s, uint64_t *out) {
    char *end;
    if (!*s) return 0;
    unsigned long long v = strtoull(s, &end, 10);
    if (*end) return 0;
    *out = v;
    return 1;
}

static char *copy_text(const char *s) {
    char *r = malloc(strlen(s) + 1);
    if (r) memcpy(r, s, strlen(s) + 1);
    return r;
}

/* program: source text to run instead of the contents of the named file, or NULL */
static int cmd_file(const char *cmd, const char *program, int argc, char **argv) {
    Opts o;
    memset(&o, 0, sizeof o);
    int i = 0;
    for (; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (strcmp(argv[i], "--json") == 0) o.json = 1;
        else if (strcmp(argv[i], "--deterministic") == 0) o.deterministic = 1;
        else if (strcmp(argv[i], "--max-heap") == 0 && i + 1 < argc && parse_u64(argv[i + 1], &o.max_heap)) i++;
        else if (strcmp(argv[i], "--max-instr") == 0 && i + 1 < argc && parse_u64(argv[i + 1], &o.max_instr)) i++;
        else if (strcmp(argv[i], "--max-runtime-ms") == 0 && i + 1 < argc && parse_u64(argv[i + 1], &o.max_ms)) i++;
        else if (strncmp(argv[i], "--allow-read=", 13) == 0 && o.nr < MAX_ALLOW) o.allow_r[o.nr++] = argv[i] + 13;
        else if (strncmp(argv[i], "--allow-write=", 14) == 0 && o.nw < MAX_ALLOW) o.allow_w[o.nw++] = argv[i] + 14;
        else if (strcmp(argv[i], "--allow-random") == 0) o.allow_random = 1;
        else if (strcmp(argv[i], "--allow-clock") == 0) o.deny_clock = 0;
        else if (strcmp(argv[i], "--deny-clock") == 0) o.deny_clock = 1;
        else if (strcmp(argv[i], "--allow-ffi") == 0) o.allow_ffi = 1;
        else if (strcmp(argv[i], "--allow-asm") == 0) o.allow_asm = 1;
        else if (strcmp(argv[i], "--allow-window") == 0) o.allow_window = 1;
        else if (strcmp(argv[i], "--allow-all") == 0) o.allow_all = 1;
        else if (strcmp(argv[i], "--no-quicken") == 0) o.no_quicken = 1;
        else if (strcmp(argv[i], "--no-jit") == 0) o.no_jit = 1;
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) o.out = argv[++i];
        else if (strcmp(argv[i], "--") == 0) { i++; break; }
        else return usage(stderr);
    }
    if (i >= argc) return usage(stderr);
    const char *path = argv[i++];
    size_t len = 0;
    char *src = program ? copy_text(program) : sp_read_file(path, &len);
    if (src && program) len = strlen(src);
    if (!src) { (void)fprintf(stderr, "sprint: cannot read '%s'\n", path); return 3; }
    size_t own_len = 0;
    const uint8_t *own = program && strcmp(path, "<lua>") == 0 ? sp_boot_image(0, &own_len) : program && strcmp(path, "<love>") == 0 ? sp_boot_image(1, &own_len) : NULL;
    int is_img = own != NULL || (len >= 4 && memcmp(src, "SPRC", 4) == 0);
    if (strcmp(cmd, "exec") == 0 && !is_img) {
        (void)fprintf(stderr, "%s: LoadError: not a program image (use 'sprint run' for source files)\n", path);
        free(src);
        return 13;
    }
    if (!is_img) len = sp_normalize(src, len);
    Diag pre;
    memset(&pre, 0, sizeof pre);
    pre.kind = "LexError"; pre.code = E_LEX; pre.line = 1; pre.col = 1;
    (void)snprintf(pre.file, sizeof pre.file, "%s", path);
    size_t bad;
    if (!is_img && !utf8_validate(src, len, &bad)) {
        (void)snprintf(pre.msg, sizeof pre.msg, "invalid UTF-8 at byte %zu", bad);
        print_diag(&pre, o.json); free(src); return 12;
    }
    if (!is_img && memchr(src, 0, len)) {
        (void)snprintf(pre.msg, sizeof pre.msg, "NUL byte in source");
        print_diag(&pre, o.json); free(src); return 12;
    }

    Limits lim;
    limits_default(&lim);
    if (o.max_heap) lim.max_heap_bytes = o.max_heap;
    if (o.max_instr) lim.max_instructions = o.max_instr;
    if (lua_program) { lim.max_call_depth = 40000; lim.max_operand_stack = 1048576; lim.max_handlers = 20000; }
    int caps = CAP_STDIO_READ | CAP_STDIO_WRITE | (o.deny_clock ? 0 : CAP_CLOCK);
    if (o.allow_random || o.allow_all) caps |= CAP_RANDOM;
    if (o.allow_ffi) caps |= CAP_FFI; /* deliberately not part of --allow-all */
    if (o.allow_window) caps |= CAP_WINDOW; /* opening a host window is explicit, like ffi */
    if (o.allow_asm) caps |= CAP_ASM; /* likewise: running machine code is a separate, stronger grant */
    VM *vm = vm_new(&lim, caps);
    vm->deterministic = o.deterministic;
#if defined(__linux__) || defined(__APPLE__)
    if (lua_program) vm->max_reentry = 1000;   /* some 2 KB of the 8 MB stack each */
#else
    if (lua_program) vm->max_reentry = 190;
#endif
    if (o.max_ms) {
        struct timespec ts;
        (void)SP_WALLCLOCK(ts);
        vm->deadline_s = (double)ts.tv_sec + (double)ts.tv_nsec / 1e9 + (double)o.max_ms / 1000.0;
    }
    vm->no_quicken = o.no_quicken;
    if (o.no_jit) vm->jit_on = 0;
    if (o.allow_all) {
        o.allow_r[o.nr++ % MAX_ALLOW] = ".";
        o.allow_w[o.nw++ % MAX_ALLOW] = ".";
    }
    for (int k = 0; k < o.nr && k < MAX_ALLOW; k++)
        if (lib_allow_dir(vm, 0, o.allow_r[k]) != 0) {
            (void)fprintf(stderr, "sprint: cannot use --allow-read=%s\n", o.allow_r[k]);
            vm_free(vm); free(src); return 2;
        }
    for (int k = 0; k < o.nw && k < MAX_ALLOW; k++)
        if (lib_allow_dir(vm, 1, o.allow_w[k]) != 0) {
            (void)fprintf(stderr, "sprint: cannot use --allow-write=%s\n", o.allow_w[k]);
            vm_free(vm); free(src); return 2;
        }
    Front F;
    memset(&F, 0, sizeof F);
    F.file = path;
    (void)snprintf(F.diag.file, sizeof F.diag.file, "%s", path);
    Program *prog = NULL;
    char verr[256];
    verr[0] = 0;
    int rc = 0;
    if (is_img) {
        prog = own ? image_decode_from(vm, own, own_len, 1, verr, sizeof verr) : image_decode(vm, (const uint8_t *)src, len, verr, sizeof verr);
        free(src);
        if (!prog) {
            (void)fprintf(stderr, "%s: LoadError: %s\n", path, verr);
            vm_free(vm);
            return 13;
        }
    } else {
        prog = frontend(&F, vm, path, src, len);
        if (prog && verify_program(prog, verr, sizeof verr)) {
            (void)fprintf(stderr, "%s: internal compiler error (verifier): %s\n", path, verr);
            program_free(prog);
            vm_free(vm);
            return 70;
        }
    }
    if (!prog) {
        print_diag(&F.diag, o.json);
        rc = diag_exit(&F.diag);
    } else if (strcmp(cmd, "check") == 0) {
        rc = 0;
    } else if (strcmp(cmd, "compile") == 0) {
        char defout[512];
        const char *outp = o.out;
        if (!outp) {
            (void)snprintf(defout, sizeof defout, "%s", path);
            char *dot = strrchr(defout, '.');
            char *sl = strrchr(defout, '/');
            if (dot && (!sl || dot > sl)) *dot = 0;
            size_t dl = strlen(defout);
            if (dl + 5 < sizeof defout) memcpy(defout + dl, ".spc", 5);
            outp = defout;
        }
        size_t ilen = 0;
        uint8_t *img = image_encode(prog, &ilen);
        char tmpn[600];
        (void)snprintf(tmpn, sizeof tmpn, "%s.tmp", outp);
        FILE *of = fopen(tmpn, "wb");
        int wok = of && fwrite(img, 1, ilen, of) == ilen;
        if (of && fclose(of) != 0) wok = 0;
        if (wok && rename(tmpn, outp) != 0) wok = 0;
        if (!wok) {
            (void)remove(tmpn);
            (void)fprintf(stderr, "sprint: cannot write '%s'\n", outp);
            rc = 3;
        }
        free(img);
    } else if (strcmp(cmd, "disasm") == 0) {
        for (int k = 0; k < prog->nprotos; k++) proto_disasm(prog->protos[k], stdout);
    } else {
        vm->lazy_trace = 1;
        RunStatus st = vm_run_program(vm, prog, argc - i, argv + i);
        vm_out_flush(vm);
        if (st == RS_OK) rc = 0;
        else if (st == RS_EXIT) rc = vm->exit_code;
        else { vm_print_uncaught(vm, o.json); rc = (int)st; }
    }
#if defined(__SANITIZE_ADDRESS__)
    if (prog) program_free(prog);
    vm_free(vm);
#else
    vm_leave(vm);
#endif
    return rc;
}

/* the directory a program may read: DIR itself, or the one FILE is in */
static void dir_of(char *out, size_t cap, const char *path, int is_dir) {
    (void)snprintf(out, cap, "%s", path);
    if (is_dir) return;
    char *sl = strrchr(out, '/');
    if (sl == out) sl++;
    if (sl) *sl = 0;
    else (void)snprintf(out, cap, ".");
}
static int is_directory(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
static void make_dirs(char *path) {
    for (char *q = path + 1; ; q++) {
        if (*q != '/' && *q != 0) continue;
        const char c = *q;
        *q = 0;
#ifdef _WIN32
        (void)mkdir(path);
#else
        (void)mkdir(path, 0755);
#endif
        *q = c;
        if (c == 0) return;
    }
}
/* sprint love DIR, sprint lua FILE: the modules lovelua and lua do the work. A game may open a window, read its own directory and write to its
 * save directory; a Lua script may read the directory it is in. More is granted with the usual options. */
static int cmd_lua(int love, int argc, char **argv) {
    int n = 0, i = 0;
    char dir[1024], rd[1100], save[1024] = "", sr[1100], sw[1100];
    static char window[] = "--allow-window", rnd[] = "--allow-random", heap[] = "--max-heap", heap_n[] = "2147483648", name_love[] = "<love>", name_lua[] = "<lua>";
    while (i < argc && argv[i][0] == '-' && argv[i][1]) i += (strcmp(argv[i], "--max-heap") == 0 || strcmp(argv[i], "--max-instr") == 0 || strcmp(argv[i], "--max-runtime-ms") == 0) ? 2 : 1;
    if (i >= argc) return usage(stderr);
    struct stat st;
    if (stat(argv[i], &st) != 0) { (void)fprintf(stderr, "sprint: cannot read '%s'\n", argv[i]); return 3; }
    char **av = malloc(((size_t)argc + 12) * sizeof *av);
    if (!av) return 5;
    dir_of(dir, sizeof dir, argv[i], love && is_directory(argv[i]));
    (void)snprintf(rd, sizeof rd, "--allow-read=%s", dir);
    if (love) {
        const char *h = getenv("XDG_DATA_HOME"), *home = getenv("HOME"), *app = getenv("APPDATA");
        if (h && *h) (void)snprintf(save, sizeof save, "%s/sprint-love", h);
        else if (app && *app) (void)snprintf(save, sizeof save, "%s/sprint-love", app);
        else if (home && *home) (void)snprintf(save, sizeof save, "%s/.local/share/sprint-love", home);
        if (save[0]) make_dirs(save);
        if (!is_directory(save)) save[0] = 0;     /* nowhere to write: files live in memory */
        av[n++] = window;
        av[n++] = rnd;
        if (save[0]) {
            (void)snprintf(sr, sizeof sr, "--allow-read=%s", save);
            (void)snprintf(sw, sizeof sw, "--allow-write=%s", save);
            av[n++] = sr;
            av[n++] = sw;
        }
    }
    av[n++] = rd;
    av[n++] = heap;                  /* what LuaJIT may use; an option given by the user comes later and wins */
    av[n++] = heap_n;
    for (int k = 0; k < i; k++) av[n++] = argv[k];
    av[n++] = love ? name_love : name_lua;
    if (love) av[n++] = save;
    for (; i < argc; i++) av[n++] = argv[i];
    int rc;
    lua_program = 1;
    do rc = cmd_file("run", love ? "import lovelua\nlovelua.main()\n" : "import lua\nlua.main()\n", n, av);
    while (love && rc == 213);       /* love.event.quit("restart") */
    free(av);
    return rc;
}

int main(int argc, char **argv) {
#ifdef __GLIBC__
    /* big arrays and strings are mmap'ed and handed back to the system as soon as they are freed (glibc would otherwise
     * raise the threshold after the first big free and keep such blocks in the heap): peak memory follows live data */
    (void)mallopt(M_MMAP_THRESHOLD, 256 * 1024);
    /* the GC frees garbage in batches: with the default 128 KiB trim threshold the heap top is handed back after every batch and the next
     * allocations fault the same pages in again (a 16 KB buffer cost 5 us, mostly page faults). Keep up to 16 MiB of free top space. */
    (void)mallopt(M_TRIM_THRESHOLD, 16 * 1024 * 1024);
    (void)mallopt(M_TOP_PAD, 1024 * 1024);
#endif
    if (argc < 2) return usage(stderr);
    const char *cmd = argv[1];
    if (strcmp(cmd, "version") == 0) { (void)puts("sprint " SPRINT_VERSION); return 0; }
    if (strcmp(cmd, "features") == 0) {
        (void)puts("core\nmodules: math str table io sys time gc coroutine json random fs");
        return 0;
    }
    if (strcmp(cmd, "run") == 0 || strcmp(cmd, "check") == 0 || strcmp(cmd, "disasm") == 0 ||
        strcmp(cmd, "compile") == 0 ||
        strcmp(cmd, "exec") == 0)
        return cmd_file(cmd, NULL, argc - 2, argv + 2);
    if (strcmp(cmd, "love") == 0 || strcmp(cmd, "lua") == 0) return cmd_lua(cmd[2] == 'v', argc - 2, argv + 2);
    if (strcmp(cmd, "fmt") == 0) { int r = tool_fmt(argc - 2, argv + 2); return r == 2 ? usage(stderr) : r; }
    if (strcmp(cmd, "repl") == 0) { int ue; int r = tool_repl(argc - 2, argv + 2, &ue); return ue ? usage(stderr) : r; }
    if (strcmp(cmd, "lint") == 0) { int r = tool_lint(argc - 2, argv + 2); return r == 2 ? usage(stderr) : r; }
    if (strcmp(cmd, "help") == 0 || strcmp(cmd, "--help") == 0) return usage(stdout);
    return usage(stderr);
}
