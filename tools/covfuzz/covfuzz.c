/* Coverage-guided fuzzing of Sprint code (the TLS parsers written in Sprint), with libFuzzer.
 *
 * The VM is built with -DSP_COVSTEP, which counts every executed instruction edge in sp_cov_map; that map is registered with libFuzzer as an
 * 8-bit counter region, so libFuzzer keeps the inputs that reach new Sprint code. One VM runs a target script once (it imports the modules and
 * registers a callback with fuzz.register); every input is then passed to that callback as an array of ints.
 *
 *   sh tools/covfuzz/run.sh [SECONDS]      env: TARGET=x509 JOBS=4
 *
 * A target script defines the callback; it returns nil when the input was handled (accepted or rejected cleanly) and a string naming the
 * problem otherwise. A VM error that is not a Sprint exception (budget exhausted: a hang, out of memory) aborts, and so does a string. */
#include "sprint.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

uint8_t sp_cov_map[65536];
uint32_t sp_cov_prev;
extern void __sanitizer_cov_8bit_counters_init(uint8_t *start, uint8_t *stop);

static SpVM *vm;
static SpRef *cb;
static const char *target;

static SpStatus h_register(SpVM *v, int argc, const SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    if (cb) sp_unref(v, cb);
    return sp_ref(v, argv[0], &cb);
}
static const SpNativeDesc fuzz_fns[] = {{"register", 1, 1, 0, 0, h_register}};

static char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)len + 1);
    if (!b || fread(b, 1, (size_t)len, f) != (size_t)len) { fclose(f); free(b); return NULL; }
    fclose(f);
    b[len] = 0;
    *n = (size_t)len;
    return b;
}

static SpStatus loader(void *ud, const char *name, const char **src, size_t *len, const char **disp) {
    (void)ud;
    static char path[512];
    if (strcmp(name, "main") == 0) snprintf(path, sizeof path, "tools/covfuzz/targets/%s.sp", target);
    else snprintf(path, sizeof path, "sprintssl/sp/%s.sp", name);
    char *b = slurp(path, len);      /* kept for the life of the process: the VM may refer to the source text */
    if (!b) return SP_E_IMPORT;
    *src = b;
    *disp = strdup(path);
    return SP_OK;
}

static size_t sink(void *ud, int stream, const char *d, size_t n) { (void)ud; if (getenv("COV_VERBOSE")) fwrite(d, 1, n, stream == 2 ? stderr : stdout); return n; }

int LLVMFuzzerInitialize(int *argc, char ***argv) {
    (void)argc; (void)argv;
    target = getenv("TARGET");
    if (!target) target = "x509";
    setenv("SPRINT_JIT", "0", 1);
    __sanitizer_cov_8bit_counters_init(sp_cov_map, sp_cov_map + sizeof sp_cov_map);
    SpConfig cfg;
    sp_config_init(&cfg);
    static const char *const roots[] = {"sprintssl"};
    cfg.capabilities = SP_CAP_STDIO_WRITE | SP_CAP_FS_READ;     /* targets read their keys and seeds from sprintssl/tests/data */
    cfg.read_roots = roots; cfg.read_root_count = 1;
    cfg.deterministic = 1;
    cfg.limits.max_heap_bytes = 256u << 20;
    cfg.limits.max_instructions = getenv("COV_BUDGET") ? strtoull(getenv("COV_BUDGET"), 0, 10) : 20u * 1000 * 1000;     /* per sp_run / sp_call: a longer run is a hang */
    cfg.write = sink;
    cfg.loader = loader;
    if (sp_vm_new(&cfg, &vm) != SP_OK) { fprintf(stderr, "vm\n"); exit(2); }
    if (sp_register_module(vm, "fuzz", fuzz_fns, 1) != SP_OK) exit(2);
    SpProgram *prog;
    if (sp_compile(vm, "main", &prog) != SP_OK) {
        const SpDiagnostic *d = sp_diagnostic(vm, 0);
        fprintf(stderr, "compile: %s:%u: %s\n", d ? d->file : "?", d ? d->line : 0, d ? d->message : "?");
        exit(2);
    }
    if (sp_run(vm, prog, 0, NULL) != SP_OK || !cb) { fprintf(stderr, "target script failed or registered no callback\n"); exit(2); }
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > 1 << 16) return 0;
    SpValue arr, ret;
    if (sp_new_array(vm, size, &arr) != SP_OK) abort();
    SpRef *keep;
    if (sp_ref(vm, arr, &keep) != SP_OK) abort();
    for (size_t i = 0; i < size; i++) (void)sp_array_push(vm, arr, sp_int(data[i]));
    SpStatus st = sp_call(vm, sp_ref_get(cb), 1, &arr, &ret);
    sp_unref(vm, keep);
    if (st != SP_OK) {
        fprintf(stderr, "covfuzz: the callback failed with status %d (a hang, out-of-memory or an escaped error)\n", (int)st);
        SpValue le = sp_last_error(vm);
        if (le.type == SP_T_STRING) { size_t n; fprintf(stderr, "  %s\n", sp_string_data(le, &n)); }
        else if (le.type != 0) { SpValue m; if (sp_get_member(vm, le, "message", &m) == SP_OK && m.type == SP_T_STRING) { size_t n; fprintf(stderr, "  %s: %s\n", sp_type_name(le), sp_string_data(m, &n)); } else fprintf(stderr, "  %s\n", sp_type_name(le)); }
        else { const SpDiagnostic *d = sp_diagnostic(vm, 0); if (d) fprintf(stderr, "  %s: %s\n", d->kind, d->message); }
        abort();
    }
    if (ret.type == SP_T_STRING) {
        size_t n;
        const char *s = sp_string_data(ret, &n);
        fprintf(stderr, "covfuzz: %s\n", s);
        abort();
    }
    return 0;
}
