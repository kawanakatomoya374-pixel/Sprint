#ifndef SPRINT_RUNTIME_JIT_INTERNAL_H
#define SPRINT_RUNTIME_JIT_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include "../../sp.h"

typedef struct JRegion JRegion;
typedef struct TraceRegion TraceRegion;

struct JitProto {
    uint8_t wait_callee, nwait;
    uint8_t nsplit;   /* tables that got their list for a trace of this function (table_split_early): a few only, the next ones may be small and many */   /* the unit was refused only because a callee is not compiled yet: try again, a few times */
    JRegion **r;
    int n, cap, nok;
    JRegion *unit;
    TraceRegion *traces;
    size_t trace_bytes;
    uint32_t tf_hdr, tf_gen;  /* the last root found by jit_trace_site (valid while tf_gen == trace_gen + 1) */
    void *tf_root;
    uint32_t trace_gen;      /* bumped whenever a trace is added, removed or demoted: caches keyed on it (the exit link of a trace) are then recomputed */
    unsigned trace_count;
    uint64_t trace_clock;
    struct TraceIndexSlot *trace_index;
    TraceRegion *trace_slots[64];
    uint8_t *rfb;            /* type feedback: rfb[pc] = type (T_INT / T_FLOAT / T_BOOL) of the value a call left on the stack when compiled code left at pc */
    uint8_t *sfb;            /* the same for the topmost operands wherever compiled code left (jit.c: feedback_note) */
    uint8_t *cfb;            /* cfb[pc] = how often compiled code left at the CALL / INVOKE at pc (jit.c: call_feedback) */
    uint8_t *efb;            /* per parameter: how often the function's compiled code refused it on entry; ety / ecls = the type and the class it wanted */
    uint8_t *ety;
    const SClass **ecls;
    uint32_t again[8];       /* loops whose traces were given up after their first turns and may be recorded once more */
    uint32_t nagain;
    uint32_t *live_idx;      /* which locals may be read from where on (trace_dead_slots), kept for the next trace of the function */
    uint64_t *live_bits;
    uint8_t live_bad;
    struct { uint32_t hdr, gen; uint8_t has, known; } tk[4];   /* the last answers of jit_trace_has and jit_trace_known (valid while gen == trace_gen + 1) */
    int last_r;              /* the region jit_site found last: r[last_r], if there are that many */
    uint32_t heads[4];             /* loops whose traces need their head marked (jit_trace.c g_head_mode), their pcs + 1 */
    struct { uint32_t h, n; } filling[4];   /* loops that were adding names to a table when they were recorded: how often they were looked at again */
};

/* one per traced inner loop a region JIT code entered through htrace: once the trace has been run through the full path and left
 * at its own loop exit, the next entries skip the checks (valid while gen == jp->trace_gen + 1; 0 = not armed) */
typedef struct BridgeCell {
    struct JitProto *jp;
    TraceRegion *tr;
    uint32_t gen;            /* offset 16: the htrace stencil tests it */
    uint32_t pending;        /* offset 20: what the stencil's direct call returned (the full path must finish it), or UINT32_MAX */
    int (*fast)(VM *, SpValue *, struct BridgeCell *, uint8_t *);   /* offset 24: jit_trace_bridge */
    uint32_t hdr_pc, depth, sp_off, exit_pc;
} BridgeCell;
#if SP_JIT
_Static_assert(offsetof(BridgeCell, gen) == 16 && offsetof(BridgeCell, pending) == 20 && offsetof(BridgeCell, fast) == 24, "BridgeCell layout (stencils.S)");
#endif
int jit_trace_bridge(VM *vm, SpValue *base, BridgeCell *c, uint8_t *side_parent_slot_out);
void jit_trace_bridge_arm(VM *vm, Proto *p, uint32_t hdr_pc, uint32_t depth, uint32_t exit_pc, BridgeCell *c);

typedef struct {
    const uint8_t *pool;
    size_t count;
    uint32_t used;
    int32_t owner[32];
} JitRegBank;

extern const uint8_t JIT_TRACE_GPR_POOL[11];
void jit_ra_init(JitRegBank *bank, const uint8_t *pool, size_t count);
void jit_ra_reset(JitRegBank *bank);
uint32_t jit_ra_mask(const JitRegBank *bank);
int jit_ra_alloc(JitRegBank *bank, int32_t owner);
int jit_ra_reassign(JitRegBank *bank, int reg, int32_t owner);
int jit_ra_take(JitRegBank *bank, int reg, int32_t owner);
int32_t jit_ra_owner(const JitRegBank *bank, int reg);
void jit_ra_release(JitRegBank *bank, int reg);

struct JitProto *jit_proto(Proto *p);
int jit_magic_of(int64_t d, uint64_t *m); /* reciprocal of a constant divisor, shared by the region JIT and the TraceJIT */
void *jit_code_publish(const void *bytes, size_t length, size_t *mapped_size);
void jit_code_unmap(void *mem, size_t mapped_size);
void jit_trace_free_all(struct JitProto *jp);

#endif
