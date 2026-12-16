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
#include <dirent.h>
#include <sys/sysinfo.h>
#include <sys/wait.h>
#include <sys/statvfs.h>
#define FUTEX_WAIT 0
#define FUTEX_WAKE 1
#include <sched.h>
#include <time.h>
#include <unistd.h>

static int trace;
static uint64_t sys_count;

/* ---- loading: the executable and its DT_NEEDED libraries (.c-osll), the dl interface ---- */
#define MAXOBJ 32
#define FAIL ((long)-1)
#define MAXIFUNC 192
struct obj {
    char name[64], path[512], dir[512];
    uint64_t bias, lo, hi, entry, phdr; int phnum;
    Elf64_Dyn *dyn; Elf64_Sym *symtab; const char *strtab; uint32_t nsyms;
    Elf64_Rela *rela; uint64_t relasz, jmprel, pltrelsz;
    uint64_t init, init_array, init_array_sz, fini, fini_array, fini_array_sz, preinit, preinit_sz;
    uint64_t tls_image, tls_filesz, tls_memsz, tls_align; int tls_modid; int64_t tls_offset;
    uint64_t needed_off[16]; int nneeded; char rpath[512];
    int relocated; uint32_t serial;
};
static struct obj objs[MAXOBJ]; static int nobj; static uint32_t next_serial = 1;
static char dl_error[160];

/* what the C-OS kernel publishes through AUX tag 0x434F5300 (userland/lib/cos_rtld.c reads it): the objects, constructors, TLS layout, ifunc slots */
typedef struct {
    uint64_t base, map_start, map_end, dynamic, init, init_array, init_array_sz, fini, fini_array, fini_array_sz, preinit_array, preinit_array_sz;
    int32_t tls_modid; int64_t tls_offset; uint64_t tls_image, tls_filesz, tls_memsz, tls_align; uint32_t flags, serial; char name[64];
} lm_obj_t;
typedef struct {
    uint64_t magic; uint32_t version, obj_count; uint64_t tls_tp, tls_block_size; uint32_t ifunc_count, _pad;
    uint64_t ifunc_target[MAXIFUNC], ifunc_resolver[MAXIFUNC]; lm_obj_t obj[MAXOBJ];
} linkmap_t;
static linkmap_t *linkmap;
static uint64_t main_tp, tls_total, tls_maxalign = 8;

static uint64_t align_up(uint64_t v, uint64_t a) { return a > 1 ? (v + a - 1) & ~(a - 1) : v; }
static void fail(const char *a, const char *b) { fprintf(stderr, "sp-cosrun: %s: %s\n", a, b); exit(126); }

static int find_file(const char *name, const char *rpath, const char *dir, char *out) {
    if (strchr(name, '/')) { if (access(name, R_OK) == 0) { strcpy(out, name); return 1; } return 0; }
    char list[1536]; snprintf(list, sizeof list, "%s:%s:/lib:/usr/lib:/", rpath, dir);
    for (char *save, *d = strtok_r(list, ":", &save); d; d = strtok_r(0, ":", &save)) {
        snprintf(out, 512, "%s/%s", *d ? d : ".", name); if (access(out, R_OK) == 0) return 1;
    }
    snprintf(out, 512, "%s", name); return access(out, R_OK) == 0;
}

static struct obj *load_object(const char *name, const char *rpath, const char *dir);
static struct obj *load_file(const char *path, const char *name) {
    for (int i = 0; i < nobj; i++) if (!strcmp(objs[i].name, name) || !strcmp(objs[i].path, path)) return &objs[i];
    if (nobj >= MAXOBJ) fail(path, "too many objects");
    int fd = open(path, O_RDONLY);
    if (fd < 0) fail(path, strerror(errno));
    struct stat st; fstat(fd, &st);
    uint8_t *f = mmap(0, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (f == MAP_FAILED) fail(path, "mmap");
    Elf64_Ehdr *eh = (Elf64_Ehdr *)f;
    if (st.st_size < (off_t)sizeof *eh || memcmp(eh->e_ident, ELFMAG, 4) || eh->e_ident[EI_CLASS] != ELFCLASS64 || eh->e_machine != EM_X86_64) fail(path, "not an x86-64 ELF");
    Elf64_Phdr *ph = (Elf64_Phdr *)(f + eh->e_phoff);
    uint64_t lo = ~0ull, hi = 0;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == PT_INTERP) fail(path, "PT_INTERP (a C-OS program has none)");
        if (ph[i].p_type != PT_LOAD) continue;
        if ((ph[i].p_vaddr & ~4095ull) < lo) lo = ph[i].p_vaddr & ~4095ull;
        if (ph[i].p_vaddr + ph[i].p_memsz > hi) hi = ph[i].p_vaddr + ph[i].p_memsz;
    }
    hi = (hi + 4095) & ~4095ull;
    uint8_t *base = mmap(eh->e_type == ET_EXEC ? (void *)lo : 0, hi - lo, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | (eh->e_type == ET_EXEC ? MAP_FIXED : 0), -1, 0);
    if (base == MAP_FAILED) fail(path, "mmap image");
    struct obj *o = &objs[nobj]; memset(o, 0, sizeof *o);
    o->bias = eh->e_type == ET_EXEC ? 0 : (uint64_t)base - lo; o->lo = lo; o->hi = hi;
    o->entry = o->bias + eh->e_entry; o->phdr = o->bias + lo + eh->e_phoff; o->phnum = eh->e_phnum;
    snprintf(o->name, sizeof o->name, "%s", name); snprintf(o->path, sizeof o->path, "%s", path);
    snprintf(o->dir, sizeof o->dir, "%s", path); char *sl = strrchr(o->dir, '/'); if (sl) *sl = 0; else strcpy(o->dir, ".");
    int patched = 0;
    for (int i = 0; i < eh->e_phnum; i++) {
        if (ph[i].p_type == PT_DYNAMIC) o->dyn = (Elf64_Dyn *)(o->bias + ph[i].p_vaddr);
        if (ph[i].p_type == PT_TLS) { o->tls_image = o->bias + ph[i].p_vaddr; o->tls_filesz = ph[i].p_filesz; o->tls_memsz = ph[i].p_memsz; o->tls_align = ph[i].p_align ? ph[i].p_align : 1; }
        if (ph[i].p_type != PT_LOAD) continue;
        memcpy((void *)(o->bias + ph[i].p_vaddr), f + ph[i].p_offset, ph[i].p_filesz);
        if (ph[i].p_flags & PF_X) {
            uint8_t *c = (uint8_t *)(o->bias + ph[i].p_vaddr);
            for (uint64_t k = 0; k + 1 < ph[i].p_filesz; k++) if (c[k] == 0xcd && c[k + 1] == 0x80) { c[k] = 0x0f; c[k + 1] = 0x0b; patched++; k++; }
        }
    }
    if (trace) fprintf(stderr, "[cosrun] %s: bias %#lx, %d int-0x80 sites patched\n", path, (unsigned long)o->bias, patched);
    uint64_t rpath_off = 0; int have_rpath = 0;
    if (o->dyn) for (Elf64_Dyn *d = o->dyn; d->d_tag != DT_NULL; d++) switch (d->d_tag) {
        case DT_RELA: o->rela = (Elf64_Rela *)(o->bias + d->d_un.d_ptr); break;
        case DT_RELASZ: o->relasz = d->d_un.d_val; break;
        case DT_JMPREL: o->jmprel = o->bias + d->d_un.d_ptr; break;
        case DT_PLTRELSZ: o->pltrelsz = d->d_un.d_val; break;
        case DT_SYMTAB: o->symtab = (Elf64_Sym *)(o->bias + d->d_un.d_ptr); break;
        case DT_STRTAB: o->strtab = (const char *)(o->bias + d->d_un.d_ptr); break;
        case DT_NEEDED: if (o->nneeded < 16) o->needed_off[o->nneeded++] = d->d_un.d_val; break;
        case DT_RPATH: if (!have_rpath) { rpath_off = d->d_un.d_val; have_rpath = 1; } break;
        case DT_RUNPATH: rpath_off = d->d_un.d_val; have_rpath = 1; break;
        case DT_INIT: o->init = o->bias + d->d_un.d_ptr; break;
        case DT_FINI: o->fini = o->bias + d->d_un.d_ptr; break;
        case DT_INIT_ARRAY: o->init_array = o->bias + d->d_un.d_ptr; break;
        case DT_INIT_ARRAYSZ: o->init_array_sz = d->d_un.d_val; break;
        case DT_FINI_ARRAY: o->fini_array = o->bias + d->d_un.d_ptr; break;
        case DT_FINI_ARRAYSZ: o->fini_array_sz = d->d_un.d_val; break;
        case DT_PREINIT_ARRAY: o->preinit = o->bias + d->d_un.d_ptr; break;
        case DT_PREINIT_ARRAYSZ: o->preinit_sz = d->d_un.d_val; break;
    }
    if (o->symtab && o->strtab && (const char *)o->strtab > (const char *)o->symtab) o->nsyms = ((const char *)o->strtab - (const char *)o->symtab) / sizeof(Elf64_Sym);
    if (have_rpath && o->strtab) snprintf(o->rpath, sizeof o->rpath, "%s", o->strtab + rpath_off);
    o->serial = next_serial++;
    nobj++;
    munmap(f, st.st_size);
    return o;
}

static struct obj *load_object(const char *name, const char *rpath, const char *dir) {
    char path[512];
    if (!find_file(name, rpath, dir, path)) { snprintf(dl_error, sizeof dl_error, "%s: not found", name); return 0; }
    const char *base = strrchr(name, '/'); base = base ? base + 1 : name;
    int before = nobj;
    struct obj *o = load_file(path, base);
    if (nobj == before) return o;                                     /* already loaded */
    int idx = (int)(o - objs);
    for (int i = 0; i < o->nneeded; i++) {
        const char *dep = o->strtab + o->needed_off[i];
        char sub[512]; snprintf(sub, sizeof sub, "%s", o->rpath);
        if (!load_object(dep, sub, objs[idx].dir)) return 0;
    }
    return &objs[idx];
}

/* global scope: the executable, then the libraries in load order */
static Elf64_Sym *lookup(const char *name, struct obj **def, int allow_undef_weak) {
    (void)allow_undef_weak;
    for (int i = 0; i < nobj; i++) {
        struct obj *o = &objs[i];
        for (uint32_t k = 1; k < o->nsyms; k++) {
            Elf64_Sym *s = &o->symtab[k];
            if (s->st_shndx == SHN_UNDEF || ELF64_ST_BIND(s->st_info) == STB_LOCAL) continue;
            if (!strcmp(o->strtab + s->st_name, name)) { *def = o; return s; }
        }
    }
    return 0;
}

static void assign_tls(int from) {
    for (int i = from; i < nobj; i++) {
        struct obj *o = &objs[i];
        if (!o->tls_memsz) continue;
        if (from > 0 && main_tp) fail(o->path, "a library with thread-local data cannot be opened after startup");
        o->tls_modid = 0; for (int j = 0; j < i; j++) if (objs[j].tls_modid >= o->tls_modid) o->tls_modid = objs[j].tls_modid;
        o->tls_modid++;
        tls_total = align_up(tls_total + o->tls_memsz, o->tls_align);
        o->tls_offset = (int64_t)tls_total;
        if (o->tls_align > tls_maxalign) tls_maxalign = o->tls_align;
    }
}

static int nifunc;
static uint64_t ifunc_target[MAXIFUNC], ifunc_resolver[MAXIFUNC];
static int relocate_object(struct obj *o) {
    for (int pass = 0; pass < 2; pass++) {
        Elf64_Rela *r = pass ? (Elf64_Rela *)o->jmprel : o->rela; uint64_t n = (pass ? o->pltrelsz : o->relasz) / sizeof *r;
        for (uint64_t i = 0; i < n; i++) {
            uint64_t *where = (uint64_t *)(o->bias + r[i].r_offset);
            uint32_t type = ELF64_R_TYPE(r[i].r_info), sym = ELF64_R_SYM(r[i].r_info);
            struct obj *def = o; Elf64_Sym *sp = sym ? &o->symtab[sym] : 0; uint64_t sval = 0;
            if (sp && type != R_X86_64_RELATIVE) {
                if (ELF64_ST_BIND(sp->st_info) != STB_LOCAL) {
                    Elf64_Sym *g = lookup(o->strtab + sp->st_name, &def, 1);
                    if (g) { sp = g; } else if (sp->st_shndx == SHN_UNDEF) {
                        if (ELF64_ST_BIND(sp->st_info) != STB_WEAK) { snprintf(dl_error, sizeof dl_error, "%s: undefined symbol %s", o->name, o->strtab + sp->st_name); return -1; }
                        def = 0;
                    }
                }
                sval = def ? sp->st_value : 0;
            }
            switch (type) {
            case R_X86_64_NONE: break;
            case R_X86_64_RELATIVE: *where = o->bias + r[i].r_addend; break;
            case R_X86_64_64: case R_X86_64_GLOB_DAT: case R_X86_64_JUMP_SLOT: {
                if (!def) { *where = 0; break; }
                if (ELF64_ST_TYPE(sp->st_info) == 10 /* STT_GNU_IFUNC */) { if (nifunc < MAXIFUNC) { ifunc_target[nifunc] = (uint64_t)where; ifunc_resolver[nifunc++] = def->bias + sval; } *where = 0; break; }
                *where = def->bias + sval + (type == R_X86_64_64 ? r[i].r_addend : 0); break;
            }
            case R_X86_64_COPY: if (def && def != o) memcpy(where, (void *)(def->bias + sval), sp->st_size); break;
            case R_X86_64_DTPMOD64: *where = sym ? (def ? def->tls_modid : 0) : o->tls_modid; break;
            case R_X86_64_DTPOFF64: *where = sval + r[i].r_addend; break;
            case R_X86_64_TPOFF64: { struct obj *t = sym ? def : o; *where = t ? sval + r[i].r_addend - t->tls_offset : 0; break; }
            case R_X86_64_IRELATIVE: if (nifunc < MAXIFUNC) { ifunc_target[nifunc] = (uint64_t)where; ifunc_resolver[nifunc++] = o->bias + r[i].r_addend; } *where = 0; break;
            default: snprintf(dl_error, sizeof dl_error, "%s: unsupported relocation type %u", o->name, type); return -1;
            }
        }
    }
    o->relocated = 1; return 0;
}

static void fill_linkmap(void) {
    if (!linkmap) { linkmap = mmap(0, sizeof *linkmap, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); linkmap->magic = 0x434F534C4D415031ULL; linkmap->version = 1; }
    linkmap->obj_count = (uint32_t)nobj; linkmap->tls_tp = main_tp; linkmap->tls_block_size = tls_total; linkmap->ifunc_count = (uint32_t)nifunc;
    memcpy(linkmap->ifunc_target, ifunc_target, sizeof ifunc_target); memcpy(linkmap->ifunc_resolver, ifunc_resolver, sizeof ifunc_resolver);
    for (int i = 0; i < nobj; i++) {
        struct obj *o = &objs[i]; lm_obj_t *m = &linkmap->obj[i];
        m->base = o->bias; m->map_start = o->bias + o->lo; m->map_end = o->bias + o->hi; m->dynamic = (uint64_t)o->dyn;
        m->init = o->init; m->init_array = o->init_array; m->init_array_sz = o->init_array_sz; m->fini = o->fini; m->fini_array = o->fini_array; m->fini_array_sz = o->fini_array_sz; m->preinit_array = o->preinit; m->preinit_array_sz = o->preinit_sz;
        m->tls_modid = o->tls_modid; m->tls_offset = o->tls_offset; m->tls_image = o->tls_image; m->tls_filesz = o->tls_filesz; m->tls_memsz = o->tls_memsz; m->tls_align = o->tls_align;
        m->serial = o->serial; snprintf(m->name, sizeof m->name, "%s", o->name);
    }
}

/* the main thread's TLS block (variant II): [module data][TCB (self pointer, DTV pointer)][DTV] */
static void build_main_tls(void) {
    if (!tls_total) return;
    int mods = 0; for (int i = 0; i < nobj; i++) if (objs[i].tls_modid > 0) mods++;
    uint64_t need = tls_total + 64 + ((uint64_t)mods + 1) * 8 + tls_maxalign;
    uint8_t *base = mmap(0, need, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    uint64_t tp = align_up((uint64_t)base + tls_total, tls_maxalign), dtv = tp + 64;
    for (int i = 0; i < nobj; i++) {
        struct obj *o = &objs[i]; if (o->tls_modid <= 0) continue;
        uint8_t *dest = (uint8_t *)(tp - (uint64_t)o->tls_offset); memcpy(dest, (void *)o->tls_image, o->tls_filesz);
        ((uint64_t *)dtv)[o->tls_modid] = (uint64_t)dest;
    }
    *(uint64_t *)tp = tp; *(uint64_t *)(tp + 8) = dtv; *(uint64_t *)dtv = (uint64_t)mods;
    main_tp = tp;
}

/* SYS_DLOPEN2 / DLOPEN: loads (with its DT_NEEDED libraries), relocates and returns a handle (the serial of the object) */
static long dl_open(const char *name) {
    int first = nobj; dl_error[0] = 0;
    struct obj *o = load_object(name, "", ".");
    if (!o) { return FAIL; }
    if (nobj > first) {
        assign_tls(first);
        for (int i = first; i < nobj; i++) if (relocate_object(&objs[i])) { nobj = first; return FAIL; }
        fill_linkmap();
    }
    return (long)o->serial;
}
static long dl_sym(long handle, const char *name) {
    struct obj *root = 0; for (int i = 0; i < nobj; i++) if ((long)objs[i].serial == handle) root = &objs[i];
    if (handle && !root) return 0;
    struct obj *def; Elf64_Sym *s = lookup(name, &def, 0);
    if (!s) return 0;
    if (root) { /* the symbol must come from the handle's object or one of its dependencies: accept any loaded object (global scope) */ }
    return (long)(def->bias + s->st_value);
}

/* ---- the C-OS system calls (src/kernel/syscall.c: the native numbers; not the Linux-style table in src/include/syscall.h) ---- */
enum { C_SETTINGS_GET = 198, C_SYSTEM_INFO = 216, C_PROCLIST = 217, C_SPAWN = 12, C_WAITPID = 13, C_FD_OPENDIR = 17, C_FD_READDIR = 21, C_SIGACTION = 23, C_KILL = 24, C_SPAWN2 = 50, C_STAT_EX = 190, C_FS_SPACE = 191, C_UI_PREFS = 193, C_LISTDIR_EX = 194, C_CLIP_SET = 195, C_CLIP_GET = 196, C_RTC_NOW = 197, C_CPU_STATS = 298, C_GETCPU = 299, C_WIN2_RESIZE = 254, C_WIN2_CREATE = 180, C_WIN2_PRESENT = 181, C_WIN2_POLL = 182, C_WIN2_WAIT = 183, C_WIN2_SET_TITLE = 184, C_WIN2_CLOSE = 185, C_WIN2_SCREEN = 186, C_WIN2_PRESENT_RECTS = 213, C_WIN2_INPUT = 251, C_WIN2_GRAB = 252, C_WIN2_FULLSCREEN = 253, C_DLOPEN = 14, C_DLSYM = 15, C_DL_INFO = 44, C_DLOPEN2 = 45, C_DLCLOSE = 46, C_DLCTL = 248, C_THREAD_CREATE = 30, C_THREAD_EXIT = 31, C_THREAD_JOIN = 32, C_MKDIR = 35, C_UNLINK = 36, C_RENAME = 37, C_STAT = 38, C_FUTEX_WAIT = 47, C_FUTEX_WAKE = 48, C_WRITE = 0, C_EXIT = 1, C_BRK = 5, C_SBRK = 6, C_READ_FILE = 7, C_WRITE_FILE = 8, C_YIELD = 9, C_SLEEP_MS = 10, C_GETPID = 11,
       C_FD_OPEN = 16, C_FD_READ = 18, C_FD_WRITE = 19, C_FD_LSEEK = 20, C_FD_CLOSE = 22, C_MMAP = 26, C_MUNMAP = 27,
       C_TIME_MS = 33, C_TIME_UNIX = 34, C_SET_TLS = 42, C_GET_TLS = 43, C_GETTID = 49, C_MPROTECT = 57, C_TIME_US = 261 };
#include <sys/syscall.h>
#define NOSSP __attribute__((no_stack_protector))           /* the handler starts with the program's FS: nothing may read the runner's stack canary before FS is switched */
static inline long rawsys(long n, long a, long b) { long r; __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b) : "rcx", "r11", "memory"); return r; }
#define MAXTH 64
static struct { long tid; uint64_t own_fs, prog_fs; pthread_t th; volatile int done; } thr[MAXTH];
static NOSSP uint64_t self_fs(void) { uint64_t v; __asm__ volatile("mov %%fs:0, %0" : "=r"(v)); return v; }   /* musl: the thread pointer points at itself (ARCH_GET_FS is not available on every kernel) */
static NOSSP __attribute__((noinline)) int th_slot(long tid) { for (int i = 0; i < MAXTH; i++) if (thr[i].tid == tid) return i; return -1; }
static int th_new(long tid) { for (int i = 0; i < MAXTH; i++) if (!thr[i].tid) { memset(&thr[i], 0, sizeof thr[i]); thr[i].tid = tid; return i; } return -1; }
static uint8_t *heap_lo, *heap_end; static size_t heap_max = 256u << 20;
#define MAXFD 256
static int fdmap[MAXFD]; static DIR *dirmap[MAXFD];               /* C-OS descriptor (slot+1) -> host descriptor, -1 = free */

static const char *cpath(long p) { static char b[4096]; strncpy(b, (const char *)p, sizeof b - 1); b[sizeof b - 1] = 0; return b; }
static int cprot(long p) { return PROT_READ | ((p & 2) ? PROT_WRITE : 0) | ((p & 4) ? PROT_EXEC : 0); }

/* ---- windows: a C-OS window is a SprintOS game window (guid shows /dev/shm/glwin*: header, pixels from byte 16384, an input ring from byte 64) ---- */
#define GLW_PIX 16384
#define MAXWIN 8
struct win { int used; uint8_t *base; size_t size, cap; int32_t w, h; int64_t handle; uint64_t seen; uint8_t mods, buttons; int32_t mx, my; char path[64]; uint8_t keys[32]; };
static struct win wins[MAXWIN]; static int64_t next_handle = 1;
static volatile uint64_t *whdr(struct win *w) { return (volatile uint64_t *)w->base; }
static struct win *win_get(long h) { for (int i = 0; i < MAXWIN; i++) if (wins[i].used && wins[i].handle == h) return &wins[i]; return 0; }
typedef struct { int64_t handle; uint32_t *pixels; int32_t width, height, stride, reserved; } win_info_t;
typedef struct { uint32_t type; int32_t x, y; uint8_t button, buttons, mods, special; int32_t wheel; char ascii; uint8_t pad[3]; } win_event_t;

static void win_title(struct win *w, const char *t) { if (!t) return; size_t l = strlen(t); if (l > 99) l = 99; memcpy(w->base + 12288, t, l); w->base[12288 + l] = 0; }
static int32_t scr_w = 1024, scr_h = 768;   /* the desktop's usable size (COS_SCREEN=WxH from guid); windows are kept inside it */
static long win_create(const char *title, long wh, win_info_t *out) {
    int32_t w = (int32_t)(wh & 0xffffffff), h = (int32_t)(wh >> 32);
    if (w > scr_w) w = scr_w; if (h > scr_h) h = scr_h;
    if (w < 8 || h < 8 || w > 2000 || h > 2000) return FAIL;
    struct win *x = 0; for (int i = 0; i < MAXWIN; i++) if (!wins[i].used) { x = &wins[i]; break; }
    if (!x) return FAIL;
    memset(x, 0, sizeof *x);
    mkdir("/dev", 0777); mkdir("/dev/shm", 0777);                                          /* (a plain SprintOS disk has none) */
    snprintf(x->path, sizeof x->path, "/dev/shm/glwin%d_%ld", (int)getpid(), (long)next_handle);
    int fd = open(x->path, O_RDWR | O_CREAT | O_TRUNC, 0666); if (fd < 0) { fprintf(stderr, "[cosrun] window: open %s: %s\n", x->path, strerror(errno)); return FAIL; }
    size_t want = (size_t)w * h * 4, floor = (size_t)1280 * 800 * 4; x->cap = want > floor ? want : floor;      /* room for the window to grow (WIN2_RESIZE keeps the same buffer) */
    x->size = GLW_PIX + x->cap;
    if (ftruncate(fd, (off_t)x->size)) { fprintf(stderr, "[cosrun] window: ftruncate: %s\n", strerror(errno)); close(fd); return FAIL; }
    x->base = mmap(0, x->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); close(fd);
    if (x->base == MAP_FAILED) { fprintf(stderr, "[cosrun] window: mmap: %s\n", strerror(errno)); return FAIL; }
    volatile uint64_t *hd = whdr(x); hd[1] = (uint64_t)w; hd[2] = (uint64_t)h; hd[3] = 0; hd[4] = 0; hd[5] = 0; hd[6] = 0;
    __sync_synchronize(); hd[0] = 0x57474C53;                         /* the magic last: guid reads the size once it sees it */
    x->w = w; x->h = h; x->handle = next_handle++; x->used = 1;
    win_title(x, title);
    if (out) { out->handle = x->handle; out->pixels = (uint32_t *)(x->base + GLW_PIX); out->width = w; out->height = h; out->stride = w; out->reserved = 0; }
    return (long)x->handle;
}
static void win_present(struct win *w) { volatile uint64_t *hd = whdr(w); __sync_synchronize(); hd[4]++; }

static int sc_special(uint32_t code, int ext) {
    if (!ext) switch (code) { case 0x1c: return 1; case 0x0e: return 2; case 0x01: return 3; case 0x0f: return 8; case 0x47: return 10; case 0x4f: return 11; case 0x49: return 12; case 0x51: return 13; case 0x52: return 14; }
    else switch (code) { case 0x1c: return 1; case 0x48: return 4; case 0x50: return 5; case 0x4b: return 6; case 0x4d: return 7; case 0x53: return 9; case 0x47: return 10; case 0x4f: return 11; case 0x49: return 12; case 0x51: return 13; case 0x52: return 14; }
    if (!ext && code >= 0x3b && code <= 0x44) return 16 + (int)(code - 0x3b);
    if (!ext && (code == 0x57 || code == 0x58)) return 16 + 10 + (int)(code - 0x57);
    return 0;
}
/* turns the next guid input event into a C-OS event; 1 = filled, 0 = none */
static int win_poll(struct win *w, win_event_t *ev) {
    volatile uint64_t *hd = whdr(w);
    for (;;) {
        uint64_t wr = hd[5], rd = hd[6];
        if (rd >= wr) { if (hd[3] & 4) { memset(ev, 0, sizeof *ev); ev->type = 6; hd[3] &= ~4ull; return 1; } return 0; }   /* flags bit 4: the user closed the window */
        if (wr - rd > 256) rd = wr - 256;
        volatile uint64_t *e = (volatile uint64_t *)(w->base + 64 + (rd % 256) * 32);
        uint64_t t = e[0], a = e[1], b = e[2]; hd[6] = rd + 1;
        memset(ev, 0, sizeof *ev); ev->mods = w->mods; ev->buttons = w->buttons; ev->x = w->mx; ev->y = w->my;
        if (t == 1) {                                                  /* key: scan code | extended << 8, down */
            uint32_t code = (uint32_t)(a & 0xff); int ext = (a >> 8) & 1; int down = (int)b;
            uint8_t bit = 0; if (!ext && (code == 0x2a || code == 0x36)) bit = 1; else if (code == 0x1d) bit = 2; else if (code == 0x38) bit = 4;
            if (bit) { if (down) w->mods |= bit; else w->mods &= ~bit; continue; }
            uint32_t k = code + (ext ? 128 : 0); if (k < 256) { if (down) w->keys[k >> 3] |= 1u << (k & 7); else w->keys[k >> 3] &= ~(1u << (k & 7)); }
            int sp = sc_special(code, ext);
            if (down && sp) { ev->type = 1; ev->special = (uint8_t)sp; ev->mods = w->mods; return 1; }
            continue;
        } else if (t == 5) {                                           /* a typed character */
            if (a < 32 || a == 127 || a > 126) continue;
            ev->type = 1; ev->ascii = (char)a; ev->mods = w->mods; return 1;
        } else if (t == 6) { w->mx = (int32_t)a; w->my = (int32_t)b; ev->x = w->mx; ev->y = w->my; ev->type = 2; return 1;
        } else if (t == 3) {
            uint8_t m = a == 0 ? 1 : a == 1 ? 2 : 4;
            if (b) w->buttons |= m; else w->buttons &= ~m;
            ev->buttons = w->buttons; ev->button = m; ev->type = b ? 3 : 4; return 1;
        } else if (t == 4) { ev->type = 5; ev->wheel = (int32_t)(-(int64_t)a); return 1; }
    }
}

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


typedef struct { uint64_t uptime_ticks, ctx_switches, load_now, load_1m, load_5m, load_15m, ram_total, kheap_used, kheap_free, pages_total, pages_free, stor_total, stor_used, stor_free, ustor_total, ustor_free;
    uint32_t ustor_devices, has_password, cpus_online, cpus_possible, cpus_bios, has_apic, has_acpi, reserved; char cpu_vendor[16], bios_vendor[16], bios_version[16], bios_date[16], os_name[48], os_version[32], boot_msg[96]; uint32_t pcache_frames, pcache_maps; } sysinfo_c;
typedef struct { uint64_t pid, parent_pid, cpu_time, ctx_switches, page_faults, heap_bytes; uint32_t state, is_user, threads, caps; char name[32]; } procinfo_c;
typedef struct { uint64_t mem_total, mem_used, mem_free, storage_total, storage_used, storage_free; char cpu_vendor[64], os_version[32], build_info[96]; int32_t screen_w, screen_h, net_connected; char net_ip[16], net_mac[24], net_iface[16], net_netmask[16], net_gateway[16];
    int32_t theme_idx, font_scale, wallpaper_idx, wallpaper_count, dark_mode, japanese, icon_size, file_count, developer_mode; uint32_t auto_save_interval; int32_t font_family, font_pixel_width, render_backend, render_backend_gpu_available, gpu_full_draw, virgl_available, window_animations,
    notifications_enabled, fps_overlay, autostart_terminal, autostart_file_manager, autostart_browser, mouse_sensitivity, mouse_raw_input, mouse_drag_threshold, multi_cursor, efm_show_hidden, efm_confirm_delete, efm_default_view, terminal_autoscroll, has_password, desktop_color, desktop_color2; } settings_c;
static char self_exe[512]; static char dirnames[MAXFD][1024];
static char *clip_buf; static size_t clip_len;
static void *guest_sig[65];
static NOSSP void sig_tramp(int sig, siginfo_t *si, void *uc) {
    (void)si; (void)uc;
    uint64_t entry_fs; __asm__ volatile("mov %%fs:0, %0" : "=r"(entry_fs));
    int ti = th_slot(rawsys(SYS_gettid, 0, 0));
    uint64_t pf = ti >= 0 ? thr[ti].prog_fs : 0;
    if (pf) rawsys(SYS_arch_prctl, 0x1002, (long)pf);
    if (guest_sig[sig] > (void *)1) ((void (*)(int))guest_sig[sig])(sig);
    if (pf) rawsys(SYS_arch_prctl, 0x1002, (long)entry_fs);
}
static void fill_dirent(const char *dir, struct dirent *de, char *name, uint8_t *is_dir, uint64_t *size, uint64_t *mtime, uint8_t *attr) {
    char p[1024]; snprintf(p, sizeof p, "%s/%s", dir, de->d_name); struct stat st;
    snprintf(name, 256, "%s", de->d_name); *is_dir = 0; *size = 0; if (mtime) *mtime = 0; if (attr) *attr = 0;
    if (!stat(p, &st)) { *is_dir = S_ISDIR(st.st_mode); *size = (uint64_t)st.st_size; if (mtime) *mtime = (uint64_t)st.st_mtime; if (attr && !(st.st_mode & 0200)) *attr = 1; }
}
static long cos_spawn(const char *path, char **argv, char **envp) {
    char *args[64]; int n = 0; args[n++] = self_exe; args[n++] = (char *)path;
    if (argv) for (int i = 1; argv[i] && n < 62; i++) args[n++] = argv[i];
    args[n] = 0;
    pid_t p = fork();
    if (p < 0) return FAIL;
    if (p == 0) { extern char **environ; execve(self_exe, args, envp ? envp : environ); _exit(127); }
    return (long)p;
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
    case C_FD_CLOSE: if (a <= 0 || a >= MAXFD || fdmap[a] < 0) return FAIL; if (dirmap[a]) { closedir(dirmap[a]); dirmap[a] = 0; } else close(fdmap[a]); fdmap[a] = -1; return 0;
    case C_MMAP: { if (a <= 0) return FAIL; void *p = mmap(0, (size_t)a, cprot(b), MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); return p == MAP_FAILED ? FAIL : (long)p; }
    case C_MUNMAP: return munmap((void *)a, (size_t)b) ? FAIL : 0;
    case C_MPROTECT: if ((c & 2) && (c & 4)) return FAIL; return mprotect((void *)a, (size_t)b, cprot(c)) ? FAIL : 0;
    case C_TIME_MS: case C_TIME_US: { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return n == C_TIME_MS ? t.tv_sec * 1000 + t.tv_nsec / 1000000 : t.tv_sec * 1000000 + t.tv_nsec / 1000; }
    case C_TIME_UNIX: return time(0);
    case C_SET_TLS: { int i = th_slot(syscall(SYS_gettid)); if (i >= 0) thr[i].prog_fs = (uint64_t)a; return 0; }
    case C_GET_TLS: { int i = th_slot(syscall(SYS_gettid)); return i >= 0 ? (long)thr[i].prog_fs : 0; }
    case C_DLOPEN: case C_DLOPEN2: return dl_open(cpath(a));
    case C_DLSYM: return dl_sym(a, cpath(b));
    case C_DL_INFO: return (long)linkmap;
    case C_DLCLOSE: return 0;
    case C_DLCTL: if (a == 4) { size_t l = strlen(dl_error); if (!l) return -1; size_t cap = (size_t)c; if (l + 1 > cap) l = cap - 1; memcpy((void *)b, dl_error, l); ((char *)b)[l] = 0; return (long)l; } if (a == 1) return 0; return FAIL;
    case C_WIN2_CREATE: return win_create((const char *)a, b, (win_info_t *)c);
    case C_WIN2_PRESENT: case C_WIN2_PRESENT_RECTS: { struct win *w = win_get(a); if (!w) return FAIL; win_present(w); return 0; }
    case C_WIN2_POLL: { struct win *w = win_get(a); if (!w) return FAIL; return win_poll(w, (win_event_t *)b); }
    case C_WIN2_WAIT: {
        struct win *w = win_get(a); if (!w) return FAIL;
        for (long ms = 0;; ms += 4) { if (win_poll(w, (win_event_t *)b)) return 1; if (c && ms >= c) return 0; usleep(4000); }
    }
    case C_WIN2_SET_TITLE: { struct win *w = win_get(a); if (!w) return FAIL; win_title(w, (const char *)b); return 0; }
    case C_WIN2_RESIZE: {
        struct win *w = win_get(a); if (!w) return FAIL;
        int32_t nw = (int32_t)(b & 0xffffffff), nh = (int32_t)(b >> 32);
        if (nw < 8 || nh < 8 || nw > 2000 || nh > 2000 || (size_t)nw * nh * 4 > w->cap) return FAIL;
        if (nw > scr_w) nw = scr_w; if (nh > scr_h) nh = scr_h;
        w->w = nw; w->h = nh; volatile uint64_t *hd = whdr(w); hd[1] = (uint64_t)nw; hd[2] = (uint64_t)nh;
        win_info_t *o = (win_info_t *)c; if (o) { o->handle = w->handle; o->pixels = (uint32_t *)(w->base + GLW_PIX); o->width = nw; o->height = nh; o->stride = nw; o->reserved = 0; }
        return 0;
    }
    case C_WIN2_CLOSE: { struct win *w = win_get(a); if (!w) return FAIL; whdr(w)[3] |= 2; munmap(w->base, w->size); unlink(w->path); w->used = 0; return 0; }
    case C_WIN2_SCREEN: ((int32_t *)a)[0] = scr_w; ((int32_t *)a)[1] = scr_h; return 0;
    case C_WIN2_INPUT: { struct win *w = win_get(a); if (!w) return FAIL; unsigned char *o = (unsigned char *)b; memset(o, 0, 44); memcpy(o, w->keys, 32); o[40] = 1; return 0; }
    case C_WIN2_GRAB: case C_WIN2_FULLSCREEN: return FAIL;
    case C_SYSTEM_INFO: {
        sysinfo_c *o = (sysinfo_c *)a; struct sysinfo si; sysinfo(&si); memset(o, 0, sizeof *o);
        struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); o->uptime_ticks = (uint64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
        o->ram_total = (uint64_t)si.totalram * si.mem_unit; o->pages_total = o->ram_total / 4096; o->pages_free = (uint64_t)si.freeram * si.mem_unit / 4096;
        o->kheap_used = (o->ram_total - (uint64_t)si.freeram * si.mem_unit) ; o->kheap_free = (uint64_t)si.freeram * si.mem_unit;
        struct statvfs sv; if (!statvfs("/", &sv)) { o->stor_total = (uint64_t)sv.f_blocks * sv.f_frsize; o->stor_free = (uint64_t)sv.f_bavail * sv.f_frsize; o->stor_used = o->stor_total - o->stor_free; }
        long nc = sysconf(_SC_NPROCESSORS_ONLN); o->cpus_online = o->cpus_possible = (uint32_t)(nc < 1 ? 1 : nc);
        snprintf(o->os_name, sizeof o->os_name, "C-OS programs on SprintOS (sp-cosrun)"); snprintf(o->os_version, sizeof o->os_version, "sp-cosrun"); snprintf(o->cpu_vendor, sizeof o->cpu_vendor, "x86-64");
        return 0;
    }
    case C_PROCLIST: { procinfo_c *o = (procinfo_c *)a; if (b < 1) return 0; memset(o, 0, sizeof *o); o->pid = (uint64_t)getpid(); o->parent_pid = (uint64_t)getppid(); o->state = 3; o->is_user = 1; o->threads = 1; o->caps = 0xFFFF; snprintf(o->name, sizeof o->name, "sp-cosrun"); return 1; }
    case C_SETTINGS_GET: {
        settings_c *o = (settings_c *)a; struct sysinfo si; sysinfo(&si); memset(o, 0, sizeof *o);
        o->mem_total = (uint64_t)si.totalram * si.mem_unit; o->mem_free = (uint64_t)si.freeram * si.mem_unit; o->mem_used = o->mem_total - o->mem_free;
        struct statvfs sv; if (!statvfs("/", &sv)) { o->storage_total = (uint64_t)sv.f_blocks * sv.f_frsize; o->storage_free = (uint64_t)sv.f_bavail * sv.f_frsize; o->storage_used = o->storage_total - o->storage_free; }
        snprintf(o->cpu_vendor, sizeof o->cpu_vendor, "x86-64"); snprintf(o->os_version, sizeof o->os_version, "sp-cosrun"); snprintf(o->build_info, sizeof o->build_info, "C-OS programs on SprintOS");
        o->screen_w = scr_w; o->screen_h = scr_h; o->theme_idx = 1; o->font_scale = 1; o->wallpaper_count = 1; o->icon_size = 48; o->font_pixel_width = 8; o->mouse_sensitivity = 2; o->mouse_drag_threshold = 4; o->notifications_enabled = 1; o->efm_confirm_delete = 1;
        return 0;
    }
    case C_SPAWN: return cos_spawn(cpath(a), 0, 0);
    case C_SPAWN2: { static char pb[4096]; snprintf(pb, sizeof pb, "%s", cpath(a)); return cos_spawn(pb, (char **)b, (char **)c); }
    case C_WAITPID: { int st = 0; pid_t r = waitpid((pid_t)a, &st, c ? 0 : WNOHANG); if (r < 0) return FAIL; if (r > 0 && b) *(int *)b = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st); return r; }
    case C_KILL: if (b == 0) return kill((pid_t)a, 0) ? FAIL : 0; return kill((pid_t)a, (int)b) ? FAIL : 0;
    case C_SIGACTION: {
        if (a <= 0 || a >= 65) return FAIL;
        struct sigaction sa; memset(&sa, 0, sizeof sa);
        guest_sig[a] = (void *)b;
        if (b == 0) sa.sa_handler = SIG_DFL; else if (b == 1) sa.sa_handler = SIG_IGN; else { sa.sa_sigaction = sig_tramp; sa.sa_flags = SA_SIGINFO | SA_RESTART; }
        return sigaction((int)a, &sa, 0) ? FAIL : 0;
    }
    case C_FD_OPENDIR: {
        DIR *d = opendir(cpath(a)); if (!d) return FAIL;
        for (int i = 1; i < MAXFD; i++) if (fdmap[i] < 0) { fdmap[i] = dirfd(d); dirmap[i] = d; strncpy(dirnames[i], cpath(a), 1023); return i; }
        closedir(d); return FAIL;
    }
    case C_FD_READDIR: {
        if (a <= 0 || a >= MAXFD || !dirmap[a]) return FAIL;
        struct dirent *de; do de = readdir(dirmap[a]); while (de && (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")));
        if (!de) return 0;
        uint8_t *o = (uint8_t *)b; uint8_t isd; uint64_t sz; fill_dirent(dirnames[a], de, (char *)o, &isd, &sz, 0, 0); o[256] = isd; *(uint64_t *)(o + 264) = sz; return 1;
    }
    case C_STAT_EX: { struct stat st; if (stat(cpath(a), &st)) return FAIL; uint8_t *o = (uint8_t *)b; memset(o, 0, 24); *(uint64_t *)o = (uint64_t)st.st_size; *(uint64_t *)(o + 8) = (uint64_t)st.st_mtime; o[16] = S_ISDIR(st.st_mode); o[17] = !(st.st_mode & 0200); return 0; }
    case C_LISTDIR_EX: {
        DIR *d = opendir(cpath(a)); if (!d) return FAIL; char dir[1024]; snprintf(dir, sizeof dir, "%s", cpath(a));
        long n = 0; struct dirent *de;
        while (n < c && (de = readdir(d))) {
            if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
            uint8_t *o = (uint8_t *)b + n * 288; memset(o, 0, 288); uint8_t isd, attr; uint64_t sz, mt;
            fill_dirent(dir, de, (char *)o, &isd, &sz, &mt, &attr); *(uint64_t *)(o + 256) = sz; *(uint64_t *)(o + 264) = mt; o[272] = isd; o[273] = attr; n++;
        }
        closedir(d); return n;
    }
    case C_FS_SPACE: { struct statvfs sv; if (statvfs("/", &sv)) return FAIL; ((uint64_t *)a)[0] = (uint64_t)sv.f_blocks * sv.f_frsize; ((uint64_t *)a)[1] = (uint64_t)sv.f_bavail * sv.f_frsize; return 0; }
    case C_CLIP_SET: { free(clip_buf); clip_buf = 0; clip_len = 0; if (b > 0 || a) { if ((size_t)b > (256u << 10)) return FAIL; clip_buf = malloc((size_t)b + 1); if (!clip_buf) return FAIL; memcpy(clip_buf, (void *)a, (size_t)b); clip_len = (size_t)b; } return 0; }
    case C_CLIP_GET: { if (!a) return (long)clip_len; size_t n = clip_len < (size_t)b ? clip_len : (size_t)b; if (n) memcpy((void *)a, clip_buf, n); return (long)n; }
    case C_RTC_NOW: { time_t t = time(0); struct tm tm; localtime_r(&t, &tm); uint32_t *o = (uint32_t *)a; o[0] = (uint32_t)tm.tm_year + 1900; o[1] = (uint32_t)tm.tm_mon + 1; o[2] = (uint32_t)tm.tm_mday; o[3] = (uint32_t)tm.tm_hour; o[4] = (uint32_t)tm.tm_min; o[5] = (uint32_t)tm.tm_sec; return 0; }
    case C_CPU_STATS: { long nc = sysconf(_SC_NPROCESSORS_ONLN); if (nc < 1) nc = 1; for (long i = 0; i < nc && i < b; i++) ((uint8_t *)a)[i] = 0; return nc; }
    case C_GETCPU: return sched_getcpu() < 0 ? 0 : sched_getcpu();
    case C_UI_PREFS: return 0;
    case 170: case 171: case 172: case 173: case 174: case 175: case 176: return -1;   /* audio: no sound device behind sp-cosrun yet (a program carries on without sound) */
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

static NOSSP void on_ill(int sig, siginfo_t *si, void *uc_) {
    ucontext_t *uc = uc_; greg_t *g = uc->uc_mcontext.gregs;
    uint8_t *ip = (uint8_t *)g[REG_RIP];
    if (ip[0] != 0x0f || ip[1] != 0x0b) { fprintf(stderr, "[cosrun] SIGILL at %p\n", (void *)ip); _exit(132); }
    long n = g[REG_RAX];
    sys_count++;
    long me = rawsys(SYS_gettid, 0, 0); int ti = th_slot(me);
    uint64_t pf = ti >= 0 ? thr[ti].prog_fs : 0;
    if (ti >= 0) rawsys(SYS_arch_prctl, 0x1002, (long)thr[ti].own_fs);   /* the program's FS points at its own TLS: use the runner's while emulating */
    long r = cos_syscall(n, g[REG_RDI], g[REG_RSI], g[REG_RDX]);
    if (trace) fprintf(stderr, "[cosrun] syscall %ld(%#lx,%#lx,%#lx) = %ld\n", n, (long)g[REG_RDI], (long)g[REG_RSI], (long)g[REG_RDX], r);
    g[REG_RAX] = r; g[REG_RIP] += 2;
    ti = th_slot(me); if (ti >= 0) { pf = thr[ti].prog_fs; if (pf) rawsys(SYS_arch_prctl, 0x1002, (long)pf); }   /* ARCH_SET_FS back to the program's TLS */
    (void)sig; (void)si;
}

int main(int argc, char **argv, char **envp) {
    if (argc < 2) { fprintf(stderr, "usage: sp-cosrun PROGRAM.c-os [ARGS...]\n"); return 2; }
    trace = getenv("COS_TRACE") != NULL;
    for (int i = 0; i < MAXFD; i++) fdmap[i] = -1;
    /* COS_STDOUT=FILE: the program's output is appended to FILE (C-OS Studio reads the compiler's and the program's output that way) */
    { const char *sc = getenv("COS_SCREEN"); int sw = 0, sh = 0; if (sc && sscanf(sc, "%dx%d", &sw, &sh) == 2 && sw >= 320 && sh >= 240) { scr_w = sw; scr_h = sh; } }
    { const char *so = getenv("COS_STDOUT"); if (so && so[0]) { int lf = open(so, O_WRONLY | O_CREAT | O_APPEND, 0666); if (lf >= 0) { dup2(lf, 1); dup2(lf, 2); if (lf > 2) close(lf); } } }
    { ssize_t l = readlink("/proc/self/exe", self_exe, sizeof self_exe - 1); if (l > 0) self_exe[l] = 0; else snprintf(self_exe, sizeof self_exe, "%s", argv[0]); }
    { int i = th_new(syscall(SYS_gettid)); thr[i].own_fs = self_fs(); thr[i].th = pthread_self(); }
    heap_lo = mmap(0, heap_max, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); heap_end = heap_lo;
    struct obj *exe = load_object(argv[1], "", ".");
    if (!exe) fail(argv[1], dl_error);
    assign_tls(0);
    for (int i = 0; i < nobj; i++) if (relocate_object(&objs[i])) fail(argv[1], dl_error);
    build_main_tls();
    fill_linkmap();
    uint64_t entry = exe->entry, phdr = exe->phdr; int phnum = exe->phnum;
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
    uint64_t aux[][2] = {{AT_PHDR, phdr}, {AT_PHENT, sizeof(Elf64_Phdr)}, {AT_PHNUM, (uint64_t)phnum}, {AT_PAGESZ, 4096}, {AT_BASE, 0}, {AT_ENTRY, entry}, {0x434F5300u, (uint64_t)linkmap}, {0x434F5301u, main_tp}, {AT_NULL, 0}};
    for (unsigned i = 0; i < sizeof aux / sizeof *aux; i++) { *p++ = aux[i][0]; *p++ = aux[i][1]; }
    (void)strs;
    if (main_tp) { int ti = th_slot(syscall(SYS_gettid)); thr[ti].prog_fs = main_tp; rawsys(SYS_arch_prctl, 0x1002, (long)main_tp); }   /* the kernel sets the main thread's FS before the entry */
    __asm__ volatile("mov %0, %%rsp\n xor %%ebp, %%ebp\n xor %%edx, %%edx\n jmp *%%rax" : : "r"(sp), "a"(entry) : "memory");
    __builtin_unreachable();
}
