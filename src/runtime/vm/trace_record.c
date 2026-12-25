/* Optional TraceJIT execution-path recorder. Allocations stay out of the VM hot path. */
#include "../vm_int.h"
#include "internal.h"
#include <stdlib.h>
#include <string.h>

static _Thread_local VMTraceCapture trace_pool[VM_TRACE_NEST_MAX];
static _Thread_local unsigned trace_depth;

VMTraceCapture *vm_trace_capture_begin(int print_records) {
    if (trace_depth >= VM_TRACE_NEST_MAX) return NULL;
    VMTraceCapture *t = &trace_pool[trace_depth++];
    /* only the scalar state: the step and seen arrays (several KB) are valid up to count/nseen and need no clearing.
     * run_loop is entered for every callback and nested call, so a full memset here was a per-call cost. */
    t->root = NULL;
    t->header = t->stack_depth = 0;
    t->count = t->nseen = 0;
    t->active = t->overflow = 0;
    t->is_side = t->parent_slot = 0;
    t->print_records = print_records != 0;
    return t;
}

void vm_trace_capture_end(VMTraceCapture *t) {
    if (t && trace_depth && t == &trace_pool[trace_depth - 1]) trace_depth--;
}

unsigned vm_trace_capture_mark(void) { return trace_depth; }

void vm_trace_capture_restore(unsigned mark) {
    if (mark <= VM_TRACE_NEST_MAX) trace_depth = mark;
}

int vm_trace_capture_edge(VMTraceCapture *t, const Proto *p, const uint8_t *code,
                          const uint8_t *hdr, const SpValue *base, const SpValue *sp) {
    size_t depth;
    if (!t || !p || !base || !sp || sp < base + p->nlocals) return 0;
    depth = (size_t)(sp - (base + p->nlocals));
    if (depth > UINT16_MAX) return 0;
    uint32_t h = (uint32_t)(hdr - code);
    if (!t->active) {
        if (proto_trace_blocked(p, h)) return 0;
        for (unsigned i = 0; i < t->nseen; i++)
            if (t->seen[i].proto == p && t->seen[i].header == h) {
                if (p->trace_again != h + 1U) return 0;
                t->seen[i] = t->seen[--t->nseen];
                break;
            }
        if (p->trace_again == h + 1U) ((Proto *)(uintptr_t)p)->trace_again = 0U;
        if (t->nseen >= sizeof t->seen / sizeof t->seen[0]) return 0;
        t->root = p;
        t->header = h;
        t->stack_depth = (uint32_t)depth;
        t->restarts = 0U;
        t->count = 0;
        t->overflow = 0;
        t->is_side = 0U;
        t->parent_slot = 0U;
        t->foreign = 0U;
        t->active = 1;
        return 0;
    }
    if (t->root != p || t->header != h) {
        if (++t->foreign > 512U) {   /* the loop does not come round again (its function runs compiled now): give the recording up, as at the step limit */
            t->active = 0;
            t->overflow = 1;
            if (!t->is_side) proto_trace_reject((Proto *)(uintptr_t)t->root, t->header);
        }
        return 0;
    }
    if (t->stack_depth != (uint32_t)depth) {
        t->active = 0;
        t->overflow = 1;
        return 0;
    }

    /* The iteration left the loop (break, `continue outer`, the loop's own end) and an outer loop came back to it: not a path of this loop.
     * What ran since the loop was entered again is a whole iteration when its first instruction was recorded; otherwise (that instruction was
     * fused with one before the loop) the recording begins again here instead of giving the loop up. */
    if (!t->overflow) {
        unsigned out = 0U, in = 0U;   /* 1 + the last step outside the loop; the first step at the header after it */
        for (unsigned i = 0; i < t->count; i++) if (t->steps[i].proto == p && t->steps[i].pc < h) out = i + 1U;
        if (out != 0U) {
            for (in = out; in < t->count && (t->steps[in].proto != p || t->steps[in].pc != h); in++) {}
            if (in < t->count) {
                t->count -= in;
                memmove(t->steps, t->steps + in, t->count * sizeof t->steps[0]);
            } else if (t->restarts < 16U) {
                t->restarts++;
                t->count = 0;
                return 0;
            }
        }
    }
    t->seen[t->nseen++] = (VMTraceSeen){p, h};
    const char *name = p->name ? p->name : "?";
    if (t->print_records) {
        (void)fprintf(stderr, "trace-record: %s@%u steps=%u%s path=", name, h, t->count,
                      t->overflow ? "+ (truncated)" : "");
        unsigned n = t->count < VM_TRACE_PRINT_MAX ? t->count : VM_TRACE_PRINT_MAX;
        for (unsigned i = 0; i < n; i++) {
            const TraceStep *st = &t->steps[i];
            (void)fprintf(stderr, "%s%s@%u:%02x", i ? " " : "",
                          st->proto->name ? st->proto->name : "?", st->pc, st->op);
        }
        if (t->count > n) (void)fprintf(stderr, " ...(+%u)", t->count - n);
        (void)fputc('\n', stderr);
    }
    t->active = 0;
    return 1;
}


void vm_trace_capture_start_side(VMTraceCapture *t, const Proto *p,
                                 const uint8_t *code, const uint8_t *hdr,
                                 const SpValue *base, const SpValue *sp,
                                 uint8_t parent_slot) {
    if (t == NULL || p == NULL || code == NULL || hdr == NULL ||
        base == NULL || sp == NULL || sp < base + p->nlocals ||
        hdr < code || (size_t)(hdr - code) >= p->code_len ||
        t->nseen >= VM_TRACE_SEEN_MAX) return;
    size_t depth = (size_t)(sp - (base + p->nlocals));
    if (depth > UINT16_MAX) return;
    t->root = p;
    t->header = (uint32_t)(hdr - code);
    t->stack_depth = (uint32_t)depth;
    t->restarts = 0U;
    t->count = 0U;
    t->overflow = 0;
    t->foreign = 0U;
    t->active = 1;
    t->is_side = 1U;
    t->parent_slot = parent_slot;
}

void vm_trace_capture_clear_side(VMTraceCapture *t) {
    if (t == NULL) return;
    t->is_side = 0U;
    t->parent_slot = 0U;
}

void proto_trace_reject(Proto *p, uint32_t header) {
    const uint32_t need = (header >> 3) + 1U;
    if (need > p->trace_settled_bytes) {
        uint32_t cap = (p->code_len >> 3) + 1U;
        if (cap < need) cap = need;
        uint8_t *nb = realloc(p->trace_settled, cap);
        if (!nb) return; /* out of memory: the loop is simply recorded again later */
        memset(nb + p->trace_settled_bytes, 0, cap - p->trace_settled_bytes);
        p->trace_settled = nb;
        p->trace_settled_bytes = cap;
    }
    p->trace_settled[header >> 3] = (uint8_t)(p->trace_settled[header >> 3] | (1U << (header & 7U)));
}

void proto_jit_off_set(Proto *p, uint32_t header) {
    const uint32_t need = (header >> 3) + 1U;
    if (need > p->jit_off_bytes) {
        uint32_t cap = (p->code_len >> 3) + 1U;
        if (cap < need) cap = need;
        uint8_t *nb = realloc(p->jit_off, cap);
        if (!nb) return;
        memset(nb + p->jit_off_bytes, 0, cap - p->jit_off_bytes);
        p->jit_off = nb;
        p->jit_off_bytes = cap;
    }
    p->jit_off[header >> 3] = (uint8_t)(p->jit_off[header >> 3] | (1U << (header & 7U)));
}
