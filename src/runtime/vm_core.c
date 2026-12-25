/* VM creation and error construction (the interpreter loop is in vm.c). */
#include "vm_int.h"
#include "value_int.h"

/* ---------------------------------------------------------------- */
/* creation                                                          */
/* ---------------------------------------------------------------- */
VM *vm_new(const Limits *lim, int caps) {
    VM *vm = calloc(1, sizeof *vm);
    if (!vm) return NULL;
    vm->lim = *lim;
    value_vm_init(vm);
    jit_configure(vm);
    {
        const char *gs = getenv("SPRINT_GC_STRESS");
        const char *ml = getenv("SPRINT_GC_MARK_LIMIT");
        vm->gc_stress = gs && gs[0] == '1';
        if (ml != NULL && ml[0] >= '1' && ml[0] <= '9') {
            char *end = NULL;
            unsigned long long parsed = strtoull(ml, &end, 10);
            if (end != ml && *end == '\0' && (unsigned long long)(size_t)parsed == parsed)
                vm->gc_mark_limit = (size_t)parsed;
        }
    }
    vm->caps = caps;
    vm->gc_next = vm->gc_stress ? 1U : ((size_t)1 << 20);
    vm->gc_black = GC_BLACK_A;
    vm->gc_window_pct = 75;
    vm->jit_wb = sp_jit_wb_addr();
    vm->gc_gen = 1;
    vm->gc_nursery = (size_t)4U << 20U;
    vm->gc_major_next = (size_t)4U << 20U;
    {
        const char *eg = getenv("SPRINT_GC_GEN"), *ev = getenv("SPRINT_GC_VERIFY"), *en = getenv("SPRINT_GC_NURSERY_KB");
        if (eg && eg[0] == '0') vm->gc_gen = 0;
        if (ev && ev[0] && ev[0] != '0') vm->gc_verify = 1;
        const char *ew = getenv("SPRINT_GC_WINDOW_PCT");
        if (ew && ew[0] && atoi(ew) > 0) vm->gc_window_pct = atoi(ew);
        const char *et = getenv("SPRINT_GC_TRACE");
        if (et && et[0] >= '1' && et[0] <= '9') vm->gc_trace = et[0] - '0';
        if (en && en[0]) { long kb = atol(en); if (kb >= 64) vm->gc_nursery = (size_t)kb << 10U; }
    }
    vm->gray = NULL;
    vm->capgray = 0U;
    vm->h_append = str_hash_calc("append", 6);
    vm->h_pop = str_hash_calc("pop", 3);
    vm->stack = malloc(sizeof(SpValue) * (size_t)vm->lim.max_operand_stack);
    vm->frames = malloc(sizeof(Frame) * (size_t)vm->lim.max_call_depth);
    vm->handlers = malloc(sizeof(Handler) * ((size_t)vm->lim.max_handlers + (size_t)vm->lim.max_defer_records));   /* a `defer` in a function has one, too */
    vm->drecs = malloc(sizeof(DeferRec) * (size_t)vm->lim.max_defer_records);
    vm->dvals = malloc(sizeof(SpValue) * (size_t)vm->lim.max_defer_values);
    vm->outcap = vm->lim.stdout_buffer_bytes < 256 ? 256 : vm->lim.stdout_buffer_bytes;
    vm->outbuf = malloc(vm->outcap);
    if (!vm->stack || !vm->frames || !vm->handlers || !vm->drecs || !vm->dvals || !vm->outbuf) {
        exec_save(vm, &vm->main_exec);
        vm_free(vm);
        return NULL;
    }
    vm->stack_end = vm->stack + vm->lim.max_operand_stack;
    vm->sp = vm->stack;
    vm->max_frames = (int)vm->lim.max_call_depth;
    vm->hcap = (int)(vm->lim.max_handlers + vm->lim.max_defer_records);
    vm->drcap = (int)vm->lim.max_defer_records;
    vm->dvcap = (int)vm->lim.max_defer_values;
    exec_save(vm, &vm->main_exec);
    vm->pend_obj = v_nil();
    vm->sw_val = v_nil();
    vm->uncaught = v_nil();
    vm->fatal_armed = 0;
    vm->max_reentry = 32;
    for (int i = 0; i <= T_UNINIT; i++) {
        SpValue tmp = v_obj(i, NULL);
        const char *nm = type_name(tmp);
        vm->type_names[i] = vm_new_string(vm, nm, strlen(nm));
    }
    {
        static const char *const co_names[4] = {"suspended", "running", "normal", "dead"};
        for (int i = 0; i < 4; i++) vm->co_status_names[i] = vm_new_string(vm, co_names[i], strlen(co_names[i]));
    }
    lib_init(vm);
    return vm;
}

/* ---------------------------------------------------------------- */
/* errors                                                            */
/* ---------------------------------------------------------------- */
int vm_set_error(VM *vm, int code, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(vm->pend_msg, sizeof vm->pend_msg, fmt, ap);
    va_end(ap);
    vm->pend_code = code;
    vm->pend_obj = v_nil();
    return 1;
}

void vm_fatal(VM *vm, int status, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(vm->fatal_msg, sizeof vm->fatal_msg, fmt, ap);
    va_end(ap);
    vm->fatal_status = status;
    if (vm->fatal_armed) longjmp(vm->fatal_jb, 1);
    (void)fprintf(stderr, "fatal: %s\n", vm->fatal_msg);
    exit(status == RS_MEMORY ? 14 : status);
}

static void line_for(const Proto *p, const uint8_t *ipc, int *line, int *col) {
    uint32_t off = (uint32_t)(ipc - p->code);
    *line = 0;
    *col = 0;
    for (int i = 0; i < p->nlines; i++) {
        if (p->lines[i].pc > off) break;
        *line = p->lines[i].line;
        *col = p->lines[i].col;
    }
}

static const char *proto_file(const VM *vm, const Proto *p) {
    return vm->prog->mods[p->mod].file;
}

int vm_where(const VM *vm, int level, const char **file, int *line) {
    if (level < 1 || level > vm->nframes || !vm->prog) return 0;
    const Frame *f = &vm->frames[vm->nframes - level];
    int col;
    if (!f->fn->proto) return 0;
    line_for(f->fn->proto, level == 1 ? f->pc : f->pc - 1, line, &col);
    *file = proto_file(vm, f->fn->proto);
    return 1;
}

static const char *fn_name(const SFunc *f) {
    if (f->nat) return f->nat->name;
    if (f->proto->is_module) return "<module>";
    return f->proto->name ? f->proto->name : "<anonymous>";
}

/* one line of a call trace: position ip of f */
static void trace_line(const VM *vm, Out *o, const SFunc *f, const uint8_t *ip) {
    char buf[640];
    int line, col;
    line_for(f->proto, ip, &line, &col);
    int k = snprintf(buf, sizeof buf, "  %s:%d:%d in %s\n", proto_file(vm, f->proto), line, col, fn_name(f));
    if (k < 0) k = 0;
    if ((size_t)k >= sizeof buf) k = (int)sizeof buf - 1;
    out_put(o, buf, (size_t)k);
}
static void trace_left_out(Out *o, int n) {
    char buf[64];
    out_put(o, buf, (size_t)snprintf(buf, sizeof buf, "  ... %d frames omitted ...\n", n));
}
static void trace_fmt(VM *vm, Out *o) {
    int n = vm->nframes;
    int maxf = (int)vm->lim.max_trace_frames;
    int head = n > maxf ? maxf / 2 : n;
    int tail = n > maxf ? maxf - head : 0;
    for (int i = 0; i < n; i++) {
        if (n > maxf && i >= head && i < n - tail) {
            if (i == head) trace_left_out(o, n - head - tail);
            continue;
        }
        const Frame *f = &vm->frames[i];
        trace_line(vm, o, f->fn, i == n - 1 ? f->pc : f->pc - 1);
    }
}
/* the frames as they are now, to write the trace from later: two values each */
static SArray *trace_keep(VM *vm) {
    const int n = vm->nframes, maxf = (int)vm->lim.max_trace_frames;
    const int head = n > maxf ? maxf / 2 : n, tail = n > maxf ? maxf - head : 0;
    SArray *a = vm_new_array(vm, 2 * (int64_t)(head + tail + (n > maxf)));
    for (int i = 0; i < n; i++) {
        if (n > maxf && i == head) {
            if (array_push(vm, a, v_nil()) || array_push(vm, a, v_int(n - head - tail))) return NULL;
            i = n - tail;
        }
        if (i >= n) break;
        const Frame *f = &vm->frames[i];
        if (array_push(vm, a, v_obj(T_FUNCTION, f->fn)) || array_push(vm, a, v_int((i == n - 1 ? f->pc : f->pc - 1) - f->fn->proto->code))) return NULL;
    }
    return a;
}
static void trace_put(const VM *vm, Out *o, const SArray *a) {
    for (int64_t i = 0; i + 1 < a->len; i += 2) {
        const SpValue f = array_get(a, i), at = array_get(a, i + 1);
        if (f.type == T_FUNCTION) trace_line(vm, o, AS_FUNC(f), AS_FUNC(f)->proto->code + at.as.i);
        else trace_left_out(o, (int)at.as.i);
    }
}
SString *error_trace(VM *vm, SError *e) {
    if (e->trace == NULL) {
        Out m = {0};
        trace_put(vm, &m, e->frames);
        SString *t = vm_alloc_string(vm, m.len);
        Out w = {0};
        w.dst = t->dp;
        w.cap = m.len;
        trace_put(vm, &w, e->frames);
        string_finish(t);
        gc_wb(vm, &e->h, v_obj(T_STRING, t));
        e->trace = t;
        e->frames = NULL;
    }
    return e->trace;
}

SError *vm_make_error(VM *vm, int code, SString *kind, SString *msg) {
    SError *e = vm_new_error_obj(vm);
    e->kind = kind;
    e->message = msg;
    e->code = code;
    e->cause = v_nil();
    e->data = v_nil();
    e->suppressed = v_nil();
    if (vm->nframes > 0 && vm->prog) {
        const Frame *top = &vm->frames[vm->nframes - 1];
        int line = 0, col = 0;
        line_for(top->fn->proto, top->pc, &line, &col);
        e->line = line;
        e->col = col;
        e->file = vm_new_string(vm, proto_file(vm, top->fn->proto), strlen(proto_file(vm, top->fn->proto)));
        if (vm->lazy_trace && vm->lim.max_trace_frames > 0 && (e->frames = trace_keep(vm)) != NULL) return e;
        Out m = {0};
        trace_fmt(vm, &m);
        SString *t = vm_alloc_string(vm, m.len);
        Out w = {0};
        w.dst = t->dp;
        w.cap = m.len;
        trace_fmt(vm, &w);
        string_finish(t);
        e->trace = t;
    } else {
        e->file = vm_new_string(vm, "", 0);
        e->trace = vm_new_string(vm, "", 0);
    }
    return e;
}

SError *vm_new_error(VM *vm, int code, const char *kind, size_t klen, const char *msg, size_t mlen) {
    SString *k = vm_new_string(vm, kind, klen);
    SString *m = vm_new_string(vm, msg, mlen);
    return vm_make_error(vm, code, k, m);
}

const uint8_t *vm_error_ipc(const VM *vm) { return vm->nframes ? vm->frames[vm->nframes - 1].pc : NULL; }
