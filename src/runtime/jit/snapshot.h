#ifndef SPRINT_RUNTIME_JIT_SNAPSHOT_H
#define SPRINT_RUNTIME_JIT_SNAPSHOT_H

#include <stddef.h>
#include <stdint.h>
#include "../../sp.h"
#include "../trace_ir.h"

enum {
    SP_JIT_SNAPSHOT_EXIT = 0,
    SP_JIT_SNAPSHOT_DEOPT = 1,
    SP_JIT_SNAPSHOT_MISS = 2,
    SP_JIT_SNAPSHOT_BUDGET = 3,
    SP_JIT_SNAPSHOT_KIND_COUNT = 4,
    SP_JIT_SNAPSHOT_SLOT_COUNT = 64
};

#define SP_JIT_SNAPSHOT_TAG UINT32_C(0x80000000)
#define SP_JIT_SNAPSHOT_SLOT_SHIFT 2U
#define SP_JIT_SNAPSHOT_SLOT_MASK UINT32_C(0x000000fc)
#define SP_JIT_SNAPSHOT_KIND_MASK UINT32_C(0x00000003)

typedef enum {
    SP_JIT_SNAPSHOT_FROM_IR = 1,
    /* Value is already materialized in its VM frame slot and is preserved in place. */
    SP_JIT_SNAPSHOT_FROM_SLOT = 2
} SpJitSnapshotSource;

typedef struct {
    uint32_t value;
    uint16_t slot;       /* absolute slot from Frame.base: locals, then operand stack */
    uint8_t source;
    uint8_t type;        /* SpTIRType */
    uint8_t runtime_type;/* exact SpType present in the VM slot */
    uint8_t reserved;
} SpJitSnapshotEntry;

typedef struct {
    const SpJitSnapshotEntry *entries;
    uint32_t local_count;
    uint32_t slot_count; /* local_count + stack_depth */
    uint16_t entry_count;
    uint16_t stack_depth;
} SpJitSnapshotMap;

typedef struct {
    const SpJitSnapshotMap *map;
    uint32_t resume_pc;
    uint8_t kind;
} SpJitSnapshot;

typedef struct {
    SpJitSnapshotEntry *entries;
    SpJitSnapshotEntry *entry_entries;
    SpJitSnapshotMap loop_map;
    SpJitSnapshotMap entry_map;
    SpJitSnapshot snapshots[SP_JIT_SNAPSHOT_KIND_COUNT];
    size_t bytes;
} SpJitSnapshotSet;

int sp_jit_snapshot_set_init(SpJitSnapshotSet *set, const SpTraceIR *ir,
                             const int32_t *phi_slot, const SpValue *base,
                             uint32_t local_count, uint32_t stack_depth,
                             uint32_t header_pc, uint32_t exit_pc,
                             uint32_t backedge_pc);
void sp_jit_snapshot_set_destroy(SpJitSnapshotSet *set);
int sp_jit_snapshot_make_token(uint8_t slot, uint8_t kind, uint32_t *token_out);
static inline int sp_jit_snapshot_decode_token(uint32_t token, uint8_t *slot_out, uint8_t *kind_out) {
    uint32_t payload;
    if ((token & SP_JIT_SNAPSHOT_TAG) == 0U || slot_out == NULL || kind_out == NULL) return 0;
    payload = token & ~SP_JIT_SNAPSHOT_TAG;
    if ((payload & ~(SP_JIT_SNAPSHOT_SLOT_MASK | SP_JIT_SNAPSHOT_KIND_MASK)) != 0U) return 0;
    *slot_out = (uint8_t)((payload & SP_JIT_SNAPSHOT_SLOT_MASK) >> SP_JIT_SNAPSHOT_SLOT_SHIFT);
    *kind_out = (uint8_t)(payload & SP_JIT_SNAPSHOT_KIND_MASK);
    return *slot_out < SP_JIT_SNAPSHOT_SLOT_COUNT && *kind_out < SP_JIT_SNAPSHOT_KIND_COUNT;
}
int sp_jit_snapshot_validate(const SpJitSnapshot *snapshot, const Proto *proto);
static inline int sp_jit_snapshot_restore(const SpJitSnapshot *snapshot, const Proto *proto,
                            Frame *frame, SpValue *base,
                            SpValue **sp_out, const uint8_t **pc_out) {
    if (frame == NULL || base == NULL || sp_out == NULL || pc_out == NULL ||
        frame->fn == NULL || frame->fn->proto != proto || frame->base != base ||
        proto == NULL || proto->code == NULL || snapshot == NULL || snapshot->map == NULL ||
        snapshot->resume_pc > proto->code_len) return 0;   /* the shape was validated when the trace was compiled */
#ifndef NDEBUG_SP   /* audit: the exit code stored every mapped slot's tag (the release build trusts it, this loop was most of an exit's cost) */
    for (uint16_t i = 0U; i < snapshot->map->entry_count; i++) {
        const SpJitSnapshotEntry *entry = &snapshot->map->entries[i];
        if (entry->source == (uint8_t)SP_JIT_SNAPSHOT_FROM_IR &&
            base[entry->slot].type != entry->runtime_type) return 0;
    }
#endif
    *pc_out = proto->code + snapshot->resume_pc;
    *sp_out = base + snapshot->map->slot_count;
    return 1;
}

#endif
