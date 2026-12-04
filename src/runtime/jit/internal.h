#ifndef SPRINT_RUNTIME_JIT_INTERNAL_H
#define SPRINT_RUNTIME_JIT_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include "../../sp.h"

typedef struct JRegion JRegion;
typedef struct TraceRegion TraceRegion;

struct JitProto {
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
};

/* one per traced inner loop a region JIT code entered through htrace: once the trace has been run through the full path and left
 * at its own loop exit, the next entries skip the checks (valid while gen == jp->trace_gen + 1; 0 = not armed) */
typedef struct BridgeCell {
    struct JitProto *jp;
    TraceRegion *tr;
    uint32_t gen, hdr_pc, depth, sp_off, exit_pc;
} BridgeCell;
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
