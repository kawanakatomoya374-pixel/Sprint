#include "../sp.h"
#if SP_JIT_TRACE
#include "trace_ir.h"
#include "value_int.h"
#include "jit/internal.h"
#include "jit/snapshot.h"
#if SP_JIT_X86
#include <emmintrin.h>
#include "jit/stencils.h"
#endif
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#if SP_JIT_X86
#include "jit/layout.h"
#else
#include "jit/layout_a64.h"
#endif

static unsigned rd16(const uint8_t *p) {
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

static int32_t rd32s(const uint8_t *p) {
    uint32_t value = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    int32_t result;
    memcpy(&result, &value, sizeof result);
    return result;
}

enum {
    TRACE_CACHE_MAX_REGIONS = SP_JIT_SNAPSHOT_SLOT_COUNT,
    TRACE_CACHE_MAX_BYTES = 1 << 20,
    TRACE_INDEX_CAP = 128,
    TRACE_SIDE_MAX = 12,
    TRACE_SIDE_DEPTH_MAX = 8,
    TRACE_SIDE_ATTEMPT_MAX = 8,
    TRACE_LINKS = 24,          /* branches of a path that lead straight to another variant */
    TRACE_KEYED = 8,           /* checks of a class, function or object that do so */
    TRACE_KEYS = 6             /* ... and for how many others each */
};
/* a conditional branch of a recorded path: its place, the path before it (a hash) and the direction taken */
typedef struct { uint64_t before; uint16_t at; uint8_t taken; } TraceBranch;
/* a check that a value is of a class (aux 0), is an object (1) or has a prototype (6): its place, the path before it, how many such checks the same place has before it */
typedef struct { uint64_t before, key; uint16_t at; uint8_t aux, nth; } TraceGuard;

typedef uint32_t (*TraceEntry)(SpValue *, uint64_t *);
typedef struct { struct { uint64_t key; TraceEntry entry; } to[TRACE_KEYS]; } TraceKeyed;
#define TRACE_MODS 16U
typedef struct {
    TraceEntry link_entry;
    uint64_t last_used;
    uint64_t *clock;
    TraceEntry deopt_entry;   /* the next path variant of this loop: a deopt jumps here, with the iteration-start state in the frame */
    uint64_t round;           /* how many more variants there are to try when an iteration does not fit this one */
    TraceEntry links[TRACE_LINKS]; TraceKeyed keyed[TRACE_KEYED];   /* branch k + 1 went the other way: the variant whose path does that (NULL: none known) */
    uint64_t side[TRACE_LINKS + TRACE_KEYED];   /* where the code that leaves there goes on first: into the middle of that variant (jit/trace_side.inc), or on to the chain */
} TraceRuntimeCells;
_Static_assert(sizeof(void *) == 8U && sizeof(TraceEntry) == 8U &&
               offsetof(TraceRuntimeCells, last_used) == 8U &&
               offsetof(TraceRuntimeCells, clock) == 16U &&
               offsetof(TraceRuntimeCells, deopt_entry) == 24U && offsetof(TraceRuntimeCells, round) == 32U && offsetof(TraceRuntimeCells, links) == 40U &&
               offsetof(TraceRuntimeCells, keyed) == 232U && sizeof(TraceKeyed) == 96U && TRACE_LINKS == 24,
               "TraceJIT runtime-cell ABI");
struct TraceRegion {
    struct TraceRegion *next;
    struct TraceRegion *link;
    struct TraceRegion *parent;
    struct TraceRegion *sides[TRACE_SIDE_MAX];
    uint32_t header;
    uint32_t exit_pc;
    uint32_t backedge_pc;
    void *mem;
    size_t msize;
    TraceEntry entry;
    TraceRuntimeCells runtime;
    SpJitSnapshotSet snapshot_set;
    size_t meta_size;
    uint64_t signature_hash;
    uint64_t side_attempts[TRACE_SIDE_ATTEMPT_MAX];
    BridgeCell sbc;               /* the re-entry cell of jit_trace_site: armed once the trace has left at its own exit */
    uint64_t ticks;               /* loop iterations run in this trace over its life (region-vs-trace policy) */
    uint8_t idle;                 /* entries that ran no iteration */
    uint64_t entries, entry_iters; /* entries into the trace and loop iterations they ran, over the current window (a loop that runs only a few iterations per entry is faster in the region JIT) */
    uint8_t hop_bad;              /* consecutive windows of 4096 hops that ran too few iterations each */
    uint64_t hops, hop_iters;     /* hops between path variants taken, and loop iterations run (a chain that is switched at every other iteration costs more than the region JIT) */
    uint64_t deopts, deopt_iters; /* deopt exits taken, and loop iterations completed between them (demotion policy) */
    uint8_t dead;                 /* demoted: the loop is left to the region JIT */
    uint8_t nmod;                 /* module variables (at most TRACE_MODS) the trace keeps in scratch slots (mod_slot0 + k) of the frame */
    uint16_t mod_idx[TRACE_MODS]; /* ... and their indices in vm->slots */
    uint32_t link_gen;            /* jp->trace_gen + 1 when `link` was last computed */
    uint32_t fast_tok, fast_pc, fast_sp;   /* the result token of this trace's own loop exit, and the pc / stack depth it resumes with (0: not seen yet) */
    uint16_t mod_w;               /* bit k: this trace (or one below it in the tree) stores to module variable k: only those are copied back */
    uint32_t mod_slot0;
    uint8_t slot;
    uint8_t is_side;
    uint8_t is_variant;           /* a path variant: same entry signature as its parent, reached from the parent's deopt */
    uint8_t vdeopts;              /* deopts that returned to the host from this trace without a variant to go to */
    uint8_t vtries;               /* variant recordings requested for this trace */
    uint64_t type_hash;           /* hash of the instructions and the types they expect: the same path over other types is a variant of its own */
    uint8_t ntags, tags[63];      /* the tags its loads expect, in order (ntags 255: more than fit) */
    uint64_t shape;               /* hash of what the trace tests and loads, but for the kinds of the numbers */
    uint8_t obsolete;             /* a later variant of the same path takes everything this one takes: the chain passes it by */
    uint8_t eqs;                  /* string comparisons of the path */
    uint8_t loads;                /* it reads fields or elements: a hop (most go on in the middle of the iteration) costs less than what the region JIT does more */
    uint8_t rich;                 /* the path works on tables and objects, where the region JIT is several times slower (Lua code only: Sprint's own objects do well there): worth a hop per iteration */
    TraceBranch br[TRACE_LINKS];  /* the branches of the path */
    TraceGuard kg[TRACE_KEYED];   /* its keyed checks */
    uint8_t nbr, nkg;
    uint64_t path_hash;           /* hash of the recorded path (pc sequence): a variant that repeats a path is not compiled twice */
    uint32_t size;                /* instructions of its IR */
    uint8_t again;                /* demoted, and the loop is being recorded once more: the new trace replaces this one */
    uint8_t dead_hops;            /* demoted for hopping between variants too often: revived when the region JIT cannot take the loop */
    uint8_t hop_exempt;           /* revived: the hop policy no longer applies */
    uint8_t turns;                /* turns of inner loops the path is unrolled over */
    uint8_t nturns;               /* head of a chain: variants whose inner loops go round another number of times */
    uint8_t sunk;                 /* objects an iteration does not allocate because the trace keeps them in registers (the region JIT would) */
    uint8_t variant_pending;      /* a variant recording is under way: the next side trace compiled under this parent is that variant */
    uint8_t side_count;
    uint8_t side_attempt_count;
    uint8_t depth;
    struct TraceSide *side;       /* what trace_side_enter needs to know of the code (NULL: no side entries) */
};
struct TraceIndexSlot {
    uint32_t header;
    TraceRegion *region;
    uint8_t state; /* 0 = empty, 1 = occupied, 2 = tombstone */
};

/* ------------------------------------------------------------------ */
/* TraceJIT: record one hot path, lower it through verified SSA, and   */
/* execute a guarded x86-64 trace.  Unsupported bytecode is left to    */
/* the regular region JIT / interpreter.                               */
/* ------------------------------------------------------------------ */
typedef struct {
    uint8_t op;
    uint16_t arg;
    int64_t imm;
} TraceBuildOp;

typedef struct {
    uint8_t bytes[16384];
    size_t len;
    struct { size_t disp; unsigned label; int32_t addend; uint8_t kind; } fix[512];
    size_t nfix;
    uint8_t fl_ovf, fl_fp;   /* AArch64: the last flag-setting instruction was an overflow-checked imul / a float compare (jit/trace_a64.inc) */
    size_t labels[13 + TRACE_LINKS + TRACE_KEYED];
    uint8_t label_set[13 + TRACE_LINKS + TRACE_KEYED];
    TraceGuard kg[TRACE_KEYED];
    uint8_t kreg[TRACE_KEYED];   /* the register with the value checked */
    unsigned nkg;
    size_t plen;             /* length of the prologue */
    uint32_t *off;           /* per instruction: where its code begins (UINT32_MAX: it has none of its own) */
    uint32_t body;           /* the instruction the loop begins with */
    uint32_t cont[TRACE_LINKS + TRACE_KEYED], from[TRACE_LINKS + TRACE_KEYED];   /* see struct TraceSide */
    uint32_t cur, ea_at;     /* the instruction being emitted; the one that set r10: */
    SpTIRValue ea_base, ea_key;   /* r10 = the entry of this key in this run (ta_run_addr); 0: it does not */
    unsigned gl;             /* where the branch guard being emitted leaves to */
    int failed;
} TraceAsm;

typedef struct {
    int32_t h[6];
    uint64_t q, q2;
    uint8_t b[6];
    unsigned target;
} TracePatch;

enum { TA_LOOP = 0, TA_EXIT, TA_DEOPT, TA_MISS, TA_BUDGET, TA_EPILOGUE, TA_UNDO0 /* .. TA_UNDO0 + 3: see ta_coalesce_phi */, TA_LINK0 = TA_UNDO0 + 4, TA_KEYED0 = TA_LINK0 + TRACE_LINKS, TA_RECHECK = TA_KEYED0 + TRACE_KEYED, TA_SKIP, TA_JOIN };
static _Thread_local TraceBranch g_br[TRACE_LINKS];   /* the branches of the path just built */
static _Thread_local unsigned g_nbr;
static _Thread_local uint64_t g_before[1025];   /* the hash of the path before place k */
#define TA_SPILL 0xFDU /* regs[] mark of a loop-carried integer kept in its frame slot (register pressure; see ta_spill_phis) */
#define TA_MEMREG 0xFEU /* regs[] mark of a loop-invariant integer that stays in its slot (see ta_is_invariant_mem) */
#define TA_NO_LABEL ((unsigned)-1)
/* in the aux of a table read: `let v = t[k]; if v != nil: ...` where the block is all that is left of the loop body.  A missing entry
 * gives 0 and the code goes straight to the end of the iteration (ta_skip_at says when that is sound) */
#define TIR_SKIPNIL 0x100U
/* in the d of a loop-carried value, what the path without the entry does with it (set only where there is such a read): the same move as the other
 * path, or none, the variable keeps what it had (it is assigned in the block and nowhere else) */
enum { TIR_PHI_MOVES = 1, TIR_PHI_KEEPS = 2 };
/* (a read with aux bit 7 keeps the first key of its run from bit 8 on: the flag means something only without bit 7) */
#define TIR_IS_SKIP(in) ((in)->op == SP_TIR_ALOAD && ((in)->aux & (8U | 128U | TIR_SKIPNIL)) == (8U | TIR_SKIPNIL))

static TracePatch ta_patch(void) {
    TracePatch p = {{0, 0, 0, 0, 0, 0}, 0U, 0U, {0, 0, 0, 0, 0, 0}, TA_NO_LABEL};
    return p;
}

static int ta_label(TraceAsm *a, unsigned label) {
    if (label >= sizeof a->labels / sizeof a->labels[0] || a->label_set[label]) {
        a->failed = 1;
        return 0;
    }
#if SP_JIT_X86
    if (label == TA_LOOP) {   /* the loop's head on a 64-byte boundary (the code is copied to the start of a page): where it falls decides the speed of short loops */
        static const uint8_t nop[8][8] = {{0x90U}, {0x66U, 0x90U}, {0x0fU, 0x1fU, 0x00U}, {0x0fU, 0x1fU, 0x40U, 0x00U}, {0x0fU, 0x1fU, 0x44U, 0x00U, 0x00U},
            {0x66U, 0x0fU, 0x1fU, 0x44U, 0x00U, 0x00U}, {0x0fU, 0x1fU, 0x80U, 0x00U, 0x00U, 0x00U, 0x00U}, {0x0fU, 0x1fU, 0x84U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U}};
        size_t pad = (64U - (a->len & 63U)) & 63U;
        if (a->len + pad > sizeof a->bytes) { a->failed = 1; return 0; }
        while (pad != 0U) {
            const size_t k = pad > 8U ? 8U : pad;
            memcpy(a->bytes + a->len, nop[k - 1U], k);
            a->len += k;
            pad -= k;
        }
    }
#endif
    a->labels[label] = a->len;
    a->label_set[label] = 1U;
    return 1;
}

static int ta_fix_at(TraceAsm *a, size_t disp, unsigned label, int32_t addend) {
    if (a->nfix >= sizeof a->fix / sizeof a->fix[0] ||
        label >= sizeof a->labels / sizeof a->labels[0] ||
        disp > sizeof a->bytes - sizeof(int32_t)) {
        a->failed = 1;
        return 0;
    }
    a->fix[a->nfix].disp = disp;
    a->fix[a->nfix].label = label;
    a->fix[a->nfix].addend = addend;
    a->nfix++;
    memset(a->bytes + disp, 0, sizeof(int32_t));
    return 1;
}

/* TraceJIT consumes the same generated stencil table as the regular JIT.
 * Every atom is copied from stencils.S, then the generator-described holes
 * are patched. Local branches are resolved after all trace labels are laid out. */
#if SP_JIT_X86
/* The stencils carry 32-bit displacements and immediates. Once the holes are filled, one that fits in a byte is re-encoded that way (and a constant
 * below 2^32 as mov r32, imm32): a loop then takes fewer cache lines and decoder slots. The instruction must not hold a jump. */
static void ta_shorten(TraceAsm *a, int sid, size_t start) {
    uint8_t *const c = a->bytes + start;
    size_t modrm = 0U, at = 0U, drop = 3U;
    int32_t v;
    switch (sid) {
        case ST_tr_local_load: case ST_tr_local_store: case ST_tr_alu_mem: case ST_tr_cmp_mem_imm: modrm = 2U; at = 4U; break;
        case ST_tr_imul_mem: modrm = 3U; at = 5U; break;
        case ST_tr_sse_loc: modrm = 4U; at = 6U; break;
        case ST_tr_sse_base: modrm = 4U; at = 5U; break;
        case ST_tr_ab_addr: case ST_tr_pk_addr: modrm = 9U; at = 10U; break;
        case ST_tr_lea_disp: case ST_tr_ab_bounds: case ST_tr_pk_ldp: case ST_tr_setlen: case ST_tr_mem_load: case ST_tr_mem_store_val: case ST_tr_mem_store_tag:
        case ST_tr_cmp_mem_reg: case ST_tr_sstr_len: case ST_tr_sstr_dp: case ST_tr_obj_tagcmp: modrm = 2U; at = 3U; break;
        case ST_tr_alu_imm: case ST_tr_imul_imm:
            memcpy(&v, c + 3U, sizeof v);
            if (v < -128 || v > 127) return;
            c[1] = (uint8_t)(c[1] | 2U);   /* 81 -> 83, 69 -> 6b */
            a->len -= 3U;
            return;
        case ST_tr_reg_imm: {
            uint32_t hi;
            memcpy(&hi, c + 6U, sizeof hi);
            if (hi != 0U) return;
            if ((c[0] & 1U) != 0U) { c[0] = 0x41U; a->len -= 4U; }
            else { memmove(c, c + 1U, 5U); a->len -= 5U; }
            return;
        }
        default: return;
    }
    if ((c[modrm] & 0xc0U) != 0x80U) return;
    memcpy(&v, c + at, sizeof v);
    if (v < -128 || v > 127) return;
    c[modrm] = (uint8_t)(c[modrm] ^ 0xc0U);   /* mod 10 -> 01 */
    memmove(c + at + 1U, c + at + 1U + drop, a->len - start - at - 1U - drop);
    a->len -= drop;
}
static int ta_stencil(TraceAsm *a, int sid, const TracePatch *patch) {
    const JStencil *s;
    size_t start;
    if (!a || !patch || sid < 0 || sid >= ST_COUNT || a->failed) return 0;
    s = &jst_tab[sid];
    if ((size_t)s->len > sizeof a->bytes - a->len) {
        a->failed = 1;
        return 0;
    }
    start = a->len;
    memcpy(a->bytes + start, jst_code + s->off, s->len);
    for (uint32_t i = 0U; i < s->nrel; i++) {
        const JReloc *r = &jst_rel[s->rel0 + i];
        size_t at = start + r->at;
        if ((size_t)r->at >= s->len) {
            a->failed = 1;
            return 0;
        }
        if (r->hole <= HOLE_H5) {
            int64_t v = (int64_t)patch->h[r->hole] + r->addend;
            int32_t v32;
            if (r->kind != REL_ABS32 || v < INT32_MIN || v > INT32_MAX ||
                (size_t)r->at + sizeof v32 > s->len) {
                a->failed = 1;
                return 0;
            }
            v32 = (int32_t)v;
            memcpy(a->bytes + at, &v32, sizeof v32);
        } else if (r->hole == HOLE_HQ || r->hole == HOLE_HQ2) {
            uint64_t base = r->hole == HOLE_HQ ? patch->q : patch->q2;
            uint64_t v = base + (uint64_t)(int64_t)r->addend;
            if (r->kind != REL_ABS64 || (size_t)r->at + sizeof v > s->len) {
                a->failed = 1;
                return 0;
            }
            memcpy(a->bytes + at, &v, sizeof v);
        } else if (r->hole >= HOLE_B0 && r->hole <= HOLE_B5) {
            int64_t v = (int64_t)patch->b[r->hole - HOLE_B0] + r->addend;
            if (r->kind != REL_ABS8 || v < 0 || v > UINT8_MAX) {
                a->failed = 1;
                return 0;
            }
            a->bytes[at] = (uint8_t)v;
        } else if (r->hole == HOLE_T || r->hole == HOLE_X) {
            if (r->kind != REL_PC32 || patch->target == TA_NO_LABEL ||
                (size_t)r->at + sizeof(int32_t) > s->len ||
                !ta_fix_at(a, at, patch->target, r->addend)) return 0;
        } else {
            a->failed = 1;
            return 0;
        }
    }
    a->len += s->len;
    ta_shorten(a, sid, start);
    return 1;
}
#endif

#if SP_JIT_X86
static int ta_jmp(TraceAsm *a, unsigned label) {
    TracePatch p = ta_patch();
    p.target = label;
    return ta_stencil(a, ST_tr_jmp, &p);
}
#endif
#if SP_JIT_X86
static int ta_jcc(TraceAsm *a, uint8_t cc, unsigned label) {
    TracePatch p = ta_patch();
    p.b[0] = cc;
    p.target = label;
    return ta_stencil(a, ST_tr_jcc, &p);
}
#endif
#if SP_JIT_X86
static int ta_resolve(TraceAsm *a) {
    if (a->failed) return 0;
    for (size_t i = 0U; i < a->nfix; i++) {
        unsigned label = a->fix[i].label;
        size_t disp = a->fix[i].disp;
        int64_t rel;
        int32_t r32;
        if (label >= sizeof a->labels / sizeof a->labels[0] || !a->label_set[label] ||
            disp > (size_t)INT64_MAX || a->labels[label] > (size_t)INT64_MAX) return 0;
        rel = (int64_t)a->labels[label] + a->fix[i].addend - (int64_t)disp;
        if (rel < INT32_MIN || rel > INT32_MAX) return 0;
        r32 = (int32_t)rel;
        memcpy(a->bytes + disp, &r32, sizeof r32);
    }
    return 1;
}
#endif

/* ---- f64 values live in XMM registers: regs[] holds 16 + n for xmm n (xmm0 / xmm1 are scratch, the pool is xmm2 .. xmm15) ----------- */
#define SP_JIT_RAW (SP_JIT_X86 || SP_JIT_A64)
#define TA_XBASE 16U
static int ta_isx(uint8_t r) { return r >= TA_XBASE && r < 32U; }
#if !SP_JIT_X86
#include "jit/trace_a64.inc"
#endif
#if SP_JIT_X86
static int ta_sse_rr(TraceAsm *a, uint8_t prefix, uint8_t op, uint8_t reg, uint8_t rm, int w) {
    TracePatch p = ta_patch();
    p.b[0] = prefix;
    p.b[1] = (uint8_t)(0x40U | (w ? 8U : 0U) | (reg >= 8U ? 4U : 0U) | (rm >= 8U ? 1U : 0U));
    p.b[2] = op;
    p.b[3] = (uint8_t)(0xc0U | ((reg & 7U) << 3) | (rm & 7U));
    return ta_stencil(a, ST_tr_sse_rr, &p);
}
#endif
#if SP_JIT_X86
static int ta_sse_loc(TraceAsm *a, uint8_t op, uint8_t x, uint32_t local) {   /* movsd xmm, [slot payload] (op 10) / movsd [slot payload], xmm (op 11) */
    TracePatch p = ta_patch();
    uint64_t d = (uint64_t)local * 16U + 8U;
    if (d > INT32_MAX) return 0;
    p.h[0] = (int32_t)d;
    p.b[0] = 0xf2U;
    p.b[1] = (uint8_t)(0x41U | (x >= 8U ? 4U : 0U));
    p.b[2] = op;
    p.b[3] = (uint8_t)(0x84U | ((x & 7U) << 3));
    return ta_stencil(a, ST_tr_sse_loc, &p);
}
#endif
#if SP_JIT_X86
static int ta_sse_r10(TraceAsm *a, uint8_t op, uint8_t x) {   /* movsd xmm, [r10 + 8] / movsd [r10 + 8], xmm */
    TracePatch p = ta_patch();
    p.b[0] = 0xf2U;
    p.b[1] = (uint8_t)(0x41U | (x >= 8U ? 4U : 0U));
    p.b[2] = op;
    p.b[3] = (uint8_t)(0x42U | ((x & 7U) << 3));
    return ta_stencil(a, ST_tr_sse_r10, &p);
}
#endif
#if SP_JIT_X86
static int ta_sse_base(TraceAsm *a, uint8_t op, uint8_t x, uint8_t base, uint32_t disp) {   /* movsd xmm, [base + disp] / movsd [base + disp], xmm */
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)disp;
    p.b[0] = 0xf2U;
    p.b[1] = (uint8_t)(0x40U | (x >= 8U ? 4U : 0U) | (base >= 8U ? 1U : 0U));
    p.b[2] = op;
    p.b[3] = (uint8_t)(0x80U | ((x & 7U) << 3) | (base & 7U));
    return ta_stencil(a, ST_tr_sse_base, &p);
}
#endif
static int ta_movapd(TraceAsm *a, uint8_t dx, uint8_t sx) { return dx == sx || ta_sse_rr(a, 0x66U, 0x28U, dx, sx, 0); }
static int ta_movq_xg(TraceAsm *a, uint8_t x, uint8_t gpr) { return ta_sse_rr(a, 0x66U, 0x6eU, x, gpr, 1); }   /* xmm = gpr */
static int ta_movq_gx(TraceAsm *a, uint8_t gpr, uint8_t x) { return ta_sse_rr(a, 0x66U, 0x7eU, x, gpr, 1); }   /* gpr = xmm */
static int ta_f64_compare(TraceAsm *a, uint8_t left, uint8_t right) { return ta_sse_rr(a, 0x66U, 0x2eU, (uint8_t)(left - TA_XBASE), (uint8_t)(right - TA_XBASE), 0); }
#if SP_JIT_X86
static int ta_local_type_guard(TraceAsm *a, uint32_t local, uint8_t expected_type) {
    TracePatch p = ta_patch();
    uint64_t d = (uint64_t)local * 16U;
    if (d > INT32_MAX) return 0;
    p.h[0] = (int32_t)d;
    p.b[0] = expected_type;
    p.target = TA_MISS;
    return ta_stencil(a, ST_tr_local_guard, &p);
}
#endif
#if SP_JIT_X86
static int ta_local_load_reg(TraceAsm *a, uint32_t local, uint8_t dst) {
    TracePatch p = ta_patch();
    if (ta_isx(dst)) return ta_sse_loc(a, 0x10U, (uint8_t)(dst - TA_XBASE), local);
    uint64_t d = (uint64_t)local * 16U + 8U;
    if (d > INT32_MAX) return 0;
    p.h[0] = (int32_t)d;
    p.b[0] = (uint8_t)(0x49U | (dst >= 8U ? 0x04U : 0U));
    p.b[1] = (uint8_t)(0x84U | ((dst & 7U) << 3));
    return ta_stencil(a, ST_tr_local_load, &p);
}
#endif
#if SP_JIT_X86
static int ta_local_store_reg(TraceAsm *a, uint32_t local, uint8_t src) {
    TracePatch p = ta_patch();
    if (ta_isx(src)) return ta_sse_loc(a, 0x11U, (uint8_t)(src - TA_XBASE), local);
    uint64_t d = (uint64_t)local * 16U + 8U;
    if (d > INT32_MAX) return 0;
    p.h[0] = (int32_t)d;
    p.b[0] = (uint8_t)(0x49U | (src >= 8U ? 0x04U : 0U));
    p.b[1] = (uint8_t)(0x84U | ((src & 7U) << 3));
    return ta_stencil(a, ST_tr_local_store, &p);
}
#endif
static int ta_materialize(const SpTraceIR *ir, const uint8_t *regs, SpTIRValue object, uint32_t slot, TraceAsm *a);
static int ta_is_virtual(const SpTraceIR *ir, SpTIRValue v) {
    if (v == 0U || v > ir->nvalues) return 0;
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].dst == v) return (ir->inst[i].op == SP_TIR_PHI || ir->inst[i].op == SP_TIR_NEWINST) && ir->inst[i].aux == 1U;
    return 0;
}
/* the frame slot a spilled value (the PHI, or its entry PARAM) lives in; -1 if unknown */
static int32_t ta_spill_home(const SpTraceIR *ir, const int32_t *phi_local, SpTIRValue v) {
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_PHI && (in->dst == v || in->a == v) && in->dst <= ir->nvalues) return phi_local[in->dst];
    }
    return -1;
}
static int ta_emit_snapshot_stores(const SpTraceIR *ir, TraceAsm *a, const SpJitSnapshot *snapshot,
                                   const uint8_t *regs, uint32_t nvalues, const int32_t *phi_local) {
    if (!a || !snapshot || !snapshot->map || !regs) return 0;
    for (uint16_t i = 0U; i < snapshot->map->entry_count; i++) {
        const SpJitSnapshotEntry *entry = &snapshot->map->entries[i];
        if (entry->source != (uint8_t)SP_JIT_SNAPSHOT_FROM_IR) continue;
        if (entry->value != 0U && entry->value <= nvalues && regs[entry->value] == TA_MEMREG) continue;   /* never changed: already in its slot */
        if (entry->value != 0U && entry->value <= nvalues && regs[entry->value] == TA_SPILL) {   /* spilled: its slot holds it; copy when the snapshot wants it elsewhere */
            const int32_t home = ta_spill_home(ir, phi_local, entry->value);
            if (home < 0 || entry->slot >= snapshot->map->slot_count) return 0;
            if ((uint32_t)home == (uint32_t)entry->slot) continue;
            if (!ta_local_load_reg(a, (uint32_t)home, 10U) || !ta_local_store_reg(a, (uint32_t)entry->slot, 10U)) return 0;
            continue;
        }
        if (ta_is_virtual(ir, entry->value)) {   /* a sunk object: allocate it now and fill its fields */
            if (entry->slot >= snapshot->map->slot_count || !ta_materialize(ir, regs, entry->value, (uint32_t)entry->slot, a)) return 0;
            continue;
        }
        if (entry->value == 0U || entry->value > nvalues ||
            entry->slot >= snapshot->map->slot_count || regs[entry->value] == UINT8_MAX ||
            !ta_local_store_reg(a, (uint32_t)entry->slot, regs[entry->value])) return 0;
    }
    return 1;
}

#if SP_JIT_X86
static int ta_reg_mov(TraceAsm *a, uint8_t dst, uint8_t src) {
    TracePatch p = ta_patch();
    if (dst == src) return 1;
    if (ta_isx(dst) && ta_isx(src)) return ta_movapd(a, (uint8_t)(dst - TA_XBASE), (uint8_t)(src - TA_XBASE));
    if (ta_isx(dst)) return ta_movq_xg(a, (uint8_t)(dst - TA_XBASE), src);
    if (ta_isx(src)) return ta_movq_gx(a, dst, (uint8_t)(src - TA_XBASE));
    p.b[0] = (uint8_t)(0x48U | (src >= 8U ? 0x04U : 0U) | (dst >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((src & 7U) << 3) | (dst & 7U));
    return ta_stencil(a, ST_tr_reg_mov, &p);
}
#endif

#if SP_JIT_X86
static int ta_raw(TraceAsm *a, const uint8_t *b, size_t n) {   /* machine code without a stencil */
    if (n > sizeof a->bytes - a->len) { a->failed = 1; return 0; }
    memcpy(a->bytes + a->len, b, n);
    a->len += n;
    return 1;
}
/* r10 = src when the condition cc (as in jcc 0f 8x) holds */
static int ta_cmov10(TraceAsm *a, uint8_t src, uint8_t cc) {
    const uint8_t c[4] = {(uint8_t)(0x4cU | (src >= 8U ? 1U : 0U)), 0x0fU, (uint8_t)(0x40U | (cc & 15U)), (uint8_t)(0xd0U | (src & 7U))};
    return ta_raw(a, c, sizeof c);
}
#endif

/* dst = zero-extended low 32 bits of src (mov r32, r32) */
#if SP_JIT_X86
static int ta_mov32(TraceAsm *a, uint8_t dst, uint8_t src) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x40U | (src >= 8U ? 0x04U : 0U) | (dst >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((src & 7U) << 3) | (dst & 7U));
    return ta_stencil(a, ST_tr_reg_mov, &p);
}
#endif

/* Resolve loop-carried PHI assignments as a parallel copy. Reference locals
 * can flow between PHIs, so emitting moves in source order could clobber a
 * value needed by a later assignment. r10 is intentionally outside the
 * allocator's GPR pool and is used only as a cycle-breaking temporary. */
static int ta_emit_phi_moves(const SpTraceIR *ir, const uint8_t *regs, int skipped, TraceAsm *a) {   /* skipped: on the path of TIR_SKIPNIL */
    uint8_t dst[256], src[256], active[256];
    size_t count = 0U, remaining;
    if (ir == NULL || regs == NULL || a == NULL || ir->nvalues > 2048U) return 0;
    memset(active, 0, sizeof active);
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *phi = &ir->inst[i];
        if (phi->op != SP_TIR_PHI || phi->b == phi->dst || phi->aux == 1U || phi->aux == 2U) continue;
        if (skipped && phi->d == TIR_PHI_KEEPS) continue;
        if (phi->dst == 0U || phi->dst > ir->nvalues || phi->b == 0U ||
            phi->b > ir->nvalues || regs[phi->dst] == UINT8_MAX ||
            regs[phi->b] == UINT8_MAX || count >= sizeof dst) return 0;
        if (regs[phi->dst] == regs[phi->b]) continue;   /* coalesced: already in place */
        dst[count] = regs[phi->dst];
        src[count] = regs[phi->b];
        active[count] = 1U;
        count++;
    }
    remaining = count;
    while (remaining != 0U) {
        size_t safe = SIZE_MAX;
        for (size_t i = 0U; i < count; i++) {
            int destination_is_source = 0;
            if (active[i] == 0U) continue;
            for (size_t j = 0U; j < count; j++) {
                if (active[j] != 0U && src[j] == dst[i]) {
                    destination_is_source = 1;
                    break;
                }
            }
            if (!destination_is_source) { safe = i; break; }
        }
        if (safe != SIZE_MAX) {
            if (!ta_reg_mov(a, dst[safe], src[safe])) return 0;
            active[safe] = 0U;
            remaining--;
            continue;
        }
        /* A cycle remains. Save one destination's old value and redirect all
         * reads of it through the temporary before making another move. */
        size_t cycle = 0U;
        while (cycle < count && active[cycle] == 0U) cycle++;
        {
            const uint8_t tmp = cycle < count && ta_isx(dst[cycle]) ? (uint8_t)(TA_XBASE + 1U) : 10U;   /* xmm1 / r10 are outside the pools */
            if (cycle == count || !ta_reg_mov(a, tmp, dst[cycle])) return 0;
            for (size_t j = 0U; j < count; j++)
                if (active[j] != 0U && src[j] == dst[cycle]) src[j] = tmp;
        }
    }
    return 1;
}
#if SP_JIT_X86
static int ta_reg_imm(TraceAsm *a, uint8_t dst, uint64_t value) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (dst >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xb8U + (dst & 7U));
    p.q = value;
    return ta_stencil(a, ST_tr_reg_imm, &p);
}
#endif
#if SP_JIT_X86
static int ta_reg_binop(TraceAsm *a, uint8_t dst, uint8_t src, uint8_t opcode) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (src >= 8U ? 0x04U : 0U) | (dst >= 8U ? 0x01U : 0U));
    p.b[1] = opcode;
    p.b[2] = (uint8_t)(0xc0U | ((src & 7U) << 3) | (dst & 7U));
    return ta_stencil(a, ST_tr_reg_binop, &p);
}
#endif
#if SP_JIT_X86
static int ta_reg_imul(TraceAsm *a, uint8_t dst, uint8_t src) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (dst >= 8U ? 0x04U : 0U) | (src >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((dst & 7U) << 3) | (src & 7U));
    return ta_stencil(a, ST_tr_reg_imul, &p);
}
#endif
#if SP_JIT_X86
static int ta_reg_neg(TraceAsm *a, uint8_t dst) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (dst >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xd8U | (dst & 7U));
    return ta_stencil(a, ST_tr_reg_neg, &p);
}
#endif
#if SP_JIT_X86
static int ta_reg_cmp(TraceAsm *a, uint8_t left, uint8_t right) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (right >= 8U ? 0x04U : 0U) | (left >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((right & 7U) << 3) | (left & 7U));
    return ta_stencil(a, ST_tr_reg_cmp, &p);
}
#endif
#if SP_JIT_X86
static int ta_reg_setcc(TraceAsm *a, uint8_t dst, uint8_t cc) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x40U | (dst >= 8U ? 0x01U : 0U));
    p.b[1] = cc;
    p.b[2] = (uint8_t)(0xc0U | (dst & 7U));
    p.b[3] = (uint8_t)(0x48U | (dst >= 8U ? 0x05U : 0U));
    p.b[4] = (uint8_t)(0xc0U | ((dst & 7U) << 3) | (dst & 7U));
    return ta_stencil(a, ST_tr_reg_setcc, &p);
}
#endif
#if SP_JIT_X86
static int ta_reg_test(TraceAsm *a, uint8_t reg) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (reg >= 8U ? 0x05U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((reg & 7U) << 3) | (reg & 7U));
    return ta_stencil(a, ST_tr_reg_test, &p);
}
#endif
#if SP_JIT_X86
static int ta_fdiv_zero_guard(TraceAsm *a) {
    TracePatch p = ta_patch();
    p.target = TA_DEOPT;
    return ta_stencil(a, ST_tr_fdiv_guard, &p);
}
#endif
#if SP_JIT_X86
static int ta_div_guard(TraceAsm *a) {
    TracePatch p = ta_patch();
    p.target = TA_DEOPT;
    return ta_stencil(a, ST_tr_div_guard, &p);
}
#endif
/* shift `reg` by an immediate: ext 4 = shl, 7 = sar */
#if SP_JIT_X86
static int ta_shift_imm(TraceAsm *a, uint8_t reg, uint8_t ext, uint8_t count) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (reg >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((unsigned)ext << 3) | (reg & 7U));
    p.b[2] = count;
    return ta_stencil(a, ST_tr_sar_imm, &p);
}
#endif
static int ta_sar_imm(TraceAsm *a, uint8_t reg, uint8_t count) { return ta_shift_imm(a, reg, 7U, count); }
/* ror r32, imm8 (REX without W: the upper half is cleared) */
#if SP_JIT_X86
static int ta_movs32(TraceAsm *a, uint8_t dst, uint8_t src) {   /* movsxd dst, src32 */
    if (a->len + 3U > sizeof a->bytes) return 0;
    a->bytes[a->len++] = (uint8_t)(0x48U | (dst >= 8U ? 0x04U : 0U) | (src >= 8U ? 0x01U : 0U));
    a->bytes[a->len++] = 0x63U;
    a->bytes[a->len++] = (uint8_t)(0xc0U | ((dst & 7U) << 3) | (src & 7U));
    return 1;
}
static int ta_ror32_imm(TraceAsm *a, uint8_t reg, uint8_t count) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x40U | (reg >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xc0U | (1U << 3) | (reg & 7U));
    p.b[2] = count;
    return ta_stencil(a, ST_tr_sar_imm, &p);
}
#endif
/* r10 <<= cl (ext 4) or r10 >>= cl arithmetic (ext 7), through the generic three-byte register stencil */
#if SP_JIT_X86
static int ta_r10_shift_cl(TraceAsm *a, uint8_t ext) {
    TracePatch p = ta_patch();
    p.b[0] = 0x49U;
    p.b[1] = 0xd3U;
    p.b[2] = (uint8_t)(0xc0U | ((unsigned)ext << 3) | 2U);
    return ta_stencil(a, ST_tr_reg_binop, &p);
}
#endif
/* the instruction that makes value v, or NULL. Values are numbered in the order they are made: it is a few places behind the v-th one */
static const SpTIRInst *trace_def(const SpTraceIR *ir, SpTIRValue v) {
    if (v == 0U || v > ir->nvalues) return NULL;
    const size_t from = (size_t)v - 1U < ir->count ? (size_t)v - 1U : ir->count;
    for (size_t i = from; i < ir->count; i++) if (ir->inst[i].dst == v) return &ir->inst[i];
    for (size_t i = from; i > 0U; i--) if (ir->inst[i - 1U].dst == v) return &ir->inst[i - 1U];
    return NULL;
}
/* the value of an integer constant defined in this trace, for strength-reducing divisions by a constant */
static int ta_const_i64(const SpTraceIR *ir, SpTIRValue v, int64_t *out) {
    const SpTIRInst *const d = trace_def(ir, v);
    if (d == NULL || d->op != SP_TIR_CONST_I64) return 0;
    *out = (int64_t)d->imm;
    return 1;
}
/* ALU op `reg op= imm32`: ext 0 add, 5 sub, 7 cmp */
#if SP_JIT_X86
static int ta_alu_imm(TraceAsm *a, uint8_t reg, uint8_t ext, int32_t imm) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (reg >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((unsigned)ext << 3) | (reg & 7U));
    p.h[0] = imm;
    return ta_stencil(a, ST_tr_alu_imm, &p);
}
#endif
#if SP_JIT_X86
static int ta_imul_imm(TraceAsm *a, uint8_t dst, uint8_t src, int32_t imm) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (dst >= 8U ? 0x04U : 0U) | (src >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((dst & 7U) << 3) | (src & 7U));
    p.h[0] = imm;
    return ta_stencil(a, ST_tr_imul_imm, &p);
}
#endif
/* A constant used only as the right operand of + - * and integer comparisons (and small enough for an imm32) needs no register:
 * the operation takes it as an immediate. This saves registers and an instruction per use. */
static int ta_is_entry_cmp(const SpTraceIR *ir, size_t i);
static int ta_run_const(const SpTIRInst *in, int64_t k) {   /* the key k of a read of a run (ALOAD, aux bit 7, the first key above it): the place of the entry is a constant */
    return (in->aux & TIR_AL_BASE) ? k > -(1 << 20) && k < 1 << 20 : k >= (int64_t)(in->aux >> 8) && k < 1 << 20;
}
static int ta_is_folded(const SpTraceIR *ir, SpTIRValue v) {
    const SpTIRInst *def = trace_def(ir, v);
    int uses = 0;
    if (def == NULL || def->op != SP_TIR_CONST_I64) return 0;
    const int mask32 = def != NULL && def->imm == 0xFFFFFFFFULL;   /* 2^32 - 1: x & mask is a 32-bit register move, and an entry test loads it into r10 */
    if (def == NULL || (!mask32 && ((int64_t)def->imm < INT32_MIN || (int64_t)def->imm > INT32_MAX))) return 0;
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->b != v && in->a != v && in->aux != v) continue;
        const int arith = in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_IMUL ||
                          in->op == SP_TIR_IAND || in->op == SP_TIR_IOR || in->op == SP_TIR_IXOR ||
                          in->op == SP_TIR_ISHL || in->op == SP_TIR_ISHR ||
                          (in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_ICMP_GE);
        if (in->op == SP_TIR_PHI) { if (in->b == v || in->a == v) return 0; continue; }
        if (in->a == v || ((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && in->aux == v)) return 0;
        if (in->b == v) {
            if (in->op == SP_TIR_ALOAD && (in->aux & 136U) == 136U && !mask32 && ta_run_const(in, (int64_t)def->imm)) { uses++; continue; }
            if (in->op == SP_TIR_ASTORE && (in->imm & 3U) == 3U && (in->imm & TIR_ST_BASE) && !mask32 && (int64_t)def->imm > -(1 << 20) && (int64_t)def->imm < 1 << 20) { uses++; continue; }
            if (!arith) return 0;
            if (mask32 && in->op != SP_TIR_IAND && !(in->op == SP_TIR_ICMP_EQ && ta_is_entry_cmp(ir, (size_t)(in - ir->inst)))) return 0;
            uses++;
        }
    }
    return uses > 0;
}
/* the same for every value at once: map[v] = ta_is_folded(ir, v) (nvalues + 1 places) */
static int ta_folded_map(const SpTraceIR *ir, uint8_t *map) {
    enum { CONSTANT = 1, USED = 2, NEVER = 4 };
    const SpTIRInst **const def = (const SpTIRInst **)calloc((size_t)ir->nvalues + 1U, sizeof *def);
    if (!def) return 0;
    memset(map, 0, (size_t)ir->nvalues + 1U);
#define TA_NEVER(v) do { if ((v) != 0U && (v) <= ir->nvalues) map[(v)] |= NEVER; } while (0)
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op != SP_TIR_CONST_I64 || in->dst == 0U || in->dst > ir->nvalues || def[in->dst] != NULL) continue;
        def[in->dst] = in;
        map[in->dst] |= CONSTANT;
        if (in->imm != 0xFFFFFFFFULL && ((int64_t)in->imm < INT32_MIN || (int64_t)in->imm > INT32_MAX)) map[in->dst] |= NEVER;
    }
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        const SpTIRValue v = in->b;
        int ok;
        TA_NEVER(in->a);
        if (in->op == SP_TIR_PHI) { TA_NEVER(v); continue; }
        if (in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) TA_NEVER(in->aux);
        if (v == 0U || v > ir->nvalues || def[v] == NULL) continue;
        const int64_t c = (int64_t)def[v]->imm;
        const int mask32 = c == 0xFFFFFFFFLL;
        ok = (in->op == SP_TIR_ALOAD && (in->aux & 136U) == 136U && !mask32 && ta_run_const(in, c)) ||
             (in->op == SP_TIR_ASTORE && (in->imm & 3U) == 3U && (in->imm & TIR_ST_BASE) && !mask32 && c > -(1 << 20) && c < 1 << 20);
        if (!ok) {
            ok = in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_IMUL || in->op == SP_TIR_IAND || in->op == SP_TIR_IOR || in->op == SP_TIR_IXOR ||
                 in->op == SP_TIR_ISHL || in->op == SP_TIR_ISHR || (in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_ICMP_GE);
            if (ok && mask32 && in->op != SP_TIR_IAND && !(in->op == SP_TIR_ICMP_EQ && ta_is_entry_cmp(ir, i))) ok = 0;
        }
        map[v] |= ok ? USED : NEVER;
    }
#undef TA_NEVER
    for (uint32_t v = 0U; v <= ir->nvalues; v++) map[v] = map[v] == (CONSTANT | USED);
    free((void *)def);
    return 1;
}
/* ---- loop-invariant integers kept in their slot ---------------------------------------------------------------------------
 * A loop-carried integer that the loop never changes (a range bound, the step, `n`) and that is used only as the right operand of
 * + - * and comparisons does not need a register: those operations take it as a memory operand [r12 + slot]. regs[] marks such
 * a value with TA_MEMREG; its entry guard stays, but there is nothing to load, and exits have nothing to store (the slot never
 * changed). */
/* is v the entry value of a sunk object's field (a PARAM that loads from the object)? */
_Static_assert(offsetof(SCell, v) == 16, "sp_tir_forward_fields assumes a cell's value at offset 16");
static int ta_is_fparam(const SpTraceIR *ir, SpTIRValue v) {
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].dst == v) return ir->inst[i].op == SP_TIR_PARAM && ir->inst[i].a != 0U;
    return 0;
}
static int ta_is_invariant_mem(const SpTraceIR *ir, SpTIRValue phi_dst) {
    const SpTIRInst *phi = trace_def(ir, phi_dst);
    int uses = 0;
    if (phi == NULL || phi->op != SP_TIR_PHI || phi->b != phi->dst) return 0;
    if (phi != NULL && phi->b == phi->dst && phi->type == SP_TIR_T_REF && phi->aux == 0U) {
        /* a loop-invariant reference (a class or function called in the loop) that only identity guards read */
        size_t head = 0U;
        while (head < ir->count && !(ir->inst[head].op >= SP_TIR_ICMP_EQ && ir->inst[head].op <= SP_TIR_FCMP_GE && !ta_is_entry_cmp(ir, head))) head++;
        for (size_t i = 0U; i < ir->count; i++) {
            const SpTIRInst *in = &ir->inst[i];
            if (in->a != phi_dst && in->b != phi_dst && in->aux != phi_dst) continue;
            if (in->op == SP_TIR_PHI) { if (in != phi && (in->a == phi_dst || in->b == phi_dst)) return 0; continue; }
            if (in->a == phi_dst || in->b == phi_dst || ((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && in->aux == phi_dst)) {
                if (in->op == SP_TIR_CGUARD && in->aux == 1U && in->a == phi_dst) uses++;
#if SP_JIT_X86
                else if (i < head && in->a == phi_dst && ((in->op == SP_TIR_CGUARD && in->aux >= 7U && in->aux <= 10U) || (in->op == SP_TIR_UCELL && in->imm == TIR_TAB_RUN))) uses++;   /* a table only the entry looks at */
#endif
                else return 0;
            }
        }
        return uses > 0;
    }
    if (phi == NULL || phi->b != phi->dst || phi->type != SP_TIR_T_I64 || ta_is_fparam(ir, phi->a)) return 0;
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->a != phi_dst && in->b != phi_dst && in->aux != phi_dst) continue;
        const int arith = in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_IMUL ||
                          (in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_ICMP_GE);
        if (in->op == SP_TIR_PHI) { if (in != phi && (in->b == phi_dst || in->a == phi_dst)) return 0; continue; }
        if (in->a == phi_dst && in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_ICMP_GE && ta_is_entry_cmp(ir, (size_t)(in - ir->inst)) &&
            ta_is_folded(ir, in->b)) { uses++; continue; }   /* the entry guard reads the slot directly */
        if (in->a == phi_dst && SP_JIT_X86 && in->op == SP_TIR_CGUARD && in->aux == 11U) { uses++; continue; }
        if (in->a == phi_dst || ((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && in->aux == phi_dst)) return 0;
        if (in->b == phi_dst) {
            if (!arith && !(in->op == SP_TIR_CGUARD && in->aux == 2U) && !(SP_JIT_X86 && ((in->op == SP_TIR_CGUARD && (in->aux == 9U || in->aux == 10U)) || (in->op == SP_TIR_UCELL && in->imm == TIR_TAB_ADDR)))) return 0;
            uses++;
        }
    }
    return uses > 0;
}
#if SP_JIT_X86
static int ta_alu_mem(TraceAsm *a, uint8_t reg, uint8_t opcode, uint32_t slot) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)(slot * 16U + 8U);
    p.b[0] = (uint8_t)(0x49U | (reg >= 8U ? 0x04U : 0U));
    p.b[1] = opcode;
    p.b[2] = (uint8_t)(0x84U | ((reg & 7U) << 3));
    return ta_stencil(a, ST_tr_alu_mem, &p);
}
#endif
#if SP_JIT_X86
static int ta_imul_mem(TraceAsm *a, uint8_t reg, uint32_t slot) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)(slot * 16U + 8U);
    p.b[0] = (uint8_t)(0x49U | (reg >= 8U ? 0x04U : 0U));
    p.b[2] = (uint8_t)(0x84U | ((reg & 7U) << 3));
    return ta_stencil(a, ST_tr_imul_mem, &p);
}
#endif
/* ---- array element access (ALOAD / ASTORE): see the stencils tr_ab_* ------------------------------------------------------ */
#if SP_JIT_X86
static int ta_ab_bounds(TraceAsm *a, uint8_t ra, uint8_t rb) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (rb >= 8U ? 0x04U : 0U) | (ra >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0x80U | ((rb & 7U) << 3) | (ra & 7U));
    return ta_stencil(a, ST_tr_ab_bounds, &p);
}
#endif
#if SP_JIT_X86
static int ta_ab_addr(TraceAsm *a, uint8_t ra, uint8_t rb) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x49U | (rb >= 8U ? 0x04U : 0U));
    p.b[1] = (uint8_t)(0xc0U | ((rb & 7U) << 3) | 2U);
    p.b[2] = (uint8_t)(0x4cU | (ra >= 8U ? 0x01U : 0U));
    p.b[3] = (uint8_t)(0x90U | (ra & 7U));
    return ta_stencil(a, ST_tr_ab_addr, &p);
}
#endif
#if SP_JIT_X86
static int ta_ab_tag(TraceAsm *a, uint8_t tag) {
    TracePatch p = ta_patch();
    p.b[0] = tag;
    return ta_stencil(a, ST_tr_ab_tag, &p);
}
#endif
#if SP_JIT_X86
static int ta_ab_load(TraceAsm *a, uint8_t dst) {
    TracePatch p = ta_patch();
    if (ta_isx(dst)) return ta_sse_r10(a, 0x10U, (uint8_t)(dst - TA_XBASE));
    p.b[0] = (uint8_t)(0x49U | (dst >= 8U ? 0x04U : 0U));
    p.b[1] = (uint8_t)(0x42U | ((dst & 7U) << 3));
    return ta_stencil(a, ST_tr_ab_load, &p);
}
#endif
/* packed arrays (see SArray): bool / int / float elements are 8-byte payloads and the array's note is their type */
/* dst / src <-> items[rb] of the packed array in ra: r10 = the data pointer, then one scaled-index access */
#if SP_JIT_X86
static int ta_pk_access(TraceAsm *a, uint8_t ra, uint8_t rb, uint8_t reg, int store) {
    TracePatch p = ta_patch(), q = ta_patch();
    p.b[0] = (uint8_t)(0x4cU | (ra >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0x90U | (ra & 7U));
    if (!ta_stencil(a, ST_tr_pk_ldp, &p)) return 0;
    const uint8_t sib = (uint8_t)(0xc0U | ((rb & 7U) << 3) | 2U);
    if (ta_isx(reg)) {
        const uint8_t x = (uint8_t)(reg - TA_XBASE);
        q.b[0] = 0xf2U; q.b[1] = (uint8_t)(0x41U | (x >= 8U ? 4U : 0U) | (rb >= 8U ? 2U : 0U)); q.b[2] = store ? 0x11U : 0x10U;
        q.b[3] = (uint8_t)(((x & 7U) << 3) | 4U); q.b[4] = sib;
        return ta_stencil(a, ST_tr_sse_r10x8, &q);
    }
    q.b[0] = (uint8_t)(0x49U | (reg >= 8U ? 4U : 0U) | (rb >= 8U ? 2U : 0U)); q.b[1] = store ? 0x89U : 0x8bU;
    q.b[2] = (uint8_t)(((reg & 7U) << 3) | 4U); q.b[3] = sib;
    return ta_stencil(a, ST_tr_pk_x8, &q);
}
#endif
/* leave (deoptimise) when the array in ra is packed / when its note is not `tag` */
#if SP_JIT_X86
static int ta_xt_notpacked(TraceAsm *a, uint8_t ra) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x44U | (ra >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0x50U | (ra & 7U));   /* mod 01, reg r10 (010), rm ra */
    p.target = TA_DEOPT;
    return ta_stencil(a, ST_tr_xt_notpacked, &p);
}
#endif
#if SP_JIT_X86
static int ta_xt_is(TraceAsm *a, uint8_t ra, uint8_t tag) {
    TracePatch xp = ta_patch();
    xp.b[0] = (uint8_t)(0x40U | (ra >= 8U ? 0x01U : 0U));
    xp.b[1] = (uint8_t)(0x78U | (ra & 7U));
    xp.b[2] = tag;
    return ta_stencil(a, ST_tr_xt_guard, &xp) && ta_jcc(a, 0x85U, TA_DEOPT);
}
#endif
#if SP_JIT_X86
static int ta_note_store(TraceAsm *a, uint8_t ra, uint8_t tag) {   /* the array's element-type note, before a store of type `tag` */
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x40U | (ra >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0x78U | (ra & 7U));
    p.b[2] = tag;
    p.b[3] = (uint8_t)(0x40U | (ra & 7U));
    return ta_stencil(a, ST_tr_note_store, &p);
}
#endif
#if SP_JIT_X86
static int ta_ab_store(TraceAsm *a, uint8_t tag, uint8_t src) {
    TracePatch p = ta_patch();
    TracePatch q = ta_patch();
    p.h[0] = (int32_t)tag;
    if (ta_isx(src)) return ta_stencil(a, ST_tr_ab_store_tag, &p) && ta_sse_r10(a, 0x11U, (uint8_t)(src - TA_XBASE));
    q.b[0] = (uint8_t)(0x49U | (src >= 8U ? 0x04U : 0U));
    q.b[1] = (uint8_t)(0x42U | ((src & 7U) << 3));
    return ta_stencil(a, ST_tr_ab_store_tag, &p) && ta_stencil(a, ST_tr_ab_store_val, &q);
}
#endif
/* ---- instance fields (FLOAD / FSTORE / CGUARD): [object + L_SINST_SLOTS + 16 * slot]: tag, then the payload 8 bytes later ---- */
static uint8_t ta_rex(uint8_t reg, uint8_t base) {
    return (uint8_t)(0x48U | (reg >= 8U ? 0x04U : 0U) | (base >= 8U ? 0x01U : 0U));
}
#if SP_JIT_X86
static int ta_field_tagcmp(TraceAsm *a, uint8_t ra, uint32_t slot, uint8_t tag) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)slot;
    p.b[0] = ta_rex(0U, ra); p.b[1] = (uint8_t)(0xb8U | (ra & 7U)); p.b[2] = tag;
    return ta_stencil(a, ST_tr_obj_tagcmp, &p);
}
#endif
#if SP_JIT_X86
static int ta_field_load(TraceAsm *a, uint8_t dst, uint8_t ra, uint32_t slot) {
    TracePatch p = ta_patch();
    if (ta_isx(dst)) return ta_sse_base(a, 0x10U, (uint8_t)(dst - TA_XBASE), ra, slot + 8U);
    p.h[0] = (int32_t)(slot + 8U);
    p.b[0] = ta_rex(dst, ra); p.b[1] = (uint8_t)(0x80U | ((dst & 7U) << 3) | (ra & 7U));
    return ta_stencil(a, ST_tr_mem_load, &p);
}
#endif
#if SP_JIT_X86
static int ta_field_num(TraceAsm *a, uint8_t dst, uint8_t ra, uint32_t slot) {   /* dst = the number there as a float, whichever kind it is; anything else deoptimises */
    const uint8_t x = ta_isx(dst) ? (uint8_t)(dst - TA_XBASE) : 0U;
    size_t other, over;
    TracePatch p = ta_patch();
    if (!ta_field_tagcmp(a, ra, slot, (uint8_t)T_FLOAT) || a->len + 2U > sizeof a->bytes) return 0;
    a->bytes[a->len] = 0x75U; other = a->len + 2U; a->len += 2U;                       /* jne */
    if (!ta_sse_base(a, 0x10U, x, ra, slot + 8U) || a->len + 2U > sizeof a->bytes) return 0;
    a->bytes[a->len] = 0xebU; over = a->len + 2U; a->len += 2U;                        /* jmp */
    a->bytes[other - 1U] = (uint8_t)(a->len - other);
    p.h[0] = (int32_t)(slot + 8U);
    p.b[0] = 0xf2U;
    p.b[1] = (uint8_t)(0x48U | (x >= 8U ? 4U : 0U) | (ra >= 8U ? 1U : 0U));
    p.b[2] = 0x2aU;                                                                    /* cvtsi2sd xmm, qword [ra + slot + 8] */
    p.b[3] = (uint8_t)(0x80U | ((x & 7U) << 3) | (ra & 7U));
    if (!ta_field_tagcmp(a, ra, slot, (uint8_t)T_INT) || !ta_jcc(a, 0x85U, TA_DEOPT) || !ta_sse_rr(a, 0x66U, 0x57U, x, x, 0) || !ta_stencil(a, ST_tr_sse_base, &p)) return 0;
    if (a->len - over > 127U) return 0;
    a->bytes[over - 1U] = (uint8_t)(a->len - over);
    return ta_isx(dst) || ta_movq_gx(a, dst, x);
}
static int ta_field_store(TraceAsm *a, uint8_t src, uint8_t ra, uint32_t slot, uint8_t tag) {
    TracePatch p = ta_patch(), q = ta_patch();
    p.h[0] = (int32_t)slot; p.h[1] = (int32_t)tag;
    p.b[0] = ta_rex(0U, ra); p.b[1] = (uint8_t)(0x80U | (ra & 7U));
    q.h[0] = (int32_t)(slot + 8U);
    if (ta_isx(src)) return ta_stencil(a, ST_tr_mem_store_tag, &p) && ta_sse_base(a, 0x11U, (uint8_t)(src - TA_XBASE), ra, slot + 8U);
    q.b[0] = ta_rex(src, ra); q.b[1] = (uint8_t)(0x80U | ((src & 7U) << 3) | (ra & 7U));
    return ta_stencil(a, ST_tr_mem_store_tag, &p) && ta_stencil(a, ST_tr_mem_store_val, &q);
}
#endif
/* allocation for traces: no collection here (registers hold unrooted references); the back edge checks vm->bytes and leaves the
 * trace, and jit_trace_site collects once the frame is consistent again */
static void *trace_new_inst(VM *vm, SClass *k) {
    SInstance *ci = vm_new_instance(vm, k);
    if (k->dflt)
        for (int i = 0; i < ci->nslots; i++) ci->slots[i] = k->dflt[i];
    return ci;
}
/* The keys of a table: what TIR_TAB_SHAPE compares, or (built) what a table literal of a trace has when it is made after all;
 * a NULL key: the entry of a list, k + 1. */
#define TRACE_LIT_MAX 16U   /* values of a literal a trace keeps apart; one with names is built with at most SP_TABLE_SMALL (no index is made) */
struct TraceShape { struct TraceShape *next; unsigned n; int built; const SString *key[TRACE_LIT_MAX]; STable *meta; uint32_t names; };
static void *trace_new_table(VM *vm, const struct TraceShape *s) {   /* the values follow (FSTORE); the entries always live in the table's own block */
    STable *t = new_obj(vm, sizeof *t + (size_t)s->n * sizeof(TEntry), T_TABLE, 1);
    if (s->n != 0U) {
        t->h.icap = (uint8_t)s->n;
        t->ents = (TEntry *)(void *)(t + 1);
        t->cap = t->nent = t->count = (int64_t)s->n;
        t->version = s->n;
        if (s->key[0] != NULL) for (unsigned k = 0U; k < s->n; k++) t->ents[k].key = v_obj(T_STRING, (void *)(uintptr_t)s->key[k]);
        else {
            for (unsigned k = 0U; k < s->n; k++) t->ents[k].key = v_int((int64_t)k + 1);
            t->run = 2U;   /* a run that starts at 1 */
        }
    }
    t->meta = s->meta;
    t->names = s->names;
    return t;
}
#if SP_JIT_X86
static int ta_new_inst(TraceAsm *a, uint8_t dst, uint64_t cls, int table) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)(-(ptrdiff_t)offsetof(VM, ileft));
    p.q = cls;
    return ta_reg_imm(a, 10U, table ? (uint64_t)(uintptr_t)&trace_new_table : (uint64_t)(uintptr_t)&trace_new_inst) && ta_stencil(a, ST_tr_new_inst, &p) &&
           ta_reg_mov(a, dst, 10U);   /* it never fails: out of memory ends the program */
}
#endif
#if SP_JIT_X86
static int ta_new_inst_raw(TraceAsm *a, uint64_t cls, int table) {   /* r10 = a new instance or table (flags: zero when the allocation failed) */
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)(-(ptrdiff_t)offsetof(VM, ileft));
    p.q = cls;
    return ta_reg_imm(a, 10U, table ? (uint64_t)(uintptr_t)&trace_new_table : (uint64_t)(uintptr_t)&trace_new_inst) && ta_stencil(a, ST_tr_new_inst, &p);
}
#endif
/* the float registers (bit n: xmm n) whose values the instructions after i still need */
static uint32_t ta_live_floats(const SpTraceIR *ir, const uint8_t *regs, size_t i) {
    uint32_t m = 0U;
    size_t loop = ir->count;
    for (size_t k = 0U; k < ir->count && loop == ir->count; k++) if (ir->inst[k].op >= SP_TIR_ICMP_EQ && ir->inst[k].op <= SP_TIR_FCMP_GE) loop = k;
    for (size_t k = 0U; k < ir->count; k++) {
        const SpTIRInst *d = &ir->inst[k];
        const int keep = d->op == SP_TIR_PHI || d->op == SP_TIR_PARAM || k < loop;   /* lives round the loop */
        if (d->dst == 0U || regs[d->dst] < TA_XBASE || regs[d->dst] >= 32U || (!keep && k > i)) continue;
        int need = keep;
        for (size_t u = 0U; u < ir->count && !need; u++) {
            const SpTIRInst *q = &ir->inst[u];
            if (u < i && q->op != SP_TIR_FSTORE && q->op != SP_TIR_ASTORE) continue;   /* a store in front of i may still be waiting for the end of the iteration */
            need = q->a == d->dst || q->b == d->dst || ((q->op == SP_TIR_FSTORE || q->op == SP_TIR_ASTORE) && q->aux == d->dst);
        }
        for (size_t u = 0U; u < ir->count && !need; u++) need = ir->inst[u].op == SP_TIR_PHI && ir->inst[u].b == d->dst;
        if (need) m |= 1U << (regs[d->dst] - TA_XBASE);
    }
    return m;
}
/* skip what follows while the first turn of the loop has not been completed (the budget is still what it was at entry); ta_skip_end patches *at */
static int ta_skip_first_turn(TraceAsm *a, size_t *at) {
#if SP_JIT_X86
    static const uint8_t c[10] = {0x4dU, 0x3bU, 0x5dU, 0x00U, 0x0fU, 0x84U, 0U, 0U, 0U, 0U};   /* cmp r11, [r13]; je ... */
    if (a->failed || a->len + sizeof c > sizeof a->bytes) return 0;
    memcpy(a->bytes + a->len, c, sizeof c);
    a->len += sizeof c;
#else
    if (!ta64_mem(a, 0, 10U, TA64_BP, 0) || !ta64_e(a, 0xEB0B015Fu) || !ta64_e(a, 0x54000000u)) return 0;   /* cmp x10, x11; b.eq ... */
#endif
    *at = a->len - 4U;
    return 1;
}
static void ta_skip_end(TraceAsm *a, size_t at) {
#if SP_JIT_X86
    const uint32_t w = (uint32_t)(a->len - at - 4U);
#else
    const uint32_t w = 0x54000000u | ((uint32_t)((a->len - at) / 4U) << 5);
#endif
    memcpy(a->bytes + at, &w, 4U);
}
/* the float registers of a mask, saved (or loaded back) around a call in the middle of a trace; the flags survive */
#if SP_JIT_X86
static int ta_raw_bytes(TraceAsm *a, const uint8_t *b, size_t n);
static int ta_float_some(TraceAsm *a, int save, uint32_t m) {
    unsigned n = 0U;
    const unsigned total = ((unsigned)__builtin_popcount(m) + 1U) / 2U * 16U;
    const uint8_t mv[8] = {0x48U, 0x8dU, 0xa4U, 0x24U, (uint8_t)(save ? 0U - total : total), save ? 0xffU : 0U, save ? 0xffU : 0U, save ? 0xffU : 0U};   /* lea rsp, [rsp -/+ total] */
    if (m == 0U) return 1;
    if (save && !ta_raw_bytes(a, mv, sizeof mv)) return 0;
    for (unsigned x = 0U; x < 16U; x++) {   /* movsd */
        if (!(m >> x & 1U)) continue;
        const uint8_t o[7] = {0xf2U, (uint8_t)(x >= 8U ? 0x44U : 0x40U), 0x0fU, save ? 0x11U : 0x10U, (uint8_t)(0x44U | ((x & 7U) << 3)), 0x24U, (uint8_t)(8U * n++)};
        if (!ta_raw_bytes(a, o, sizeof o)) return 0;
    }
    return save || ta_raw_bytes(a, mv, sizeof mv);
}
#else
static int ta_float_regs(TraceAsm *a, int save);
static int ta_float_some(TraceAsm *a, int save, uint32_t m) { return m == 0U || ta_float_regs(a, save); }
#endif
/* Every register that holds floats, saved (or loaded back) around the call that allocates: the C function may use them all. Only on the way out of
 * a trace, so nothing is spared; the flags survive. */
#if SP_JIT_X86
static int ta_float_regs(TraceAsm *a, int save) {
    static const uint8_t down[8] = {0x48U, 0x8dU, 0xa4U, 0x24U, 0x20U, 0xffU, 0xffU, 0xffU}, up[8] = {0x48U, 0x8dU, 0xa4U, 0x24U, 0xe0U, 0U, 0U, 0U};   /* lea rsp, [rsp -/+ 224] */
    if (save && !ta_raw_bytes(a, down, sizeof down)) return 0;
    for (unsigned x = 2U; x < 16U; x++) {   /* movups */
        const uint8_t o[9] = {(uint8_t)(x >= 8U ? 0x44U : 0x40U), 0x0fU, save ? 0x11U : 0x10U, (uint8_t)(0x84U | ((x & 7U) << 3)), 0x24U, (uint8_t)(16U * (x - 2U)), 0U, 0U, 0U};
        if (!ta_raw_bytes(a, o, sizeof o)) return 0;
    }
    return save || ta_raw_bytes(a, up, sizeof up);
}
#else
static int ta_float_regs(TraceAsm *a, int save) {   /* d8 .. d15 are the callee's to preserve */
    if (save && !ta64_e(a, 0xD100C3FFu)) return 0;                                                                                       /* sub sp, sp, #48 */
    for (unsigned d = 2U; d < 8U; d += 2U) if (!ta64_e(a, (save ? 0x6D000000u : 0x6D400000u) | ((d - 2U) << 15) | ((d + 1U) << 10) | (31U << 5) | d)) return 0;   /* stp / ldp */
    return save || ta64_e(a, 0x9100C3FFu);                                                                                               /* add sp, sp, #48 */
}
#endif
/* A loop variable whose object is sunk leaves the trace: build the object. Until the first turn is over the variable still holds the
 * object it had at entry, which other names may refer to: it stays. */
static int ta_materialize(const SpTraceIR *ir, const uint8_t *regs, SpTIRValue object, uint32_t slot, TraceAsm *a) {
    uint64_t cls = 0U;
    size_t skip = 0U;
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].dst == object && ir->inst[i].op == SP_TIR_PHI) cls = ir->inst[i].imm;
    if (cls == 0U || !ta_skip_first_turn(a, &skip) || !ta_float_regs(a, 1) || !ta_new_inst_raw(a, cls & ~UINT64_C(1), (int)(cls & 1U)) || !ta_float_regs(a, 0)) return 0;
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *vf = &ir->inst[i];
        if (vf->op != SP_TIR_VFIELD || vf->a != object) continue;
        if (vf->b > ir->nvalues || (regs[vf->b] >= 16U && !ta_isx(regs[vf->b])) || !ta_field_store(a, regs[vf->b], 10U, vf->aux, (uint8_t)vf->imm)) return 0;
    }
    if (!ta_local_store_reg(a, slot, 10U)) return 0;
    ta_skip_end(a, skip);
    return 1;
}
#if SP_JIT_X86
static int ta_push(TraceAsm *a, uint8_t reg) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x40U | (reg >= 8U ? 0x01U : 0U));
    p.b[1] = (uint8_t)(0x50U | (reg & 7U));
    return ta_stencil(a, ST_tr_push, &p);
}
#endif
#if SP_JIT_X86
/* op reg, [base + disp8] with 64-bit operands (reg = the opcode extension for the immediate forms, whose byte follows) */
static int ta_op_mem8(TraceAsm *a, uint8_t op, uint8_t reg, uint8_t base, uint32_t disp, int imm) {
    if (disp > 127U || a->len + 6U > sizeof a->bytes) return 0;
    a->bytes[a->len++] = (uint8_t)(0x48U | (reg >= 8U ? 0x04U : 0U) | (base >= 8U ? 0x01U : 0U));
    a->bytes[a->len++] = op;
    a->bytes[a->len++] = (uint8_t)(0x40U | ((reg & 7U) << 3) | (base & 7U));
    if ((base & 7U) == 4U) a->bytes[a->len++] = 0x24U;
    a->bytes[a->len++] = (uint8_t)disp;
    if (imm >= 0) a->bytes[a->len++] = (uint8_t)imm;
    return 1;
}
/* The entry of integer key rb in the table ra when the table is a run (table_run: its position is computed) and the value there is an integer:
 * dst = the value. Anything else falls through to the code that follows; *over is then to be patched to its end. */
static int ta_run_cmp(TraceAsm *a, uint8_t ra, unsigned v) {   /* cmp dword [ra + run], v */
    if (a->len + 6U > sizeof a->bytes || v > 127U || L_TAB_RUN > 127) return 0;
    a->bytes[a->len++] = (uint8_t)(0x40U | (ra >= 8U ? 1U : 0U));
    a->bytes[a->len++] = 0x83U;
    a->bytes[a->len++] = (uint8_t)(0x78U | (ra & 7U));
    if ((ra & 7U) == 4U) a->bytes[a->len++] = 0x24U;
    a->bytes[a->len++] = (uint8_t)L_TAB_RUN;
    a->bytes[a->len++] = (uint8_t)v;
    return 1;
}
static int ta_run_access(TraceAsm *a, uint8_t ra, uint8_t rb, uint8_t reg, size_t *over) {
    static const uint8_t cc[4] = {0x74U, 0U, 0x73U, 0x75U};
    size_t at[4];
    for (unsigned k = 0U; k < 4U; k++) {
        int ok = 0;
        if (k == 1U) continue;
        switch (k) {
        case 0U: ok = ta_run_cmp(a, ra, 0U); break;
        case 2U: ok = ta_op_mem8(a, 0x8bU, 10U, ra, L_TAB_ENTS, -1) && ta_op_mem8(a, 0x8bU, 10U, 10U, 8U, -1) && ta_reg_neg(a, 10U) &&
                      ta_reg_binop(a, 10U, rb, 0x01U) && ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_NENT, -1); break;
        case 3U: ok = ta_shift_imm(a, 10U, 4U, 5U) && ta_op_mem8(a, 0x03U, 10U, ra, L_TAB_ENTS, -1) && ta_op_mem8(a, 0x83U, 7U, 10U, 16U, T_INT); break;
        default: break;
        }
        if (!ok || a->len + 2U > sizeof a->bytes) return 0;
        a->bytes[a->len] = cc[k]; at[k] = a->len + 2U; a->len += 2U;
    }
    if (!ta_op_mem8(a, 0x8bU, reg, 10U, 24U, -1) || a->len + 5U > sizeof a->bytes) return 0;
    a->bytes[a->len] = 0xe9U;
    *over = a->len + 1U;
    memset(&a->bytes[a->len + 1U], 0, 4U);
    a->len += 5U;
    for (unsigned k = 0U; k < 4U; k++) if (k != 1U) a->bytes[at[k] - 1U] = (uint8_t)(a->len - at[k]);
    return 1;
}
static int ta_far(TraceAsm *a, size_t *at);
static int ta_lea_imm(TraceAsm *a, uint8_t dst, uint8_t ra, int32_t imm);
/* r10 = the entry of the table ra for the integer key rb, looked for where the recorded table had it (SpTIRInst.d): a list next to a few fields. Its value has
 * the type `tag`; anything else goes to slow[]. */
static int ta_near_entry(TraceAsm *a, uint8_t ra, uint8_t rb, int32_t d, uint8_t tag, size_t slow[4]) {
    static const uint8_t cc[4] = {0x73U, 0x75U, 0x75U, 0x75U};
    for (unsigned k = 0U; k < 4U; k++) {
        const int ok = k == 0U ? ta_lea_imm(a, 10U, rb, (d - 1) / 2) && ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_NENT, -1) :
            k == 1U ? ta_shift_imm(a, 10U, 4U, 5U) && ta_op_mem8(a, 0x03U, 10U, ra, L_TAB_ENTS, -1) && ta_op_mem8(a, 0x3bU, rb, 10U, 8U, -1) :
            ta_op_mem8(a, 0x83U, 7U, 10U, k == 2U ? 0U : 16U, k == 2U ? T_INT : tag);
        if (!ok || a->len + 2U > sizeof a->bytes) return 0;
        a->bytes[a->len] = cc[k]; slow[k] = a->len + 2U; a->len += 2U;
    }
    return 1;
}
static int ta_near_end(TraceAsm *a, const size_t slow[4], size_t *over) {   /* the short way ends here: over the long one, which begins */
    if (!ta_far(a, over)) return 0;
    for (unsigned k = 0U; k < 4U; k++) a->bytes[slow[k] - 1U] = (uint8_t)(a->len - slow[k]);
    return 1;
}
/* dst = the value under integer key rb in the table ra: a table without an index whose entry for the key is where the first key says (table_run,
 * or a small one). Anything else, and a value of another type, deoptimises. */
static int ta_run_load(TraceAsm *a, uint8_t ra, uint8_t rb, uint8_t dst, uint8_t tag) {
    return ta_op_mem8(a, 0x83U, 7U, ra, L_TAB_IDX, 0) && ta_jcc(a, 0x85U, TA_DEOPT) && ta_op_mem8(a, 0x83U, 7U, ra, L_TAB_NENT, 0) && ta_jcc(a, 0x84U, TA_DEOPT) &&
           ta_op_mem8(a, 0x8bU, 10U, ra, L_TAB_ENTS, -1) && ta_op_mem8(a, 0x8bU, 10U, 10U, 8U, -1) && ta_reg_neg(a, 10U) && ta_reg_binop(a, 10U, rb, 0x01U) &&
           ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_NENT, -1) && ta_jcc(a, 0x83U, TA_DEOPT) && ta_shift_imm(a, 10U, 4U, 5U) && ta_op_mem8(a, 0x03U, 10U, ra, L_TAB_ENTS, -1) &&
           ta_op_mem8(a, 0x3bU, rb, 10U, 8U, -1) && ta_jcc(a, 0x85U, TA_DEOPT) && ta_op_mem8(a, 0x83U, 7U, 10U, 0U, T_INT) && ta_jcc(a, 0x85U, TA_DEOPT) &&
           (tag == ((uint8_t)T_FLOAT | TIR_NUM) ? ta_field_num(a, dst, 10U, 16U) :
            ta_op_mem8(a, 0x83U, 7U, 10U, 16U, tag) && ta_jcc(a, 0x85U, TA_DEOPT) && ta_field_load(a, dst, 10U, 16U));
}
static int ta_op_mem32(TraceAsm *a, uint8_t op, uint8_t reg, uint8_t base, uint32_t disp);
static int ta_run_is(TraceAsm *a, uint8_t ra, int64_t first) {   /* leaves unless the table is a run from this key on */
    return first >= 0 && first <= 100 && ta_run_cmp(a, ra, (unsigned)first + 1U) && ta_jcc(a, 0x85U, TA_DEOPT);
}
/* the same where the table was shown to hold consecutive keys from `first` on (CGUARD 7) */
static int ta_run_load_fast(TraceAsm *a, const SpTraceIR *ir, const SpTIRInst *in, uint8_t ra, uint8_t rb, uint8_t dst) {
    const uint8_t tag = (uint8_t)in->imm;
    const int64_t first = in->aux >> 8;
    int64_t k = 0;
    uint32_t at = 16U;
    if (ta_const_i64(ir, in->b, &k) && ta_run_const(in, k)) {
        const uint32_t e = (uint32_t)(k - first);
        if (!ta_op_mem32(a, 0x81U, 7U, ra, L_TAB_NENT) || a->len + 4U > sizeof a->bytes) return 0;   /* cmp qword [ra + nent], e */
        memcpy(&a->bytes[a->len], &e, 4U);
        a->len += 4U;
        if (!ta_jcc(a, 0x86U, TA_DEOPT) || !ta_op_mem8(a, 0x8bU, 10U, ra, L_TAB_ENTS, -1)) return 0;
        at += e * 32U;
    } else if (rb >= 16U || !ta_reg_mov(a, 10U, rb) || (first != 0 && !ta_alu_imm(a, 10U, 5U, (int32_t)first)) || !ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_NENT, -1) ||
               !ta_jcc(a, 0x83U, TA_DEOPT) || !ta_shift_imm(a, 10U, 4U, 5U) || !ta_op_mem8(a, 0x03U, 10U, ra, L_TAB_ENTS, -1)) return 0;
    return tag == ((uint8_t)T_FLOAT | TIR_NUM) ? ta_field_num(a, dst, 10U, at) : ta_field_tagcmp(a, 10U, at, tag) && ta_jcc(a, 0x85U, TA_DEOPT) && ta_field_load(a, dst, 10U, at);
}
static int ta_op_mem32(TraceAsm *a, uint8_t op, uint8_t reg, uint8_t base, uint32_t disp) {
    if (a->len + 8U > sizeof a->bytes) return 0;
    a->bytes[a->len++] = (uint8_t)(0x48U | (reg >= 8U ? 0x04U : 0U) | (base >= 8U ? 0x01U : 0U));
    a->bytes[a->len++] = op;
    a->bytes[a->len++] = (uint8_t)(0x80U | ((reg & 7U) << 3) | (base & 7U));
    if ((base & 7U) == 4U) a->bytes[a->len++] = 0x24U;
    memcpy(&a->bytes[a->len], &disp, 4U);
    a->len += 4U;
    return 1;
}
/* dst = the entry array of the table ra, whose entry e holds the string `key` */
/* `have`: dst holds the entries' address already and the table is known to be long enough; `most`: the highest entry this address is used for */
static int ta_tents(TraceAsm *a, uint8_t dst, uint8_t ra, uint32_t e, uint32_t most, uint64_t key, int have) {
    if (have) return ta_field_tagcmp(a, dst, e * 32U, T_STRING) && ta_jcc(a, 0x85U, TA_DEOPT) && ta_reg_imm(a, 10U, key) && ta_op_mem32(a, 0x3bU, 10U, dst, e * 32U + 8U) && ta_jcc(a, 0x85U, TA_DEOPT);
    if (!ta_op_mem32(a, 0x81U, 7U, ra, L_TAB_NENT) || a->len + 4U > sizeof a->bytes) return 0;   /* cmp qword [ra + nent], e */
    memcpy(&a->bytes[a->len], &most, 4U);
    a->len += 4U;
    return ta_jcc(a, 0x86U, TA_DEOPT) && ta_op_mem8(a, 0x8bU, dst, ra, L_TAB_ENTS, -1) && ta_field_tagcmp(a, dst, e * 32U, T_STRING) && ta_jcc(a, 0x85U, TA_DEOPT) &&
           ta_reg_imm(a, 10U, key) && ta_op_mem32(a, 0x3bU, 10U, dst, e * 32U + 8U) && ta_jcc(a, 0x85U, TA_DEOPT);
}
static void ta_run_end(TraceAsm *a, size_t over) { const int32_t d = (int32_t)(a->len - (over + 4U)); memcpy(&a->bytes[over], &d, sizeof d); }
#endif
/* dst = byte `rb` of the string in ra; an index outside 0 .. len-1 deoptimises */
#if SP_JIT_X86
static int ta_sload(TraceAsm *a, uint8_t dst, uint8_t ra, uint8_t rb) {
    TracePatch lp = ta_patch(), dp = ta_patch(), sp = ta_patch();
    lp.b[0] = (uint8_t)(0x44U | (ra >= 8U ? 0x01U : 0U));
    lp.b[1] = (uint8_t)(0x90U | (ra & 7U));
    dp.b[0] = (uint8_t)(0x4cU | (ra >= 8U ? 0x01U : 0U));
    dp.b[1] = (uint8_t)(0x90U | (ra & 7U));
    sp.b[0] = (uint8_t)(0x41U | (dst >= 8U ? 0x04U : 0U) | (rb >= 8U ? 0x02U : 0U));
    sp.b[1] = (uint8_t)(((dst & 7U) << 3) | 4U);
    sp.b[2] = (uint8_t)(((rb & 7U) << 3) | 2U);
    return ta_stencil(a, ST_tr_sstr_len, &lp) && ta_reg_binop(a, rb, 10U, 0x39U) && ta_jcc(a, 0x83U, TA_DEOPT) &&
           ta_stencil(a, ST_tr_sstr_dp, &dp) && ta_stencil(a, ST_tr_sload, &sp);
}
#endif
#if SP_JIT_X86
static int ta_leaf_call(TraceAsm *a, uint8_t dst, uint8_t ra, uint8_t rb, uint64_t fn) {
    TracePatch p = ta_patch();
    p.b[0] = (uint8_t)(0x48U | (dst >= 8U ? 0x04U : 0U));
    p.b[1] = (uint8_t)(0x04U | ((dst & 7U) << 3));
    return ta_push(a, ra) && ta_push(a, rb) && ta_reg_imm(a, 10U, fn) && ta_stencil(a, ST_tr_leaf_call, &p) && ta_jcc(a, 0x85U, TA_DEOPT);
}
#endif
#if SP_JIT_X86
static int ta_gc_check(TraceAsm *a) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)((ptrdiff_t)offsetof(VM, bytes) - (ptrdiff_t)offsetof(VM, ileft));
    p.h[1] = (int32_t)((ptrdiff_t)offsetof(VM, gc_next) - (ptrdiff_t)offsetof(VM, ileft));
    return ta_stencil(a, ST_tr_gc_check, &p) && ta_jcc(a, 0x83U, TA_BUDGET);
}
#endif
/* dst = [ra + off] (a raw 64-bit load) */
#if SP_JIT_X86
static int ta_mem_load(TraceAsm *a, uint8_t dst, uint8_t ra, uint32_t off) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)off;
    p.b[0] = ta_rex(dst, ra); p.b[1] = (uint8_t)(0x80U | ((dst & 7U) << 3) | (ra & 7U));
    return ta_stencil(a, ST_tr_mem_load, &p);
}
#endif
#if SP_JIT_X86
/* dst = the function the trace's loop is in: vm->frames[vm->nframes - 1].fn (r13 is &vm->ileft) */
static int ta_own_fn(TraceAsm *a, uint8_t dst) {
    const int32_t n = (int32_t)offsetof(VM, nframes) - (int32_t)offsetof(VM, ileft), f = (int32_t)offsetof(VM, frames) - (int32_t)offsetof(VM, ileft);
    const uint8_t r = dst >= 8U ? 0x04U : 0U, m = (uint8_t)(0x85U | (dst & 7U) << 3);
    _Static_assert(offsetof(Frame, fn) == 0U && sizeof(Frame) < 128U, "Frame");
    if (a->len + 24U > sizeof a->bytes) return 0;
    a->bytes[a->len++] = (uint8_t)(0x49U | r); a->bytes[a->len++] = 0x63U; a->bytes[a->len++] = m; memcpy(a->bytes + a->len, &n, 4U); a->len += 4U;   /* movsxd dst, [r13 + n] */
    if (!ta_imul_imm(a, dst, dst, (int32_t)sizeof(Frame))) return 0;
    if (a->len + 16U > sizeof a->bytes) return 0;
    a->bytes[a->len++] = (uint8_t)(0x49U | r); a->bytes[a->len++] = 0x03U; a->bytes[a->len++] = m; memcpy(a->bytes + a->len, &f, 4U); a->len += 4U;   /* add dst, [r13 + f] */
    a->bytes[a->len++] = (uint8_t)(0x48U | (dst >= 8U ? 5U : 0U)); a->bytes[a->len++] = 0x8bU; a->bytes[a->len++] = (uint8_t)(0x40U | (dst & 7U) << 3 | (dst & 7U));
    if ((dst & 7U) == 4U) a->bytes[a->len++] = 0x24U;
    a->bytes[a->len++] = (uint8_t)(256U - sizeof(Frame));   /* mov dst, [dst - sizeof(Frame)] */
    return 1;
}
#endif
static int ta_ref_guard(TraceAsm *a, uint8_t ra, uint64_t ptr) {
    return ta_reg_imm(a, 10U, ptr) && ta_reg_binop(a, ra, 10U, 0x39U) && ta_jcc(a, 0x85U, a->gl);
}
#if SP_JIT_X86
static int ta_class_guard_to_off(TraceAsm *a, uint8_t ra, uint64_t cls, unsigned target, int32_t off) {
    TracePatch p = ta_patch();
    p.h[0] = off;
    p.b[0] = ta_rex(10U, ra); p.b[1] = (uint8_t)(0x80U | (2U << 3) | (ra & 7U));
    return ta_reg_imm(a, 10U, cls) && ta_stencil(a, ST_tr_cmp_mem_reg, &p) && ta_jcc(a, 0x85U, target);
}
#endif
static int ta_class_guard_to(TraceAsm *a, uint8_t ra, uint64_t cls, unsigned target) { return ta_class_guard_to_off(a, ra, cls, target, (int32_t)L_SINST_CLS); }
static int ta_class_guard(TraceAsm *a, uint8_t ra, uint64_t cls) { return ta_class_guard_to(a, ra, cls, a->gl); }
static uint8_t trace_ir_runtime_type(const SpTraceIR *ir, SpTIRValue value);
/* the tag a stored value carries in the array: from its IR type, or the recorded runtime type of a reference */
static int ta_store_tag(const SpTraceIR *ir, const SpTIRInst *in, uint8_t *tag) {
    switch (in->type) {
    case SP_TIR_T_I64: *tag = (uint8_t)T_INT; return 1;
    case SP_TIR_T_F64: *tag = (uint8_t)T_FLOAT; return 1;
    case SP_TIR_T_BOOL: *tag = (uint8_t)T_BOOL; return 1;
    case SP_TIR_T_REF: *tag = trace_ir_runtime_type(ir, in->aux); return *tag != UINT8_MAX;
    default: return 0;
    }
}
/* The stores of an iteration are performed after its last point that can still deoptimise (a deopt re-runs the iteration, which
 * would apply a store twice): first every bounds check, then every write. */
/* arr.append(v) from a trace: argv[0] = the array, argv[1] = the payload (the type tag comes as an argument). Growing the array allocates but never collects. */
static unsigned trace_arr_append(VM *vm, SpValue *argv, unsigned tag) {
    SpValue v;
    switch ((SpType)tag) {
    case T_INT: v = v_int(argv[1].as.i); break;
    case T_FLOAT: v = v_float(argv[1].as.f); break;
    case T_BOOL: v = v_bool(argv[1].as.b != 0); break;
    case T_NIL: v = v_nil(); break;
    case T_ARRAY: case T_STRING: case T_TABLE: case T_FUNCTION: case T_CLASS: case T_INSTANCE: case T_MODULE:
    case T_ITERATOR: case T_COROUTINE: case T_ERROR: case T_NATIVE: case T_CELL: v = v_obj((SpType)tag, argv[1].as.o); break;
    case T_UNINIT:
    default: return 0U;
    }
    (void)array_push(vm, (SArray *)argv[0].as.o, v);
    return 1U;
}
/* integer-keyed reads and writes of a table from a trace. The reads are leaf calls (rax = the payload, rdx != 0 deoptimises): `hit` expects an
 * integer value under the key, `miss` expects the key to be absent (the insert path of `if t[k] == nil`). */
typedef struct { int64_t v; uint64_t fail; } TrTGet;
static TrTGet tr_tget_hit(const STable *t, int64_t key) {
    TrTGet r = {0, 1U};
    const int64_t ix = table_find_int(t, key);
    if (ix >= 0 && t->ents[ix].val.type == T_INT) { r.v = t->ents[ix].val.as.i; r.fail = 0U; }
    return r;
}
#define TGET_HIT(T) static TrTGet tr_tget_hit_##T(const STable *t, int64_t key) { \
    TrTGet r = {0, 1U}; \
    const int64_t ix = table_find_int(t, key); \
    if (ix >= 0 && t->ents[ix].val.type == T_##T) { r.v = t->ents[ix].val.as.i; r.fail = 0U; } \
    return r; \
}
TGET_HIT(BOOL) TGET_HIT(STRING) TGET_HIT(ARRAY) TGET_HIT(TABLE) TGET_HIT(FUNCTION) TGET_HIT(INSTANCE) TGET_HIT(FLOAT)
#undef TGET_HIT
#if SP_JIT_X86
/* for TIR_SKIPNIL: 0 (never a reference) when there is nothing under the key; a metatable may have something, so that goes to the interpreter */
#define TGET_OPT(T) static TrTGet tr_tget_opt_##T(const STable *t, int64_t key) { \
    TrTGet r = {0, 1U}; \
    const int64_t ix = table_find_int(t, key); \
    if (ix >= 0 && t->ents[ix].val.type == T_##T) { r.v = t->ents[ix].val.as.i; r.fail = 0U; } \
    else if (t->meta == NULL && (ix < 0 || t->ents[ix].val.type == T_NIL)) r.fail = 0U; \
    return r; \
}
TGET_OPT(ARRAY) TGET_OPT(TABLE) TGET_OPT(INSTANCE)
#undef TGET_OPT
static uint64_t tr_tget_opt_helper(uint8_t type) {
    return type == (uint8_t)T_TABLE ? (uint64_t)(uintptr_t)&tr_tget_opt_TABLE : type == (uint8_t)T_INSTANCE ? (uint64_t)(uintptr_t)&tr_tget_opt_INSTANCE :
           type == (uint8_t)T_ARRAY ? (uint64_t)(uintptr_t)&tr_tget_opt_ARRAY : 0U;
}
/* The read whose missing entry may skip the rest of the iteration, or SIZE_MAX.  Skipping is sound only when the end of the iteration needs nothing
 * that the skipped instructions make: a loop-carried value it moves comes from before the read, one it keeps is still where it was, every store is
 * behind the read (the held-back ones are emitted before the jump's target), and no value is put away in a slot behind the read. */
static size_t ta_skip_at(const SpTraceIR *ir, const uint8_t *regs) {
    size_t at = SIZE_MAX, phis = 0U;
    if (ir->recheck) return SIZE_MAX;
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_ASTORE || (at == SIZE_MAX ? in->op == SP_TIR_FSTORE : in->op == SP_TIR_STLOC)) return SIZE_MAX;
        if (in->op == SP_TIR_PHI) phis = i + 1U;
        if (TIR_IS_SKIP(in)) {
            if (at != SIZE_MAX) return SIZE_MAX;
            at = i;
        }
    }
    if (at == SIZE_MAX) return SIZE_MAX;
    for (size_t i = 0U; i < phis; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op != SP_TIR_PHI || in->b == in->dst) continue;
        if (in->aux == 1U || in->aux == 2U || (in->d != TIR_PHI_MOVES && in->d != TIR_PHI_KEEPS)) return SIZE_MAX;   /* (one a later pass made) */
        if (in->d == TIR_PHI_MOVES) {
            for (size_t k = at; k < ir->count; k++) if (ir->inst[k].dst == in->b) return SIZE_MAX;
        } else {
            if (regs[in->dst] >= 32U) return SIZE_MAX;
            for (size_t k = phis; k <= at; k++)
                if (ir->inst[k].dst != 0U && ir->inst[k].dst <= ir->nvalues && regs[ir->inst[k].dst] == regs[in->dst]) return SIZE_MAX;
        }
    }
    return at;
}
#endif
/* the same under a string that is not known before: its hash is computed once, the entry is where it was found the last time or is searched */
#define TGET_STR(T) static TrTGet tr_tget_str_##T(const STable *t, const SString *key) { \
    TrTGet r = {0, 1U}; \
    const int64_t ix = table_find_name(t, key); \
    if (ix >= 0 && t->ents[ix].val.type == T_##T) { r.v = t->ents[ix].val.as.i; r.fail = 0U; } \
    return r; \
}
TGET_STR(INT) TGET_STR(BOOL) TGET_STR(STRING) TGET_STR(ARRAY) TGET_STR(TABLE) TGET_STR(FUNCTION) TGET_STR(INSTANCE) TGET_STR(FLOAT)
#undef TGET_STR
static TrTGet tr_tget_str_miss(const STable *t, const SString *key) {
    TrTGet r = {0, 0U};
    r.fail = table_find_sstr(t, key) >= 0;
    return r;
}
/* where the value of t[key] is kept when it is an integer / a number with a fraction, or 0 */
static int64_t trace_name_absent(const STable *t, const SString *key) { return table_find_name(t, key) < 0; }
static int64_t trace_sent_int(const STable *t, const SString *key) {
    const int64_t ix = table_find_name(t, key);
    return ix >= 0 && t->ents[ix].val.type == T_INT ? (int64_t)(uintptr_t)&t->ents[ix].val.as : 0;
}
static int64_t trace_sent_flt(const STable *t, const SString *key) {
    const int64_t ix = table_find_name(t, key);
    return ix >= 0 && t->ents[ix].val.type == T_FLOAT ? (int64_t)(uintptr_t)&t->ents[ix].val.as : 0;
}
static uint64_t tr_tget_str_helper(uint8_t type) {
    switch ((SpType)type) {
    case T_INT: return (uint64_t)(uintptr_t)&tr_tget_str_INT;
    case T_BOOL: return (uint64_t)(uintptr_t)&tr_tget_str_BOOL;
    case T_FLOAT: return (uint64_t)(uintptr_t)&tr_tget_str_FLOAT;
    case T_STRING: return (uint64_t)(uintptr_t)&tr_tget_str_STRING;
    case T_ARRAY: return (uint64_t)(uintptr_t)&tr_tget_str_ARRAY;
    case T_TABLE: return (uint64_t)(uintptr_t)&tr_tget_str_TABLE;
    case T_FUNCTION: return (uint64_t)(uintptr_t)&tr_tget_str_FUNCTION;
    case T_INSTANCE: return (uint64_t)(uintptr_t)&tr_tget_str_INSTANCE;
    case T_NIL: case T_CLASS: case T_MODULE: case T_ITERATOR: case T_COROUTINE: case T_ERROR: case T_NATIVE: case T_CELL: case T_UNINIT:
    default: return 0U;
    }
}
static uint64_t tr_tget_helper(uint8_t type) {   /* the read of a value of that type under an integer key, or 0 */
    switch ((SpType)type) {
    case T_INT: return (uint64_t)(uintptr_t)&tr_tget_hit;
    case T_BOOL: return (uint64_t)(uintptr_t)&tr_tget_hit_BOOL;
    case T_FLOAT: return (uint64_t)(uintptr_t)&tr_tget_hit_FLOAT;
    case T_STRING: return (uint64_t)(uintptr_t)&tr_tget_hit_STRING;
    case T_ARRAY: return (uint64_t)(uintptr_t)&tr_tget_hit_ARRAY;
    case T_TABLE: return (uint64_t)(uintptr_t)&tr_tget_hit_TABLE;
    case T_FUNCTION: return (uint64_t)(uintptr_t)&tr_tget_hit_FUNCTION;
    case T_INSTANCE: return (uint64_t)(uintptr_t)&tr_tget_hit_INSTANCE;
    case T_NIL: case T_CLASS: case T_MODULE: case T_ITERATOR: case T_COROUTINE: case T_ERROR: case T_NATIVE: case T_CELL: case T_UNINIT:
    default: return 0U;
    }
}
static TrTGet tr_tget_miss(const STable *t, int64_t key) {
    TrTGet r = {0, 0U};
    if (table_find_int(t, key) >= 0) r.fail = 1U;
    return r;
}
#if SP_JIT_X86
static TrTGet tr_tlen(STable *t, int64_t unused) {
    TrTGet r = {0, 1U};
    (void)unused;
    if (t->meta == NULL) { r.v = lua_table_len(t); r.fail = 0U; }
    return r;
}
static TrTGet tr_tlacks(const STable *t, const SString *key) {
    TrTGet r = {0, 0U};
    r.fail = table_find_sstr(t, key) >= 0;
    return r;
}
static int ta_tcheck(TraceAsm *a, uint8_t dst, uint8_t ra, uint64_t imm) {
    if (imm == TIR_TAB_META || imm == TIR_TAB_LIST) return ta_op_mem8(a, 0x8bU, dst, ra, imm == TIR_TAB_META ? L_TAB_META : L_TAB_LIST, -1) && ta_reg_test(a, dst) && ta_jcc(a, 0x84U, TA_DEOPT);
    if ((imm & 7U) == TIR_TAB_LACKS) {
        TracePatch p = ta_patch();
        p.b[0] = (uint8_t)(0x48U | (dst >= 8U ? 0x04U : 0U));
        p.b[1] = (uint8_t)(0x04U | ((dst & 7U) << 3));
        return ta_push(a, ra) && ta_reg_imm(a, 10U, imm & ~UINT64_C(7)) && ta_push(a, 10U) && ta_reg_imm(a, 10U, (uint64_t)(uintptr_t)&tr_tlacks) &&
               ta_stencil(a, ST_tr_leaf_call, &p) && ta_jcc(a, 0x85U, TA_DEOPT);
    }
    const struct TraceShape *s = (const struct TraceShape *)(uintptr_t)(imm & ~UINT64_C(7));
    if (!ta_op_mem8(a, 0x83U, 7U, ra, L_TAB_NENT, (int)s->n) || !ta_jcc(a, 0x85U, TA_DEOPT) || !ta_op_mem8(a, 0x8bU, dst, ra, L_TAB_ENTS, -1)) return 0;
    for (unsigned k = 0U; k < s->n; k++)
        if (!ta_field_tagcmp(a, dst, k * 32U, T_STRING) || !ta_jcc(a, 0x85U, TA_DEOPT) || !ta_reg_imm(a, 10U, (uint64_t)(uintptr_t)s->key[k]) ||
            !ta_op_mem32(a, 0x3bU, 10U, dst, k * 32U + 8U) || !ta_jcc(a, 0x85U, TA_DEOPT)) return 0;
    return 1;
}
/* dst = #t: a run that starts at 1 is as long as it has entries, anything else is for the helper */
static int ta_tlen(TraceAsm *a, uint8_t dst, uint8_t ra) {
    size_t at[2], over;
    for (unsigned k = 0U; k < 2U; k++) {
        if (!(k == 0U ? ta_run_cmp(a, ra, 2U) : ta_op_mem8(a, 0x83U, 7U, ra, L_TAB_META, 0)) || a->len + 2U > sizeof a->bytes) return 0;
        a->bytes[a->len] = 0x75U; at[k] = a->len + 2U; a->len += 2U;
    }
    if (!ta_op_mem8(a, 0x8bU, dst, ra, L_TAB_NENT, -1) || a->len + 5U > sizeof a->bytes) return 0;
    a->bytes[a->len] = 0xe9U;
    over = a->len + 1U;
    memset(&a->bytes[a->len + 1U], 0, 4U);
    a->len += 5U;
    for (unsigned k = 0U; k < 2U; k++) a->bytes[at[k] - 1U] = (uint8_t)(a->len - at[k]);
    if (!ta_leaf_call(a, dst, ra, ra, (uint64_t)(uintptr_t)&tr_tlen)) return 0;
    ta_run_end(a, over);
    return 1;
}
#endif
/* argv[0] = the table, argv[1] = the integer key, argv[2] = the value's payload, tag = its type; table_set grows the table but never collects */
static unsigned trace_tset(VM *vm, SpValue *argv, unsigned tag) {
    SpValue v = argv[2];
    v.w = v_int(0).w;
    v.type = (SpType)tag;
    if (tag == (unsigned)T_NIL) table_delete_int(vm, (STable *)argv[0].as.o, argv[1].as.i);
    else (void)table_set_raw(vm, (STable *)argv[0].as.o, v_int(argv[1].as.i), v);   /* (the trace has made sure that no __newindex wants the key) */
    return 1U;
}
#if SP_JIT_X86
static unsigned trace_tset_name(VM *vm, SpValue *argv, unsigned tag) {   /* the same under a string */
    SpValue v = argv[2];
    v.w = v_int(0).w;
    v.type = (SpType)tag;
    table_insert_sstr_absent(vm, (STable *)argv[0].as.o, (SString *)argv[1].as.o, v);
    return 1U;
}
/* t[rb] = v, a number or a boolean, in a run (table_run): an entry is overwritten, the key after the last one is appended while there is room.
 * Both ways jump over the helper call that follows (*over); everything else falls through to it. */
static int ta_short(TraceAsm *a, uint8_t cc, size_t *at) {
    if (a->len + 2U > sizeof a->bytes) return 0;
    a->bytes[a->len] = cc;
    a->len += 2U;
    *at = a->len;
    return 1;
}
static int ta_far(TraceAsm *a, size_t *at) {
    if (a->len + 5U > sizeof a->bytes) return 0;
    a->bytes[a->len] = 0xe9U;
    *at = a->len + 1U;
    memset(&a->bytes[*at], 0, 4U);
    a->len += 5U;
    return 1;
}
static int ta_run_store(TraceAsm *a, const SpTIRInst *st, uint8_t ra, uint8_t rb, uint8_t src, uint8_t tag, int wrote, size_t over[2]) {
    size_t slow[5], app;
    if (st->imm & TIR_ST_RUN) {   /* a run at the iteration's start, and its first key; an earlier write (wrote) can have made it another kind of table */
        const unsigned first = (unsigned)(st->imm >> 16);
        slow[0] = 0U;
        if (wrote && (!ta_run_cmp(a, ra, first + 1U) || !ta_short(a, 0x75U, &slow[0]))) return 0;
        if (!ta_lea_imm(a, 10U, rb, -(int32_t)(st->imm >> 16)) || !ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_NENT, -1) || !ta_short(a, 0x77U, &slow[2]) || !ta_short(a, 0x74U, &app)) return 0;
        if (slow[0] == 0U) slow[0] = slow[2];
        slow[1] = slow[2];
    } else
    if (!ta_run_cmp(a, ra, 0U) || !ta_short(a, 0x74U, &slow[0]) || ((slow[1] = slow[0]) == 0U) ||
        !ta_op_mem8(a, 0x8bU, 10U, ra, L_TAB_ENTS, -1) || !ta_op_mem8(a, 0x8bU, 10U, 10U, 8U, -1) || !ta_reg_neg(a, 10U) || !ta_reg_binop(a, 10U, rb, 0x01U) ||
        !ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_NENT, -1) || !ta_short(a, 0x77U, &slow[2]) || !ta_short(a, 0x74U, &app)) return 0;
    if (!ta_shift_imm(a, 10U, 4U, 5U) || !ta_op_mem8(a, 0x03U, 10U, ra, L_TAB_ENTS, -1) || !ta_field_store(a, src, 10U, 16U, tag) || !ta_far(a, &over[0])) return 0;
    a->bytes[app - 1U] = (uint8_t)(a->len - app);
    if (!ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_CAP, -1) || !ta_short(a, 0x73U, &slow[3]) || !ta_op_mem8(a, 0x83U, 7U, ra, L_TAB_META, 0) || !ta_short(a, 0x75U, &slow[4]) ||
        !ta_shift_imm(a, 10U, 4U, 5U) || !ta_op_mem8(a, 0x03U, 10U, ra, L_TAB_ENTS, -1) || !ta_field_store(a, rb, 10U, 0U, (uint8_t)T_INT) || !ta_field_store(a, src, 10U, 16U, tag) ||
        !ta_op_mem8(a, 0xffU, 0U, ra, L_TAB_NENT, -1) || !ta_op_mem8(a, 0xffU, 0U, ra, L_TAB_COUNT, -1) || !ta_op_mem8(a, 0xffU, 0U, ra, L_TAB_VERSION, -1) || !ta_far(a, &over[1])) return 0;
    for (unsigned k = 0U; k < 5U; k++) {
        if (a->len - slow[k] > 127U) return 0;
        a->bytes[slow[k] - 1U] = (uint8_t)(a->len - slow[k]);
    }
    return 1;
}
/* t[rb] = nil for the last key of a run that has others: the entry goes. Everything else falls through to the helper call. */
static int ta_vm_imm(TraceAsm *a, uint8_t op, uint8_t ext, uint32_t imm);
static int ta_run_pop(TraceAsm *a, uint8_t ra, uint8_t rb, int recheck, size_t *over) {   /* recheck: the entry's checks were about a longer one */
    size_t slow[3];
    if (!ta_run_cmp(a, ra, 0U) || !ta_short(a, 0x74U, &slow[0]) || !ta_op_mem8(a, 0x8bU, 10U, ra, L_TAB_ENTS, -1) || !ta_op_mem8(a, 0x8bU, 10U, 10U, 8U, -1) ||
        !ta_reg_neg(a, 10U) || !ta_reg_binop(a, 10U, rb, 0x01U) || !ta_short(a, 0x74U, &slow[1]) || !ta_alu_imm(a, 10U, 0U, 1) || !ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_NENT, -1) ||
        !ta_short(a, 0x75U, &slow[2]) || !ta_op_mem8(a, 0xffU, 1U, ra, L_TAB_NENT, -1) || !ta_op_mem8(a, 0xffU, 1U, ra, L_TAB_COUNT, -1) || !ta_op_mem8(a, 0xffU, 0U, ra, L_TAB_VERSION, -1) ||
        !ta_op_mem8(a, 0x8bU, 10U, ra, L_TAB_NENT, -1) || !ta_shift_imm(a, 10U, 4U, 5U) || !ta_op_mem8(a, 0x03U, 10U, ra, L_TAB_ENTS, -1)) return 0;
    for (uint32_t k = 0U; k < 32U; k += 8U) if (!ta_op_mem8(a, 0x83U, 4U, 10U, k, 0)) return 0;   /* and qword [r10 + k], 0 */
    if ((recheck && !ta_vm_imm(a, 0xc7U, 0U, 1U)) || !ta_far(a, over)) return 0;
    for (unsigned k = 0U; k < 3U; k++) {
        if (a->len - slow[k] > 127U) return 0;
        a->bytes[slow[k] - 1U] = (uint8_t)(a->len - slow[k]);
    }
    return 1;
}
#endif
#if SP_JIT_X86
static int ta_ccall(TraceAsm *a, uint64_t fn, uint32_t slot, uint32_t tag) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)(slot * 16U);
    p.h[1] = (int32_t)tag;
    p.h[2] = (int32_t)(-(ptrdiff_t)offsetof(VM, ileft));
    return ta_reg_imm(a, 10U, fn) && ta_stencil(a, ST_tr_ccall, &p);
}
#endif
#if SP_JIT_X86
static int ta_wb(TraceAsm *a, uint8_t ra, uint32_t scratch) {   /* the object in ra got a reference: the write barrier */
    TracePatch p = ta_patch();
    (void)scratch;
    p.h[0] = (int32_t)(-(ptrdiff_t)offsetof(VM, ileft));
    return ta_reg_mov(a, 10U, ra) && ta_stencil(a, ST_tr_wb, &p);
}
#endif
static int ta_ref_wb(const SpTraceIR *ir, TraceAsm *a, const SpTIRInst *st, uint8_t ra, uint8_t tag, uint32_t scratch) {
    if (tag < (uint8_t)T_STRING || tag > (uint8_t)T_CELL) return 1;
    for (size_t k = 0U; k < ir->count; k++) if (ir->inst[k].op == SP_TIR_NEWINST && ir->inst[k].dst == st->a) return 1;   /* nothing collects between its allocation and here */
    return ta_wb(a, ra, scratch);
}
/* a store that runs only when a predicate register is non-zero (`if cond: a[i] = v` merged into the trace): the code of the store is
 * jumped over with a rel32 jz that is patched once the code is in place */
#if SP_JIT_X86
static int ta_skip_if_zero(TraceAsm *a, uint8_t pred, size_t *at) {
    if (pred >= 16U || !ta_reg_test(a, pred) || a->len + 6U > sizeof a->bytes) return 0;
    a->bytes[a->len] = 0x0fU; a->bytes[a->len + 1U] = 0x84U;
    *at = a->len + 2U;
    memset(&a->bytes[*at], 0, 4U);
    a->len += 6U;
    return 1;
}
#endif
#if SP_JIT_X86
static void ta_skip_here(TraceAsm *a, size_t at) {
    const int32_t d = (int32_t)(a->len - (at + 4U));
    memcpy(&a->bytes[at], &d, sizeof d);
}
#endif
#if SP_JIT_X86
/* ---- raw memory accesses of ffi views (TIR_RAW loads / stores): [base] with the width and extension of the ffi type code tc ---- */
static int ta_raw_bytes(TraceAsm *a, const uint8_t *b, size_t n) {
    if (a->len + n > sizeof a->bytes) return 0;
    memcpy(a->bytes + a->len, b, n);
    a->len += n;
    return 1;
}
static size_t ta_modrm_base(uint8_t *o, uint8_t r, uint8_t base) {   /* ModRM (+ SIB / disp8 for r12 / r13 style bases) for [base] */
    size_t n = 0U;
    if ((base & 7U) == 5U) { o[n++] = (uint8_t)(0x40U | ((r & 7U) << 3) | 5U); o[n++] = 0U; }
    else if ((base & 7U) == 4U) { o[n++] = (uint8_t)(((r & 7U) << 3) | 4U); o[n++] = 0x24U; }
    else o[n++] = (uint8_t)(((r & 7U) << 3) | (base & 7U));
    return n;
}
static int ta_raw_load(TraceAsm *a, uint8_t dst, uint8_t base, unsigned tc) {
    uint8_t b[12];
    size_t n = 0U;
    const uint8_t r = ta_isx(dst) ? (uint8_t)(dst - TA_XBASE) : dst;
    const uint8_t rx = (uint8_t)((r >= 8U ? 4U : 0U) | (base >= 8U ? 1U : 0U));
    if (base >= 16U || dst >= 32U) return 0;
    if (ta_isx(dst) != (tc == 9U || tc == 10U)) return 0;
    switch (tc) {
    case 10U: b[n++] = 0xf2U; b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x0fU; b[n++] = 0x10U; break;    /* movsd */
    case 9U: b[n++] = 0xf3U; b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x0fU; b[n++] = 0x5aU; break;     /* cvtss2sd */
    case 1U: b[n++] = (uint8_t)(0x48U | rx); b[n++] = 0x0fU; b[n++] = 0xbeU; break;                    /* movsx r64, byte */
    case 2U: b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x0fU; b[n++] = 0xb6U; break;                    /* movzx r32, byte */
    case 3U: b[n++] = (uint8_t)(0x48U | rx); b[n++] = 0x0fU; b[n++] = 0xbfU; break;                    /* movsx r64, word */
    case 4U: b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x0fU; b[n++] = 0xb7U; break;                    /* movzx r32, word */
    case 5U: b[n++] = (uint8_t)(0x48U | rx); b[n++] = 0x63U; break;                                    /* movsxd */
    case 6U: b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x8bU; break;                                    /* mov r32 (zero-extends) */
    case 7U: case 8U: case 11U: b[n++] = (uint8_t)(0x48U | rx); b[n++] = 0x8bU; break;                /* mov r64 */
    default: return 0;
    }
    n += ta_modrm_base(b + n, r, base);
    return ta_raw_bytes(a, b, n);
}
static int ta_raw_store(TraceAsm *a, uint8_t base, uint8_t val, unsigned tc) {
    uint8_t b[16];
    size_t n = 0U;
    const uint8_t r = ta_isx(val) ? (uint8_t)(val - TA_XBASE) : val;
    const uint8_t rx = (uint8_t)((r >= 8U ? 4U : 0U) | (base >= 8U ? 1U : 0U));
    if (base >= 16U || val >= 32U || ta_isx(val) != (tc == 9U || tc == 10U)) return 0;
    switch (tc) {
    case 10U: b[n++] = 0xf2U; b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x0fU; b[n++] = 0x11U; break;    /* movsd [m], xmm */
    case 9U:   /* cvtsd2ss xmm0, xval; movss [m], xmm0 */
        b[n++] = 0xf2U; b[n++] = (uint8_t)(0x40U | (r >= 8U ? 1U : 0U)); b[n++] = 0x0fU; b[n++] = 0x5aU; b[n++] = (uint8_t)(0xc0U | (r & 7U));
        b[n++] = 0xf3U; b[n++] = (uint8_t)(0x40U | (base >= 8U ? 1U : 0U)); b[n++] = 0x0fU; b[n++] = 0x11U;
        n += ta_modrm_base(b + n, 0U, base);
        return ta_raw_bytes(a, b, n);
    case 1U: case 2U: b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x88U; break;                           /* mov [m], r8 (a REX prefix makes sil / dil addressable) */
    case 3U: case 4U: b[n++] = 0x66U; b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x89U; break;           /* mov [m], r16 */
    case 5U: case 6U: b[n++] = (uint8_t)(0x40U | rx); b[n++] = 0x89U; break;                           /* mov [m], r32 */
    case 7U: case 8U: case 11U: b[n++] = (uint8_t)(0x48U | rx); b[n++] = 0x89U; break;                /* mov [m], r64 */
    default: return 0;
    }
    n += ta_modrm_base(b + n, r, base);
    return ta_raw_bytes(a, b, n);
}
#elif SP_JIT_A64
/* ---- raw memory accesses of ffi views on AArch64: [base] with the width and extension of the ffi type code tc ---- */
static int ta_raw_load(TraceAsm *a, uint8_t dst, uint8_t base, unsigned tc) {
    static const uint32_t ld[12] = {0, 0x39800000u, 0x39400000u, 0x79800000u, 0x79400000u, 0xB9800000u, 0xB9400000u, 0xF9400000u, 0xF9400000u, 0xBD400000u, 0xFD400000u, 0xF9400000u};
    if (base >= 16U || dst >= 32U || tc < 1U || tc > 11U || ta_isx(dst) != (tc == 9U || tc == 10U)) return 0;
    if (ta_isx(dst)) {
        const unsigned d = (unsigned)((dst - TA_XBASE) & 31U);
        if (!ta64_e(a, ld[tc] | (R64(base) << 5) | d)) return 0;
        return tc == 9U ? ta64_e(a, 0x1E22C000u | (d << 5) | d) : 1;   /* fcvt d, s */
    }
    return ta64_e(a, ld[tc] | (R64(base) << 5) | R64(dst));
}
static int ta_raw_store(TraceAsm *a, uint8_t base, uint8_t val, unsigned tc) {
    static const uint32_t st[12] = {0, 0x39000000u, 0x39000000u, 0x79000000u, 0x79000000u, 0xB9000000u, 0xB9000000u, 0xF9000000u, 0xF9000000u, 0xBD000000u, 0xFD000000u, 0xF9000000u};
    if (base >= 16U || val >= 32U || tc < 1U || tc > 11U || ta_isx(val) != (tc == 9U || tc == 10U)) return 0;
    if (tc == 9U) {   /* d1 is scratch: fcvt s1, d(val); str s1 */
        if (!ta64_e(a, 0x1E624000u | ((unsigned)((val - TA_XBASE) & 31U) << 5) | 1U)) return 0;
        return ta64_e(a, st[tc] | (R64(base) << 5) | 1U);
    }
    return ta64_e(a, st[tc] | (R64(base) << 5) | (ta_isx(val) ? (unsigned)((val - TA_XBASE) & 31U) : R64(val)));
}
#endif
#if SP_JIT_X86
/* an FSTORE with TIR_VIA_ENTS, without the write barrier */
static int ta_entry_store(const SpTraceIR *ir, const uint8_t *regs, const SpTIRInst *st, uint8_t *tag, TraceAsm *a) {
    const uint8_t rt = regs[st->a], rv = regs[st->aux];
    const uint8_t pop[2] = {(uint8_t)(0x40U | (rt >= 8U ? 0x01U : 0U)), (uint8_t)(0x58U | (rt & 7U))};
    return rt < 16U && (rv < 16U || ta_isx(rv)) && ta_store_tag(ir, st, tag) && ta_push(a, rt) && (rv != rt || ta_reg_mov(a, 10U, rv)) &&
           ta_op_mem8(a, 0x8bU, rt, rt, L_TAB_ENTS, -1) && ta_field_store(a, rv == rt ? 10U : rv, rt, (uint32_t)st->imm, *tag) && ta_raw_bytes(a, pop, sizeof pop);
}
#endif
#if SP_JIT_X86
/* dst = value f of the table in ra, which must have the names and the metatable of s; anything else leaves with no side effect */
static int ta_sunk_field(TraceAsm *a, uint8_t ra, uint8_t dst, const struct TraceShape *s, uint32_t f, uint8_t want) {
    const uint8_t pop[2] = {(uint8_t)(0x40U | (ra >= 8U ? 0x01U : 0U)), (uint8_t)(0x58U | (ra & 7U))};
    if (f == 0U && (!ta_op_mem8(a, 0x83U, 7U, ra, L_TAB_NENT, (int)s->n) || !ta_jcc(a, 0x85U, TA_MISS) || !ta_reg_imm(a, 10U, (uint64_t)(uintptr_t)s->meta) ||
                    !ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_META, -1) || !ta_jcc(a, 0x85U, TA_MISS))) return 0;
    return ta_push(a, ra) && ta_op_mem8(a, 0x8bU, ra, ra, L_TAB_ENTS, -1) && ta_field_tagcmp(a, ra, f * 32U, T_STRING) && ta_raw_bytes(a, pop, sizeof pop) && ta_jcc(a, 0x85U, TA_MISS) &&
           ta_push(a, ra) && ta_op_mem8(a, 0x8bU, ra, ra, L_TAB_ENTS, -1) && ta_reg_imm(a, 10U, (uint64_t)(uintptr_t)s->key[f]) && ta_op_mem32(a, 0x3bU, 10U, ra, f * 32U + 8U) &&
           ta_raw_bytes(a, pop, sizeof pop) && ta_jcc(a, 0x85U, TA_MISS) &&
           ta_op_mem8(a, 0x8bU, 10U, ra, L_TAB_ENTS, -1) && ta_field_tagcmp(a, 10U, f * 32U + 16U, want) && ta_jcc(a, 0x85U, TA_MISS) && ta_field_load(a, dst, 10U, f * 32U + 16U);
}
#endif
#if SP_JIT_X86
static int ta_vm_imm(TraceAsm *a, uint8_t op, uint8_t ext, uint32_t imm) {   /* op qword [vm->trace_re], imm32 */
    if (!ta_op_mem32(a, op, ext, 13U, (uint32_t)(int32_t)((ptrdiff_t)offsetof(VM, trace_re) - (ptrdiff_t)offsetof(VM, ileft))) || a->len + 4U > sizeof a->bytes) return 0;
    memcpy(&a->bytes[a->len], &imm, 4U);
    a->len += 4U;
    return 1;
}
/* r10 = base + (key + d) * 32 for a run's address (TIR_TAB_RUN), or nothing for a constant key; *at = the entry's place from *reg */
static int ta_run_addr(TraceAsm *a, const SpTraceIR *ir, SpTIRValue tab, SpTIRValue key, int32_t d, uint8_t base, uint8_t rb, uint8_t *reg, uint32_t *at) {
    int64_t k = 0;
    if (key == 0U || ta_const_i64(ir, key, &k)) { *reg = base; *at = (uint32_t)(int32_t)((k + d) * 32); return k >= -2000000 && k <= 2000000; }
    *reg = 10U; *at = (uint32_t)(d * 32);
    if (a->ea_base == tab && a->ea_key == key) {
        for (uint32_t q = a->ea_at + 1U; q <= a->cur && a->off != NULL; q++) a->off[q] = UINT32_MAX;   /* no other trace comes in between */
        return 1;
    }
    a->ea_base = tab; a->ea_key = key; a->ea_at = a->cur;
    return rb < 16U && ta_reg_mov(a, 10U, rb) && ta_shift_imm(a, 10U, 4U, 5U) && ta_reg_binop(a, 10U, base, 0x01U);
}
#endif
/* the loop-carried table that a run's address (TIR_TAB_RUN, TIR_TAB_ADDR) belongs to, or 0 */
static SpTIRValue ta_run_table(const SpTraceIR *ir, SpTIRValue v) {
    for (unsigned hop = 0U; hop < 3U; hop++) {
        const SpTIRInst *d = NULL;
        for (size_t i = 0U; i < ir->count && d == NULL; i++) if (ir->inst[i].dst == v) d = &ir->inst[i];
        if (d == NULL) return 0U;
        if (d->op == SP_TIR_PHI) return v;
        if (d->op == SP_TIR_LDLOC) { v = d->a; hop--; continue; }
        if (d->op != SP_TIR_UCELL || (d->imm != TIR_TAB_RUN && d->imm != TIR_TAB_ADDR)) return 0U;
        v = d->a;
    }
    return 0U;
}
static int ta_emit_pending_stores(const SpTraceIR *ir, const int32_t *phi_local, const uint8_t *regs, const size_t *pending, const uint8_t *ppred, size_t npending, uint32_t scratch, int wrote, TraceAsm *a) {   /* wrote: a write under an integer key of a table has been made that can have gone to the helper */
    size_t none = 0U;
    for (size_t k = 0U; k < npending; k++) none += ir->inst[pending[k]].op == SP_TIR_ASTORE && (ir->inst[pending[k]].imm & 0x1003U) == 3U;
    if (none != npending) a->ea_base = 0U;   /* the checks of the others use r10 */
    for (size_t k = 0U; k < npending; k++) {
        const SpTIRInst *st = &ir->inst[pending[k]];
        const int pr = ppred[k] != UINT8_MAX;
        size_t pat = 0U;
        uint8_t tg;
        if (st->op == SP_TIR_FSTORE || (st->imm & 0x1000U) || (st->imm & 3U) == 1U || (st->imm & 3U) == 3U) { if (pr && (!SP_JIT_X86 || (st->imm & 0x1003U) != 3U || st->op == SP_TIR_FSTORE)) return 0; continue; }
        if (regs[st->a] >= 16U || regs[st->b] >= 16U) return 0;
        if (pr && !ta_skip_if_zero(a, ppred[k], &pat)) return 0;
        if (!(st->imm & TIR_ST_RANGE) && (!ta_ab_bounds(a, regs[st->a], regs[st->b]) || !ta_jcc(a, 0x83U, TA_DEOPT))) return 0;
        /* the layout checks also precede every store: a deoptimisation after one of them would apply it twice */
        if ((st->imm & 3U) == 2U) { if (!ta_store_tag(ir, st, &tg) || (!(st->imm & TIR_ST_TAG) && !ta_xt_is(a, regs[st->a], tg))) return 0; }
        else if (!ta_xt_notpacked(a, regs[st->a])) return 0;
        if (pr) ta_skip_here(a, pat);
    }
    /* writes under integer keys of tables come last: they may move the entries that writes under names go to (other keys: the order does not show) */
    for (size_t k2 = 0U; k2 < npending * 2U; k2++) {
        const size_t k = k2 % npending;
        const SpTIRInst *st = &ir->inst[pending[k]];
        const int pr = ppred[k] != UINT8_MAX;
        size_t pat = 0U;
        uint8_t tag;
        if (pr || st->op != SP_TIR_ASTORE || !(st->imm & TIR_ST_BASE)) a->ea_base = 0U;
        if ((st->op != SP_TIR_FSTORE && (st->imm & 0x1000U) == 0U && (st->imm & 3U) == 3U) != (k2 >= npending)) continue;
        if (pr && (st->op == SP_TIR_FSTORE || (st->imm & 0x1000U) || (st->imm & 3U) == 1U || (!SP_JIT_X86 && (st->imm & 3U) == 3U))) return 0;
        if (st->op == SP_TIR_FSTORE && (st->imm & TIR_RAW)) {   /* an ffi view's element / field */
#if SP_JIT_RAW
            if (regs[st->a] >= 16U || !ta_raw_store(a, regs[st->a], regs[st->aux], (unsigned)(st->imm & 0xffU))) return 0;
            continue;
#else
            return 0;
#endif
        }
#if SP_JIT_X86
        if (st->op == SP_TIR_FSTORE && (st->imm & TIR_VIA_ENTS)) {   /* an entry of a table: its register holds the entries' address for a moment */
            if (!ta_entry_store(ir, regs, st, &tag, a) || !ta_ref_wb(ir, a, st, regs[st->a], tag, scratch)) return 0;
            continue;
        }
#endif
        if (st->op == SP_TIR_FSTORE) {
            if (regs[st->a] >= 16U || (regs[st->aux] >= 16U && !ta_isx(regs[st->aux])) || !ta_store_tag(ir, st, &tag) ||
                !ta_field_store(a, regs[st->aux], regs[st->a], (uint32_t)st->imm, tag) || !ta_ref_wb(ir, a, st, regs[st->a], tag, scratch)) return 0;
            continue;
        }
#if SP_JIT_X86
        if (st->imm & 0x1000U) {   /* array.pop(): the length becomes b */
            TracePatch lp = ta_patch();
            if (regs[st->a] >= 16U || regs[st->b] >= 16U) return 0;
            lp.b[0] = (uint8_t)(0x48U | (regs[st->b] >= 8U ? 0x04U : 0U) | (regs[st->a] >= 8U ? 0x01U : 0U));
            lp.b[1] = (uint8_t)(0x80U | ((regs[st->b] & 7U) << 3) | (regs[st->a] & 7U));
            if (!ta_stencil(a, ST_tr_setlen, &lp)) return 0;
            continue;
        }
#else
        if (st->imm & 0x1000U) {   /* array.pop(): the length becomes b */
            if (regs[st->a] >= 16U || regs[st->b] >= 16U || !ta64_mem(a, 1, R64(regs[st->b]), R64(regs[st->a]), L_SARRAY_LEN)) return 0;
            continue;
        }
#endif
#if SP_JIT_X86
        if ((st->imm & 3U) == 3U) {   /* a table write: the three operands go to scratch slots, the helper does the rest */
            size_t at = 0U, over[2] = {0U, 0U};
            TracePatch tp = ta_patch();
            if (regs[st->a] >= 16U || (!(st->imm & (TIR_ST_BASE | TIR_ST_NAME)) && regs[st->b] >= 16U) || (regs[st->aux] >= 16U && !ta_isx(regs[st->aux])) || !ta_store_tag(ir, st, &tag)) return 0;
            if (st->imm & TIR_ST_NAME) {
                if (pr || !ta_local_store_reg(a, scratch, regs[st->a]) || !ta_reg_imm(a, 10U, st->imm >> 16) || !ta_local_store_reg(a, scratch + 1U, 10U) || !ta_local_store_reg(a, scratch + 2U, regs[st->aux]) ||
                    !ta_ccall(a, (uint64_t)(uintptr_t)&trace_tset_name, scratch, tag)) return 0;
                wrote = 1;
                continue;
            }
            if (pr && !ta_skip_if_zero(a, ppred[k], &pat)) return 0;
            if (st->imm & TIR_ST_BASE) {
                if (wrote) return 0;   /* (trace_table_runs sees to it) */
                uint8_t br;
                uint32_t eat;
                if (!ta_run_addr(a, ir, st->a, st->b, st->d, regs[st->a], regs[st->b], &br, &eat) || !ta_field_store(a, regs[st->aux], br, eat + 16U, tag)) return 0;
                if (tag >= (uint8_t)T_STRING && tag <= (uint8_t)T_CELL) {   /* the write barrier wants the table */
                    TracePatch wp = ta_patch();
                    const SpTIRValue t = ta_run_table(ir, st->a);
                    if (t == 0U) return 0;
                    wp.h[0] = (int32_t)(-(ptrdiff_t)offsetof(VM, ileft));
                    if (!(regs[t] < 16U ? ta_reg_mov(a, 10U, regs[t]) : phi_local[t] >= 0 && ta_local_load_reg(a, (uint32_t)phi_local[t], 10U)) || !ta_stencil(a, ST_tr_wb, &wp)) return 0;
                    a->ea_base = 0U;
                }
                if (pr) { ta_skip_here(a, pat); a->ea_base = 0U; }
                continue;
            }
            if (st->d != 0 && tag >= (uint8_t)T_BOOL && tag <= (uint8_t)T_FLOAT) {
                size_t slow[4];
                if (!ta_near_entry(a, regs[st->a], regs[st->b], st->d, tag, slow) || !ta_field_store(a, regs[st->aux], 10U, 16U, tag) || !ta_near_end(a, slow, &over[0])) return 0;
            } else if (tag == (uint8_t)T_NIL) {
                if (!ta_run_pop(a, regs[st->a], regs[st->b], ir->recheck == 1, &over[0])) return 0;
            } else if ((st->type != SP_TIR_T_REF || (tag >= (uint8_t)T_STRING && tag <= (uint8_t)T_CELL)) && !ta_run_store(a, st, regs[st->a], regs[st->b], regs[st->aux], tag, wrote, over)) return 0;
            wrote = 1;
            if (tag == (uint8_t)T_INT) {   /* an existing integer entry is overwritten inline (r10 = 0); otherwise the helper inserts or converts */
                if (!ta_push(a, regs[st->a]) || !ta_push(a, regs[st->b]) || !ta_push(a, regs[st->aux]) || !ta_stencil(a, ST_tr_tset_i, &tp) ||
                    !ta_reg_test(a, 10U) || a->len + 6U > sizeof a->bytes) return 0;
                a->bytes[a->len] = 0x0fU; a->bytes[a->len + 1U] = 0x84U;   /* jz over the helper call */
                at = a->len + 2U;
                memset(&a->bytes[at], 0, 4U);
                a->len += 6U;
            }
            if (!ta_local_store_reg(a, scratch, regs[st->a]) || !ta_local_store_reg(a, scratch + 1U, regs[st->b]) ||
                !ta_local_store_reg(a, scratch + 2U, regs[st->aux]) || !ta_ccall(a, (uint64_t)(uintptr_t)&trace_tset, scratch, tag) || (ir->recheck && !ta_vm_imm(a, 0xc7U, 0U, 1U))) return 0;
            size_t end = 0U;
            if (st->type == SP_TIR_T_REF && tag != (uint8_t)T_NIL && over[0] != 0U && !ta_far(a, &end)) return 0;   /* the helper has its own barrier, a reference stored right here needs it still */
            for (unsigned q = 0U; q < 3U; q++) {
                const size_t w = q == 0U ? at : over[q - 1U];
                if (w != 0U) { const int32_t d = (int32_t)(a->len - (w + 4U)); memcpy(&a->bytes[w], &d, sizeof d); }
            }
            if (end != 0U) {
                if (!ta_ref_wb(ir, a, st, regs[st->a], tag, scratch)) return 0;
                { const int32_t d = (int32_t)(a->len - (end + 4U)); memcpy(&a->bytes[end], &d, sizeof d); }
            }
            if (pr) ta_skip_here(a, pat);
            continue;
        }
#else
        if ((st->imm & 3U) == 3U) {   /* a table write: the helper does everything */
            size_t slow, skip, endp;
            if (regs[st->a] >= 16U || regs[st->b] >= 16U || regs[st->aux] >= 16U || !ta_tset_i(a, regs[st->a], regs[st->b], regs[st->aux], &slow, &skip)) return 0;
            ta64_patch(a, slow, a->len);   /* a table without an index takes the long way too */
            if (!ta_local_store_reg(a, scratch, regs[st->a]) || !ta_local_store_reg(a, scratch + 1U, regs[st->b]) ||
                !ta_local_store_reg(a, scratch + 2U, regs[st->aux]) || !ta_ccall(a, (uint64_t)(uintptr_t)&trace_tset, scratch, (uint32_t)T_INT)) return 0;
            endp = a->len; ta64_patch(a, skip, endp);
            continue;
        }
#endif
#if SP_JIT_X86
        if ((st->imm & 3U) == 1U) {   /* an append: the array and the payload go to two scratch slots, the helper does the rest */
            if (!ta_store_tag(ir, st, &tag) || regs[st->a] >= 16U || (regs[st->aux] >= 16U && !ta_isx(regs[st->aux])) ||
                !ta_local_store_reg(a, scratch, regs[st->a]) || !ta_local_store_reg(a, scratch + 1U, regs[st->aux])) return 0;
            {   /* room in the array: appended inline; otherwise (r10d == 0) the helper grows it */
                TracePatch fp = ta_patch();
                size_t at;
                fp.h[0] = (int32_t)((scratch + 1U) * 16U);
                fp.h[1] = (int32_t)tag;
                fp.b[0] = tag;
                if (!ta_reg_mov(a, 10U, regs[st->a]) || !ta_stencil(a, (tag >= (uint8_t)T_BOOL && tag <= (uint8_t)T_FLOAT) ? ST_tr_append_fast_pk : ST_tr_append_fast, &fp) || !ta_reg_test(a, 10U) ||
                    a->len + 6U > sizeof a->bytes) return 0;
                a->bytes[a->len] = 0x0fU; a->bytes[a->len + 1U] = 0x85U;   /* jnz over the helper call */
                at = a->len + 2U;
                memset(&a->bytes[at], 0, 4U);
                a->len += 6U;
                if (!ta_ccall(a, (uint64_t)(uintptr_t)&trace_arr_append, scratch, tag)) return 0;
                { const int32_t d = (int32_t)(a->len - (at + 4U)); memcpy(&a->bytes[at], &d, sizeof d); }
            }
            if (!ta_ref_wb(ir, a, st, regs[st->a], tag, scratch)) return 0;
            continue;
        }
#else
        if ((st->imm & 3U) == 1U) {   /* an append: the helper does everything */
            if (!ta_store_tag(ir, st, &tag) || regs[st->a] >= 16U || (regs[st->aux] >= 16U && !ta_isx(regs[st->aux])) ||
                !ta_local_store_reg(a, scratch, regs[st->a]) || !ta_local_store_reg(a, scratch + 1U, regs[st->aux])) return 0;
            {   size_t over;
                if (!ta_append_inline(a, regs[st->a], tag, regs[st->aux], &over) || !ta_ccall(a, (uint64_t)(uintptr_t)&trace_arr_append, scratch, tag)) return 0;
                ta64_patch(a, over, a->len);
            }
            if (!ta_ref_wb(ir, a, st, regs[st->a], tag, scratch)) return 0;
            continue;
        }
#endif
        if (pr && !ta_skip_if_zero(a, ppred[k], &pat)) return 0;
        if ((st->imm & 3U) == 2U) {   /* a packed array holding this type: store the payload */
            if ((regs[st->aux] >= 16U && !ta_isx(regs[st->aux])) || !ta_pk_access(a, regs[st->a], regs[st->b], regs[st->aux], 1)) return 0;
            if (pr) ta_skip_here(a, pat);
            continue;
        }
        if ((regs[st->aux] >= 16U && !ta_isx(regs[st->aux])) || !ta_store_tag(ir, st, &tag) || !ta_note_store(a, regs[st->a], tag) ||
            !ta_ab_addr(a, regs[st->a], regs[st->b]) || !ta_ab_store(a, tag, regs[st->aux]) || !ta_ref_wb(ir, a, st, regs[st->a], tag, scratch)) return 0;
        if (pr) ta_skip_here(a, pat);
    }
    return 1;
}
/* does instruction i, a comparison, feed an entry guard (a loop-invariant test performed once, before the loop label)? */
static int ta_is_entry_cmp(const SpTraceIR *ir, size_t i) {
    return i + 1U < ir->count && ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && ir->inst[i + 1U].a == ir->inst[i].dst &&
           (ir->inst[i + 1U].imm & SP_TIR_GUARD_ENTRY) != 0U;
}
#if SP_JIT_X86
static int ta_cmp_mem_imm(TraceAsm *a, uint32_t slot, int32_t imm) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)(slot * 16U + 8U);
    p.h[1] = imm;
    return ta_stencil(a, ST_tr_cmp_mem_imm, &p);
}
#endif
#if SP_JIT_X86
static int ta_plain(TraceAsm *a, int sid) {
    TracePatch p = ta_patch();
    return ta_stencil(a, sid, &p);
}
#endif
#if SP_JIT_X86
static int ta_fcmp_ne_guard(TraceAsm *a, unsigned target) {
    TracePatch p = ta_patch();
    p.target = target;
    return ta_stencil(a, ST_tr_fcmp_ne_guard, &p);
}
#endif
static int ta_f64_guard_false(TraceAsm *a, SpTIROp op, unsigned target) {
    /* UCOMISD sets PF for unordered operands. Preserve the VM's IEEE rules. */
    switch (op) {
    case SP_TIR_FCMP_EQ:
        return ta_jcc(a, 0x8aU, target) && ta_jcc(a, 0x85U, target);
    case SP_TIR_FCMP_NE:
        return ta_fcmp_ne_guard(a, target);
    case SP_TIR_FCMP_LT:
        return ta_jcc(a, 0x8aU, target) && ta_jcc(a, 0x83U, target);
    case SP_TIR_FCMP_LE:
        return ta_jcc(a, 0x8aU, target) && ta_jcc(a, 0x87U, target);
    case SP_TIR_FCMP_GT:
        return ta_jcc(a, 0x86U, target);
    case SP_TIR_FCMP_GE:
        return ta_jcc(a, 0x82U, target);
    case SP_TIR_PARAM: case SP_TIR_CONST_I64: case SP_TIR_CONST_F64:
    case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF: case SP_TIR_PHI: case SP_TIR_IADD:
    case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_IDIV:
    case SP_TIR_IMOD: case SP_TIR_INEG: case SP_TIR_FADD:
    case SP_TIR_FSUB: case SP_TIR_FMUL: case SP_TIR_FDIV:
    case SP_TIR_FNEG: case SP_TIR_ICMP_EQ: case SP_TIR_ICMP_NE:
    case SP_TIR_ICMP_LT: case SP_TIR_ICMP_LE: case SP_TIR_ICMP_GT:
    case SP_TIR_ICMP_GE: case SP_TIR_GUARD_TRUE: case SP_TIR_ALOAD: case SP_TIR_ASTORE: case SP_TIR_FLOAD: case SP_TIR_VFIELD: case SP_TIR_SLOAD: case SP_TIR_LEAFCALL: case SP_TIR_FFCALL: case SP_TIR_UCELL: case SP_TIR_NEWINST: case SP_TIR_FSTORE: case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: case SP_TIR_ISHL: case SP_TIR_ISHR: case SP_TIR_I2F: case SP_TIR_B2I: case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: case SP_TIR_FFLOOR: case SP_TIR_ALEN: case SP_TIR_CGUARD: case SP_TIR_LDLOC: case SP_TIR_STLOC: case SP_TIR_LOOP:
    case SP_TIR_RETURN:
        return 0;
    default:
        return 0;
    }
}
#if SP_JIT_X86
static int ta_load_budget(TraceAsm *a) {
    TracePatch p = ta_patch();
    return ta_stencil(a, ST_tr_load_budget, &p);
}
#endif
#if SP_JIT_X86
static int ta_store_budget(TraceAsm *a) {
    TracePatch p = ta_patch();
    return ta_stencil(a, ST_tr_store_budget, &p);
}
#endif
#if SP_JIT_X86
static int ta_emit_prologue(TraceAsm *a, size_t frame_size) {
    TracePatch p = ta_patch();
    const int ok = frame_size == 16U && ta_stencil(a, ST_tr_prologue, &p);
    a->plen = a->len;
    return ok;
}
#endif
#if SP_JIT_X86
static int ta_emit_epilogue(TraceAsm *a, size_t frame_size) {
    TracePatch p = ta_patch();
    return frame_size == 16U && ta_label(a, TA_EPILOGUE) && ta_stencil(a, ST_tr_epilogue, &p);
}
#endif
#if SP_JIT_X86
static int ta_return(TraceAsm *a, uint32_t token) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)token;
    p.target = TA_EPILOGUE;
    return ta_stencil(a, ST_tr_return, &p);
}
#endif
#if SP_JIT_X86
static int ta_trace_touch(TraceAsm *a, TraceRuntimeCells *runtime) {
    TracePatch p = ta_patch();
    p.q = (uint64_t)(uintptr_t)runtime;
    return ta_stencil(a, ST_tr_touch, &p);
}
#endif
#if SP_JIT_X86
static int ta_deopt_link(TraceAsm *a, TraceRuntimeCells *runtime) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)((ptrdiff_t)offsetof(VM, trace_hops) - (ptrdiff_t)offsetof(VM, ileft));
    p.h[1] = (int32_t)((ptrdiff_t)offsetof(VM, trace_k) - (ptrdiff_t)offsetof(VM, ileft));
    p.h[2] = (int32_t)((ptrdiff_t)offsetof(VM, trace_lleft) - (ptrdiff_t)offsetof(VM, ileft));
    p.h[3] = (int32_t)((ptrdiff_t)offsetof(VM, trace_round) - (ptrdiff_t)offsetof(VM, ileft));
    p.h[4] = (int32_t)a->plen;
    p.h[5] = (int32_t)((ptrdiff_t)offsetof(VM, trace_key) - (ptrdiff_t)offsetof(VM, ileft));
    p.q = (uint64_t)(uintptr_t)runtime;
    return ta_stencil(a, ST_tr_deopt_link, &p);
}
#endif
#if SP_JIT_X86
static int ta_trace_exit(TraceAsm *a, uint32_t token, TraceRuntimeCells *runtime) {
    TracePatch p = ta_patch();
    p.h[0] = (int32_t)token;
    p.q = (uint64_t)(uintptr_t)runtime;
    p.target = TA_EPILOGUE;
    return ta_stencil(a, ST_tr_exit, &p);
}
#endif
#if SP_JIT_X86
/* dst = ra + imm without touching the flags */
static int ta_lea_imm(TraceAsm *a, uint8_t dst, uint8_t ra, int32_t imm) {
    TracePatch lp = ta_patch();
    lp.h[0] = imm;
    lp.b[0] = (uint8_t)(0x48U | (dst >= 8U ? 0x04U : 0U) | (ra >= 8U ? 0x01U : 0U));
    lp.b[1] = (uint8_t)(0x80U | ((dst & 7U) << 3) | (ra & 7U));
    return ta_stencil(a, ST_tr_lea_disp, &lp);
}
/* the loop budget counter (r11) down by one; the flags say zero */
static int ta_dec_budget(TraceAsm *a) {
    TracePatch patch = ta_patch();
    return ta_stencil(a, ST_tr_dec_r11, &patch);
}
#endif
static uint8_t ta_cmp_cc(SpTIROp op) {
    switch (op) {
    case SP_TIR_ICMP_EQ: return 0x94U;
    case SP_TIR_ICMP_NE: return 0x95U;
    case SP_TIR_ICMP_LT: return 0x9cU;
    case SP_TIR_ICMP_LE: return 0x9eU;
    case SP_TIR_ICMP_GT: return 0x9fU;
    case SP_TIR_ICMP_GE: return 0x9dU;
    case SP_TIR_PARAM: case SP_TIR_CONST_I64: case SP_TIR_CONST_F64: case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF:
    case SP_TIR_PHI: case SP_TIR_IADD: case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_IDIV:
    case SP_TIR_IMOD: case SP_TIR_INEG: case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL:
    case SP_TIR_FDIV: case SP_TIR_FNEG: case SP_TIR_FCMP_EQ: case SP_TIR_FCMP_NE:
    case SP_TIR_FCMP_LT: case SP_TIR_FCMP_LE: case SP_TIR_FCMP_GT: case SP_TIR_FCMP_GE:
    case SP_TIR_GUARD_TRUE: case SP_TIR_ALOAD: case SP_TIR_ASTORE: case SP_TIR_FLOAD: case SP_TIR_VFIELD: case SP_TIR_SLOAD: case SP_TIR_LEAFCALL: case SP_TIR_FFCALL: case SP_TIR_UCELL: case SP_TIR_NEWINST: case SP_TIR_FSTORE: case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: case SP_TIR_ISHL: case SP_TIR_ISHR: case SP_TIR_I2F: case SP_TIR_B2I: case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: case SP_TIR_FFLOOR: case SP_TIR_ALEN: case SP_TIR_CGUARD: case SP_TIR_LDLOC: case SP_TIR_STLOC: case SP_TIR_LOOP: case SP_TIR_RETURN: return 0U;
    default: return 0U;
    }
}
static uint8_t ta_cmp_false_cc(SpTIROp op) {
    switch (op) {
    case SP_TIR_ICMP_EQ: return 0x85U; /* jne */
    case SP_TIR_ICMP_NE: return 0x84U; /* je */
    case SP_TIR_ICMP_LT: return 0x8dU; /* jge */
    case SP_TIR_ICMP_LE: return 0x8fU; /* jg */
    case SP_TIR_ICMP_GT: return 0x8eU; /* jle */
    case SP_TIR_ICMP_GE: return 0x8cU; /* jl */
    case SP_TIR_PARAM: case SP_TIR_CONST_I64: case SP_TIR_CONST_F64: case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF:
    case SP_TIR_PHI: case SP_TIR_IADD: case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_IDIV:
    case SP_TIR_IMOD: case SP_TIR_INEG: case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL:
    case SP_TIR_FDIV: case SP_TIR_FNEG: case SP_TIR_FCMP_EQ: case SP_TIR_FCMP_NE:
    case SP_TIR_FCMP_LT: case SP_TIR_FCMP_LE: case SP_TIR_FCMP_GT: case SP_TIR_FCMP_GE:
    case SP_TIR_GUARD_TRUE: case SP_TIR_ALOAD: case SP_TIR_ASTORE: case SP_TIR_FLOAD: case SP_TIR_VFIELD: case SP_TIR_SLOAD: case SP_TIR_LEAFCALL: case SP_TIR_FFCALL: case SP_TIR_UCELL: case SP_TIR_NEWINST: case SP_TIR_FSTORE: case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: case SP_TIR_ISHL: case SP_TIR_ISHR: case SP_TIR_I2F: case SP_TIR_B2I: case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: case SP_TIR_FFLOOR: case SP_TIR_ALEN: case SP_TIR_CGUARD: case SP_TIR_LDLOC: case SP_TIR_STLOC: case SP_TIR_LOOP: case SP_TIR_RETURN: return 0U;
    default: return 0U;
    }
}
/* idiv works in rax and rdx. A trace that divides allocates them last (the pool order), and saves them around a division only if
 * some value was in fact assigned to one of them */
/* a write into an instance this very trace allocated needs no deferral: a deopt discards the instance with the iteration */
static int ta_store_to_fresh(const SpTraceIR *ir, const SpTIRInst *st) {
    if (st->op != SP_TIR_FSTORE) return 0;
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].dst == st->a) return ir->inst[i].op == SP_TIR_NEWINST;
    return 0;
}
#define TIR_MOD_TEST 2U   /* IMOD, aux: only whether it is 0 matters */
static int ta_has_alloc(const SpTraceIR *ir) {
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].op == SP_TIR_NEWINST || (ir->inst[i].op == SP_TIR_ASTORE && (ir->inst[i].imm & 3U) == 1U) || (ir->inst[i].op == SP_TIR_FFCALL && ir->inst[i].type == SP_TIR_T_REF)) return 1;
    return 0;
}
static int ta_has_div(const SpTraceIR *ir) {
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].op == SP_TIR_IDIV || (ir->inst[i].op == SP_TIR_IMOD && ir->inst[i].aux != TIR_MOD_TEST)) return 1;
    return 0;
}
#if SP_JIT_X86
/* `x % c` that is only compared with 0 (c a constant, no power of two): its value need only be 0 when c divides x, which is a multiplication and a
 * comparison (TIR_MOD_TEST: see the emission). */
static void trace_mod_tests(SpTraceIR *ir) {
    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst *const in = &ir->inst[i];
        int64_t c;
        int only = 1;
        if (in->op != SP_TIR_IMOD || in->type != SP_TIR_T_I64 || !ta_const_i64(ir, in->b, &c) || c < 3 || c >= (int64_t)1 << 31 || (c & (c - 1)) == 0) continue;
        for (size_t k = 0U; k < ir->count && only; k++) {
            const SpTIRInst *const u = &ir->inst[k];
            int64_t z;
            if (k == i || (u->a != in->dst && u->b != in->dst && u->aux != in->dst)) continue;
            if ((u->op == SP_TIR_ICMP_EQ || u->op == SP_TIR_ICMP_NE) && u->a == in->dst && u->b != in->dst && ta_const_i64(ir, u->b, &z) && z == 0) continue;
            if (u->a == in->dst || u->b == in->dst || u->op == SP_TIR_ASTORE || u->op == SP_TIR_FSTORE) only = 0;
        }
        if (only) in->aux = TIR_MOD_TEST;
    }
}
#endif
/* a trace with a shift by a variable count needs rcx for the count: the pool leaves it out (rax and rdx stay last, for divisions) */
static const uint8_t TA_GPR_POOL_SHIFT[10] = {3U, 6U, 7U, 8U, 9U, 14U, 15U, 5U, 0U, 2U};
static int ta_has_var_shift(const SpTraceIR *ir) {
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op != SP_TIR_ISHL && in->op != SP_TIR_ISHR) continue;
        int is_const = 0;
        for (size_t k = 0U; k < ir->count; k++)
            if (ir->inst[k].dst == in->b && ir->inst[k].op == SP_TIR_CONST_I64) is_const = 1;
        if (!is_const) return 1;
    }
    return 0;
}
static const uint8_t TA_GPR_POOL_DIV[11] = {1U, 3U, 6U, 7U, 8U, 9U, 14U, 15U, 5U, 0U, 2U};
static int ta_uses_rax_rdx(const SpTraceIR *ir, const uint8_t *regs) {
    for (uint32_t v = 1U; v <= ir->nvalues; v++)
        if (regs[v] == 0U || regs[v] == 2U) return 1;
    return 0;
}

/* `s += x` at the end of the iteration: the sum can be computed in the accumulator's own register when nothing after it can leave the
 * trace (a leaving path would see the new value instead of the iteration's start state); an overflow is undone by the inverse
 * operation before it deoptimises. Returns the accumulator PHI, or 0. */
/* a store into an array whose index, type or layout is still to be checked: the check is made at the loop jump, where every store is performed
 * (ta_emit_pending_stores), wherever in the iteration the store stands */
static int ta_store_may_fail(const SpTIRInst *in) {
    if (in->op != SP_TIR_ASTORE || (in->imm & 0x1000U) != 0U || (in->imm & 1U) != 0U) return 0;
    return (in->imm & 3U) == 0U || (in->imm & (TIR_ST_RANGE | TIR_ST_TAG)) != (TIR_ST_RANGE | TIR_ST_TAG);
}
static SpTIRValue ta_coalesce_phi(const SpTraceIR *ir, size_t i) {
    const SpTIRInst *in = &ir->inst[i];
    const SpTIRInst *phi = NULL;
    const int fl = in->op == SP_TIR_FADD || in->op == SP_TIR_FSUB || in->op == SP_TIR_FMUL;   /* floats cannot fail: nothing to undo */
    if ((in->op != SP_TIR_IADD && in->op != SP_TIR_ISUB && !fl) || in->a == 0U || in->b == 0U || in->a == in->b || in->dst == 0U) return 0U;
    phi = trace_def(ir, in->a);
    if (phi == NULL || phi->op != SP_TIR_PHI || phi->b != in->dst || phi->type != (fl ? SP_TIR_T_F64 : SP_TIR_T_I64) || phi->aux != 0U || ta_is_fparam(ir, phi->a)) return 0U;
    for (size_t k = 0U; k < ir->count; k++) {
        const SpTIRInst *o = &ir->inst[k];
        if (o->op == SP_TIR_PHI && o != phi && (o->a == in->a || o->b == in->a)) return 0U;
        if (ta_store_may_fail(o)) return 0U;
        if ((o->op == SP_TIR_ASTORE || o->op == SP_TIR_FSTORE) && (o->a == in->a || o->b == in->a || o->aux == in->a)) return 0U;   /* performed at the loop jump, with the value of now */
        if (k <= i) continue;
        if (o->a == in->a || o->b == in->a || ((o->op == SP_TIR_ASTORE || o->op == SP_TIR_FSTORE) && o->aux == in->a)) return 0U;
        if (o->op != SP_TIR_PHI && o->op != SP_TIR_LOOP && o->op != SP_TIR_CONST_I64 && o->op != SP_TIR_CONST_F64 &&
            o->op != SP_TIR_CONST_BOOL && o->op != SP_TIR_CONST_REF && o->op != SP_TIR_VFIELD) return 0U;
    }
    return phi->dst;
}

/* a raw (ffi) store after which nothing in the iteration can fail (only reads of spill slots, slot writes and more raw stores follow): it is
 * performed where it stands instead of at the loop jump, so its operands need not stay in registers until then */
static int ta_raw_store_tail(const SpTraceIR *ir, size_t i) {
    size_t t = ir->count;
    if ((!sp_tir_store_plain(ir, &ir->inst[i]) && !sp_tir_store_late(ir, &ir->inst[i])) || ir->inst[ir->count - 1U].op != SP_TIR_LOOP) return 0;
    int keyed = 1;   /* only writes under integer keys of tables so far (from the end): they may move entries whose address another write holds */
    while (t > 0U) {   /* the tail: only slot reads / writes and stores that cannot fail up to the loop jump */
        const SpTIRInst *o = &ir->inst[t - 1U];
        if (o->op == SP_TIR_ASTORE && (o->imm & 0x1003U) == 3U && sp_tir_store_late(ir, o)) { if (!keyed) return 0; t--; continue; }
        if (sp_tir_store_plain(ir, o) || sp_tir_store_late(ir, o)) { keyed = 0; t--; }
        else if (o->op == SP_TIR_LDLOC || o->op == SP_TIR_STLOC || o->op == SP_TIR_LOOP || (o->op >= SP_TIR_CONST_I64 && o->op <= SP_TIR_CONST_REF) || (o->op == SP_TIR_GUARD_TRUE && (o->imm & SP_TIR_GUARD_PRED))) t--;
        else break;
    }
    if (i < t) return 0;
    for (size_t j = 0U; j < t; j++)   /* a store before the tail is performed at the loop jump and must not be overtaken */
        if ((ir->inst[j].op == SP_TIR_ASTORE || ir->inst[j].op == SP_TIR_FSTORE) && !ta_store_to_fresh(ir, &ir->inst[j])) return 0;
    return 1;
}
static const uint8_t TA_XMM_POOL[14] = {18U, 19U, 20U, 21U, 22U, 23U, 24U, 25U, 26U, 27U, 28U, 29U, 30U, 31U};   /* xmm2 .. xmm15 */
static _Thread_local int ta_afail;
static _Thread_local uint8_t *g_ra_regs, *g_ra_pinned;   /* the latest register assignment, for trace_side_new */
static _Thread_local uint32_t *g_ra_last;
static uint32_t *ta_cmask;   /* set by the latest successful ta_alloc_regs: bit r of ta_cmask[i] = register r is live across instruction i */
/* SPRINT_TRACE_REGS=N: at most N registers of each kind for a trace, so that the tests get to the spilling */
static size_t ta_pool_limit(size_t n) {
    static int lim = -1;
    if (lim < 0) { const char *e = getenv("SPRINT_TRACE_REGS"); lim = e != NULL && atoi(e) > 0 ? atoi(e) : 0; }
    return lim > 0 && (size_t)lim < n ? (size_t)lim : n;
}
static const char *trace_debug_env(void);
static _Thread_local int g_ra_probe;   /* ta_alloc_regs is only asked whether the registers suffice */
static int ta_alloc_regs(const SpTraceIR *ir, const int32_t *phi_local, uint8_t **regs_out) {
    size_t n = (size_t)ir->nvalues + 1U;
    uint8_t *regs = (uint8_t *)malloc(n);
    uint8_t *pinned = (uint8_t *)calloc(n, 1U);
    uint32_t *last = (uint32_t *)calloc(n, sizeof *last);
    JitRegBank bank, xbank;
    uint8_t *isf = (uint8_t *)calloc(n, 1U);   /* the value is an f64: it lives in an xmm register */
    uint8_t *folded = (uint8_t *)malloc(n);
    int ok = 0;
    if (!regs || !pinned || !last || !isf || !folded || !ta_folded_map(ir, folded) || !phi_local || !regs_out) { ta_afail = __LINE__; goto done; }
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].dst > 0U && ir->inst[i].dst <= ir->nvalues && ir->inst[i].type == SP_TIR_T_F64) isf[ir->inst[i].dst] = 1U;
    jit_ra_init(&xbank, TA_XMM_POOL, ta_pool_limit(sizeof TA_XMM_POOL / sizeof TA_XMM_POOL[0]));
    if (ta_has_var_shift(ir)) jit_ra_init(&bank, TA_GPR_POOL_SHIFT, ta_pool_limit(sizeof TA_GPR_POOL_SHIFT / sizeof TA_GPR_POOL_SHIFT[0]));
    else if (ta_has_div(ir)) jit_ra_init(&bank, TA_GPR_POOL_DIV, ta_pool_limit(sizeof TA_GPR_POOL_DIV / sizeof TA_GPR_POOL_DIV[0]));
    else jit_ra_init(&bank, JIT_TRACE_GPR_POOL, ta_pool_limit(sizeof JIT_TRACE_GPR_POOL / sizeof JIT_TRACE_GPR_POOL[0]));
    memset(regs, UINT8_MAX, n);

    /* Loop-carried values and their entry parameters share one pinned register. */
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_PHI) {
            int picked;
            if (in->dst == 0U || in->dst > ir->nvalues || in->a == 0U || in->a > ir->nvalues ||
                phi_local[in->dst] == -1) { ta_afail = __LINE__; goto done; }
            if (in->aux == 1U) {   /* a sunk object: no register of its own; its entry reference lives only while the field loads run */
                int pa = jit_ra_alloc(isf[in->a] ? &xbank : &bank, (int32_t)in->a);
                if (pa < 0) { ta_afail = __LINE__; goto done; }
                regs[in->a] = (uint8_t)pa;
                continue;
            }
            if (in->aux == 2U) {   /* spilled (ta_spill_phis): the value lives in its slot, LDLOC / STLOC move it */
                regs[in->dst] = TA_SPILL;
                regs[in->a] = TA_SPILL;
                pinned[in->dst] = 1U;
                pinned[in->a] = 1U;
                continue;
            }
            if (ta_is_invariant_mem(ir, in->dst)) {
                regs[in->dst] = TA_MEMREG;
                regs[in->a] = TA_MEMREG;
                pinned[in->dst] = 1U;
                pinned[in->a] = 1U;
                continue;
            }
            picked = jit_ra_alloc(isf[in->dst] ? &xbank : &bank, (int32_t)in->dst);
            if (picked < 0) { ta_afail = __LINE__; goto done; }
            regs[in->dst] = (uint8_t)picked;
            regs[in->a] = (uint8_t)picked;
            pinned[in->dst] = 1U;
            pinned[in->a] = 1U;
        }
    }

    /* Loads hoisted to the entry (before the first loop test) are live across every trip. */
    {
        size_t first_cmp = ir->count;
        for (size_t i = 0U; i < ir->count && first_cmp == ir->count; i++) {
            const SpTIROp o = ir->inst[i].op;
            if (o >= SP_TIR_ICMP_EQ && o <= SP_TIR_FCMP_GE && !ta_is_entry_cmp(ir, i)) first_cmp = i;
        }
        for (size_t i = 0U; i < first_cmp; i++) {
            const SpTIRInst *in = &ir->inst[i];
            int picked;
            if ((in->op != SP_TIR_ALOAD && in->op != SP_TIR_UCELL && in->op != SP_TIR_FLOAD && in->op != SP_TIR_CONST_REF) || in->dst == 0U || in->dst > ir->nvalues) continue;
            {   /* (what only other entry instructions read is a temporary) */
                int in_loop = 0;
                for (size_t k = first_cmp; k < ir->count && !in_loop; k++) {
                    const SpTIRInst *u = &ir->inst[k];
                    if (u->op == SP_TIR_LDLOC) continue;   /* (from its slot) */
                    in_loop = u->a == in->dst || u->b == in->dst || ((u->op == SP_TIR_ASTORE || u->op == SP_TIR_FSTORE) && u->aux == in->dst);
                }
                if (!in_loop) continue;
            }
            picked = jit_ra_alloc(isf[in->dst] ? &xbank : &bank, (int32_t)in->dst);
            if (picked < 0) { ta_afail = __LINE__; goto done; }
            regs[in->dst] = (uint8_t)picked;
            pinned[in->dst] = 1U;
        }
    }

    /* Comparison operands are live across every trip, even though their SSA
     * uses appear only once in the linear instruction list. */
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_ICMP_EQ || in->op == SP_TIR_ICMP_NE || in->op == SP_TIR_ICMP_LT ||
            in->op == SP_TIR_ICMP_LE || in->op == SP_TIR_ICMP_GT || in->op == SP_TIR_ICMP_GE ||
            in->op == SP_TIR_FCMP_EQ || in->op == SP_TIR_FCMP_NE || in->op == SP_TIR_FCMP_LT ||
            in->op == SP_TIR_FCMP_LE || in->op == SP_TIR_FCMP_GT || in->op == SP_TIR_FCMP_GE) {
            SpTIRValue values[2] = {in->a, in->b};
            if (ta_is_entry_cmp(ir, i)) continue;   /* not the loop's test: its operands need no register for the whole loop */
            for (size_t j = 0U; j < 2U; j++) {
                SpTIRValue v = values[j];
                int picked;
                if (v == 0U || v > ir->nvalues || pinned[v] || regs[v] == TA_MEMREG || folded[v]) continue;
                picked = jit_ra_alloc(isf[v] ? &xbank : &bank, (int32_t)v);
                if (picked < 0) { ta_afail = __LINE__; goto done; }
                regs[v] = (uint8_t)picked;
                pinned[v] = 1U;
            }
            break;
        }
    }

    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_LOOP) {
            for (size_t k = 0U; k < ir->count; k++) {
                const SpTIRInst *phi = &ir->inst[k];
                if (phi->op == SP_TIR_PHI && phi->aux != 2U && phi->b > 0U && phi->b <= ir->nvalues)   /* a spilled PHI's back-edge value is written back by an explicit STLOC */
                    last[phi->b] = (uint32_t)i;
            }
        } else {
            if (in->a > 0U && in->a <= ir->nvalues && in->op != SP_TIR_PHI && in->op != SP_TIR_LDLOC)
                last[in->a] = (uint32_t)i;
            if (in->b > 0U && in->b <= ir->nvalues) last[in->b] = (uint32_t)i;
            if ((in->op == SP_TIR_FSTORE || in->op == SP_TIR_ASTORE) && in->aux > 0U && in->aux <= ir->nvalues) last[in->aux] = (uint32_t)i;
        }
    }

    /* The stores of an iteration happen at its end (ta_emit_pending_stores): their operands stay live until then, whatever later
     * instructions do with the same values (this must come after the pass above, which records the last ordinary use). */
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_GUARD_TRUE && (in->imm & SP_TIR_GUARD_PRED) && in->a > 0U && in->a <= ir->nvalues) last[in->a] = (uint32_t)ir->count - 1U;
        if ((in->op != SP_TIR_ASTORE && in->op != SP_TIR_FSTORE) || ta_store_to_fresh(ir, in) || ta_raw_store_tail(ir, i)) continue;
        if (in->a <= ir->nvalues) last[in->a] = (uint32_t)ir->count - 1U;
        if (in->b <= ir->nvalues) last[in->b] = (uint32_t)ir->count - 1U;
        if (in->aux > 0U && in->aux <= ir->nvalues) last[in->aux] = (uint32_t)ir->count - 1U;
    }

    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        const SpTIRInst *const pv = i != 0U ? in - 1 : in;
        const SpTIRValue ends[4] = {pv->a, pv->b, pv->dst, pv->aux};   /* what can have been needed for the last time */
        for (unsigned q = 0U; q < 4U; q++) {
            const SpTIRValue v = ends[q];
            if (v == 0U || v > ir->nvalues) continue;
            if (!pinned[v] && regs[v] != UINT8_MAX && last[v] < (uint32_t)i) {
                uint8_t r = regs[v];
                JitRegBank *bk = ta_isx(r) ? &xbank : &bank;
                if (jit_ra_owner(bk, (int)r) == (int32_t)v) {
                    jit_ra_release(bk, (int)r);
                }
            }
        }
        if (in->dst == 0U || in->op == SP_TIR_PARAM || in->op == SP_TIR_PHI) continue;
        if (in->op == SP_TIR_NEWINST && in->aux == 1U) continue;   /* sunk: no code, no register */
        if (pinned[in->dst]) continue;
        if ((in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_FADD || in->op == SP_TIR_FSUB || in->op == SP_TIR_FMUL) && pinned[in->a] && ta_coalesce_phi(ir, i) != 0U && (isf[in->dst] ? ta_isx(regs[in->a]) && ta_isx(regs[in->b]) : regs[in->a] < 16U && regs[in->b] < 16U)) {
            regs[in->dst] = regs[in->a];
            pinned[in->dst] = 1U;
            continue;
        }
        if (in->op == SP_TIR_UCELL && in->b != 0U && (in->imm & 7U) == 0U) continue;   /* a check only (sp_tir_share_ents) */
        if (in->op == SP_TIR_CONST_I64 && folded[in->dst]) continue;
        if ((in->op == SP_TIR_ICMP_EQ || in->op == SP_TIR_ICMP_NE || in->op == SP_TIR_ICMP_LT ||
             in->op == SP_TIR_ICMP_LE || in->op == SP_TIR_ICMP_GT || in->op == SP_TIR_ICMP_GE ||
             in->op == SP_TIR_FCMP_EQ || in->op == SP_TIR_FCMP_NE || in->op == SP_TIR_FCMP_LT ||
             in->op == SP_TIR_FCMP_LE || in->op == SP_TIR_FCMP_GT || in->op == SP_TIR_FCMP_GE) &&
            i + 1U < ir->count && ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && !(ir->inst[i + 1U].imm & SP_TIR_GUARD_PRED) &&
            ir->inst[i + 1U].a == in->dst) continue;
        if (in->dst > ir->nvalues) { ta_afail = __LINE__; goto done; }
        int chosen = -1;
        if (in->a > 0U && in->a <= ir->nvalues && !pinned[in->a] &&
            regs[in->a] != UINT8_MAX && regs[in->a] != TA_MEMREG && last[in->a] == (uint32_t)i && isf[in->a] == isf[in->dst]) {
            chosen = regs[in->a];
        } else if ((in->op == SP_TIR_FADD || in->op == SP_TIR_FMUL) && in->b > 0U && in->b <= ir->nvalues && !pinned[in->b] &&
                   regs[in->b] != UINT8_MAX && regs[in->b] != TA_MEMREG && last[in->b] == (uint32_t)i && isf[in->b] && isf[in->dst]) {
            chosen = regs[in->b];     /* the right operand dies here: the commutative op writes into it (emitted as dst == rb) */
        } else {
            chosen = jit_ra_alloc(isf[in->dst] ? &xbank : &bank, (int32_t)in->dst);
        }
        if (chosen < 0) { ta_afail = __LINE__; if (trace_debug_env()) { fprintf(stderr, "trace-jit: alloc fails at inst %zu (v%u) live:", i, (unsigned)in->dst); for (uint32_t v = 1U; v <= ir->nvalues; v++) if (regs[v] != UINT8_MAX && regs[v] != TA_MEMREG && regs[v] != TA_SPILL && (pinned[v] || last[v] >= (uint32_t)i)) fprintf(stderr, " v%u%s", (unsigned)v, pinned[v] ? "*" : ""); fputc(10, stderr); if (getenv("SPRINT_TRACE_JIT_DUMP_FAIL")) (void)sp_tir_dump(ir, stderr); } goto done; }
        {
            JitRegBank *bk = isf[in->dst] ? &xbank : &bank;
            if (jit_ra_owner(bk, chosen) != (int32_t)in->dst &&
                !jit_ra_reassign(bk, chosen, (int32_t)in->dst)) { ta_afail = __LINE__; goto done; }
        }
        regs[in->dst] = (uint8_t)chosen;
    }
    if (g_ra_probe) { ok = 1; goto done; }
    {   /* per instruction: the registers holding values that are live across it (the C-call sequence saves just those) */
        uint32_t *def = (uint32_t *)calloc(n, sizeof *def);
        uint32_t *cm = (uint32_t *)calloc(ir->count ? ir->count : 1U, sizeof *cm);
        if (def && cm) {
            for (size_t i = 0U; i < ir->count; i++)
                if (ir->inst[i].dst > 0U && ir->inst[i].dst <= ir->nvalues && !def[ir->inst[i].dst]) def[ir->inst[i].dst] = (uint32_t)i + 1U;
            for (size_t i = 0U; i < ir->count; i++) {
                if (ir->inst[i].op != SP_TIR_FCALL1 && (ir->inst[i].op != SP_TIR_FFCALL || SP_TIR_FF_INLINE(&ir->inst[i]))) continue;
                for (uint32_t v = 1U; v <= ir->nvalues; v++) {
                    uint8_t r = regs[v];
                    if (r >= 32U) continue;
                    if (pinned[v] || (def[v] && def[v] - 1U < (uint32_t)i && last[v] > (uint32_t)i) || (!def[v] && last[v] > (uint32_t)i))
                        cm[i] |= 1U << r;
                }
            }
            free(ta_cmask);
            ta_cmask = cm;
            cm = NULL;
        }
        free(def);
        free(cm);
    }
    free(g_ra_regs); free(g_ra_pinned); free(g_ra_last);
    g_ra_regs = (uint8_t *)malloc(n);
    if (g_ra_regs != NULL) memcpy(g_ra_regs, regs, n);
    g_ra_pinned = pinned; g_ra_last = last;
    pinned = NULL; last = NULL;
    *regs_out = regs;
    regs = NULL;
    ok = 1;
done:
    free(regs);
    free(pinned);
    free(last);
    free(isf);
    free(folded);
    return ok;
}

/* A trace keeps module variables in scratch slots above the frame's operand stack; on every exit the registers holding them are
 * stored there (the snapshot maps only describe the frame's own slots), and jit_trace_site copies them back to vm->slots. */
static int ta_emit_module_stores(const SpTraceIR *ir, const int32_t *phi_local, const uint8_t *regs, uint32_t slot0, TraceAsm *a) {
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op != SP_TIR_PHI || in->dst > ir->nvalues || phi_local[in->dst] < 0 || (uint32_t)phi_local[in->dst] < slot0) continue;
        if (regs[in->dst] == TA_MEMREG || regs[in->dst] == TA_SPILL) continue;
        if (in->aux == 1U) { if (!ta_materialize(ir, regs, in->dst, (uint32_t)phi_local[in->dst], a)) return 0; continue; }
        if ((regs[in->dst] >= 16U && !ta_isx(regs[in->dst])) || !ta_local_store_reg(a, (uint32_t)phi_local[in->dst], regs[in->dst])) return 0;
    }
    return 1;
}

static _Thread_local size_t fail_at;
/* call *r10 (a C function of one double) saving only the caller-saved registers that hold live values: the stack stays 16-byte aligned at the call */
/* C functions known to have no effect besides their result (errno aside): a trace may re-run an iteration after a deoptimisation, so only
 * these are called from compiled traces */
/* math.max / math.min of two ints (the interpreter keeps the first argument unless the second compares greater / smaller) */
static int64_t trace_imax(int64_t a, int64_t b) { return b > a ? b : a; }
static int64_t trace_imin(int64_t a, int64_t b) { return b < a ? b : a; }
static int trace_pin(SpValue v);
static int64_t trace_streq(SString *a, SString *b) {
    if (a == b) return 1;
    if (a->len != b->len) return 0;
    if (a->len <= 32U && str_hash(a) != str_hash(b)) return 0;   /* the hashes stay: the next comparison is decided in place */
    return memcmp(a->dp, b->dp, a->len) == 0;
}
/* ---- calls of the library's functions of strings (SP_TIR_FF_CALL) -------------------------------------------------------------
 * A description per call: the arguments, those the trace does not know left open. One instruction hands over two values; a call that needs
 * more has instructions before it that only put theirs in place and give the number 0, which the next one takes as an argument, so that the
 * order stays. Nothing but the result is changed: an iteration that begins anew does the call again. */
enum { TC_ARGS = 10, TC_PARTS = 12, TC_OPS = 8, TC_RES = 8 };
typedef struct TraceCallOp { struct TraceCall *c; uint64_t hash; int64_t *g[2]; double *x[2]; } TraceCallOp;
struct TraceCall {
    struct TraceCall *next;
    NativeFn fn;
    int argc, what, sub;
    int mixed;                     /* tonumber: integers are given as floats, both came lately */
    SpValue res[TC_RES + 1];       /* string.match, gmatch, tonumber: the values, and how far gmatch got */
    unsigned nparts, nops;         /* nparts: the result is these texts and numbers in a row, unless one of them is out of the ordinary */
    int straight;                  /* the parts are the arguments */
    int64_t none; double nonex;    /* where an operand that carries nothing goes */
    SpValue argv[TC_ARGS];
    SpValue part[TC_PARTS];
    int8_t from[TC_PARTS];         /* the part is argument from[k] (-1: a text of the format) */
    TraceCallOp op[TC_OPS];
};
/* what a call is, the same number for the same call in another trace of the loop (its operands aside) */
static uint64_t trace_call_hash(uint64_t imm) { return ((const TraceCallOp *)(uintptr_t)imm)->hash; }
/* does it hand over arguments, or leave its results where only its own trace looks? */
static int trace_call_part(uint64_t imm) { const TraceCallOp *const o = (const TraceCallOp *)(uintptr_t)imm; return o->c->what >= 6 || o != &o->c->op[o->c->nops - 1U]; }
#if SP_JIT_X86
static int64_t trace_call_arg(int64_t g0, int64_t g1, VM *vm, const TraceCallOp *o, double x0, double x1) {
    (void)vm;
    *o->g[0] = g0; *o->g[1] = g1; *o->x[0] = x0; *o->x[1] = x1;
    return 0;
}
/* a copy of a value, read in two halves (one of them was stored just now, and a load of both at once would have to wait until that store is done)
 * and written in one piece (the library function may read it so) */
static inline void trace_call_copy(SpValue *to, const SpValue *from) {
    const __m128i lo = _mm_loadl_epi64((const __m128i *)(const void *)from);
    _mm_storeu_si128((__m128i *)(void *)to, _mm_castps_si128(_mm_loadh_pi(_mm_castsi128_ps(lo), (const __m64 *)(const void *)((const char *)from + 8))));
}
_Static_assert(sizeof(SpValue) == 16U, "trace_call_copy");
static int64_t trace_call_go(int64_t g0, int64_t g1, VM *vm, const TraceCallOp *o, double x0, double x1) {
    struct TraceCall *const c = o->c;
    SP_NOINIT SpValue v[TC_PARTS];
    *o->g[0] = g0; *o->g[1] = g1; *o->x[0] = x0; *o->x[1] = x1;
    if (c->nparts != 0U) {
        const SpValue *ops = c->argv;
        if (!c->straight) {
            for (unsigned k = 0U; k < c->nparts; k++) trace_call_copy(&v[k], c->from[k] < 0 ? &c->part[k] : &c->argv[c->from[k]]);
            ops = v;
        }
        SString *const s = vm_concat_short(vm, ops, c->nparts);
        if (s != NULL) return (int64_t)(intptr_t)s;
    }
    if (c->sub && c->argv[1].type == T_INT && c->argv[2].type == T_INT && c->argv[1].as.i > 0) {   /* a piece from the middle */
        const SString *const s = AS_STR(c->argv[0]);
        const int64_t i = c->argv[1].as.i, to = c->argv[2].as.i < 0 ? c->argv[2].as.i + (int64_t)s->len + 1 : c->argv[2].as.i < (int64_t)s->len ? c->argv[2].as.i : (int64_t)s->len;
        if (to == i && vm->ch1[(unsigned char)s->dp[i - 1]] != NULL) return (int64_t)(intptr_t)vm->ch1[(unsigned char)s->dp[i - 1]];
        if (to > i) {
            SString *const piece = vm_new_string(vm, s->dp + i - 1, (size_t)(to - i + 1));
            return (int64_t)(intptr_t)piece;
        }
    }
    const int code = vm->pend_code;
    const SpValue po = vm->pend_obj;
    if (c->what == 8) {   /* 1 = an integer, 2 = a float, 0 = no number */
        c->res[0] = v_nil();
        if (c->fn(vm, c->argc, c->argv, &c->res[0])) { vm->pend_code = code; vm->pend_obj = po; return -1; }
        if (c->mixed && c->res[0].type == T_INT && c->res[0].as.i <= 1LL << 53 && c->res[0].as.i >= -(1LL << 53)) c->res[0] = v_float((double)c->res[0].as.i);
        return c->res[0].type == T_INT ? 1 : c->res[0].type == T_FLOAT ? 2 : 0;
    }
    if (c->what == 4 || c->what >= 6) {
        const int64_t r = c->what == 4 ? lua_find_pair(vm, c->argc, c->argv) : lua_match_into(vm, c->argv, c->what == 7, c->res, TC_RES);
        if (r < 0) { vm->pend_code = code; vm->pend_obj = po; }
        return r;
    }
    SpValue r = v_nil();
    for (int k = 0; k < c->argc; k++) trace_call_copy(&v[k], &c->argv[k]);
    vm->in_pure = 1;
    const int failed = c->fn(vm, c->argc, v, &r);
    vm->in_pure = 0;
    if (failed) { vm->pend_code = code; vm->pend_obj = po; return 0; }
    return r.type == T_STRING ? (int64_t)(intptr_t)r.as.o : 0;
}
#define TRACE_FF_CODE(in) (((in)->aux & SP_TIR_FF_CALL) ? trace_call_code((in)->imm) : (in)->imm)
static uint64_t trace_call_code(uint64_t imm) {
    const TraceCallOp *const o = (const TraceCallOp *)(uintptr_t)imm;
    return (uint64_t)(uintptr_t)(o == &o->c->op[o->c->nops - 1U] ? trace_call_go : trace_call_arg);
}
/* the call of d with the n values a: *out = its result (a string, or what lua_find_pair gives) */
static const char *trace_text_call(SpTraceIR *ir, VM *vm, const NativeDesc *d, const SpTIRValue *a, unsigned n, SpTIRValue *out, struct TraceCall **made) {
    static const char *const bad = "string function: operands";
    const int what = lua_text_native(d);
    SpTIRValue open[TC_ARGS], token = 0U;
    uint8_t at[TC_ARGS];
    unsigned nopen = 0U, k = 0U;
    if (n < (unsigned)d->min_args || n > TC_ARGS || n == 0U) return bad;
    struct TraceCall *const c = (struct TraceCall *)calloc(1U, sizeof *c);
    if (c == NULL) return bad;
    *made = c;
    c->next = vm->trace_calls;
    vm->trace_calls = c;
    c->fn = d->fn;
    c->argc = (int)n;
    c->what = what;
    c->sub = lua_trace_native(d) == 7 && n == 3U;
    for (unsigned i = 0U; i < n; i++) {
        const SpTIRInst *const in = trace_def(ir, a[i]);
        if (in == NULL) return bad;
        if (in->op == SP_TIR_CONST_I64) { c->argv[i] = v_int((int64_t)in->imm); continue; }
        if (in->op == SP_TIR_CONST_F64) { double f; memcpy(&f, &in->imm, sizeof f); c->argv[i] = v_float(f); continue; }
        if (in->op == SP_TIR_CONST_BOOL) { c->argv[i] = v_bool(in->imm != 0U); continue; }
        if (in->op == SP_TIR_CONST_REF) {
            if (in->aux == (uint32_t)T_NIL) c->argv[i] = v_nil();
            else if (in->aux == (uint32_t)T_STRING) c->argv[i] = v_obj(T_STRING, (void *)(uintptr_t)in->imm);
            else return bad;
            continue;
        }
        switch (ir->value_types[a[i]]) {
        case SP_TIR_T_I64: c->argv[i] = v_int(0); break;
        case SP_TIR_T_F64: c->argv[i] = v_float(0.0); break;
        case SP_TIR_T_REF: if (trace_ir_runtime_type(ir, a[i]) != (uint8_t)T_STRING) return bad; c->argv[i] = v_obj(T_STRING, NULL); break;
        case SP_TIR_T_BOOL: default: return bad;
        }
        open[nopen] = a[i];
        at[nopen++] = (uint8_t)i;
    }
    if (nopen == 0U) return "string function: of constants";
    if (what == 2 || what == 5) { c->nparts = n; c->straight = 1; for (unsigned i = 0U; i < n; i++) if (c->argv[i].type != T_STRING && c->argv[i].type != T_INT && c->argv[i].type != T_FLOAT) return bad; }
    if (what == 5 && n != 1U) return bad;
    if (what == 3) {   /* only %s and %d of what they say: the texts around them and the values, in a row */
        if (c->argv[0].type != T_STRING || c->argv[0].as.o == NULL) return "string.format: a format that is not known";
        const SString *const f = AS_STR(c->argv[0]);
        unsigned p = 0U, arg = 1U;
        int plain = 1;
        for (uint32_t i = 0U; i < f->len && plain;) {
            uint32_t j = i;
            if (p >= TC_PARTS) { plain = 0; break; }
            while (j < f->len && f->dp[j] != '%') j++;
            if (j > i) {
                SString *const t = vm_new_string(vm, f->dp + i, j - i);
                if (!trace_pin(v_obj(T_STRING, t))) return bad;
                c->part[p] = v_obj(T_STRING, t); c->from[p++] = -1;
                i = j;
                continue;
            }
            const char ch = i + 1U < f->len ? f->dp[i + 1U] : 0;
            if (arg >= n || !((ch == 'd' && c->argv[arg].type == T_INT) || (ch == 's' && (c->argv[arg].type == T_INT || c->argv[arg].type == T_STRING)))) { plain = 0; break; }
            c->from[p++] = (int8_t)arg++;
            i += 2U;
        }
        if (plain) c->nparts = p;
    }
    while (k < nopen) {
        TraceCallOp *const o = &c->op[c->nops];
        SpTIRValue v[2] = {0U, 0U};
        unsigned m = 0U, ng = 0U, nx = 0U, aux = SP_TIR_FF_CALL;
        if (c->nops >= TC_OPS) return bad;
        o->c = c;
        o->hash = (uint64_t)(uintptr_t)d->fn * UINT64_C(0x9E3779B97F4A7C15) + n * 64U + c->nops;
        for (unsigned i = 0U; i < n; i++) o->hash = (o->hash ^ o->hash >> 31 ^ (uint64_t)c->argv[i].as.i) * UINT64_C(0x9E3779B97F4A7C15) + (uint64_t)c->argv[i].type;
        o->g[0] = o->g[1] = &c->none; o->x[0] = o->x[1] = &c->nonex;
        if (token != 0U) { v[m++] = token; ng++; }
        for (; m < 2U && k < nopen; m++, k++) {
            v[m] = open[k];
            if (ir->value_types[v[m]] == SP_TIR_T_F64) { aux |= 4U << m; o->x[nx++] = &c->argv[at[k]].as.f; }
            else o->g[ng++] = &c->argv[at[k]].as.i;
        }
        c->nops++;
        if (!sp_tir_emit_ffcall(ir, k < nopen || what == 4 || what >= 6 ? SP_TIR_T_I64 : SP_TIR_T_REF, (uint64_t)(uintptr_t)o, aux | m, v[0], v[1], &token)) return bad;
    }
    *out = token;
    return NULL;
}
#else
#define TRACE_FF_CODE(in) ((in)->imm)
#endif
static int64_t trace_strcmp(const SString *a, const SString *b) {   /* the interpreter's order: bytes, then length */
    const size_t n = a->len < b->len ? a->len : b->len;
    const int c = n != 0U ? memcmp(a->dp, b->dp, n) : 0;
    return c != 0 ? c : a->len < b->len ? -1 : a->len > b->len;
}
static double trace_fmax(double a, double b) { return b > a ? b : a; }
static double trace_fmin(double a, double b) { return b < a ? b : a; }
/* min / max of two values of the same type, kept as a call in the IR and emitted as two or three instructions. A NaN operand leaves the trace. */
static int trace_minmax(SpTraceIR *ir, int mx, SpTIRValue a, SpTIRValue b, SpTIRValue *out) {
    const int f = ir->value_types[a] == SP_TIR_T_F64;
    const uint64_t fn = f ? (uint64_t)(uintptr_t)(mx ? trace_fmax : trace_fmin) : (uint64_t)(uintptr_t)(mx ? trace_imax : trace_imin);
    return sp_tir_emit_ffcall(ir, f ? SP_TIR_T_F64 : SP_TIR_T_I64, fn, 2U | (f ? 12U : 0U) | (mx ? SP_TIR_FF_MAX : SP_TIR_FF_MIN), a, b, out);
}

static int trace_ffi_pure(const void *fn) {
    static double (*const f1[])(double) = {sin, cos, tan, asin, acos, atan, sinh, cosh, tanh, exp, exp2, log, log2, log10, sqrt, cbrt, fabs, floor, ceil, round, trunc};
    static double (*const f2[])(double, double) = {pow, hypot, fmod, atan2, fmin, fmax, fdim, copysign};
    static float (*const g1[])(float) = {sinf, cosf, tanf, asinf, acosf, atanf, sinhf, coshf, tanhf, expf, exp2f, logf, log2f, log10f, sqrtf, cbrtf, fabsf, floorf, ceilf, roundf, truncf};
    static float (*const g2[])(float, float) = {powf, hypotf, fmodf, atan2f, fminf, fmaxf, fdimf, copysignf};
    int (*fa)(int) = abs;
    long (*fl)(long) = labs;
    long long (*fll)(long long) = llabs;
    const uintptr_t u = (uintptr_t)fn;
    for (size_t i = 0U; i < sizeof f1 / sizeof f1[0]; i++) if (u == (uintptr_t)f1[i]) return 1;
    for (size_t i = 0U; i < sizeof f2 / sizeof f2[0]; i++) if (u == (uintptr_t)f2[i]) return 1;
    for (size_t i = 0U; i < sizeof g1 / sizeof g1[0]; i++) if (u == (uintptr_t)g1[i]) return 1;
    for (size_t i = 0U; i < sizeof g2 / sizeof g2[0]; i++) if (u == (uintptr_t)g2[i]) return 1;
    return u == (uintptr_t)fa || u == (uintptr_t)fl || u == (uintptr_t)fll;
}
static int ta_fcall_live(TraceAsm *a, uint32_t live, const uint8_t *pre, size_t npre, const uint8_t *post, size_t npost) {
    static const uint8_t gpr[7] = {0U, 1U, 2U, 6U, 7U, 8U, 9U};
    uint8_t g[8], x[14], b[16];
    unsigned ng = 0U, nx = 0U;
    uint32_t sz, pad;
    for (unsigned k = 0U; k < 7U; k++) if (live & (1U << gpr[k])) g[ng++] = gpr[k];
    g[ng++] = 11U;   /* the budget counter */
    for (unsigned k = 18U; k < 32U; k++) if (live & (1U << k)) x[nx++] = (uint8_t)(k - TA_XBASE);
    pad = (ng & 1U) ? 0U : 8U;
    sz = 16U * nx + pad;
    for (unsigned k = 0U; k < ng; k++) {
        size_t n = 0U;
        if (g[k] >= 8U) b[n++] = 0x41U;
        b[n++] = (uint8_t)(0x50U | (g[k] & 7U));
        if (!ta_raw_bytes(a, b, n)) return 0;
    }
    if (sz) {
        uint8_t o[7] = {0x48U, 0x81U, 0xecU, (uint8_t)sz, (uint8_t)(sz >> 8), 0U, 0U};
        if (!ta_raw_bytes(a, o, 7U)) return 0;
    }
    for (unsigned k = 0U; k < nx; k++) {
        uint8_t o[9]; size_t n = 0U; uint32_t d = 16U * k;
        if (x[k] >= 8U) o[n++] = 0x44U;
        o[n++] = 0x0fU; o[n++] = 0x11U; o[n++] = (uint8_t)(0x84U | ((x[k] & 7U) << 3)); o[n++] = 0x24U;
        o[n++] = (uint8_t)d; o[n++] = (uint8_t)(d >> 8); o[n++] = 0U; o[n++] = 0U;
        if (!ta_raw_bytes(a, o, n)) return 0;
    }
    if (npre && !ta_raw_bytes(a, pre, npre)) return 0;
    { static const uint8_t call[3] = {0x41U, 0xffU, 0xd2U}; if (!ta_raw_bytes(a, call, 3U)) return 0; }
    if (npost && !ta_raw_bytes(a, post, npost)) return 0;
    for (unsigned k = 0U; k < nx; k++) {
        uint8_t o[9]; size_t n = 0U; uint32_t d = 16U * k;
        if (x[k] >= 8U) o[n++] = 0x44U;
        o[n++] = 0x0fU; o[n++] = 0x10U; o[n++] = (uint8_t)(0x84U | ((x[k] & 7U) << 3)); o[n++] = 0x24U;
        o[n++] = (uint8_t)d; o[n++] = (uint8_t)(d >> 8); o[n++] = 0U; o[n++] = 0U;
        if (!ta_raw_bytes(a, o, n)) return 0;
    }
    if (sz) {
        uint8_t o[7] = {0x48U, 0x81U, 0xc4U, (uint8_t)sz, (uint8_t)(sz >> 8), 0U, 0U};
        if (!ta_raw_bytes(a, o, 7U)) return 0;
    }
    for (unsigned k = ng; k-- > 0U;) {
        size_t n = 0U;
        if (g[k] >= 8U) b[n++] = 0x41U;
        b[n++] = (uint8_t)(0x58U | (g[k] & 7U));
        if (!ta_raw_bytes(a, b, n)) return 0;
    }
    return 1;
}
#if SP_JIT_X86
/* reg op [base + disp] (disp fits 8 bits) */
static size_t ta_enc_mem(uint8_t *o, int w, uint8_t opc, uint8_t reg, uint8_t base, int8_t disp) {
    size_t n = 0U;
    o[n++] = (uint8_t)(0x40U | (w ? 8U : 0U) | (reg >= 8U ? 4U : 0U) | (base >= 8U ? 1U : 0U));
    o[n++] = opc;
    o[n++] = (uint8_t)(0x40U | ((reg & 7U) << 3) | (base & 7U));
    if ((base & 7U) == 4U) o[n++] = 0x24U;
    o[n++] = (uint8_t)disp;
    return n;
}
#if SP_JIT_X86
/* go on at runtime->side[k]; until there is something to go to that is the code right behind */
static int ta_side_jump(TraceAsm *a, TraceRuntimeCells *runtime, unsigned k) {
    static const uint8_t j[3] = {0x41U, 0xffU, 0x22U};   /* jmp [r10] */
    if (a->from[k] == 0U || a->from[k] == UINT32_MAX || a->from[k] <= a->body) return 1;
    if (!ta_reg_imm(a, 10U, (uint64_t)(uintptr_t)&runtime->side[k]) || !ta_raw(a, j, sizeof j)) return 0;
    a->cont[k] = (uint32_t)a->len;
    return 1;
}
#endif
static int ta_jcc_open(TraceAsm *a, uint8_t cc, size_t *at) {   /* a forward jcc rel32, closed by ta_jcc_close */
    const uint8_t j[6] = {0x0fU, cc, 0U, 0U, 0U, 0U};
    if (!ta_raw(a, j, sizeof j)) return 0;
    *at = a->len;
    return 1;
}
static void ta_jcc_close(TraceAsm *a, size_t at) {
    const int32_t rel = (int32_t)(a->len - at);
    memcpy(a->bytes + at - 4U, &rel, 4U);
}
/* the cheap part of a == b for two strings; r10 = 0 / 1 at the jumps `out` (three), otherwise the bytes have to be compared */
static int ta_streq_fast(TraceAsm *a, uint8_t ra, uint8_t rb, size_t *out) {
    static const uint8_t zero[6] = {0x41U, 0xbaU, 0U, 0U, 0U, 0U}, one[6] = {0x41U, 0xbaU, 1U, 0U, 0U, 0U}, tst[3] = {0x45U, 0x85U, 0xd2U};   /* mov r10d, 0 / 1 keep the flags; test r10d, r10d */
    uint8_t b[16];
    size_t n, nh1, nh2;
    if (!ta_reg_cmp(a, ra, rb) || !ta_raw(a, one, sizeof one) || !ta_jcc_open(a, 0x84U, &out[0])) return 0;
    n = ta_enc_mem(b, 0, 0x8bU, 10U, ra, L_SSTR_LEN); n += ta_enc_mem(b + n, 0, 0x3bU, 10U, rb, L_SSTR_LEN);
    if (!ta_raw(a, b, n) || !ta_raw(a, zero, sizeof zero) || !ta_jcc_open(a, 0x85U, &out[1])) return 0;
    n = ta_enc_mem(b, 0, 0x8bU, 10U, rb, L_SSTR_HASH);   /* two hashes that are there and differ */
    if (!ta_raw(a, b, n) || !ta_raw(a, tst, sizeof tst) || !ta_jcc_open(a, 0x84U, &nh1)) return 0;
    n = ta_enc_mem(b, 0, 0x8bU, 10U, ra, L_SSTR_HASH);
    if (!ta_raw(a, b, n) || !ta_raw(a, tst, sizeof tst) || !ta_jcc_open(a, 0x84U, &nh2)) return 0;
    n = ta_enc_mem(b, 0, 0x3bU, 10U, rb, L_SSTR_HASH);
    if (!ta_raw(a, b, n) || !ta_raw(a, zero, sizeof zero) || !ta_jcc_open(a, 0x85U, &out[2])) return 0;
    ta_jcc_close(a, nh1);
    ta_jcc_close(a, nh2);
    return 1;
}
#endif
static int ta_emit_trace_ir(const SpTraceIR *ir, const int32_t *phi_local, unsigned nmod,
                            const SpJitSnapshotSet *snapshot_set, uint8_t slot,
                            TraceRuntimeCells *runtime, TraceAsm *a, size_t *frame_size_out) {
    size_t frame_size = 16U;
    fail_at = SIZE_MAX;
    uint8_t *regs = NULL;
    size_t pending[16], npending = 0U;
    uint8_t ppred[16], next_pred = UINT8_MAX;
    SpTIROp undo_op[4];
    uint8_t undo_dst[4], undo_src[4];
    unsigned nundo = 0U;   /* ASTORE instructions deferred to the end of the iteration */
    int budget_in = 0;
#if SP_JIT_X86
    size_t skip_at = SIZE_MAX;   /* the read a missing entry skips the rest of the iteration at (ta_skip_at) */
#endif
    uint32_t exit_token = 0U, deopt_token = 0U, miss_token = 0U, budget_token = 0U;
    int ok = 0;
    if (!snapshot_set ||
        !sp_jit_snapshot_make_token(slot, (uint8_t)SP_JIT_SNAPSHOT_EXIT, &exit_token) ||
        !sp_jit_snapshot_make_token(slot, (uint8_t)SP_JIT_SNAPSHOT_DEOPT, &deopt_token) ||
        !sp_jit_snapshot_make_token(slot, (uint8_t)SP_JIT_SNAPSHOT_MISS, &miss_token) ||
        !sp_jit_snapshot_make_token(slot, (uint8_t)SP_JIT_SNAPSHOT_BUDGET, &budget_token) ||
        ir->nvalues > 2048U || !ta_alloc_regs(ir, phi_local, &regs) || !ta_emit_prologue(a, frame_size)) goto done;
#if SP_JIT_X86
    skip_at = ta_skip_at(ir, regs);
    if (skip_at != SIZE_MAX && trace_debug_env()) (void)fprintf(stderr, "trace-jit: a missing entry skips the rest of the iteration\n");
#endif

    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        a->gl = TA_DEOPT;
        if (a->off != NULL) a->off[i] = (uint32_t)a->len;
        a->cur = (uint32_t)i;
        if (a->body == 0U && a->label_set[TA_LOOP]) a->body = (uint32_t)i;
#if SP_JIT_X86
        {   /* the guard this instruction is, or is fused with: of a recorded branch? */
            const SpTIRInst *gd = in->op == SP_TIR_GUARD_TRUE ? in : i + 1U < ir->count && ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && ir->inst[i + 1U].a == in->dst ? in + 1 : NULL;
            if (gd != NULL && (gd->imm & SP_TIR_GUARD_LEAVE)) a->gl = TA_EXIT;
            else if (gd != NULL && (gd->imm & (SP_TIR_GUARD_DEOPT | SP_TIR_GUARD_ENTRY | SP_TIR_GUARD_PRED)) == SP_TIR_GUARD_DEOPT)
                for (unsigned k = 0U; k < g_nbr; k++) if (g_br[k].at == gd->aux) { a->gl = TA_LINK0 + k; if (a->from[k] == 0U) a->from[k] = (uint32_t)(gd - ir->inst); else if (a->from[k] != (uint32_t)(gd - ir->inst)) a->from[k] = UINT32_MAX; }
        }
#endif
        uint8_t dst = in->dst > 0U && in->dst <= ir->nvalues ? regs[in->dst] : UINT8_MAX;
        fail_at = i;
        uint8_t ra = in->a > 0U && in->a <= ir->nvalues ? regs[in->a] : UINT8_MAX;
        uint8_t rb = in->b > 0U && in->b <= ir->nvalues ? regs[in->b] : UINT8_MAX;
#if SP_JIT_X86
        if (ir->recheck && in->op != SP_TIR_PARAM && in->op != SP_TIR_PHI && !a->label_set[TA_RECHECK]) {
            /* the budget is read once, in front of the label: vm->ileft keeps what it was at entry, which tells the first turn from later ones (ta_skip_first_turn) */
            if ((!budget_in && !ta_load_budget(a)) || !ta_label(a, TA_RECHECK) || !ta_vm_imm(a, 0xc7U, 0U, 0)) goto done;
            budget_in = 1;
        }
#endif
        /* what leaves r10 alone */
        if (!a->label_set[TA_LOOP] || !((in->op == SP_TIR_ALOAD && (in->aux & TIR_AL_BASE)) || in->op == SP_TIR_ASTORE || in->op == SP_TIR_LOOP || in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_FADD ||
                                        in->op == SP_TIR_FSUB || in->op == SP_TIR_FMUL || (in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_ICMP_GE) || (in->op == SP_TIR_GUARD_TRUE && ra == UINT8_MAX))) a->ea_base = 0U;
        /* a check before the loop starts leaves through TA_DEOPT, which writes the budget register back: it must hold the budget by then */
        if (!a->label_set[TA_LOOP]) {
            const int checks = (in->op == SP_TIR_PARAM && (in->aux & 0x40000000U) != 0U) || (in->op == SP_TIR_UCELL && in->imm == TIR_TAB_ADDR) || in->op == SP_TIR_CGUARD || in->op == SP_TIR_GUARD_TRUE || in->op == SP_TIR_ALOAD || (in->op == SP_TIR_UCELL && in->imm == TIR_TAB_RUN) ||
                               ((in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_ICMP_GE) && ta_is_entry_cmp(ir, i));
            const int plain = in->op == SP_TIR_PARAM || in->op == SP_TIR_PHI || in->op == SP_TIR_CONST_I64 || in->op == SP_TIR_CONST_F64 || in->op == SP_TIR_CONST_BOOL || in->op == SP_TIR_CONST_REF;
            if ((checks || !plain) && !budget_in) { if (!ta_load_budget(a)) goto done; budget_in = 1; }
            if (!checks && !plain && !ir->recheck) budget_in = 0;   /* (read again right in front of the loop) */
        }
        switch (in->op) {
        case SP_TIR_PARAM:
            if (in->a != 0U && (in->aux & 0x40000000U) != 0U) {   /* a[cur - 1] read once at entry (sp_tir_forward_arrays); the array is in ra, the counter in rb */
                const int32_t off = (int32_t)(in->aux & 0xffU);
                /* every check runs on r10 = counter - off and leaves the counter register alone, so a deopt sees the live counter */
                if ((dst >= 16U && !ta_isx(dst)) || ra >= 16U || rb >= 16U) goto done;
                if (in->aux & 0x100U) {
                    if (!ta_xt_is(a, ra, (uint8_t)in->imm) || !ta_reg_mov(a, 10U, rb) || !ta_alu_imm(a, 10U, 5U, off) || !ta_ab_bounds(a, ra, 10U) ||
                        !ta_jcc(a, 0x83U, TA_DEOPT) || !ta_alu_imm(a, rb, 5U, off) || !ta_pk_access(a, ra, rb, dst, 0) || !ta_alu_imm(a, rb, 0U, off)) goto done;
                } else if (!ta_xt_notpacked(a, ra) || !ta_reg_mov(a, 10U, rb) || !ta_alu_imm(a, 10U, 5U, off) || !ta_ab_bounds(a, ra, 10U) ||
                           !ta_jcc(a, 0x83U, TA_DEOPT) || !ta_ab_addr(a, ra, 10U) || !ta_ab_tag(a, (uint8_t)in->imm) || !ta_jcc(a, 0x85U, TA_DEOPT) ||
                           !ta_ab_load(a, dst)) goto done;
                break;
            }
            if (in->a != 0U && (in->aux & 0x80000000U) != 0U) {   /* the value of upvalue cell idx of the closure in ra (sp_tir_forward_fields): leave unless it is the guarded closure */
                const uint8_t want = in->type == SP_TIR_T_I64 ? (uint8_t)T_INT : in->type == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : (uint8_t)T_BOOL;
                if ((dst >= 16U && !ta_isx(dst)) || ra >= 16U ||
                    !((in->aux & 0x20000000U) != 0U ? ta_class_guard_to_off(a, ra, in->imm, TA_MISS, (int32_t)L_SFUNC_PROTO)   /* any closure of that function */
                                                    : ta_reg_imm(a, 10U, in->imm) && ta_reg_binop(a, ra, 10U, 0x39U) && ta_jcc(a, 0x85U, TA_MISS)) ||
                    !ta_mem_load(a, 10U, ra, (uint32_t)offsetof(SFunc, up)) ||
                    !ta_mem_load(a, 10U, 10U, (in->aux & 0xffffU) * 8U) ||
                    !ta_field_tagcmp(a, 10U, (uint32_t)offsetof(SCell, v), want) || !ta_jcc(a, 0x85U, TA_MISS) ||
                    !ta_field_load(a, dst, 10U, (uint32_t)offsetof(SCell, v))) goto done;
                break;
            }
#if SP_JIT_X86
            if (in->a != 0U && (in->imm & 1U) != 0U) {   /* a field of a sunk table */
                const uint8_t want = in->type == SP_TIR_T_I64 ? (uint8_t)T_INT : in->type == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : (uint8_t)T_BOOL;
                if ((dst >= 16U && !ta_isx(dst)) || ra >= 16U || !ta_sunk_field(a, ra, dst, (const struct TraceShape *)(uintptr_t)(in->imm & ~UINT64_C(1)), in->aux, want)) goto done;
                break;
            }
#endif
            if (in->a != 0U) {   /* a field of a sunk object, read once at entry: a wrong class or field type leaves with no side effect */
                const uint8_t want = in->type == SP_TIR_T_I64 ? (uint8_t)T_INT : in->type == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : (uint8_t)T_BOOL;
                if ((dst >= 16U && !ta_isx(dst)) || ra >= 16U || !ta_class_guard_to(a, ra, in->imm, TA_MISS) ||
                    !ta_field_tagcmp(a, ra, in->aux, want) || !ta_jcc(a, 0x85U, TA_MISS) ||
                    !ta_field_load(a, dst, ra, in->aux)) goto done;
                break;
            }
            if (dst == TA_MEMREG || dst == TA_SPILL) {   /* loop-invariant (or spilled): only the entry type guard, the value is in its slot */
                if (in->imm >= snapshot_set->loop_map.slot_count + nmod ||
                    !ta_local_type_guard(a, (uint32_t)in->imm, in->type == SP_TIR_T_REF ? (uint8_t)in->aux : in->type == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : (uint8_t)T_INT)) goto done;
                break;
            }
            if (dst == UINT8_MAX || in->imm >= snapshot_set->loop_map.slot_count + nmod ||
                !ta_local_type_guard(a, (uint32_t)in->imm,
                    in->type == SP_TIR_T_I64 ? (uint8_t)T_INT :
                    in->type == SP_TIR_T_F64 ? (uint8_t)T_FLOAT :
                    in->type == SP_TIR_T_BOOL ? (uint8_t)T_BOOL : (uint8_t)in->aux) ||
                !ta_local_load_reg(a, (uint32_t)in->imm, dst)) goto done;
            break;
        case SP_TIR_PHI:
            /* The entry PARAM and loop-carried PHI share a pinned native register. */
            break;
        case SP_TIR_CONST_I64: case SP_TIR_CONST_F64:
            if (in->op == SP_TIR_CONST_I64 && ta_is_folded(ir, in->dst)) break;   /* used as an immediate */
            if (ta_isx(dst)) {   /* r10 is the scratch outside the pool */
                if (!ta_reg_imm(a, 10U, in->imm) || !ta_movq_xg(a, (uint8_t)(dst - TA_XBASE), 10U)) goto done;
                break;
            }
            if (dst == UINT8_MAX || !ta_reg_imm(a, dst, in->imm)) goto done;
            break;
        case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF:
            if (dst == UINT8_MAX || !ta_reg_imm(a, dst, in->imm)) goto done;
            break;
        case SP_TIR_GUARD_TRUE:
            if (in->imm & SP_TIR_GUARD_PRED) {   /* not an exit: the next store happens only when the condition holds */
                if (ra == UINT8_MAX || ra >= 16U || next_pred != UINT8_MAX) goto done;
                next_pred = ra;
                break;
            }
            if (ra == UINT8_MAX && (i == 0U || ir->inst[i - 1U].dst != in->a)) goto done;   /* (fused with the comparison before it) */
            if (ra == TA_MEMREG) {   /* a flag the loop only reads */
                if (in->a > ir->nvalues || phi_local[in->a] < 0 || !ta_local_load_reg(a, (uint32_t)phi_local[in->a], 10U)) goto done;
                ra = 10U;
            }
            if (ra != UINT8_MAX && (!ta_reg_test(a, ra) ||
                !ta_jcc(a, (in->imm & SP_TIR_GUARD_INVERT) ? 0x85U : 0x84U,
                        (in->imm & SP_TIR_GUARD_DEOPT) ? a->gl : TA_EXIT))) goto done;
            break;
        case SP_TIR_IADD: case SP_TIR_ISUB: case SP_TIR_IMUL:
            if (rb == UINT8_MAX && dst != UINT8_MAX && ra != UINT8_MAX && ta_is_folded(ir, in->b)) {
                int64_t kb = 0;
                if (!ta_const_i64(ir, in->b, &kb)) goto done;
                if (in->op == SP_TIR_IADD && in->aux == 1U) {   /* cannot overflow (a range counter below its bound): one lea, no check */
                    if (!ta_lea_imm(a, dst, ra, (int32_t)kb)) goto done;
                    break;
                }
                if (!ta_reg_mov(a, dst, ra)) goto done;
                if (in->op == SP_TIR_IMUL ? !ta_imul_imm(a, dst, dst, (int32_t)kb)
                                          : !ta_alu_imm(a, dst, in->op == SP_TIR_IADD ? 0U : 5U, (int32_t)kb)) goto done;
                if (!ta_jcc(a, 0x80U, TA_DEOPT)) goto done;
                break;
            }
            if (rb == TA_MEMREG && dst != UINT8_MAX && ra != UINT8_MAX && ra != TA_MEMREG && phi_local[in->b] >= 0) {
                if (!ta_reg_mov(a, dst, ra)) goto done;
                if (in->op == SP_TIR_IMUL ? !ta_imul_mem(a, dst, (uint32_t)phi_local[in->b])
                                          : !ta_alu_mem(a, dst, in->op == SP_TIR_IADD ? 0x03U : 0x2bU, (uint32_t)phi_local[in->b])) goto done;
                if (!ta_jcc(a, 0x80U, TA_DEOPT)) goto done;
                break;
            }
            if (dst == UINT8_MAX || ra == UINT8_MAX || rb == UINT8_MAX || ra == TA_MEMREG || rb == TA_MEMREG) goto done;
            if (dst == ra && in->op != SP_TIR_IMUL && ta_coalesce_phi(ir, i) != 0U && nundo < 4U) {
                undo_op[nundo] = in->op; undo_dst[nundo] = dst; undo_src[nundo] = rb;
                if (!ta_reg_binop(a, dst, rb, in->op == SP_TIR_IADD ? 0x01U : 0x29U) || !ta_jcc(a, 0x80U, TA_UNDO0 + nundo)) goto done;
                nundo++;
                break;
            }
            if (!ta_reg_mov(a, dst, ra)) goto done;
            if (in->op == SP_TIR_IADD) {
                if (!ta_reg_binop(a, dst, rb, 0x01U)) goto done;
            } else if (in->op == SP_TIR_ISUB) {
                if (!ta_reg_binop(a, dst, rb, 0x29U)) goto done;
            } else if (!ta_reg_imul(a, dst, rb)) goto done;
            if (!ta_jcc(a, 0x80U, TA_DEOPT)) goto done;
            break;
        case SP_TIR_INEG:
            if (dst == UINT8_MAX || ra == UINT8_MAX || !ta_reg_mov(a, dst, ra) ||
                !ta_reg_neg(a, dst) || !ta_jcc(a, 0x80U, TA_DEOPT)) goto done;
            break;
        case SP_TIR_ICMP_EQ: case SP_TIR_ICMP_NE: case SP_TIR_ICMP_LT:
        case SP_TIR_ICMP_LE: case SP_TIR_ICMP_GT: case SP_TIR_ICMP_GE: {
            uint8_t cc = ta_cmp_false_cc(in->op);
            const int entry = ta_is_entry_cmp(ir, i);
            if (!entry && !a->label_set[TA_LOOP]) {
                /* Keep the VM's loop budget in a caller-saved register. The
                 * trace has no calls or GC points, so it is written back only
                 * on side exits or when the budget is exhausted. */
                if ((!ir->recheck && !ta_load_budget(a)) || !ta_label(a, TA_LOOP)) goto done;
            }
            if (!entry && in->a == in->b && in->op == SP_TIR_ICMP_EQ && dst == UINT8_MAX) break;   /* the loop head's mark (g_head_mode): always true */
            if (entry && cc != 0U && ra != UINT8_MAX) {
                int64_t kb = 0;
                if (!ta_const_i64(ir, in->b, &kb)) kb = 0;
                if (kb > INT32_MAX) {   /* a 32-bit mask does not fit an immediate: compare against r10 */
                    if (!ta_reg_imm(a, 10U, (uint64_t)kb)) goto done;
                    if (ra == TA_MEMREG) { if (in->op != SP_TIR_ICMP_EQ || phi_local[in->a] < 0 || !ta_alu_mem(a, 10U, 0x3bU, (uint32_t)phi_local[in->a])) goto done; }
                    else if (!ta_reg_cmp(a, ra, 10U)) goto done;
                    goto cmp_done;
                }
            }
            if (ra == TA_MEMREG && entry && cc != 0U && phi_local[in->a] >= 0 && ta_is_folded(ir, in->b)) {
                int64_t kb = 0;
                if (!ta_const_i64(ir, in->b, &kb) || !ta_cmp_mem_imm(a, (uint32_t)phi_local[in->a], (int32_t)kb)) goto done;
            } else if (rb == TA_MEMREG && ra != UINT8_MAX && ra != TA_MEMREG && cc != 0U && phi_local[in->b] >= 0) {
                if (!ta_alu_mem(a, ra, 0x3bU, (uint32_t)phi_local[in->b])) goto done;
            } else if (rb == UINT8_MAX && ra != UINT8_MAX && cc != 0U && ta_is_folded(ir, in->b)) {
                int64_t kb = 0;
                if (!ta_const_i64(ir, in->b, &kb) || !ta_alu_imm(a, ra, 7U, (int32_t)kb)) goto done;
            } else if (ra == UINT8_MAX || rb == UINT8_MAX || ra == TA_MEMREG || rb == TA_MEMREG || cc == 0U || !ta_reg_cmp(a, ra, rb)) goto done;
        cmp_done:
            if (dst == UINT8_MAX) {
                if (i + 1U >= ir->count || ir->inst[i + 1U].op != SP_TIR_GUARD_TRUE ||
                    ir->inst[i + 1U].a != in->dst) goto done;
                {
                    const uint64_t gf = ir->inst[i + 1U].imm;
                    /* the guard leaves when the comparison is false (cc), or, inverted, when it is true (setcc code - 0x10 = jcc) */
                    const uint8_t gcc = (gf & SP_TIR_GUARD_INVERT) ? (uint8_t)(ta_cmp_cc(in->op) - 0x10U) : cc;
                    if (!ta_jcc(a, gcc, (gf & SP_TIR_GUARD_DEOPT) ? a->gl : TA_EXIT)) goto done;
                }
            } else {
                uint8_t truth_cc = ta_cmp_cc(in->op);
                if (truth_cc == 0U || !ta_reg_setcc(a, dst, truth_cc)) goto done;
            }
            break;
        }
        case SP_TIR_LDLOC:   /* a spilled loop-carried value: read from its slot into a temporary register */
            if ((dst >= 16U && !ta_isx(dst)) || dst == UINT8_MAX || in->a > ir->nvalues || phi_local[in->a] < 0 || !ta_local_load_reg(a, (uint32_t)phi_local[in->a], dst)) goto done;
            break;
        case SP_TIR_STLOC:
            /* the slot of a loop-carried value is what a deoptimisation restores, and the checks of the stores may still deoptimise: the stores
             * come first (their operands are live until the loop jump, and only slot moves follow) */
            if (in->a != in->b && npending != 0U) {
                if (!ta_emit_pending_stores(ir, phi_local, regs, pending, ppred, npending, snapshot_set->loop_map.slot_count + TRACE_MODS, 0, a)) goto done;
                npending = 0U;
            }
            if ((rb >= 16U && !ta_isx(rb)) || in->a > ir->nvalues || phi_local[in->a] < 0 || !ta_local_store_reg(a, (uint32_t)phi_local[in->a], rb)) goto done;
            break;
        case SP_TIR_LOOP:
#if SP_JIT_X86
            for (size_t k = 0U; skip_at != SIZE_MAX && k < npending; k++) if (pending[k] < skip_at) goto done;
#endif
            if (!ta_emit_pending_stores(ir, phi_local, regs, pending, ppred, npending, snapshot_set->loop_map.slot_count + TRACE_MODS, 0, a)) goto done;
#if SP_JIT_X86
            if (skip_at != SIZE_MAX) {   /* behind the held-back stores, which belong to the block */
                int apart = 0;   /* a value to keep that the other path has to move */
                for (size_t k = 0U; k < ir->count; k++) {
                    const SpTIRInst *phi = &ir->inst[k];
                    apart |= phi->op == SP_TIR_PHI && phi->b != phi->dst && phi->d == TIR_PHI_KEEPS && regs[phi->dst] != regs[phi->b];
                }
                if (apart && (!ta_emit_phi_moves(ir, regs, 0, a) || !ta_jmp(a, TA_JOIN))) goto done;
                if (!ta_label(a, TA_SKIP)) goto done;
                a->ea_base = 0U;
                if (!ta_emit_phi_moves(ir, regs, apart, a) || (apart && !ta_label(a, TA_JOIN))) goto done;
            } else
#endif
            if (!ta_emit_phi_moves(ir, regs, 0, a)) goto done;
            {
                if (!ta_dec_budget(a)) goto done;
#if SP_JIT_X86
                if (ir->recheck) {
                    if (!ta_jcc(a, 0x84U, TA_BUDGET) || (ta_has_alloc(ir) && !ta_gc_check(a)) || !ta_vm_imm(a, 0x81U, 7U, 0) || !ta_jcc(a, 0x84U, TA_LOOP) || !ta_jmp(a, TA_RECHECK)) goto done;
                    break;
                }
#endif
                if (ta_has_alloc(ir)) {
                    if (!ta_jcc(a, 0x84U, TA_BUDGET) || !ta_gc_check(a) || !ta_jmp(a, TA_LOOP)) goto done;
                } else if (!ta_jcc(a, 0x85U, TA_LOOP) || !ta_jmp(a, TA_BUDGET)) goto done;   /* one fused decrement-and-branch per turn */
            }
            break;
        case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL: case SP_TIR_FDIV: {
            const uint8_t opc = in->op == SP_TIR_FADD ? 0x58U : in->op == SP_TIR_FSUB ? 0x5cU : in->op == SP_TIR_FMUL ? 0x59U : 0x5eU;
            if (!ta_isx(dst) || !ta_isx(ra) || !ta_isx(rb)) goto done;
            if (in->op == SP_TIR_FDIV) {
                /* Division by +/-0 must deopt before the VM raises its normal error (the divisor is checked in xmm1). */
                if (!ta_movapd(a, 1U, (uint8_t)(rb - TA_XBASE)) || !ta_fdiv_zero_guard(a)) goto done;
            }
            if (dst == rb && dst != ra) {
                if (in->op == SP_TIR_FADD || in->op == SP_TIR_FMUL) {   /* commutative */
                    if (!ta_sse_rr(a, 0xf2U, opc, (uint8_t)(dst - TA_XBASE), (uint8_t)(ra - TA_XBASE), 0)) goto done;
                } else if (!ta_movapd(a, 0U, (uint8_t)(ra - TA_XBASE)) ||
                           !ta_sse_rr(a, 0xf2U, opc, 0U, (uint8_t)(rb - TA_XBASE), 0) || !ta_movapd(a, (uint8_t)(dst - TA_XBASE), 0U)) goto done;
                break;
            }
            if (!ta_movapd(a, (uint8_t)(dst - TA_XBASE), (uint8_t)(ra - TA_XBASE)) ||
                !ta_sse_rr(a, 0xf2U, opc, (uint8_t)(dst - TA_XBASE), (uint8_t)(rb - TA_XBASE), 0)) goto done;
            break;
        }
        case SP_TIR_FNEG:   /* flip the sign bit: xor with 0x8000... built in xmm1 */
            if (!ta_isx(dst) || !ta_isx(ra) || !ta_reg_imm(a, 10U, UINT64_C(0x8000000000000000)) || !ta_movq_xg(a, 1U, 10U) ||
                !ta_movapd(a, (uint8_t)(dst - TA_XBASE), (uint8_t)(ra - TA_XBASE)) ||
                !ta_sse_rr(a, 0x66U, 0x57U, (uint8_t)(dst - TA_XBASE), 1U, 0)) goto done;
            break;
        case SP_TIR_FSQRT:   /* a negative (or NaN) operand: the interpreter decides */
            if (!ta_isx(dst) || !ta_isx(ra) || !ta_sse_rr(a, 0x66U, 0xefU, 1U, 1U, 0) ||
                !ta_sse_rr(a, 0x66U, 0x2eU, (uint8_t)(ra - TA_XBASE), 1U, 0) || !ta_jcc(a, 0x82U, TA_DEOPT) ||
                !ta_sse_rr(a, 0xf2U, 0x51U, (uint8_t)(dst - TA_XBASE), (uint8_t)(ra - TA_XBASE), 0)) goto done;
            break;
        case SP_TIR_ALEN:
            if (!a->label_set[TA_LOOP] && i + 1U < ir->count && ir->inst[i + 1U].op >= SP_TIR_ICMP_EQ && ir->inst[i + 1U].op <= SP_TIR_ICMP_GE &&
                ir->inst[i + 1U].b == in->dst && !ta_is_entry_cmp(ir, i + 1U)) {   /* the loop starts at the length read */
                if ((!ir->recheck && !ta_load_budget(a)) || !ta_label(a, TA_LOOP)) goto done;
            }
#if SP_JIT_X86
            if (in->aux == 1U) { if (dst >= 16U || ra >= 16U || !ta_op_mem8(a, 0x8bU, dst, ra, L_TAB_NENT, -1)) goto done; break; }
#endif
            if (dst >= 16U || ra >= 16U || !ta_mem_load(a, dst, ra, (uint32_t)offsetof(SArray, len))) goto done;
            break;
        case SP_TIR_FABS:   /* clear the sign bit */
            if (!ta_isx(dst) || !ta_isx(ra) || !ta_reg_imm(a, 10U, UINT64_C(0x7fffffffffffffff)) || !ta_movq_xg(a, 1U, 10U) ||
                !ta_movapd(a, (uint8_t)(dst - TA_XBASE), (uint8_t)(ra - TA_XBASE)) ||
                !ta_sse_rr(a, 0x66U, 0x54U, (uint8_t)(dst - TA_XBASE), 1U, 0)) goto done;
            break;
        case SP_TIR_FFLOOR: {   /* |x| < 2^62 (NaN fails both tests), then truncate and subtract one when the truncation went up */
            const uint8_t xa = (uint8_t)(ra - TA_XBASE);
            if (dst >= 16U || !ta_isx(ra) ||
                !ta_reg_imm(a, 10U, UINT64_C(0x43d0000000000000)) || !ta_movq_xg(a, 1U, 10U) ||     /* +2^62 */
                !ta_sse_rr(a, 0x66U, 0x2eU, 1U, xa, 0) || !ta_jcc(a, 0x86U, TA_DEOPT) ||             /* deopt unless 2^62 > x */
                !ta_reg_imm(a, 10U, UINT64_C(0xc3d0000000000000)) || !ta_movq_xg(a, 1U, 10U) ||     /* -2^62 */
                !ta_sse_rr(a, 0x66U, 0x2eU, xa, 1U, 0) || !ta_jcc(a, 0x86U, TA_DEOPT) ||             /* deopt unless x > -2^62 */
                !ta_sse_rr(a, 0xf2U, in->aux == 3U ? 0x2dU : 0x2cU, dst, xa, 1)) goto done;          /* dst = (int64) x, truncated (round: to the nearest) */
            if (in->aux >= 2U) break;
            if (!ta_sse_rr(a, 0x66U, 0x57U, 1U, 1U, 0) || !ta_sse_rr(a, 0xf2U, 0x2aU, 1U, dst, 1) || /* xmm1 = (double) dst */
                (in->aux == 1U ? !ta_sse_rr(a, 0x66U, 0x2eU, 1U, xa, 0) || !ta_alu_imm(a, dst, 2U, 0)         /* ceil: trunc(x) < x: adc dst, 0 */
                               : !ta_sse_rr(a, 0x66U, 0x2eU, xa, 1U, 0) || !ta_alu_imm(a, dst, 3U, 0))) goto done;   /* floor: x < trunc(x): sbb dst, 0 */
            break;
        }
        case SP_TIR_FCALL1:   /* xmm0 = arg; r10 = the function; the stencil saves every register the callee may clobber */
            if (in->aux == 1U && (!ta_isx(ra) || !ta_sse_rr(a, 0x66U, 0xefU, 1U, 1U, 0) ||
                                  !ta_sse_rr(a, 0x66U, 0x2eU, (uint8_t)(ra - TA_XBASE), 1U, 0) || !ta_jcc(a, 0x86U, TA_DEOPT))) goto done;   /* log: x > 0 */
            if (!ta_isx(dst) || !ta_isx(ra) || !ta_movapd(a, 0U, (uint8_t)(ra - TA_XBASE)) || !ta_reg_imm(a, 10U, in->imm) ||
                !ta_fcall_live(a, ta_cmask ? ta_cmask[i] : 0xffffffffU, NULL, 0U, NULL, 0U) || !ta_movapd(a, (uint8_t)(dst - TA_XBASE), 0U)) goto done;
            break;
        case SP_TIR_FFCALL: {   /* a pure scalar C function: fp arguments in xmm0 / xmm1, integer ones in rdi / rsi; only the live registers are saved */
            uint8_t pre[32], post[8];
            size_t np = 0U, nq = 0U;
            unsigned nf = 0U, ni = 0U;
            uint8_t isrc[2];
            const unsigned argc = in->aux & 3U;
            const uint8_t srcs[2] = {ra, rb};
            const int fret = in->type == SP_TIR_T_F64;
            if (dst == UINT8_MAX || (fret ? !ta_isx(dst) : dst >= 16U)) goto done;
            if (in->aux & SP_TIR_FF_RANGE) {
                const int32_t lo = (int32_t)(uint32_t)(in->imm >> 32), span = (int32_t)(uint32_t)in->imm;
                if (ra >= 16U || !ta_reg_mov(a, 10U, ra) || !ta_alu_imm(a, 10U, 5U, lo) || !ta_alu_imm(a, 10U, 7U, span) || !ta_reg_setcc(a, dst, 0x96U)) goto done;
                break;
            }
            if (in->aux & (SP_TIR_FF_MIN | SP_TIR_FF_MAX)) {   /* b < a ? b : a (min), b > a ? b : a (max) */
                const int mx = (in->aux & SP_TIR_FF_MAX) != 0U;
                if (fret) {
                    if (!ta_isx(ra) || !ta_isx(rb) || !ta_sse_rr(a, 0x66U, 0x2eU, (uint8_t)(ra - TA_XBASE), (uint8_t)(rb - TA_XBASE), 0) || !ta_jcc(a, 0x8aU, TA_DEOPT) ||
                        !ta_movapd(a, 1U, (uint8_t)(rb - TA_XBASE)) || !ta_sse_rr(a, 0xf2U, mx ? 0x5fU : 0x5dU, 1U, (uint8_t)(ra - TA_XBASE), 0) ||
                        !ta_movapd(a, (uint8_t)(dst - TA_XBASE), 1U)) goto done;
                } else {
                    if (ra >= 16U || rb >= 16U || !ta_reg_mov(a, 10U, ra) || !ta_reg_cmp(a, 10U, rb)) goto done;
                    if (!ta_cmov10(a, rb, mx ? 0x8cU : 0x8fU) || !ta_reg_mov(a, dst, 10U)) goto done;   /* less / greater */
                }
                break;
            }
#if SP_JIT_X86
            if (in->aux & SP_TIR_FF_RES) {   /* mov r10, imm ; mov dst, [r10] */
                if (!ta_reg_imm(a, 10U, in->imm) || !ta_op_mem8(a, 0x8bU, fret ? 10U : dst, 10U, 0, -1) || (fret && !ta_movq_xg(a, (uint8_t)(dst - TA_XBASE), 10U))) goto done;
                break;
            }
#endif
            for (unsigned k = 0U; k < argc; k++) {
                if (in->aux & (4U << k)) {
                    if (!ta_isx(srcs[k]) || !ta_movapd(a, (uint8_t)nf, (uint8_t)(srcs[k] - TA_XBASE))) goto done;
                    if (in->aux & (16U << k)) { pre[np++] = 0xf2U; pre[np++] = 0x0fU; pre[np++] = 0x5aU; pre[np++] = (uint8_t)(0xc0U | (nf << 3) | nf); }   /* cvtsd2ss xmmN, xmmN */
                    nf++;
                } else {
                    if (srcs[k] >= 16U) goto done;
                    isrc[ni++] = srcs[k];
                }
            }
            for (unsigned k = 0U; k < ni; k++) {   /* a parallel move through the stack: the sources may be rdi / rsi themselves */
                if (isrc[k] >= 8U) pre[np++] = 0x41U;
                pre[np++] = (uint8_t)(0x50U | (isrc[k] & 7U));
            }
            for (unsigned k = ni; k-- > 0U;) pre[np++] = (uint8_t)(0x58U | (k == 0U ? 7U : 6U));   /* pop rdi / rsi */
#if SP_JIT_X86
            if (in->aux & SP_TIR_FF_CALL) {   /* lea rdx, [r13 - ileft] (the VM); mov rcx, the description */
                const int32_t d = -(int32_t)offsetof(VM, ileft);
                pre[np++] = 0x49U; pre[np++] = 0x8dU; pre[np++] = 0x95U; memcpy(pre + np, &d, 4U); np += 4U;
                pre[np++] = 0x48U; pre[np++] = 0xb9U; memcpy(pre + np, &in->imm, 8U); np += 8U;
            }
#endif
            if (fret && (in->aux & 64U)) { post[0] = 0xf3U; post[1] = 0x0fU; post[2] = 0x5aU; post[3] = 0xc0U; nq = 4U; }   /* cvtss2sd xmm0, xmm0 */
            if (!fret) {
                switch ((in->aux >> 8) & 15U) {
                case 1U: { static const uint8_t e[3] = {0x4cU, 0x63U, 0xd0U}; memcpy(post, e, 3U); nq = 3U; break; }              /* movsxd r10, eax */
                case 2U: { static const uint8_t e[3] = {0x41U, 0x89U, 0xc2U}; memcpy(post, e, 3U); nq = 3U; break; }              /* mov r10d, eax */
                case 3U: { static const uint8_t e[4] = {0x4cU, 0x0fU, 0xbfU, 0xd0U}; memcpy(post, e, 4U); nq = 4U; break; }       /* movsx r10, ax */
                case 4U: { static const uint8_t e[4] = {0x44U, 0x0fU, 0xb7U, 0xd0U}; memcpy(post, e, 4U); nq = 4U; break; }       /* movzx r10d, ax */
                case 5U: { static const uint8_t e[4] = {0x4cU, 0x0fU, 0xbeU, 0xd0U}; memcpy(post, e, 4U); nq = 4U; break; }       /* movsx r10, al */
                case 6U: { static const uint8_t e[4] = {0x44U, 0x0fU, 0xb6U, 0xd0U}; memcpy(post, e, 4U); nq = 4U; break; }       /* movzx r10d, al */
                default: { static const uint8_t e[3] = {0x49U, 0x89U, 0xc2U}; memcpy(post, e, 3U); nq = 3U; break; }              /* mov r10, rax */
                }
            }
#if SP_JIT_X86
            size_t fj[3];
            const unsigned nfj = (in->aux & SP_TIR_FF_STREQ) != 0U ? 3U : 0U;
            if (nfj != 0U && !ta_streq_fast(a, ra, rb, fj)) goto done;
#endif
            if (!ta_reg_imm(a, 10U, TRACE_FF_CODE(in)) || !ta_fcall_live(a, ta_cmask ? ta_cmask[i] : 0xffffffffU, pre, np, post, nq)) goto done;
#if SP_JIT_X86
            for (unsigned k = 0U; k < nfj; k++) ta_jcc_close(a, fj[k]);
#endif
#if SP_JIT_X86
            if (in->aux & SP_TIR_FF_CALL) {   /* test r10, r10: no string came, or -1 */
                static const uint8_t t[3] = {0x4dU, 0x85U, 0xd2U};
                if (!ta_raw_bytes(a, t, 3U) || !ta_jcc(a, in->type == SP_TIR_T_REF ? 0x84U : 0x88U, TA_DEOPT)) goto done;
            }
#endif
            if (fret ? !ta_movapd(a, (uint8_t)(dst - TA_XBASE), 0U) : !ta_reg_mov(a, dst, 10U)) goto done;
            break;
        }
        case SP_TIR_B2I:   /* the comparison's register already holds 0 or 1 */
            if (dst >= 16U || ra >= 16U || !ta_reg_mov(a, dst, ra)) goto done;
            break;
        case SP_TIR_I2F:   /* cvtsi2sd: the whole destination register is written by the partial move first, avoiding a false dependency */
            if (!ta_isx(dst) || ra >= 16U || ra == UINT8_MAX ||
                !ta_sse_rr(a, 0x66U, 0x57U, (uint8_t)(dst - TA_XBASE), (uint8_t)(dst - TA_XBASE), 0) ||
                !ta_sse_rr(a, 0xf2U, 0x2aU, (uint8_t)(dst - TA_XBASE), ra, 1)) goto done;
            break;
        case SP_TIR_FCMP_EQ: case SP_TIR_FCMP_NE: case SP_TIR_FCMP_LT:
        case SP_TIR_FCMP_LE: case SP_TIR_FCMP_GT: case SP_TIR_FCMP_GE:
            if (!a->label_set[TA_LOOP]) {
                if ((!ir->recheck && !ta_load_budget(a)) || !ta_label(a, TA_LOOP)) goto done;
            }
            if (!ta_isx(ra) || !ta_isx(rb) || dst != UINT8_MAX ||
                i + 1U >= ir->count || ir->inst[i + 1U].op != SP_TIR_GUARD_TRUE ||
                ir->inst[i + 1U].a != in->dst) goto done;
            {
                const unsigned tg = (ir->inst[i + 1U].imm & SP_TIR_GUARD_DEOPT) ? a->gl : TA_EXIT;
                if (!(ir->inst[i + 1U].imm & SP_TIR_GUARD_INVERT)) {   /* leave when the comparison is false */
                    if (!ta_f64_compare(a, ra, rb) || !ta_f64_guard_false(a, in->op, tg)) goto done;
                    break;
                }
                /* leave when the comparison is true (NaN operands make every comparison but != false): a < b is b > a, tested with `above` */
                switch (in->op) {
                case SP_TIR_FCMP_LT: if (!ta_f64_compare(a, rb, ra) || !ta_jcc(a, 0x87U, tg)) goto done; break;
                case SP_TIR_FCMP_LE: if (!ta_f64_compare(a, rb, ra) || !ta_jcc(a, 0x83U, tg)) goto done; break;
                case SP_TIR_FCMP_GT: if (!ta_f64_compare(a, ra, rb) || !ta_jcc(a, 0x87U, tg)) goto done; break;
                case SP_TIR_FCMP_GE: if (!ta_f64_compare(a, ra, rb) || !ta_jcc(a, 0x83U, tg)) goto done; break;
                case SP_TIR_FCMP_EQ: if (!ta_f64_compare(a, ra, rb) || !ta_fcmp_ne_guard(a, tg)) goto done; break;   /* equal and ordered */
                case SP_TIR_FCMP_NE: if (!ta_f64_compare(a, ra, rb) || !ta_jcc(a, 0x8aU, tg) || !ta_jcc(a, 0x85U, tg)) goto done; break;
                case SP_TIR_PARAM: case SP_TIR_CONST_I64: case SP_TIR_CONST_F64: case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF: case SP_TIR_PHI: case SP_TIR_IADD:
                case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_IDIV: case SP_TIR_IMOD: case SP_TIR_INEG: case SP_TIR_FADD: case SP_TIR_FSUB:
                case SP_TIR_FMUL: case SP_TIR_FDIV: case SP_TIR_FNEG: case SP_TIR_ICMP_EQ: case SP_TIR_ICMP_NE: case SP_TIR_ICMP_LT:
                case SP_TIR_ICMP_LE: case SP_TIR_ICMP_GT: case SP_TIR_ICMP_GE: case SP_TIR_GUARD_TRUE: case SP_TIR_ALOAD: case SP_TIR_ASTORE:
                case SP_TIR_FLOAD: case SP_TIR_FSTORE: case SP_TIR_NEWINST: case SP_TIR_SLOAD: case SP_TIR_LEAFCALL: case SP_TIR_FFCALL: case SP_TIR_UCELL:
                case SP_TIR_VFIELD: case SP_TIR_CGUARD: case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: case SP_TIR_ISHL: case SP_TIR_ISHR:
                case SP_TIR_I2F: case SP_TIR_B2I: case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: case SP_TIR_FFLOOR: case SP_TIR_ALEN: case SP_TIR_LOOP:
                case SP_TIR_LDLOC: case SP_TIR_STLOC:
                case SP_TIR_RETURN:
                default: goto done;
                }
            }
            break;
        case SP_TIR_ALOAD:
            if (in->aux & 8U) {   /* a table read */
                if ((dst >= 16U && !(ta_isx(dst) && in->type == SP_TIR_T_F64)) || ra >= 16U || (rb >= 16U && !(in->aux & 128U))) goto done;
                if (in->aux & 64U) {   /* under a string */
                    const uint64_t fn = (in->aux & 16U) ? (uint64_t)(uintptr_t)&tr_tget_str_miss : tr_tget_str_helper((uint8_t)in->imm);
                    if (fn == 0U || !ta_leaf_call(a, dst < 16U ? dst : 10U, ra, rb, fn)) goto done;
#if SP_JIT_X86
                    if (dst >= 16U && !ta_movq_xg(a, (uint8_t)(dst - TA_XBASE), 10U)) goto done;
#else
                    if (dst >= 16U) goto done;
#endif
#if SP_JIT_X86
                } else if (i == skip_at) {   /* (not the inline probe: that one leaves the trace when the key is not there) */
                    if (!ta_leaf_call(a, dst, ra, rb, tr_tget_opt_helper((uint8_t)in->imm)) || !ta_reg_test(a, dst) || !ta_jcc(a, 0x84U, TA_SKIP)) goto done;
#endif
                } else if (in->aux & 16U) {   /* the key is expected to be absent: the helper */
                    if (!ta_leaf_call(a, dst, ra, rb, (uint64_t)(uintptr_t)&tr_tget_miss)) goto done;
                } else if (in->aux & 32U) {   /* a value of another type than integer */
#if SP_JIT_X86
                    if (in->aux & TIR_AL_BASE) {
                        uint8_t br;
                        uint32_t at;
                        if (!ta_run_addr(a, ir, in->a, in->b, in->d, ra, rb, &br, &at)) goto done;
                        if (in->imm == ((uint64_t)T_FLOAT | TIR_NUM) ? !ta_field_num(a, dst, br, at + 16U) :
                            !ta_field_tagcmp(a, br, at + 16U, (uint8_t)in->imm) || !ta_jcc(a, 0x85U, TA_DEOPT) || !ta_field_load(a, dst, br, at + 16U)) goto done;
                        break;
                    }
                    if (!((in->aux & 128U) ? ta_run_load_fast(a, ir, in, ra, rb, dst) : ta_run_load(a, ra, rb, dst, (uint8_t)in->imm))) goto done;
#else
                    goto done;
#endif
                } else {   /* inline probe; the helper only serves a table without an index */
#if !SP_JIT_X86
                    if (dst >= 16U || tr_tget_helper((uint8_t)in->imm) == 0U || !ta_tget_i(a, dst, ra, rb, tr_tget_helper((uint8_t)in->imm), (uint8_t)in->imm)) goto done;
#else
                    size_t over = 0U;
                    const int isint = in->imm == (uint64_t)T_INT;
                    TracePatch tp = ta_patch();
                    if (tr_tget_helper((uint8_t)in->imm) == 0U) goto done;
                    if (dst < 16U) {
                        tp.b[0] = (uint8_t)(0x48U | (dst >= 8U ? 0x04U : 0U));
                        tp.b[1] = (uint8_t)(0x04U | ((dst & 7U) << 3));
                    }
                    tp.b[2] = (uint8_t)in->imm;
                    if (in->d != 0 && in->imm != (uint64_t)((uint8_t)T_FLOAT | TIR_NUM)) {
                        size_t slow[4];
                        if (!ta_near_entry(a, ra, rb, in->d, (uint8_t)in->imm, slow) || !ta_field_load(a, dst, 10U, 16U) || !ta_near_end(a, slow, &over)) goto done;
                    } else if ((isint && !ta_run_access(a, ra, rb, dst, &over))) goto done;
                    if (!ta_push(a, ra) || !ta_push(a, rb) || !ta_reg_imm(a, 10U, tr_tget_helper((uint8_t)in->imm)) ||
                        !ta_stencil(a, dst < 16U ? ST_tr_tget_i : ST_tr_tget_x, &tp) || !ta_jcc(a, 0x85U, TA_DEOPT) ||
                        (dst >= 16U && !ta_movapd(a, (uint8_t)(dst - TA_XBASE), 0U))) goto done;
                    if (over != 0U) ta_run_end(a, over);
#endif
                }
                break;
            }
            if ((dst >= 16U && !ta_isx(dst)) || ra >= 16U || rb >= 16U || in->imm > 255U) goto done;
            if (!(in->aux & 1U) && (!ta_ab_bounds(a, ra, rb) || !ta_jcc(a, 0x83U, TA_DEOPT))) goto done;   /* aux bit 0: range proven at entry */
            if (in->aux & 4U) {   /* a packed array: the note is the element type (bit 1: settled on entry), the payload is all there is */
                if (!(in->aux & 2U) && !ta_xt_is(a, ra, (uint8_t)in->imm)) goto done;
                if (!ta_pk_access(a, ra, rb, dst, 0)) goto done;
                break;
            }
            if (!(in->aux & 2U) && !ta_xt_notpacked(a, ra)) goto done;   /* a boxed array must not have become packed (bit 1: its note is a reference type) */
            if (!ta_ab_addr(a, ra, rb)) goto done;
            if (!(in->aux & 2U) && (!ta_ab_tag(a, (uint8_t)in->imm) || !ta_jcc(a, 0x85U, TA_DEOPT))) goto done;   /* bit 1: the array's note settles the tag */
            if (!ta_ab_load(a, dst)) goto done;
            break;
        case SP_TIR_FLOAD:
            if (in->imm & TIR_RAW) {   /* an ffi view's element / field: a plain load, no check */
#if SP_JIT_RAW
                if (ra >= 16U || (dst >= 16U && !ta_isx(dst)) || !ta_raw_load(a, dst, ra, (unsigned)(in->imm & 0xffU))) goto done;
                break;
#else
                goto done;
#endif
            }
            if ((dst >= 16U && !ta_isx(dst)) || ra >= 16U || in->imm > 255U) goto done;
#if SP_JIT_X86
            if (in->imm == ((uint64_t)T_FLOAT | TIR_NUM)) { if (!ta_field_num(a, dst, ra, in->aux)) goto done; break; }
#endif
            if (!ta_field_tagcmp(a, ra, in->aux, (uint8_t)in->imm) || !ta_jcc(a, 0x85U, TA_DEOPT) ||
                !ta_field_load(a, dst, ra, in->aux)) goto done;
            break;
        case SP_TIR_CGUARD:
#if SP_JIT_X86
            if ((in->aux <= 1U || in->aux == 6U) && ra < 16U && in->at != 0U && in->at <= 1024U && a->nkg < TRACE_KEYED) {
                uint8_t nth = 0U;
                for (unsigned k = 0U; k < a->nkg; k++) nth = (uint8_t)(nth + (a->kg[k].at == in->at));
                a->kg[a->nkg] = (TraceGuard){g_before[in->at], in->imm, (uint16_t)in->at, (uint8_t)in->aux, nth};
                a->kreg[a->nkg] = ra;
                a->from[TRACE_LINKS + a->nkg] = (uint32_t)i;
                a->gl = TA_KEYED0 + a->nkg++;
            }
#endif
            if (in->aux == 2U) {   /* entry: bound (rb) <= length of the array */
                uint8_t bound = rb;
                if (ra >= 16U) goto done;
                if (rb == TA_MEMREG && in->b <= ir->nvalues && phi_local[in->b] >= 0) {
                    if (!ta_local_load_reg(a, (uint32_t)phi_local[in->b], 10U)) goto done;
                    bound = 10U;
                }
                if (bound >= 16U || !ta_ab_bounds(a, ra, bound) || !ta_jcc(a, 0x87U, TA_DEOPT)) goto done;
                break;
            }
            if (in->aux == 4U) {   /* entry: every element of the array has the type in->imm (its note) */
                if (ra >= 16U || !ta_xt_is(a, ra, (uint8_t)in->imm)) goto done;
                break;
            }
            if (in->aux == 5U) {   /* the two references differ (imm 1: are the same) */
                if (ra >= 16U || rb >= 16U || !ta_reg_cmp(a, ra, rb) || !ta_jcc(a, in->imm != 0U ? 0x85U : 0x84U, TA_DEOPT)) goto done;
                break;
            }
#if SP_JIT_X86
            if (in->aux == 7U) {   /* the table: consecutive integer keys from in->imm on */
                if (ra == TA_MEMREG && phi_local[in->a] >= 0 && ta_local_load_reg(a, (uint32_t)phi_local[in->a], 10U)) ra = 10U;
                if (ra >= 16U || !ta_run_is(a, ra, (int64_t)in->imm)) goto done;
                break;
            }
#endif
#if SP_JIT_X86
            if (in->aux == 12U) {   /* a list or empty */
                size_t list;
                if (ra >= 16U || !ta_run_cmp(a, ra, 0U) || !ta_short(a, 0x75U, &list) || !ta_op_mem8(a, 0x83U, 7U, ra, L_TAB_NENT, 0) || !ta_jcc(a, 0x85U, TA_DEOPT)) goto done;
                a->bytes[list - 1U] = (uint8_t)(a->len - list);
                break;
            }
            if (in->aux == 9U || in->aux == 10U) {   /* 9: the key b is one of the run's; 10: the last key (b - imm of them; no b: imm of them) is */
                const uint32_t e = (uint32_t)in->imm;
                if (ra == TA_MEMREG && phi_local[in->a] >= 0) {   /* the table in its slot: r10 = the number of its keys */
                    if (!ta_local_load_reg(a, (uint32_t)phi_local[in->a], 10U) || !ta_op_mem8(a, 0x8bU, 10U, 10U, L_TAB_NENT, -1)) goto done;
                    if (in->b == 0U) { if (!ta_alu_imm(a, 10U, 7U, (int32_t)e) || !ta_jcc(a, 0x8cU, TA_DEOPT)) goto done; break; }
                    if (e != 0U && !ta_alu_imm(a, 10U, 0U, (int32_t)e)) goto done;
                    if (rb == TA_MEMREG && phi_local[in->b] >= 0) {
                        if (!ta_alu_mem(a, 10U, 0x3bU, (uint32_t)phi_local[in->b]) || !ta_jcc(a, in->aux == 9U ? 0x8eU : 0x8cU, TA_DEOPT) ||
                            (in->aux == 9U && (!ta_cmp_mem_imm(a, (uint32_t)phi_local[in->b], (int32_t)e) || !ta_jcc(a, 0x8cU, TA_DEOPT)))) goto done;
                    } else if (rb >= 16U || !ta_reg_cmp(a, 10U, rb) || !ta_jcc(a, in->aux == 9U ? 0x8eU : 0x8cU, TA_DEOPT) ||
                               (in->aux == 9U && (!ta_alu_imm(a, rb, 7U, (int32_t)e) || !ta_jcc(a, 0x8cU, TA_DEOPT)))) goto done;
                    break;
                }
                if (in->b == 0U) {
                    if (ra >= 16U || !ta_op_mem32(a, 0x81U, 7U, ra, L_TAB_NENT) || a->len + 4U > sizeof a->bytes) goto done;
                    memcpy(&a->bytes[a->len], &e, 4U);
                    a->len += 4U;
                    if (!ta_jcc(a, 0x8cU, TA_DEOPT)) goto done;
                    break;
                }
                if (rb == TA_MEMREG && phi_local[in->b] >= 0) { if (!ta_local_load_reg(a, (uint32_t)phi_local[in->b], 10U)) goto done; rb = 10U; }
                if (ra >= 16U || rb >= 16U || !ta_lea_imm(a, 10U, rb, -(int32_t)e) || !ta_op_mem8(a, 0x3bU, 10U, ra, L_TAB_NENT, -1) || !ta_jcc(a, in->aux == 9U ? 0x83U : 0x8fU, TA_DEOPT)) goto done;
                break;
            }
            if (in->aux == 11U) {   /* the counter is imm or more */
                uint8_t r = ra;
                if (ra == TA_MEMREG && in->a <= ir->nvalues && phi_local[in->a] >= 0) { if (!ta_local_load_reg(a, (uint32_t)phi_local[in->a], 10U)) goto done; r = 10U; }
                if (r >= 16U || !ta_alu_imm(a, r, 7U, (int32_t)(int64_t)in->imm) || !ta_jcc(a, 0x8cU, TA_DEOPT)) goto done;
                break;
            }
#endif
            if (in->aux == 8U) {   /* the table has no metatable */
#if SP_JIT_X86
                if (ra == TA_MEMREG && phi_local[in->a] >= 0 && ta_local_load_reg(a, (uint32_t)phi_local[in->a], 10U)) ra = 10U;
                if (ra >= 16U || !ta_op_mem8(a, 0x83U, 7U, ra, L_TAB_META, 0) || !ta_jcc(a, 0x85U, TA_DEOPT)) goto done;
#else
                if (ra >= 16U || !ta_mem_load(a, 10U, ra, L_TAB_META) || !ta_reg_test(a, 10U) || !ta_jcc(a, 0x85U, TA_DEOPT)) goto done;
#endif
                break;
            }
            if (in->aux == 6U) {   /* the function value has this prototype */
                if (ra >= 16U || !ta_class_guard_to_off(a, ra, in->imm, a->gl, (int32_t)L_SFUNC_PROTO)) goto done;
                break;
            }
            if (in->aux == 3U) {   /* entry: the counter is not negative */
                if (ra >= 16U || !ta_reg_test(a, ra) || !ta_jcc(a, 0x88U, TA_DEOPT)) goto done;
                break;
            }
            if (in->aux == 1U && ra == TA_MEMREG && phi_local[in->a] >= 0) {   /* the reference sits in its slot */
                if (!ta_reg_imm(a, 10U, in->imm) || !ta_alu_mem(a, 10U, 0x3bU, (uint32_t)phi_local[in->a]) || !ta_jcc(a, 0x85U, TA_DEOPT)) goto done;
                break;
            }
            if (ra >= 16U || !(in->aux == 1U ? ta_ref_guard(a, ra, in->imm) : ta_class_guard(a, ra, in->imm))) goto done;
            break;
        case SP_TIR_SLOAD:
            if (dst >= 16U || ra >= 16U || rb >= 16U || !ta_sload(a, dst, ra, rb)) goto done;
            break;
        case SP_TIR_LEAFCALL:
            if (dst >= 16U || ra >= 16U || (in->aux == 2U ? rb >= 16U : 0) || !ta_leaf_call(a, dst, ra, in->aux == 2U ? rb : ra, in->imm)) goto done;
            break;
        case SP_TIR_VFIELD:
            break;
        case SP_TIR_NEWINST:
            if (in->aux == 1U) break;   /* sunk */
            {
                const uint32_t fm = ta_live_floats(ir, regs, i);
                if (dst >= 16U || !ta_float_some(a, 1, fm) || !ta_new_inst(a, dst, in->imm, in->aux == 2U) || !ta_float_some(a, 0, fm)) goto done;
            }
            break;
        case SP_TIR_UCELL:
            if (in->imm != 0U) {
#if SP_JIT_X86
                if (in->imm == TIR_TAB_ADDR) {
                    if (rb == TA_MEMREG && phi_local[in->b] >= 0) { if (!ta_local_load_reg(a, (uint32_t)phi_local[in->b], 10U)) goto done; rb = 10U; }
                    if (dst >= 16U || ra >= 16U || rb >= 16U || !ta_reg_mov(a, 10U, rb) || !ta_shift_imm(a, 10U, 4U, 5U) || !ta_reg_binop(a, 10U, ra, 0x01U) || !ta_reg_mov(a, dst, 10U)) goto done;
                    break;
                }
                if (in->imm == TIR_TAB_RUN) {
                    if (ra == TA_MEMREG && dst < 16U && phi_local[in->a] >= 0 && ta_local_load_reg(a, (uint32_t)phi_local[in->a], dst)) ra = dst;
                    if (dst >= 16U || ra >= 16U || !ta_run_is(a, ra, (int64_t)in->aux) || !ta_op_mem8(a, 0x8bU, 10U, ra, L_TAB_ENTS, -1) ||
                        (in->aux != 0U && !ta_alu_imm(a, 10U, 5U, (int32_t)(in->aux * 32U))) || !ta_reg_mov(a, dst, 10U)) goto done;
                    break;
                }
                if (in->imm == TIR_TAB_VERSION) { if (dst >= 16U || ra >= 16U || !ta_op_mem8(a, 0x8bU, dst, ra, L_TAB_VERSION, -1)) goto done; break; }
                if (in->imm == TIR_TAB_ENTRY) {
                    if (dst >= 16U || ra >= 16U || rb >= 16U || !ta_reg_mov(a, 10U, rb) || !ta_shift_imm(a, 10U, 4U, 5U) || !ta_op_mem8(a, 0x03U, 10U, ra, L_TAB_ENTS, -1) || !ta_reg_mov(a, dst, 10U)) goto done;
                    break;
                }
                if (in->imm == 1U) { if (dst >= 16U || ra >= 16U || !ta_tlen(a, dst, ra)) goto done; break; }
                if ((in->imm & 7U) == 0U) {
                    uint32_t most = in->d > (int32_t)in->aux ? (uint32_t)in->d : in->aux;
                    if (in->b != 0U) { if (rb >= 16U || !ta_tents(a, rb, ra, in->aux, 0U, in->imm, 1)) goto done; break; }
                    for (size_t k = i + 1U; k < ir->count; k++) if (ir->inst[k].op == SP_TIR_UCELL && ir->inst[k].b == in->dst && ir->inst[k].imm > 7U && ir->inst[k].aux > most) most = ir->inst[k].aux;
                    if (dst >= 16U || ra >= 16U || !ta_tents(a, dst, ra, in->aux, most, in->imm, 0)) goto done;
                    break;
                }
                if (dst >= 16U || ra >= 16U || !ta_tcheck(a, dst, ra, in->imm)) goto done;
                break;
#else
                goto done;
#endif
            }
#if SP_JIT_X86
            if (in->a == 0U) { if (dst >= 16U || !ta_own_fn(a, dst)) goto done; ra = dst; }
#endif
            if (dst >= 16U || ra >= 16U || !ta_mem_load(a, dst, ra, (uint32_t)offsetof(SFunc, up)) ||
                !ta_mem_load(a, dst, dst, in->aux * 8U)) goto done;
            break;
        case SP_TIR_ASTORE: case SP_TIR_FSTORE:
            if (ta_store_to_fresh(ir, in)) {
                uint8_t tag;
                if (next_pred != UINT8_MAX) goto done;
                if (ra >= 16U || (regs[in->aux] >= 16U && !ta_isx(regs[in->aux])) || !ta_store_tag(ir, in, &tag) ||
                    !ta_field_store(a, regs[in->aux], ra, (uint32_t)in->imm, tag)) goto done;
                break;
            }
#if SP_JIT_RAW
            if (ta_raw_store_tail(ir, i)) {
                if (!sp_tir_store_plain(ir, in) || next_pred != UINT8_MAX) {
                    const uint8_t nopred = next_pred;
                    next_pred = UINT8_MAX;
                    int wrote = 0;
                    for (size_t j = 0U; j < i; j++) wrote |= ir->inst[j].op == SP_TIR_ASTORE && (ir->inst[j].imm & 0x1003U) == 3U && (ir->inst[j].imm & TIR_ST_BASE) == 0U;   /* (one to a known place moves nothing) */
                    if (!ta_emit_pending_stores(ir, phi_local, regs, &i, &nopred, 1U, snapshot_set->loop_map.slot_count + TRACE_MODS, wrote, a)) goto done;
                    break;
                }
                if (in->op == SP_TIR_ASTORE) {
                    if (ra >= 16U || rb >= 16U || regs[in->aux] == UINT8_MAX || !ta_pk_access(a, ra, rb, regs[in->aux], 1)) goto done;
                    break;
                }
                if (!(in->imm & TIR_RAW)) {
                    uint8_t tag;
#if SP_JIT_X86
                    if (in->imm & TIR_VIA_ENTS) { if (!ta_entry_store(ir, regs, in, &tag, a) || !ta_ref_wb(ir, a, in, ra, tag, snapshot_set->loop_map.slot_count + TRACE_MODS)) goto done; break; }
#endif
                    if (ra >= 16U || (regs[in->aux] >= 16U && !ta_isx(regs[in->aux])) || !ta_store_tag(ir, in, &tag) ||
                        !ta_field_store(a, regs[in->aux], ra, (uint32_t)in->imm, tag) || !ta_ref_wb(ir, a, in, ra, tag, snapshot_set->loop_map.slot_count + TRACE_MODS)) goto done;
                    break;
                }
                if (ra >= 16U || regs[in->aux] == UINT8_MAX || !ta_raw_store(a, ra, regs[in->aux], (unsigned)(in->imm & 0xffU))) goto done;
                break;
            }
#endif
            if (npending >= sizeof pending / sizeof pending[0]) goto done;
            ppred[npending] = next_pred;
            next_pred = UINT8_MAX;
            pending[npending++] = i;
            break;
        case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: {
            const uint8_t opc = in->op == SP_TIR_IAND ? 0x21U : in->op == SP_TIR_IOR ? 0x09U : 0x31U;
            const uint8_t ext = in->op == SP_TIR_IAND ? 4U : in->op == SP_TIR_IOR ? 1U : 6U;
            if (dst == UINT8_MAX || ra == UINT8_MAX || ra == TA_MEMREG) goto done;
            if (rb == UINT8_MAX && ta_is_folded(ir, in->b)) {
                int64_t kb = 0;
                if (!ta_const_i64(ir, in->b, &kb)) goto done;
                if (kb == 0xFFFFFFFFLL && in->op == SP_TIR_IAND) { if (!ta_mov32(a, dst, ra)) goto done; break; }
                if (!ta_reg_mov(a, dst, ra) || !ta_alu_imm(a, dst, ext, (int32_t)kb)) goto done;
                break;
            }
            if (rb == UINT8_MAX || rb == TA_MEMREG) goto done;
            if (dst == rb && dst != ra) { if (!ta_reg_binop(a, dst, ra, opc)) goto done; break; }   /* commutative */
            if (!ta_reg_mov(a, dst, ra) || !ta_reg_binop(a, dst, rb, opc)) goto done;
            break;
        }
        case SP_TIR_ISHL: case SP_TIR_ISHR: {
            const uint8_t ext = in->op == SP_TIR_ISHL ? 4U : 7U;
            int64_t kb = 0;
            if (dst == UINT8_MAX || ra == UINT8_MAX || ra == TA_MEMREG) goto done;
            if (in->op == SP_TIR_ISHR && in->aux == 2U) { if (!ta_movs32(a, dst, ra)) goto done; break; }   /* the low 32 bits, with their sign */
            if (in->op == SP_TIR_ISHR && in->aux == 1U) {   /* ror32 by a constant: the low 32 bits of the operand, zero-extended result */
                if (!ta_const_i64(ir, in->b, &kb) || kb < 1 || kb > 31 || !ta_mov32(a, dst, ra) || !ta_ror32_imm(a, dst, (uint8_t)kb)) goto done;
                break;
            }
            if (ta_const_i64(ir, in->b, &kb)) {
                if (kb < 0 || kb > 63 || !ta_reg_mov(a, dst, ra) || !ta_shift_imm(a, dst, ext, (uint8_t)kb)) goto done;
                break;
            }
            if (rb == UINT8_MAX || rb == TA_MEMREG) goto done;
            /* a count outside 0 .. 63 deoptimises; otherwise r10 = a shifted by cl (rcx is not allocatable here) */
            if (!ta_alu_imm(a, rb, 7U, 63) || !ta_jcc(a, 0x87U, TA_DEOPT) ||
                !ta_reg_mov(a, 10U, ra) || !ta_reg_mov(a, 1U, rb) || !ta_r10_shift_cl(a, ext) || !ta_reg_mov(a, dst, 10U)) goto done;
            break;
        }
        case SP_TIR_IDIV: case SP_TIR_IMOD:
            /* floor division / modulo; a zero or -1 divisor deoptimises (the interpreter raises the error, and handles
             * INT64_MIN / -1 without the idiv trap). rax and rdx belong to the division (see ta_has_div). */
            if (dst == UINT8_MAX || ra == UINT8_MAX || rb == UINT8_MAX) goto done;
            {
                int64_t c;
                const int save = ta_uses_rax_rdx(ir, regs);
#if SP_JIT_X86
                if (in->op == SP_TIR_IMOD && in->aux == TIR_MOD_TEST && ta_const_i64(ir, in->b, &c)) {
                    /* c = m * 2^k, m odd: x / m (exact, by m's inverse) is in range and has k zero bits at its end, or c does not divide x. dst = 0 or -1 */
                    const unsigned k = (unsigned)__builtin_ctzll((unsigned long long)c);
                    const uint64_t m = (uint64_t)c >> k, most = (uint64_t)INT64_MAX / m >> k << k;
                    uint64_t inv = m;
                    for (unsigned s = 0U; s < 5U; s++) inv *= 2U - m * inv;
                    if (!ta_reg_mov(a, dst, ra) || !ta_reg_imm(a, 10U, inv) || !ta_reg_imul(a, dst, 10U) || !ta_reg_imm(a, 10U, most) || !ta_reg_binop(a, dst, 10U, 0x01U) ||
                        (k != 0U && !ta_shift_imm(a, dst, 1U, (uint8_t)k)) || !ta_reg_imm(a, 10U, most * 2U >> k) || !ta_reg_cmp(a, 10U, dst) || !ta_reg_binop(a, dst, dst, 0x19U)) goto done;
                    break;
                }
#endif
                if (ta_const_i64(ir, in->b, &c) && c > 0 && (c & (c - 1)) == 0) {
                    /* a power of two: floor division is an arithmetic shift, floor modulo a mask; no divide at all */
                    if (!ta_reg_mov(a, dst, ra)) goto done;
                    if (in->op == SP_TIR_IDIV) {
                        if (c > 1 && !ta_sar_imm(a, dst, (uint8_t)__builtin_ctzll((unsigned long long)c))) goto done;
                    } else if (!ta_reg_imm(a, 10U, (uint64_t)(c - 1)) || !ta_reg_binop(a, dst, 10U, 0x21U)) goto done;
                    break;
                }
                if (ta_const_i64(ir, in->b, &c) && c > 1 && c < ((int64_t)1 << 31)) {
                    /* another small constant divisor: multiply by its reciprocal (nothing to guard) */
                    TracePatch mp = ta_patch();
                    uint64_t magic;
                    int shift = jit_magic_of(c, &magic);
                    mp.q = magic; mp.h[0] = (int32_t)c; mp.b[0] = (uint8_t)shift;
                    if ((save && !ta_plain(a, ST_tr_div_save)) || !ta_reg_mov(a, 0U, ra) ||
                        !ta_stencil(a, in->op == SP_TIR_IDIV ? ST_tr_idiv_magic : ST_tr_imod_magic, &mp) ||
                        (save && !ta_plain(a, ST_tr_div_restore)) || !ta_reg_mov(a, dst, 10U)) goto done;
                    break;
                }
                if (ta_const_i64(ir, in->b, &c) && c > 1) {
                    /* another constant divisor: nothing to guard */
                    if (!ta_reg_imm(a, 10U, (uint64_t)c) || (save && !ta_plain(a, ST_tr_div_save)) || !ta_reg_mov(a, 0U, ra) ||
                        !ta_plain(a, in->op == SP_TIR_IDIV ? ST_tr_idiv_core : ST_tr_imod_core) ||
                        (save && !ta_plain(a, ST_tr_div_restore)) || !ta_reg_mov(a, dst, 10U)) goto done;
                    break;
                }
                if (!ta_reg_mov(a, 10U, rb) || !ta_div_guard(a) || (save && !ta_plain(a, ST_tr_div_save)) ||
                    !ta_reg_mov(a, 0U, ra) ||
                    !ta_plain(a, in->op == SP_TIR_IDIV ? ST_tr_idiv_core : ST_tr_imod_core) ||
                    (save && !ta_plain(a, ST_tr_div_restore)) || !ta_reg_mov(a, dst, 10U)) goto done;
            }
            break;
        case SP_TIR_RETURN:
            goto done;
        default:
            goto done;
        }
    }
    for (unsigned u = 0U; u < nundo; u++) {   /* an overflowed accumulation: take it back, then deoptimise */
        if (!ta_label(a, TA_UNDO0 + u) ||
            !ta_reg_binop(a, undo_dst[u], undo_src[u], undo_op[u] == SP_TIR_IADD ? 0x29U : 0x01U) || !ta_jmp(a, TA_DEOPT)) goto done;
    }
    if (!a->label_set[TA_LOOP] || !ta_label(a, TA_EXIT)) goto done;
    if (!ta_emit_snapshot_stores(ir, a, &snapshot_set->snapshots[SP_JIT_SNAPSHOT_EXIT], regs,
                                 ir->nvalues, phi_local) ||
        !ta_emit_module_stores(ir, phi_local, regs, snapshot_set->loop_map.slot_count, a) ||
        !ta_store_budget(a) || !ta_trace_exit(a, exit_token, runtime)) goto done;
    if (!ta_label(a, TA_DEOPT)) goto done;
    if (!ta_emit_snapshot_stores(ir, a, &snapshot_set->snapshots[SP_JIT_SNAPSHOT_DEOPT], regs,
                                 ir->nvalues, phi_local) ||
        !ta_emit_module_stores(ir, phi_local, regs, snapshot_set->loop_map.slot_count, a) ||
        !ta_store_budget(a) || !ta_deopt_link(a, runtime) || !ta_trace_touch(a, runtime) || !ta_return(a, deopt_token)) goto done;
#if SP_JIT_X86
    uint8_t links[TRACE_LINKS];   /* those something jumps to */
    memset(links, 0, sizeof links);
    for (size_t q = 0U; q < a->nfix; q++) if (a->fix[q].label >= TA_LINK0 && a->fix[q].label < TA_LINK0 + TRACE_LINKS) links[a->fix[q].label - TA_LINK0] = 1U;
    for (unsigned k = 0U; k < TRACE_LINKS; k++) {   /* mov dword [r13 + trace_k], link */
        uint8_t mk[11] = {0x41U, 0xc7U, 0x85U};
        const int32_t d = (int32_t)((ptrdiff_t)offsetof(VM, trace_k) - (ptrdiff_t)offsetof(VM, ileft));
        const uint32_t v = k + 1U;
        if (!links[k]) continue;
        memcpy(mk + 3, &d, 4U); memcpy(mk + 7, &v, 4U);
        if (!ta_label(a, TA_LINK0 + k) || !ta_side_jump(a, runtime, k) || !ta_raw(a, mk, sizeof mk) || !ta_jmp(a, TA_DEOPT)) goto done;
    }
    _Static_assert(L_SFUNC_PROTO == L_SINST_CLS, "one load serves both");
    for (unsigned k = 0U; k < a->nkg; k++) {   /* mov [r13 + trace_key], what was found; mov dword [r13 + trace_k], TRACE_LINKS + 1 + k */
        uint8_t mv[7] = {0x4dU, 0x89U, 0x95U}, mk[11] = {0x41U, 0xc7U, 0x85U};
        const int32_t dk = (int32_t)((ptrdiff_t)offsetof(VM, trace_key) - (ptrdiff_t)offsetof(VM, ileft)), d = (int32_t)((ptrdiff_t)offsetof(VM, trace_k) - (ptrdiff_t)offsetof(VM, ileft));
        const uint32_t v = TRACE_LINKS + 1U + k;
        memcpy(mv + 3, &dk, 4U); memcpy(mk + 3, &d, 4U); memcpy(mk + 7, &v, 4U);
        if (!ta_label(a, TA_KEYED0 + k) ||
            !(a->kg[k].aux == 1U ? ta_reg_mov(a, 10U, a->kreg[k]) : ta_mem_load(a, 10U, a->kreg[k], (uint32_t)L_SFUNC_PROTO)) ||
            !ta_raw(a, mv, sizeof mv) || !ta_side_jump(a, runtime, TRACE_LINKS + k) || !ta_raw(a, mk, sizeof mk) || !ta_jmp(a, TA_DEOPT)) goto done;
    }
#endif
    if (!ta_label(a, TA_MISS) || !ta_trace_touch(a, runtime) || !ta_return(a, miss_token) ||
        !ta_label(a, TA_BUDGET) ||
        !ta_emit_snapshot_stores(ir, a, &snapshot_set->snapshots[SP_JIT_SNAPSHOT_BUDGET], regs,
                                 ir->nvalues, phi_local) ||
        !ta_emit_module_stores(ir, phi_local, regs, snapshot_set->loop_map.slot_count, a) ||
        !ta_store_budget(a) || !ta_trace_touch(a, runtime) || !ta_return(a, budget_token) ||
        !ta_emit_epilogue(a, frame_size) || !ta_resolve(a)) goto done;
    *frame_size_out = frame_size;
    ok = 1;
done:
    if (!ok && getenv("SPRINT_TRACE_JIT_DEBUG")) (void)fprintf(stderr, "trace-jit: emitter stopped at instruction %zu (alloc line %d)\n", fail_at, ta_afail);
    free(regs);
    return ok;
}

typedef struct {
    uint8_t op;
    uint8_t type;
    uint16_t arg;
    uint64_t imm;
} TraceBodyOp;

static int trace_value_type(SpType runtime_type, SpTIRType *tir_type) {
    if (tir_type == NULL) return 0;
    switch (runtime_type) {
    case T_INT: *tir_type = SP_TIR_T_I64; return 1;
    case T_FLOAT: *tir_type = SP_TIR_T_F64; return 1;
    case T_BOOL: *tir_type = SP_TIR_T_BOOL; return 1;
    case T_NIL: case T_STRING: case T_ARRAY: case T_TABLE: case T_FUNCTION:
    case T_CLASS: case T_INSTANCE: case T_MODULE: case T_ITERATOR: case T_COROUTINE:
    case T_ERROR: case T_NATIVE: case T_CELL:
        *tir_type = SP_TIR_T_REF;
        return 1;
    case T_UNINIT:
        return 0;
    default:
        return 0;
    }
}

static uint8_t trace_ir_runtime_type(const SpTraceIR *ir, SpTIRValue value) {
    const SpTIRInst *const in = ir == NULL ? NULL : trace_def(ir, value);
    if (in != NULL) {
        switch (in->op) {
        case SP_TIR_PARAM: return in->type == SP_TIR_T_REF ? (uint8_t)in->aux :
            (in->type == SP_TIR_T_I64 ? (uint8_t)T_INT :
             in->type == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : (uint8_t)T_BOOL);
        case SP_TIR_PHI: return trace_ir_runtime_type(ir, in->a);
        case SP_TIR_LDLOC: return in->type == SP_TIR_T_REF ? trace_ir_runtime_type(ir, in->a) : (uint8_t)T_INT;
        case SP_TIR_STLOC: return UINT8_MAX;
        case SP_TIR_CONST_I64: return (uint8_t)T_INT;
        case SP_TIR_CONST_F64: return (uint8_t)T_FLOAT;
        case SP_TIR_CONST_BOOL: return (uint8_t)T_BOOL;
        case SP_TIR_CONST_REF: return (uint8_t)in->aux;
        case SP_TIR_IADD: case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_IDIV:
        case SP_TIR_IMOD: case SP_TIR_INEG: case SP_TIR_FFLOOR: case SP_TIR_ALEN: case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR:
        case SP_TIR_ISHL: case SP_TIR_ISHR: return (uint8_t)T_INT;
        case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL: case SP_TIR_FDIV:
        case SP_TIR_FNEG: case SP_TIR_I2F: case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: return (uint8_t)T_FLOAT;
        case SP_TIR_B2I: return (uint8_t)T_INT;
        case SP_TIR_ICMP_EQ: case SP_TIR_ICMP_NE: case SP_TIR_ICMP_LT:
        case SP_TIR_ICMP_LE: case SP_TIR_ICMP_GT: case SP_TIR_ICMP_GE:
        case SP_TIR_FCMP_EQ: case SP_TIR_FCMP_NE: case SP_TIR_FCMP_LT:
        case SP_TIR_FCMP_LE: case SP_TIR_FCMP_GT: case SP_TIR_FCMP_GE:
            return (uint8_t)T_BOOL;
        case SP_TIR_ALOAD: case SP_TIR_FLOAD:
            if (in->op == SP_TIR_FLOAD && (in->imm & TIR_RAW)) return in->type == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : (uint8_t)T_INT;
            return (uint8_t)in->imm & (uint8_t)~TIR_NUM;
        case SP_TIR_UCELL: return in->type == SP_TIR_T_I64 ? (uint8_t)T_INT : in->imm == TIR_TAB_META || in->imm == TIR_TAB_LIST ? (uint8_t)T_TABLE : (uint8_t)T_CELL;
        case SP_TIR_SLOAD: return (uint8_t)T_INT;
        case SP_TIR_LEAFCALL: return in->type == SP_TIR_T_BOOL ? (uint8_t)T_BOOL : (uint8_t)T_INT;
        case SP_TIR_FFCALL: return in->type == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : in->type == SP_TIR_T_REF ? (uint8_t)T_STRING : (uint8_t)T_INT;
        case SP_TIR_NEWINST:
            if (in->aux == 2U) return (uint8_t)T_TABLE;
            /* the top bits mark a sunk array / table literal (imm = flags | element count); an instance carries its class pointer, which may have a tag
                               * in its own top byte on Android (pointer tagging): a literal is told by a small count under the flags */
            return ((in->imm >> 63) != 0U && (in->imm & ((UINT64_C(1) << 62) - 1U)) < (UINT64_C(1) << 32)) ? ((in->imm >> 62) & 1U ? (uint8_t)T_TABLE : (uint8_t)T_ARRAY) : (uint8_t)T_INSTANCE;
        case SP_TIR_GUARD_TRUE: case SP_TIR_ASTORE: case SP_TIR_FSTORE: case SP_TIR_CGUARD: case SP_TIR_VFIELD: case SP_TIR_LOOP: case SP_TIR_RETURN:
            return UINT8_MAX;
        default:
            return UINT8_MAX;
        }
        return UINT8_MAX;
    }
    return UINT8_MAX;
}

static int64_t trace_flt(double a, double b) { return a < b; }
static int64_t trace_fle(double a, double b) { return a <= b; }
static int64_t trace_feq(double a, double b) { return sp_feq(a, b); }
static int64_t trace_fne(double a, double b) { return !sp_feq(a, b); }
static int64_t trace_fgt(double a, double b) { return a > b; }
static int64_t trace_fge(double a, double b) { return a >= b; }
static uint64_t trace_fcmp_fn(int op) {
    return op == OP_LT ? (uint64_t)(uintptr_t)trace_flt : op == OP_LE ? (uint64_t)(uintptr_t)trace_fle : op == OP_GT ? (uint64_t)(uintptr_t)trace_fgt :
           op == OP_GE ? (uint64_t)(uintptr_t)trace_fge : op == OP_EQ ? (uint64_t)(uintptr_t)trace_feq : (uint64_t)(uintptr_t)trace_fne;
}
static int trace_cmp_ir(int op, int is_float, SpTIROp *out) {
    switch (op) {
    case OP_EQ: *out = is_float ? SP_TIR_FCMP_EQ : SP_TIR_ICMP_EQ; return 1;
    case OP_NE: *out = is_float ? SP_TIR_FCMP_NE : SP_TIR_ICMP_NE; return 1;
    case OP_LT: *out = is_float ? SP_TIR_FCMP_LT : SP_TIR_ICMP_LT; return 1;
    case OP_LE: *out = is_float ? SP_TIR_FCMP_LE : SP_TIR_ICMP_LE; return 1;
    case OP_GT: *out = is_float ? SP_TIR_FCMP_GT : SP_TIR_ICMP_GT; return 1;
    case OP_GE: *out = is_float ? SP_TIR_FCMP_GE : SP_TIR_ICMP_GE; return 1;
    default: return 0;
    }
}

static size_t trace_index_hash(uint32_t header) {
    return (size_t)(((uint64_t)header * UINT64_C(11400714819323198485)) >> 57);
}

static int trace_index_insert(struct JitProto *jp, TraceRegion *region) {
    size_t first_tombstone = TRACE_INDEX_CAP;
    size_t start;
    if (!jp->trace_index) {
        jp->trace_index = calloc(TRACE_INDEX_CAP, sizeof *jp->trace_index);
        if (!jp->trace_index) return 0;
    }
    start = trace_index_hash(region->header);
    for (size_t probe = 0U; probe < TRACE_INDEX_CAP; probe++) {
        size_t at = (start + probe) & (TRACE_INDEX_CAP - 1U);
        struct TraceIndexSlot *slot = &jp->trace_index[at];
        if (slot->state == 1U && slot->header == region->header) {
            slot->region = region;
            return 1;
        }
        if (slot->state == 2U && first_tombstone == TRACE_INDEX_CAP) first_tombstone = at;
        if (slot->state == 0U) {
            if (first_tombstone != TRACE_INDEX_CAP) slot = &jp->trace_index[first_tombstone];
            slot->header = region->header;
            slot->region = region;
            slot->state = 1U;
            return 1;
        }
    }
    if (first_tombstone != TRACE_INDEX_CAP) {
        struct TraceIndexSlot *slot = &jp->trace_index[first_tombstone];
        slot->header = region->header;
        slot->region = region;
        slot->state = 1U;
        return 1;
    }
    return 0;
}

static void trace_index_remove(struct JitProto *jp, uint32_t header) {
    size_t start;
    if (!jp->trace_index) return;
    start = trace_index_hash(header);
    for (size_t probe = 0U; probe < TRACE_INDEX_CAP; probe++) {
        size_t at = (start + probe) & (TRACE_INDEX_CAP - 1U);
        struct TraceIndexSlot *slot = &jp->trace_index[at];
        if (slot->state == 0U) return;
        if (slot->state == 1U && slot->header == header) {
            slot->region = NULL;
            slot->state = 2U;
            return;
        }
    }
}

/* Demotion: a trace that keeps leaving through its deopt exit gains nothing, because every deopt re-runs an iteration in the
 * interpreter (an unpredictable branch made 23x worse than the region JIT in the first measurement). After TRACE_DEOPT_MIN
 * deopts, if fewer than TRACE_DEOPT_ITERS iterations ran per deopt on average, the loop goes back to the region JIT. */
enum { TRACE_FEW_TURNS = 3 };   /* so many turns of inner loops can each have a path of their own */
enum { TRACE_TURN_VARIANTS = 3, TRACE_DEOPT_MIN = 16, TRACE_DEOPT_ITERS = 64 };   /* (of a body of up to 32 instructions; a longer one has to run fewer turns to be worth a deopt) */
#define TRACE_CALL_SIZE 60U   /* a library function a trace calls counts for so many of its instructions (one that only hands over arguments or finds something, for half of them) */
#define TRACE_HOP_ITERS 6U   /* fewer iterations than this per variant hop: the region JIT is tried instead (a loop it cannot take keeps its traces) */
#ifndef TRACE_HOPS_MAX
#if SP_JIT_X86
#define TRACE_HOPS_MAX 4096U  /* deopt-to-variant hops per native run */
#define TRACE_ROUND 1         /* a trace left by a guard: no variant took that iteration (VM.trace_round) */
#else
#define TRACE_HOPS_MAX 256U
#define TRACE_ROUND 0
#endif
#endif

static TraceRegion *trace_find(struct JitProto *jp, uint32_t header) {
    if (jp->trace_index) {
        size_t start = trace_index_hash(header);
        for (size_t probe = 0U; probe < TRACE_INDEX_CAP; probe++) {
            size_t at = (start + probe) & (TRACE_INDEX_CAP - 1U);
            const struct TraceIndexSlot *slot = &jp->trace_index[at];
            if (slot->state == 0U) return NULL;
            if (slot->state == 1U && slot->header == header) return slot->region;
        }
        return NULL;
    }
    for (TraceRegion *t = jp->traces; t; t = t->next)
        if (!t->is_side && t->header == header) return t;
    return NULL;
}

/* A demoted loop may be recorded once more: its variants were used up by what it did in its first turns (the edge of a grid, a table being filled). One that never got through a turn is hopeless, and one with few variants fell for another reason. */
static unsigned trace_side_total(const TraceRegion *root);
static void trace_second_chance(struct JitProto *jp, Proto *p, TraceRegion *root) {
    const uint32_t h = root->header;
    if (root->again || root->deopt_iters < root->deopts || trace_side_total(root) < 6U || jp->nagain >= sizeof jp->again / sizeof jp->again[0] || (h >> 3) >= p->trace_settled_bytes) return;
    for (uint32_t k = 0U; k < jp->nagain; k++) if (jp->again[k] == h) return;
    jp->again[jp->nagain++] = h;
    root->again = 1U;
    p->trace_settled[h >> 3] &= (uint8_t)~(1U << (h & 7U));
    p->trace_again = h + 1U;
}

static void trace_mark_used(struct JitProto *jp, TraceRegion *tr) {
    /* a recency stamp, not a counter: a plain load and store (no locked read-modify-write on every trace entry) */
    uint64_t used = __atomic_load_n(&jp->trace_clock, __ATOMIC_RELAXED) + UINT64_C(1);
    __atomic_store_n(&jp->trace_clock, used, __ATOMIC_RELAXED);
    __atomic_store_n(&tr->runtime.last_used, used, __ATOMIC_RELAXED);
}

static void trace_update_incoming_links(struct JitProto *jp, TraceRegion *target,
                                        TraceEntry entry) {
    if (jp == NULL || target == NULL) return;
    for (TraceRegion *tr = jp->traces; tr; tr = tr->next) {
        if (tr->link == target)
            __atomic_store_n(&tr->runtime.link_entry, entry, __ATOMIC_RELEASE);
    }
}

static uint64_t trace_signature_hash(const TraceRegion *tr, const SpValue *base,
                                     uint32_t stack_depth) {
    const SpJitSnapshotMap *map;
    uint64_t hash = UINT64_C(1469598103934665603);
    if (tr == NULL || base == NULL) return 0U;
    map = &tr->snapshot_set.loop_map;
    if (map->entry_count == 0U || map->entries == NULL || map->stack_depth != stack_depth) return 0U;
    hash ^= stack_depth;
    hash *= UINT64_C(1099511628211);
    for (uint16_t i = 0U; i < map->entry_count; i++) {
        const SpJitSnapshotEntry *entry = &map->entries[i];
        if (entry->source != (uint8_t)SP_JIT_SNAPSHOT_FROM_IR) continue;
        if (entry->slot >= map->slot_count) return 0U;
        hash ^= ((uint64_t)entry->slot << 8U) | (uint64_t)base[entry->slot].type;
        hash *= UINT64_C(1099511628211);
    }
    return hash == 0U ? UINT64_C(1) : hash;
}

static int trace_signature_matches(const TraceRegion *tr, const SpValue *base,
                                   uint32_t stack_depth) {
    uint64_t hash;
    if (tr == NULL || base == NULL) return 0;
    hash = trace_signature_hash(tr, base, stack_depth);
    if (hash == 0U || hash != tr->signature_hash) return 0;
    const SpJitSnapshotMap *map = &tr->snapshot_set.loop_map;
    for (uint16_t i = 0U; i < map->entry_count; i++) {
        const SpJitSnapshotEntry *entry = &map->entries[i];
        if (entry->source == (uint8_t)SP_JIT_SNAPSHOT_FROM_IR &&
            (entry->slot >= map->slot_count || base[entry->slot].type != entry->runtime_type)) return 0;
    }
    return 1;
}

static TraceRegion *trace_find_signature(TraceRegion *parent, const SpValue *base,
                                         uint32_t stack_depth) {
    if (parent == NULL) return NULL;
    if (trace_signature_matches(parent, base, stack_depth)) return parent;
    for (uint8_t i = 0U; i < parent->side_count; i++) {
        TraceRegion *found = trace_find_signature(parent->sides[i], base, stack_depth);
        if (found != NULL) return found;
    }
    return NULL;
}

/* Side traces form a bounded tree. Keep the total number of descendants per
 * root bounded as well as the per-parent fan-out, so Side-of-Side cannot
 * multiply cache pressure beyond the original four-side budget. */
static unsigned trace_side_total(const TraceRegion *root) {
    unsigned total = 0U;
    if (root == NULL) return 0U;
    for (uint8_t i = 0U; i < root->side_count; i++) {
        const TraceRegion *child = root->sides[i];
        if (child != NULL) total += 1U + trace_side_total(child);
    }
    return total;
}

static TraceRegion *trace_root_region(TraceRegion *region) {
    while (region != NULL && region->parent != NULL) region = region->parent;
    return region;
}

static TraceRegion *trace_choose_miss_parent(TraceRegion *node, uint32_t stack_depth) {
    TraceRegion *best = NULL;
    if (node == NULL) return NULL;
    const SpJitSnapshotMap *map = &node->snapshot_set.loop_map;
    if (map->stack_depth == stack_depth && node->depth < TRACE_SIDE_DEPTH_MAX &&
        node->side_count < TRACE_SIDE_MAX) best = node;
    for (uint8_t i = 0U; i < node->side_count; i++) {
        TraceRegion *candidate = trace_choose_miss_parent(node->sides[i], stack_depth);
        if (candidate != NULL &&
            (best == NULL || candidate->depth > best->depth ||
             (candidate->depth == best->depth &&
              __atomic_load_n(&candidate->runtime.last_used, __ATOMIC_RELAXED) >
              __atomic_load_n(&best->runtime.last_used, __ATOMIC_RELAXED)))) {
            best = candidate;
        }
    }
    return best;
}

static int trace_side_attempted(const TraceRegion *root, uint64_t hash) {
    if (root == NULL || hash == 0U) return 0;
    for (uint8_t i = 0U; i < root->side_attempt_count; i++) {
        if (root->side_attempts[i] == hash) return 1;
    }
    return 0;
}

static int trace_side_attempt_add(TraceRegion *root, uint64_t hash) {
    if (root == NULL || hash == 0U || trace_side_attempted(root, hash) ||
        root->side_attempt_count >= TRACE_SIDE_ATTEMPT_MAX) return 0;
    root->side_attempts[root->side_attempt_count++] = hash;
    return 1;
}

static void trace_side_attempt_remove(TraceRegion *root, uint64_t hash) {
    if (root == NULL || hash == 0U) return;
    for (uint8_t i = 0U; i < root->side_attempt_count; i++) {
        if (root->side_attempts[i] == hash) {
            for (uint8_t j = i; j + 1U < root->side_attempt_count; j++)
                root->side_attempts[j] = root->side_attempts[j + 1U];
            root->side_attempt_count--;
            root->side_attempts[root->side_attempt_count] = 0U;
            return;
        }
    }
}

static int trace_side_attach(TraceRegion *root, TraceRegion *side) {
    TraceRegion *tree_root = trace_root_region(root);
    if (root == NULL || side == NULL || !side->is_side ||
        root->side_count >= TRACE_SIDE_MAX || root->depth >= TRACE_SIDE_DEPTH_MAX ||
        tree_root == NULL || trace_side_total(tree_root) >= TRACE_SIDE_MAX ||
        side->parent != root || side->depth != (uint8_t)(root->depth + 1U) ||
        side->signature_hash == 0U) return 0;
    for (uint8_t i = 0U; i < root->side_count; i++) {
        if (root->sides[i] == NULL || root->sides[i]->signature_hash == side->signature_hash)
            return 0;
    }
    root->sides[root->side_count++] = side;
    (void)trace_side_attempt_add(root, side->signature_hash);
    return 1;
}

static int trace_slot_candidate(struct JitProto *jp, const TraceRegion *protect,
                                uint8_t *slot_out) {
    TraceRegion *oldest = NULL;
    uint64_t oldest_used = UINT64_MAX;
    if (!jp || !slot_out) return 0;
    for (uint8_t i = 0U; i < (uint8_t)SP_JIT_SNAPSHOT_SLOT_COUNT; i++) {
        if (jp->trace_slots[i] == NULL) {
            *slot_out = i;
            return 1;
        }
    }
    for (TraceRegion *tr = jp->traces; tr; tr = tr->next) {
        uint64_t used;
        if (tr == protect) continue;
        used = __atomic_load_n(&tr->runtime.last_used, __ATOMIC_RELAXED);
        if (used < oldest_used) {
            oldest_used = used;
            oldest = tr;
        }
    }
    if (!oldest) return 0;
    *slot_out = oldest->slot;
    return 1;
}

#if SP_JIT_X86
#include "jit/trace_side.inc"
#define TRACE_SIDE_FREE(t) trace_side_free((t)->side)
#else
#define TRACE_SIDE_FREE(t) ((void)0)
#endif
static void trace_chain_link(TraceRegion *head);
static int trace_cache_evict_slot(struct JitProto *jp, uint8_t slot) {
    TraceRegion *victim;
    TraceRegion **link;
    if (!jp || slot >= SP_JIT_SNAPSHOT_SLOT_COUNT) return 0;
    victim = jp->trace_slots[slot];
    if (victim == NULL) return 1;
    /* A root owns a bounded set of side traces. Evict children first because
     * each child may precede its parent in the global LRU list. */
    {
        while (victim->side_count != 0U) {
            TraceRegion *child = victim->sides[victim->side_count - 1U];
            if (child == NULL || !trace_cache_evict_slot(jp, child->slot)) return 0;
        }
    }
    for (link = &jp->traces; *link && *link != victim; link = &(*link)->next) {}
    if (*link != victim) return 0;
    *link = victim->next;
    jp->trace_slots[slot] = NULL;
    if (victim->is_side) {
        TraceRegion *parent = victim->parent;
        if (parent != NULL) {
            for (uint8_t i = 0U; i < parent->side_count; i++) {
                if (parent->sides[i] == victim) {
                    for (uint8_t j = i; j + 1U < parent->side_count; j++)
                        parent->sides[j] = parent->sides[j + 1U];
                    parent->side_count--;
                    parent->sides[parent->side_count] = NULL;
                    break;
                }
            }
            if (victim->is_variant) {   /* the chain ends at the parent now */
                TraceRegion *head = parent;
                while (head->is_variant && head->parent != NULL) head = head->parent;
                trace_chain_link(head);
            }
            trace_side_attempt_remove(parent, victim->signature_hash);
            if (parent->side_count == 0U)
                trace_update_incoming_links(jp, parent, parent->entry);
        }
    } else {
        trace_index_remove(jp, victim->header);
    }
    for (TraceRegion *tr = jp->traces; tr; tr = tr->next) {
        if (tr->link == victim) {
            tr->link = NULL;
            __atomic_store_n(&tr->runtime.link_entry, (TraceEntry)NULL, __ATOMIC_RELEASE);
        }
    }
    if (victim->msize <= SIZE_MAX - victim->meta_size) {
        size_t released = victim->msize + victim->meta_size;
        if (jp->trace_bytes >= released) jp->trace_bytes -= released;
        else jp->trace_bytes = 0U;
    } else jp->trace_bytes = 0U;
    if (jp->trace_count > 0U) jp->trace_count--;
    jp->trace_gen++;
    jit_code_unmap(victim->mem, victim->msize);
    sp_jit_snapshot_set_destroy(&victim->snapshot_set);
    TRACE_SIDE_FREE(victim);
    free(victim);
    return 1;
}

static int trace_cache_evict_lru(struct JitProto *jp) {
    TraceRegion *oldest = NULL;
    uint64_t oldest_used = UINT64_MAX;
    if (!jp) return 0;
    for (TraceRegion *tr = jp->traces; tr; tr = tr->next) {
        uint64_t used = __atomic_load_n(&tr->runtime.last_used, __ATOMIC_RELAXED);
        if (used < oldest_used) {
            oldest_used = used;
            oldest = tr;
        }
    }
    return oldest ? trace_cache_evict_slot(jp, oldest->slot) : 0;
}

static int trace_cache_make_room(struct JitProto *jp, size_t bytes) {
    if (!jp || bytes > (size_t)TRACE_CACHE_MAX_BYTES) return 0;
    while (jp->trace_count >= (unsigned)TRACE_CACHE_MAX_REGIONS ||
           jp->trace_bytes > (size_t)TRACE_CACHE_MAX_BYTES - bytes) {
        if (!trace_cache_evict_lru(jp)) return 0;
    }
    return 1;
}

/* SPRINT_TRACE_JIT_DEBUG is consulted on hot paths (every loop back edge): read it once */
static const char *trace_debug_env(void) {
    static int state = -1;
    static const char *value;
    if (state < 0) { value = getenv("SPRINT_TRACE_JIT_DEBUG"); state = 1; }
    return value;
}

/* The part every builder shares once the loop body is in the IR: verify, optimise, verify again, apply the f64 gate and map every
 * PHI to its local slot. On failure the caller destroys the IR. */
/* slots of the scratch frame area above the module variables and the table-write scratch: the homes of values spilled by sp_tir_spill_values
 * (STLOC / LDLOC whose `a` is not a PHI). A trace is entered only when the stack has room for them. */
#define TRACE_SPILL_MAX 56U
#define TRACE_SCRATCH (TRACE_SPILL_MAX + TRACE_MODS + 8U)
/* values that are read from their slots where they are needed anyway: nothing is won by sp_tir_spill_phis choosing them */
static void trace_no_spill(const SpTraceIR *ir, int32_t *phi_local) {
    for (size_t i = 0U; i < ir->count; i++) if (ir->inst[i].op == SP_TIR_PHI && ta_is_invariant_mem(ir, ir->inst[i].dst)) phi_local[ir->inst[i].dst] = -2;
}
static int trace_assign_spill_slots(const SpTraceIR *ir, int32_t *phi_local, uint32_t slot_count) {
    unsigned k = 0U;
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if ((in->op != SP_TIR_STLOC && in->op != SP_TIR_LDLOC) || in->a > ir->nvalues || phi_local[in->a] != -1) continue;
        if (k >= TRACE_SPILL_MAX) return 0;
        phi_local[in->a] = (int32_t)(slot_count + TRACE_MODS + 3U + k++)   /* 3: the operands of a table write */;
    }
    return 1;
}

/* the slot of every PHI (-2: a field of a sunk object); 0 if some PHI has no entry parameter in the frame */
static int trace_make_phi_local(const SpTraceIR *ir, uint32_t slot_count, int32_t **out) {
    int32_t *pl = (int32_t *)malloc(((size_t)ir->nvalues + 1U) * sizeof *pl);
    if (!pl) return 0;
    for (uint32_t i = 0U; i <= ir->nvalues; i++) pl[i] = -1;
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        const SpTIRInst *pin = NULL;
        if (in->op != SP_TIR_PHI) continue;
        for (size_t k = 0U; k < ir->count; k++) if (ir->inst[k].dst == in->a && ir->inst[k].op == SP_TIR_PARAM) { pin = &ir->inst[k]; break; }
        if (pin && pin->a != 0U) { pl[in->dst] = -2; continue; }
        if (!pin || pin->imm >= (uint64_t)slot_count) { free(pl); return 0; }
        pl[in->dst] = (int32_t)pin->imm;
    }
    *out = pl;
    return 1;
}

static int64_t trace_same(const void *a, const void *b) { return a == b; }
/* two tables: 1 = the same one, 0 = not, -1 = both have a metatable, whose __eq may say so (Lua) */
static int64_t trace_tab_eq(const STable *a, const STable *b) { return a == b ? 1 : a->meta != NULL && b->meta != NULL ? -1 : 0; }
static double trace_fmod(double x, double y) { return num_fmod(0, x, y); }
static _Thread_local unsigned g_turns;  /* turns of inner loops in the path just built */
/* the chain a side trace is to join: whether there is room for one like it is known before the work of finishing it */
static _Thread_local TraceRegion *g_chain;
static _Thread_local uint64_t g_path_hash, g_type_hash;
static _Thread_local int g_early;   /* the build was given up for one of these: 1 the chain has the path, 2 another number of turns of the inner loops */
static uint64_t trace_type_hash(const SpTraceIR *ir);
static int trace_chain_has_path(TraceRegion *parent, uint64_t ph, uint64_t th);
static TraceRegion *trace_chain_head(TraceRegion *parent);
static int trace_finish_ir(SpTraceIR *ir, uint32_t slot_count, int32_t **phi_local_out) {
    char verify_message[128];
    int32_t *phi_local = NULL;
    g_type_hash = trace_type_hash(ir);
    if (g_chain != NULL) {
        if (g_chain->variant_pending && trace_chain_has_path(g_chain, g_path_hash, g_type_hash)) { g_early = 1; return 0; }
        if (g_chain->turns != g_turns && trace_chain_head(g_chain)->nturns >= TRACE_TURN_VARIANTS) { g_early = 2; return 0; }
    }
    if (!sp_tir_verify(ir, verify_message, sizeof verify_message)) {
        if (trace_debug_env()) fprintf(stderr, "trace-jit: initial IR verify: %s\n", verify_message);
        return 0;
    }
    if (!sp_tir_optimize(ir, NULL, NULL)) {
        if (trace_debug_env()) fprintf(stderr, "trace-jit: IR optimize rejected\n");
        return 0;
    }
    if (sp_tir_share_ents(ir) < 0 || sp_tir_store_tables(ir, 0) < 0 || (g_turns != 0U && sp_tir_early_guards(ir) < 0)) return 0;
    if (!sp_tir_verify(ir, verify_message, sizeof verify_message)) {
        if (trace_debug_env()) fprintf(stderr, "trace-jit: optimized IR verify: %s\n", verify_message);
        return 0;
    }
    /* f64 values live in XMM registers (ta_alloc_regs). A trace that calls a leaf function would have to save them around the C call, as
     * an allocation does (ta_live_floats), which is not done yet: such traces stay with the region JIT. SPRINT_TRACE_JIT_F64=0 keeps every
     * f64 trace out (development). */
    {
        static int f64_gate = -1;
        if (f64_gate < 0) { const char *e = getenv("SPRINT_TRACE_JIT_F64"); f64_gate = e != NULL && e[0] == '0'; }
        {
            int has_f64 = 0, has_call = 0;
            for (size_t i = 0U; i < ir->count; i++) {
                const SpTIRInst *g = &ir->inst[i];
                if (g->type == SP_TIR_T_F64 && g->dst != 0U) has_f64 = 1;
                if (g->op == SP_TIR_LEAFCALL) has_call = 1;
            }
            if (has_f64 && has_call) {
                if (trace_debug_env()) fprintf(stderr, "trace-jit: f64 trace with a call left to the region JIT (xmm registers are not saved around it)\n");
                goto fail;
            }
        }
        if (f64_gate) {
            for (size_t i = 0U; i < ir->count; i++) {
                const SpTIROp o = ir->inst[i].op;
                if (o == SP_TIR_FADD || o == SP_TIR_FSUB || o == SP_TIR_FMUL || o == SP_TIR_FDIV || o == SP_TIR_FNEG) {
                    if (trace_debug_env()) fprintf(stderr, "trace-jit: f64 trace left to the region JIT (slower in the trace backend)\n");
                    goto fail;
                }
            }
        }
    }

    {
        /* the IR as the optimiser left it: every attempt below starts from it */
        SpTraceIR orig;
        orig = *ir;
        orig.inst = (SpTIRInst *)malloc(ir->count * sizeof *orig.inst);
        orig.value_types = (SpTIRType *)malloc(ir->type_capacity * sizeof *orig.value_types);
        if (!orig.inst || !orig.value_types) { free(orig.inst); free(orig.value_types); goto fail; }
        memcpy(orig.inst, ir->inst, ir->count * sizeof *orig.inst);
        memcpy(orig.value_types, ir->value_types, ir->type_capacity * sizeof *orig.value_types);
        /* with nothing in the slots; then with all there can be (when that is not enough, nothing is); then the fewest that will do, by halving */
        unsigned slo = 1U, shi = 24U, sall = UINT_MAX;   /* sall: how many can be kept in slots */
        int sfound = 0, stables = 0;
        for (unsigned spills = 0U;;) {
            uint8_t *probe = NULL;
            int pass_ok = 1;
            for (int round = 0; round < 2 && pass_ok; round++) {   /* round 0: slots of the PHIs in this numbering; round 1 (after a spill): in the new one */
                if (round == 1 && spills == 0U) break;
                free(phi_local);
                phi_local = (int32_t *)malloc(((size_t)ir->nvalues + 1U) * sizeof *phi_local);
                if (!phi_local) { pass_ok = 0; break; }
                for (uint32_t i = 0U; i <= ir->nvalues; i++) phi_local[i] = -1;
                for (size_t i = 0U; i < ir->count; i++) {
                    const SpTIRInst *in = &ir->inst[i];
                    if (in->op == SP_TIR_PHI) {
                        uint32_t param_id = in->a;
                        const SpTIRInst *pin = NULL;
                        for (size_t k = 0U; k < ir->count; k++) if (ir->inst[k].dst == param_id && ir->inst[k].op == SP_TIR_PARAM) { pin = &ir->inst[k]; break; }
                        if (pin && pin->a != 0U) { phi_local[in->dst] = -2; continue; }   /* a field of a sunk object */
                        if (!pin || pin->imm >= (uint64_t)slot_count) { pass_ok = 0; break; }
                        phi_local[in->dst] = (int32_t)pin->imm;
                    }
                }
                if (pass_ok && round == 0 && spills > 0U) {
                    char vmsg[128];
                    trace_no_spill(ir, phi_local);
                    const int sr = sp_tir_spill_phis(ir, phi_local, spills);
                    if (sr >= 0 && (unsigned)sr < spills) { sall = (unsigned)sr; if (shi > sall) shi = sall; }
                    if (sr <= 0 || !sp_tir_verify(ir, vmsg, sizeof vmsg)) { if (sp_tir_spill_debug()) fprintf(stderr, "spill_phis sr=%d verify: %s\n", sr, vmsg); pass_ok = 0; break; }
                } else break;
            }
            if (!pass_ok && spills == 0U) { free(orig.inst); free(orig.value_types); goto fail; }
            g_ra_probe = 1;
            const int good = pass_ok && ta_alloc_regs(ir, phi_local, &probe);
            g_ra_probe = 0;
            if (good && spills > 0U) { sfound = 1; if (shi > spills) shi = spills; if (spills > shi) spills = shi; }
            if (good && (spills == 0U || slo >= shi)) {   /* the registers suffice */
                if (spills > 0U && trace_debug_env()) fprintf(stderr, "trace-jit: out of registers: %u loop-carried value(s) kept in their slots\n", spills);
                free(orig.inst); free(orig.value_types);
                goto filled;
            }
            if (sp_tir_spill_debug()) fprintf(stderr, "spill round %u: alloc failed (line %d)\n", spills, ta_afail);
            if (spills == 0U) {
                if (!stables && sp_tir_store_tables(&orig, 1) > 0) stables = 1;   /* first by not holding the addresses of table entries */
                else spills = shi;
            } else {
                if (!sfound || slo >= shi) break;
                if (!good) slo = spills + 1U;
                spills = slo >= shi ? shi : (slo + shi) / 2U;
            }
            /* out of registers: start again from the optimised IR with one more loop-carried integer in its frame slot */
            free(ir->inst); free(ir->value_types);
            ir->inst = (SpTIRInst *)malloc(orig.count * sizeof *ir->inst);
            ir->value_types = (SpTIRType *)malloc(orig.type_capacity * sizeof *ir->value_types);
            if (!ir->inst || !ir->value_types) { free(orig.inst); free(orig.value_types); goto fail; }
            memcpy(ir->inst, orig.inst, orig.count * sizeof *ir->inst);
            memcpy(ir->value_types, orig.value_types, orig.type_capacity * sizeof *ir->value_types);
            ir->count = orig.count; ir->capacity = orig.count; ir->nvalues = orig.nvalues; ir->type_capacity = orig.type_capacity;
        }
        /* the loop-carried values are not enough: spill long-lived values into scratch slots too (with 0, 2, 4 .. loop-carried values in slots) */
        int hopeless = 0;   /* with everything that can be in a slot in one it still does not fit: the finer choices need not be tried */
        static const uint8_t TRY[10][2] = {{16U, 2U}, {0U, 2U}, {0U, 0U}, {4U, 0U}, {0U, 1U}, {4U, 1U}, {16U, 1U}, {0U, 2U}, {4U, 2U}, {16U, 2U}};   /* loop-carried values, which others (see refs) */
        for (unsigned look = 0U; look < 10U; look++) {   /* then the same with references as well, and with what is read in front of the loop */
            const unsigned ps = TRY[look][0] < sall ? TRY[look][0] : sall;
            const int refs = TRY[look][1];
            if (look == 1U && hopeless == 0) continue;
            if (look == 2U && hopeless == 2) break;
            if (look > 2U && ps <= TRY[look - 1U][0] && TRY[look - 1U][1] == TRY[look][1]) continue;   /* the same as the one before */
            /* as many as there can be first: when that is not enough nothing is; then the fewest that will do: few usually are enough, and halving after that */
            static const uint8_t FEW[4] = {4U, 7U, 14U, 28U};
            unsigned lo = 1U, hi = TRACE_SPILL_MAX, vs = TRACE_SPILL_MAX, few = 0U;
            SpTraceIR best = *ir;   /* the one with the fewest so far, and its slots */
            int32_t *bpl = NULL;
            for (;;) {
                char vmsg[128];
                int32_t *pl = NULL;
                uint8_t *probe = NULL;
                int good = 0;
                free(ir->inst); free(ir->value_types);
                ir->inst = (SpTIRInst *)malloc(orig.count * sizeof *ir->inst);
                ir->value_types = (SpTIRType *)malloc(orig.type_capacity * sizeof *ir->value_types);
                if (!ir->inst || !ir->value_types) { free(orig.inst); free(orig.value_types); goto fail; }
                memcpy(ir->inst, orig.inst, orig.count * sizeof *ir->inst);
                memcpy(ir->value_types, orig.value_types, orig.type_capacity * sizeof *ir->value_types);
                ir->count = orig.count; ir->capacity = orig.count; ir->nvalues = orig.nvalues; ir->type_capacity = orig.type_capacity;
                if (ps > 0U) {
                    if (!trace_make_phi_local(ir, slot_count, &pl)) break;
                    trace_no_spill(ir, pl);
                    if (sp_tir_spill_phis(ir, pl, ps) <= 0 || !sp_tir_verify(ir, vmsg, sizeof vmsg)) { free(pl); hopeless += look < 2U; break; }
                    free(pl); pl = NULL;
                }
                if (sp_tir_spill_values(ir, vs, refs) > 0 && sp_tir_verify(ir, vmsg, sizeof vmsg)) {
                    if (!trace_make_phi_local(ir, slot_count, &pl)) break;
                    g_ra_probe = 1;
                    good = trace_assign_spill_slots(ir, pl, slot_count) && ta_alloc_regs(ir, pl, &probe);
                    g_ra_probe = 0;
                }
                if (sp_tir_spill_debug()) { fprintf(stderr, "stage2 ps=%u vs=%u refs=%d: %s\n", ps, vs, refs, good ? "ok" : "no"); if (!good && sp_tir_spill_debug()[0] == '2') (void)sp_tir_dump(ir, stderr); }
                if (look < 2U) { free(pl); hopeless += !good; break; }
                if (!good) free(pl);
                if (!good && bpl == NULL) break;
                if (good) {
                    if (bpl != NULL) { free(best.inst); free(best.value_types); free(bpl); few = 4U; }
                    best = *ir; bpl = pl;
                    ir->inst = NULL; ir->value_types = NULL;
                    hi = vs;
                } else lo = vs + 1U;
                if (hi <= lo + 3U + lo / 3U) {   /* near enough: every look costs a register allocation */
                    free(ir->inst); free(ir->value_types);
                    *ir = best;
                    free(phi_local);
                    phi_local = bpl;
                    if (trace_debug_env()) fprintf(stderr, "trace-jit: out of registers: %u loop-carried and %u other value(s) kept in scratch slots\n", ps, hi);
                    free(orig.inst); free(orig.value_types);
                    goto filled;
                }
                while (few < 4U && FEW[few] < lo) few++;
                vs = few < 4U && FEW[few] < hi ? FEW[few++] : (lo + hi) / 2U;
            }
            if (bpl != NULL) { free(best.inst); free(best.value_types); free(bpl); }
        }
        /* no luck: put the optimised IR back and let the emitter report the failure as before */
        free(ir->inst); free(ir->value_types);
        ir->inst = orig.inst; ir->value_types = orig.value_types;
        ir->count = orig.count; ir->capacity = orig.count; ir->nvalues = orig.nvalues; ir->type_capacity = orig.type_capacity;
        free(phi_local);
        phi_local = (int32_t *)malloc(((size_t)ir->nvalues + 1U) * sizeof *phi_local);
        if (!phi_local) goto fail;
        for (uint32_t i = 0U; i <= ir->nvalues; i++) phi_local[i] = -1;
        for (size_t i = 0U; i < ir->count; i++) {
            const SpTIRInst *in = &ir->inst[i];
            if (in->op == SP_TIR_PHI) {
                const SpTIRInst *pin = NULL;
                for (size_t k = 0U; k < ir->count; k++) if (ir->inst[k].dst == in->a && ir->inst[k].op == SP_TIR_PARAM) { pin = &ir->inst[k]; break; }
                if (pin && pin->a != 0U) { phi_local[in->dst] = -2; continue; }
                if (!pin || pin->imm >= (uint64_t)slot_count) goto fail;
                phi_local[in->dst] = (int32_t)pin->imm;
            }
        }
    }
filled:
    *phi_local_out = phi_local;
    return 1;
fail:
    free(phi_local);
    return 0;
}

static int trace_build_ir(Proto *p, const SpValue *locals, uint32_t stack_depth,
                          uint32_t header, const TraceStep *steps, unsigned count,
                          SpTraceIR *ir, int32_t **phi_local_out,
                          uint32_t *exit_pc_out, uint32_t *backedge_pc_out) {
    const uint8_t *code = p->ocode ? p->ocode : p->code;
    TraceBodyOp body[256];
    uint8_t *used = NULL;
    SpTIRValue *param = NULL, *phi = NULL, *current = NULL;
    SpTIRValue *stack = NULL;
    size_t stack_capacity;
    uint32_t slot_count;
    int32_t *phi_local = NULL;
    unsigned nbody = 0U, depth = 0U;
    uint32_t pc = header, body_pc = 0U, exit_pc = 0U, backedge_pc = 0U;
    unsigned left_local, right_local = 0U;
    int right_is_local = 0;
    uint64_t right_const = 0U;
    int is_float = 0;
    SpTIROp cmp;
    SpTIRValue cond, rhs;
    int ok = 0;
    int build_stage = 1;

    if (!p || !locals || !code || !steps || count < 2U || count > 256U ||
        p->nlocals <= 0 || p->nlocals > 512 || stack_depth > UINT16_MAX - (uint32_t)p->nlocals) return 0;
    slot_count = (uint32_t)p->nlocals + stack_depth;
    stack_capacity = (size_t)stack_depth + (size_t)count + 4U;
    if (steps[0].proto != p || steps[0].pc >= p->code_len) return 0;
    for (unsigned i = 0U; i < count; i++) {
        if (steps[i].proto != p || steps[i].pc < header || steps[i].pc >= p->code_len ||
            (i != 0U && steps[i].pc <= steps[i - 1U].pc)) return 0;
    }
    build_stage = 2;
    used = (uint8_t *)calloc((size_t)slot_count, sizeof *used);
    param = (SpTIRValue *)calloc((size_t)slot_count, sizeof *param);
    phi = (SpTIRValue *)calloc((size_t)slot_count, sizeof *phi);
    current = (SpTIRValue *)calloc((size_t)slot_count, sizeof *current);
    stack = (SpTIRValue *)calloc(stack_capacity, sizeof *stack);
    if (!used || !param || !phi || !current || !stack) goto done;
    depth = (unsigned)stack_depth;
    /* Entry Operand Stack cells are SSA loop values too.  They may be popped,
     * duplicated, transformed, and restored as long as the backedge height
     * matches the entry height. */
    for (uint32_t i = 0U; i < stack_depth; i++) {
        uint32_t slot = (uint32_t)p->nlocals + i;
        SpTIRType stack_type;
        if (!trace_value_type((SpType)locals[slot].type, &stack_type)) goto done;
        used[slot] = 1U;
    }

    build_stage = 3;
    /* This first TraceJIT tier intentionally specializes the canonical two-operand loop guard. */
    if (pc + 3U > p->code_len || code[pc] != OP_LOAD_LOCAL) goto done;
    left_local = rd16(code + pc + 1U);
    if (left_local >= (unsigned)p->nlocals) goto done;
    if (locals[left_local].type != T_INT && locals[left_local].type != T_FLOAT) goto done;
    is_float = locals[left_local].type == T_FLOAT;
    used[left_local] = 1U;
    pc += 3U;
    if (pc >= p->code_len) goto done;
    if (code[pc] == OP_LOAD_LOCAL) {
        if (pc + 3U > p->code_len) goto done;
        right_local = rd16(code + pc + 1U);
        if (right_local >= (unsigned)p->nlocals) goto done;
        if (locals[right_local].type != locals[left_local].type) goto done;
        used[right_local] = 1U; right_is_local = 1; pc += 3U;
    } else if (code[pc] == OP_SMALLINT) {
        if (pc + 3U > p->code_len) goto done;
        if (is_float) {
            double value = (double)(int16_t)rd16(code + pc + 1U);
            memcpy(&right_const, &value, sizeof right_const);
        } else {
            right_const = (uint64_t)(int64_t)(int16_t)rd16(code + pc + 1U);
        }
        pc += 3U;
    } else if (code[pc] == OP_CONST) {
        unsigned ci;
        if (pc + 3U > p->code_len) goto done;
        ci = rd16(code + pc + 1U);
        if (ci >= (unsigned)p->nconsts) goto done;
        if (is_float) {
            double value;
            if (p->consts[ci].type == T_FLOAT) value = p->consts[ci].as.f;
            else if (p->consts[ci].type == T_INT) value = (double)p->consts[ci].as.i;
            else goto done;
            memcpy(&right_const, &value, sizeof right_const);
        } else {
            if (p->consts[ci].type != T_INT) goto done;
            right_const = (uint64_t)p->consts[ci].as.i;
        }
        pc += 3U;
    } else goto done;
    if (pc >= p->code_len || !trace_cmp_ir(code[pc], is_float, &cmp)) goto done;
    pc++;
    if (pc + 5U > p->code_len || code[pc] != OP_JUMP_IF_FALSE) goto done;
    {
        int32_t off = rd32s(code + pc + 1U);
        int64_t target = (int64_t)pc + 5 + off;
        if (off <= 0 || target <= (int64_t)(pc + 5U) || target >= (int64_t)p->code_len) goto done;
        exit_pc = (uint32_t)target;
    }
    pc += 5U;
    body_pc = pc;
    build_stage = 4;
    /* Depending on the quickened condition form, the recorder can start at
     * the loop header or immediately after the guard.  Both describe the
     * same single-entry loop and the bytecode decoder below remains canonical. */
    if ((steps[0].pc != body_pc && steps[0].pc != header) ||
        steps[count - 1U].pc < body_pc) goto done;

    build_stage = 5;
    while (pc < p->code_len) {
        int op = code[pc];
        int len = op_len(op);
        if (len <= 0 || pc + (uint32_t)len > p->code_len) goto done;
        if (op == OP_JUMP) {
            int32_t off = rd32s(code + pc + 1U);
            int64_t target = (int64_t)pc + 5 + off;
            if (off >= 0 || target != (int64_t)header) goto done;
            backedge_pc = pc;
            pc += 5U;
            break;
        }
        if (nbody >= 256U) goto done;
        body[nbody].op = (uint8_t)op;
        body[nbody].arg = 0U;
        body[nbody].imm = 0;
        switch (op) {
        case OP_LOAD_LOCAL: case OP_STORE_LOCAL:
            body[nbody].arg = (uint16_t)rd16(code + pc + 1U);
            if (body[nbody].arg >= (unsigned)p->nlocals) goto done;
            {
                SpTIRType local_type;
                if (!trace_value_type((SpType)locals[body[nbody].arg].type, &local_type)) goto done;
            }
            used[body[nbody].arg] = 1U;
            break;
        case OP_SMALLINT:
            if (is_float) {
                double value = (double)(int16_t)rd16(code + pc + 1U);
                memcpy(&body[nbody].imm, &value, sizeof body[nbody].imm);
                body[nbody].type = (uint8_t)T_FLOAT;
            } else {
                body[nbody].imm = (uint64_t)(int64_t)(int16_t)rd16(code + pc + 1U);
                body[nbody].type = (uint8_t)T_INT;
            }
            break;
        case OP_CONST: {
            unsigned ci = rd16(code + pc + 1U);
            if (ci >= (unsigned)p->nconsts) goto done;
            if (is_float) {
                double value;
                if (p->consts[ci].type == T_FLOAT) value = p->consts[ci].as.f;
                else if (p->consts[ci].type == T_INT) value = (double)p->consts[ci].as.i;
                else goto done;
                memcpy(&body[nbody].imm, &value, sizeof body[nbody].imm);
                body[nbody].type = (uint8_t)T_FLOAT;
            } else {
                if (p->consts[ci].type != T_INT) goto done;
                body[nbody].imm = (uint64_t)p->consts[ci].as.i;
                body[nbody].type = (uint8_t)T_INT;
            }
            break;
        }
        case OP_NOP: case OP_POP: case OP_DUP: case OP_DUP2:
        case OP_ADD: case OP_SUB: case OP_MUL: case OP_NEG:
        case OP_DIV:
            if (op == OP_DIV && !is_float) goto done;
            break;
        case OP_MOD: case OP_FLOOR_DIV:
            if (is_float) goto done;
            break;
        default:
            goto done;
        }
        nbody++;
        pc += (uint32_t)len;
    }
    if (backedge_pc == 0U || pc != backedge_pc + 5U || nbody == 0U || steps[count - 1U].pc != backedge_pc) goto done;

    build_stage = 6;
    sp_tir_init(ir);
    build_stage = 61;
    for (uint32_t i = 0U; i < slot_count; i++) {
        SpTIRType slot_type;
        if (used[i]) {
            if (!trace_value_type((SpType)locals[i].type, &slot_type) ||
                !sp_tir_emit_param_ex(ir, slot_type, i,
                    slot_type == SP_TIR_T_REF ? locals[i].type : 0U, &param[i])) goto done;
        }
    }
    for (uint32_t i = 0U; i < slot_count; i++) {
        if (used[i]) {
            if (!sp_tir_emit_phi(ir, ir->value_types[param[i]], param[i], &phi[i])) goto done;
            current[i] = phi[i];
        }
    }
    for (uint32_t i = 0U; i < stack_depth; i++)
        stack[i] = phi[(uint32_t)p->nlocals + i];

    build_stage = 62;
    if (right_is_local) rhs = phi[right_local];
    else if (is_float) {
        double value;
        memcpy(&value, &right_const, sizeof value);
        if (!sp_tir_emit_const_f64(ir, value, &rhs)) goto done;
    } else if (!sp_tir_emit_const_i64(ir, (int64_t)right_const, &rhs)) goto done;
    if (!sp_tir_emit_binary(ir, cmp, phi[left_local], rhs, &cond) ||
        !sp_tir_emit_guard_true(ir, cond, exit_pc)) goto done;

    build_stage = 63;
    for (unsigned i = 0U; i < nbody; i++) {
        const TraceBodyOp *op = &body[i];
        SpTIRValue a, b, result;
        switch (op->op) {
        case OP_NOP:
            break;
        case OP_LOAD_LOCAL:
            if ((size_t)depth >= stack_capacity || !current[op->arg]) goto done;
            stack[depth++] = current[op->arg];
            break;
        case OP_STORE_LOCAL:
            if (depth == 0U) goto done;
            current[op->arg] = stack[--depth];
            if (ir->value_types[current[op->arg]] != ir->value_types[phi[op->arg]] ||
                trace_ir_runtime_type(ir, current[op->arg]) != locals[op->arg].type) goto done;
            break;
        case OP_SMALLINT: case OP_CONST:
            if ((size_t)depth >= stack_capacity) goto done;
            if (op->type == (uint8_t)T_FLOAT) {
                double value;
                memcpy(&value, &op->imm, sizeof value);
                if (!sp_tir_emit_const_f64(ir, value, &result)) goto done;
            } else if (!sp_tir_emit_const_i64(ir, (int64_t)op->imm, &result)) goto done;
            stack[depth++] = result;
            break;
        case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV:
            if (depth < 2U) goto done;
            b = stack[--depth]; a = stack[--depth];
            if (ir->value_types[a] == SP_TIR_T_F64 && ir->value_types[b] == SP_TIR_T_F64) {
                if (!sp_tir_emit_binary(ir,
                    op->op == OP_ADD ? SP_TIR_FADD : op->op == OP_SUB ? SP_TIR_FSUB :
                    op->op == OP_MUL ? SP_TIR_FMUL : SP_TIR_FDIV, a, b, &result)) goto done;
            } else if (ir->value_types[a] == SP_TIR_T_I64 && ir->value_types[b] == SP_TIR_T_I64 &&
                       op->op != OP_DIV) {
                if (!sp_tir_emit_binary(ir,
                    op->op == OP_ADD ? SP_TIR_IADD : op->op == OP_SUB ? SP_TIR_ISUB : SP_TIR_IMUL,
                    a, b, &result)) goto done;
            } else goto done;
            stack[depth++] = result;
            break;
        case OP_MOD: case OP_FLOOR_DIV:
            if (depth < 2U) goto done;
            b = stack[--depth]; a = stack[--depth];
            if (ir->value_types[a] != SP_TIR_T_I64 || ir->value_types[b] != SP_TIR_T_I64 ||
                !sp_tir_emit_binary(ir, op->op == OP_MOD ? SP_TIR_IMOD : SP_TIR_IDIV, a, b, &result)) goto done;
            stack[depth++] = result;
            break;
        case OP_NEG:
            if (depth == 0U) goto done;
            a = stack[--depth];
            if (ir->value_types[a] == SP_TIR_T_F64) {
                if (!sp_tir_emit_unary(ir, SP_TIR_FNEG, a, &result)) goto done;
            } else if (ir->value_types[a] == SP_TIR_T_I64) {
                if (!sp_tir_emit_unary(ir, SP_TIR_INEG, a, &result)) goto done;
            } else goto done;
            stack[depth++] = result;
            break;
        case OP_POP:
            if (depth == 0U) goto done;
            depth--;
            break;
        case OP_DUP:
            if (depth == 0U || (size_t)depth >= stack_capacity) goto done;
            stack[depth] = stack[depth - 1U]; depth++;
            break;
        case OP_DUP2:
            if (depth < 2U || (size_t)depth + 2U > stack_capacity) goto done;
            stack[depth] = stack[depth - 2U]; stack[depth + 1U] = stack[depth - 1U]; depth += 2U;
            break;
        default:
            goto done;
        }
    }
    if (depth != stack_depth) goto done;
    for (uint32_t i = 0U; i < slot_count; i++) {
        if (used[i] && !sp_tir_set_phi_backedge(ir, phi[i], current[i])) goto done;
    }
    build_stage = 64;
    if (!sp_tir_emit_loop(ir)) goto done;
    build_stage = 65;
    if (!trace_finish_ir(ir, slot_count, &phi_local)) goto done;
    *phi_local_out = phi_local; phi_local = NULL;
    *exit_pc_out = exit_pc;
    *backedge_pc_out = backedge_pc;
    ok = 1;
    p->trace_any = 1;
done:
    if (!ok) {
        const char *debug_env = trace_debug_env();
        if (debug_env && debug_env[0] && debug_env[0] != '0')
            (void)fprintf(stderr, "trace-jit: IR build stage=%d header=%u pc=%u body=%u backedge=%u count=%u nbody=%u depth=%u first=%u last=%u op=%u\n",
                          build_stage, header, pc, body_pc, backedge_pc, count, nbody, depth,
                          count ? steps[0].pc : 0U, count ? steps[count - 1U].pc : 0U,
                          pc < p->code_len ? (unsigned)code[pc] : 0U);
    }
    if (used) free(used);
    if (param) free(param);
    if (phi) free(phi);
    if (current) free(current);
    if (stack) free(stack);
    if (phi_local) free(phi_local);
    if (!ok) sp_tir_destroy(ir);
    return ok;
}

/* ---- general path builder ---------------------------------------------------------------------------------------------
 * trace_build_ir above only understands "while LOCAL <cmp> LOCAL/CONST" with a straight-line body of one numeric type. This builder
 * follows the path the recorder actually executed instead: it walks the pristine bytecode from the loop header, decides every
 * conditional branch from the next recorded step, and turns each one into a guard in the direction that was observed. Locals are
 * loop-carried SSA values exactly as before. A guard that fails leaves through the deopt exit (the iteration-start state is
 * restored and the interpreter re-runs the iteration, which is sound because an iteration only changes locals), except the first
 * guard of an iteration when it leaves the loop: that one uses the loop exit and resumes right after the loop.
 * Supported: LOAD/STORE_LOCAL, int and float constants, + - * (same type), float /, int // and %, unary -, comparisons that feed a
 * conditional jump, forward JUMP / JUMP_IF_FALSE / JUMP_IF_TRUE, POP / DUP / DUP2. Anything else rejects the trace. */
typedef struct {
    uint32_t pc;
    uint32_t target;  /* conditional jumps: where the jump goes */
    uint16_t arg;
    uint8_t op, taken;
    uint8_t lvl;          /* inlining depth: 0 = the loop's own function */
    uint8_t mod;          /* a module variable (arg indexes the root frame's scratch slots whatever the depth) */
    Proto *proto;         /* the function the instruction belongs to */
    Proto *callee;        /* OP_CALL: the inlined callee */
    uint8_t native;       /* OP_INVOKE: a native (math) function called on a module: no steps were recorded for it */
    uint8_t nvars;        /* OP_FOR_NEXT: loop variables (1 or 2) */
    uint8_t leaf;         /* OP_CALL: the callee is called as a native leaf predicate instead of being walked */
    uint8_t pred;         /* 2: an op of such a conditional block. OP_JUMP_IF_FALSE (1): `if cond: a[i] = v` -- the store block is walked whatever was recorded and its store is conditional */
    uint8_t inner;        /* a loop inside the traced one, unrolled: RANGE_NEXT / FOR_NEXT with a recorded direction (taken: the loop ends here) */
    uint8_t skip;         /* OP_JUMP_IF_FALSE of `let v = t[k]; if v != nil:` whose block runs to the end of the loop body: see TIR_SKIPNIL */
    uint8_t tinv;         /* o.f(args) of a function kept in a field: GET_MEMBER (1 + the number of arguments above the object), then CALL (1) */
    int32_t next;         /* the recorded step after this instruction: its `top` is what the instruction left on the stack (-1: unknown) */
} PathOp;

/* Pending field writes of the iteration (object value + byte offset -> value): later reads of the same location take the
 * written value; a read or write of the same offset through another object might alias, so the trace is refused. */
typedef struct {
    SpTIRValue obj[16], val[16];
    uint32_t off[16];
    unsigned n;
    SpTIRValue ne_a[16], ne_b[16];   /* pairs of objects already guarded to be different */
    unsigned nne;
    SpTIRValue ro[8], rv[8];         /* reference fields already read in this iteration (a trace never writes references into fields): the same SSA value stands for every read */
    uint32_t roff[8];
    unsigned nr;
    const void *id, *ids[16];        /* the very object the next access goes to in the recorded iteration (NULL: not certain); those of the pending writes */
} FieldState;
/* a class / identity guard on a value that an earlier guard of this iteration already covers is redundant */
typedef struct { SpTIRValue v[32]; uint64_t k[32]; unsigned n; } GuardSet;
static int trace_guard_once(SpTraceIR *ir, GuardSet *g, int identity, SpTIRValue v, uint64_t key) {
    for (unsigned i = 0U; i < g->n; i++) if (g->v[i] == v && g->k[i] == key) return 1;
    if (g->n < 32U) { g->v[g->n] = v; g->k[g->n] = key; g->n++; }
    return identity == 2 ? sp_tir_emit_pguard(ir, v, key) : identity ? sp_tir_emit_rguard(ir, v, key) : sp_tir_emit_cguard(ir, v, key);
}
/* a function value about to be called: the very closure, or (by_proto) any closure of the same Sprint function */
static int trace_guard_fn(SpTraceIR *ir, GuardSet *g, SpTIRValue fv, const SFunc *f, int by_proto) {
    return by_proto && f->proto != NULL ? trace_guard_once(ir, g, 2, fv, (uint64_t)(uintptr_t)f->proto) : trace_guard_once(ir, g, 1, fv, (uint64_t)(uintptr_t)f);
}
/* A sunk object ("virtual instance"): its fields are SSA values, the object itself is never built unless a trace exit needs it
 * (the backend then allocates it and stores the fields from the registers). */
typedef struct {
    SpTIRValue id;                 /* the SSA value standing for the object (a virtual PHI or a virtual NEWINST) */
    const SClass *cls;
    unsigned nf;
    SpTIRValue fv[TRACE_LIT_MAX];  /* the current value of each field; 0 = still the class default */
    uint8_t tag[TRACE_LIT_MAX];    /* the runtime type each field holds */
    int arr;                       /* 1: a sunk array literal (fv[] are its elements); 2: a sunk table literal (fv[] are its values, key[] its keys); 3: the same for a list, {a, b}: the keys 1 .. nf; no class, no loop-carried form */
    const SString *key[TRACE_LIT_MAX];
    int real;                      /* a table literal that something else needs: it is built (the values are still known) */
    STable *metah;                 /* its metatable, or NULL */
    int phi;                       /* the table a variable had when the turn began: other names may refer to it in the first turn */
} VObj;
#define VOBJ_MAX 16U
#define TRACE_TST_MAX 24U
#define TRACE_LVL_MAX 6U   /* calls inlined into one another */
#define TRACE_LIM ((uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U)   /* the hint arrays cover the values below */
/* is the value instruction i leaves thrown away at once?  (a NOP marks the call of a defer) */
static int path_pops(const PathOp *path, unsigned np, unsigned i) {
    if (i + 1U < np && path[i + 1U].op == OP_NOP) i++;
    return i + 1U < np && path[i + 1U].op == OP_POP;
}
static _Thread_local VM *g_tvm;   /* the VM of the compilation under way (builtins are read from its link table) */
static VObj *trace_vobj_find(VObj *v, unsigned n, SpTIRValue id) {
    for (unsigned i = 0U; i < n; i++) if (v[i].id == id) return &v[i];
    return NULL;
}
static int trace_tag_type(uint8_t tag, SpTIRType *t) {
    switch (tag) {
    case T_INT: *t = SP_TIR_T_I64; return 1;
    case T_FLOAT: *t = SP_TIR_T_F64; return 1;
    case T_BOOL: *t = SP_TIR_T_BOOL; return 1;
    default: return 0;
    }
}
/* the value of field f: a recorded one, or the class default as a constant */
static int trace_vobj_get(SpTraceIR *ir, VObj *vo, unsigned f, SpTIRValue *out) {
    SpTIRType t;
    if (f >= vo->nf) return 0;
    if (vo->fv[f] == 0U) {
        const SpValue d = vo->cls->dflt != NULL ? vo->cls->dflt[f] : v_nil();
        if (!trace_tag_type((uint8_t)d.type, &t)) return 0;
        if (t == SP_TIR_T_I64 ? !sp_tir_emit_const_i64(ir, d.as.i, &vo->fv[f])
          : t == SP_TIR_T_F64 ? !sp_tir_emit_const_f64(ir, d.as.f, &vo->fv[f])
          : !sp_tir_emit_const_bool(ir, d.as.b != 0, &vo->fv[f])) return 0;
        vo->tag[f] = (uint8_t)d.type;
    }
    *out = vo->fv[f];
    return 1;
}
/* v is about to be kept somewhere: a table literal is built after all (where it was written, its values follow here; nothing of the iteration is
 * visible outside before its end). 0 when v is a sunk object that cannot be. */
static int trace_vobj_real(SpTraceIR *ir, VObj *vobj, unsigned nvobj, SpTIRValue v) {
    VObj *vo = nvobj != 0U ? trace_vobj_find(vobj, nvobj, v) : NULL;
    struct TraceShape *s;
    if (vo == NULL || vo->real) return 1;
#if SP_JIT_X86
    if ((vo->arr != 2 && vo->arr != 3) || vo->phi || vo->nf > (vo->arr == 3 ? TRACE_LIT_MAX : (unsigned)SP_TABLE_SMALL)) return 0;
    if ((s = (struct TraceShape *)calloc(1U, sizeof *s)) == NULL) return 0;
    s->built = 1;
    s->n = vo->nf;
    s->meta = vo->metah;
    s->next = g_tvm->trace_shapes;
    g_tvm->trace_shapes = s;
    for (unsigned k = 0U; k < vo->nf; k++) {
        s->key[k] = vo->key[k];
        if (vo->arr == 2) s->names |= SP_NAME_BIT(str_hash_peek(vo->key[k]));
        if (vo->arr == 2 && !trace_pin(v_obj(T_STRING, (void *)(uintptr_t)vo->key[k]))) return 0;
    }
    if (vo->metah != NULL && !trace_pin(v_obj(T_TABLE, vo->metah))) return 0;
    vo->real = 1;
    for (size_t i = 0U; i < ir->count; i++) if (ir->inst[i].op == SP_TIR_NEWINST && ir->inst[i].dst == v) { ir->inst[i].aux = 2U; ir->inst[i].imm = (uint64_t)(uintptr_t)s; }
    for (unsigned k = 0U; k < vo->nf; k++)
        if (!trace_vobj_real(ir, vobj, nvobj, vo->fv[k]) || trace_ir_runtime_type(ir, vo->fv[k]) == UINT8_MAX || trace_ir_runtime_type(ir, vo->fv[k]) == (uint8_t)T_NIL ||
            !sp_tir_emit_fstore(ir, v, (uint32_t)(sizeof(STable) + k * sizeof(TEntry) + offsetof(TEntry, val)), vo->fv[k])) return 0;
    return 1;
#else
    (void)ir; (void)s;
    return 0;
#endif
}
#if SP_JIT_X86
/* a table a loop variable holds that can live as its values: few names, each with a number or a boolean */
static int trace_sink_table(const STable *t) {
    SpTIRType tt;
    if (t->nent < 1 || t->nent > 8 || t->nent > SP_TABLE_SMALL || t->count != t->nent) return 0;
    for (int64_t k = 0; k < t->nent; k++)
        if (t->ents[k].key.type != T_STRING || AS_STR(t->ents[k].key)->h.xt != 1U || !trace_tag_type((uint8_t)t->ents[k].val.type, &tt)) return 0;
    return 1;
}
static const struct TraceShape *trace_sink_shape(const STable *t) {
    struct TraceShape *s;
    for (s = g_tvm->trace_shapes; s != NULL; s = s->next) {
        int same = s->built && s->n == (unsigned)t->nent && s->meta == t->meta;
        for (unsigned k = 0U; same && k < s->n; k++) same = s->key[k] == AS_STR(t->ents[k].key);
        if (same) return s;
    }
    if ((s = (struct TraceShape *)calloc(1U, sizeof *s)) == NULL) return NULL;
    s->built = 1;
    s->n = (unsigned)t->nent;
    s->meta = t->meta;
    s->next = g_tvm->trace_shapes;
    g_tvm->trace_shapes = s;
    for (unsigned k = 0U; k < s->n; k++) {
        s->key[k] = AS_STR(t->ents[k].key);
        s->names |= SP_NAME_BIT(str_hash_peek(s->key[k]));
        if (!trace_pin(v_obj(T_STRING, (void *)(uintptr_t)s->key[k]))) return NULL;
    }
    if (t->meta != NULL && !trace_pin(v_obj(T_TABLE, t->meta))) return NULL;
    return s;
}
#else
static const struct TraceShape *trace_sink_shape(const STable *t) { (void)t; return NULL; }
#endif
/* a table that is made for real gets one more key: it is made with it */
static int trace_vobj_grow(SpTraceIR *ir, const VObj *vo, const SString *key) {
#if SP_JIT_X86
    for (size_t i = 0U; i < ir->count; i++) {
        if (ir->inst[i].op != SP_TIR_NEWINST || ir->inst[i].dst != vo->id || ir->inst[i].aux != 2U) continue;
        struct TraceShape *s = (struct TraceShape *)(uintptr_t)ir->inst[i].imm;
        if (s == NULL || s->n != vo->nf || s->n >= SP_TABLE_SMALL || !trace_pin(v_obj(T_STRING, (void *)(uintptr_t)key))) return 0;
        s->key[s->n++] = key;
        s->names |= SP_NAME_BIT(str_hash_peek(key));
        return 1;
    }
#else
    (void)ir; (void)vo; (void)key;
#endif
    return 0;
}
/* may the reference v be stored into the heap: its type is known and it is a real object (or nil) */
static int trace_ref_storable(SpTraceIR *ir, VObj *vobj, unsigned nvobj, SpTIRValue v) {
    const uint8_t t = trace_ir_runtime_type(ir, v);
    return t != UINT8_MAX && t != (uint8_t)T_UNINIT && trace_vobj_real(ir, vobj, nvobj, v);
}
/* the tag a read in the instruction po expects: in Lua code a float field may hold an integer the next time (p.y = 0) */
#define NUM_TAG(ty) ((ty) == T_FLOAT && po->proto != NULL && po->proto->lua ? (uint8_t)((uint8_t)T_FLOAT | TIR_NUM) : (uint8_t)(ty))
static int trace_field_access_(SpTraceIR *ir, FieldState *fs, int is_set, SpTIRValue obj, uint32_t off, SpTIRValue v,
                              SpTIRType fty, uint8_t tag, SpTIRValue *out) {
    if (is_set) {
        /* writes are deferred to the iteration's end and performed in program order: two objects that might be the same need no guard here */
        if (fs->n >= 16U || !sp_tir_emit_fstore(ir, obj, off, v)) return 0;
        fs->obj[fs->n] = obj; fs->off[fs->n] = off; fs->val[fs->n] = v; fs->ids[fs->n] = fs->id; fs->n++;
        return 1;
    }
    /* a read of a location another object's pending write might cover: speculate that the objects differ (a guard; the iteration is re-run by the
     * interpreter if they do not), then a pending write through the same object is forwarded, otherwise the field is loaded */
    unsigned same = fs->n;   /* the last write to this location went through another value that was the very same object: it has to be again */
    if (fs->id != NULL) for (unsigned k = fs->n; k > 0U; k--) {
        if (fs->off[k - 1U] != off) continue;
        if (fs->obj[k - 1U] == obj) break;
        if (fs->ids[k - 1U] == fs->id) { same = k - 1U; break; }
    }
    for (unsigned k = same < fs->n ? same : 0U; k < fs->n; k++) {
        unsigned q;
        int known = 0;
        if (fs->off[k] != off || fs->obj[k] == obj || k == same) continue;
        for (q = 0U; q < fs->nne; q++) if ((fs->ne_a[q] == obj && fs->ne_b[q] == fs->obj[k]) || (fs->ne_b[q] == obj && fs->ne_a[q] == fs->obj[k])) known = 1;
        if (known) continue;
        if (fs->nne >= 16U || !sp_tir_emit_neguard(ir, obj, fs->obj[k])) return 0;
        fs->ne_a[fs->nne] = obj; fs->ne_b[fs->nne] = fs->obj[k]; fs->nne++;
    }
    if (same < fs->n) {
        if (!sp_tir_emit_eqguard(ir, obj, fs->obj[same])) return 0;
        *out = fs->val[same];
        return 1;
    }
    for (unsigned k = fs->n; k > 0U; k--) {
        if (fs->off[k - 1U] != off || fs->obj[k - 1U] != obj) continue;
        *out = fs->val[k - 1U];
        return 1;
    }
    if (fty != SP_TIR_T_REF) return sp_tir_emit_fload(ir, fty, tag, obj, off, out);
    for (unsigned k = 0U; k < fs->nr; k++) if (fs->ro[k] == obj && fs->roff[k] == off) { *out = fs->rv[k]; return 1; }
    if (!sp_tir_emit_fload(ir, fty, tag, obj, off, out)) return 0;
    if (fs->nr < 8U) { fs->ro[fs->nr] = obj; fs->roff[fs->nr] = off; fs->rv[fs->nr] = *out; fs->nr++; }
    return 1;
}


static int trace_field_access(SpTraceIR *ir, FieldState *fs, int is_set, SpTIRValue obj, uint32_t off, SpTIRValue v, SpTIRType fty, uint8_t tag, SpTIRValue *out) {
    const int ok = trace_field_access_(ir, fs, is_set, obj, off, v, fty, tag, out);
    fs->id = NULL;
    return ok;
}
/* h, what `v` was when the iteration was recorded, when that is certain: of a local at the start of the iteration only its last value is known */
static const void *trace_sure(const SpTraceIR *ir, SpTIRValue v, const void *h) {
    for (size_t q = 0U; q < ir->count; q++) if (ir->inst[q].dst == v) return ir->inst[q].op == SP_TIR_PHI || ir->inst[q].op == SP_TIR_PARAM ? NULL : h;
    return NULL;
}

/* The entries under constant string keys that a trace uses: each (table value, key) has one entry-array reference for the iteration (nothing in it
 * moves the entries: a trace that inserts keys has no writes through them, and those are all performed at the iteration's end) */
typedef struct { SpTIRValue dt[4]; const STable *dh[4]; const SString *dk[4]; unsigned nd;   /* tables written under a name that is not known */
                 SpTIRValue t[48], base[48]; const SString *key[48]; uint32_t e[48]; unsigned n; int grown; SpTIRValue lt[16]; const SString *lk[16]; unsigned nl; } TentState;
#if SP_JIT_X86
static int trace_tent(SpTraceIR *ir, TentState *ts, const STable *h, SpTIRValue t, const SString *key, uint32_t *e, SpTIRValue *base) {
    int64_t at = -1;
    for (unsigned k = 0U; k < ts->nd; k++) {   /* it must not be the entry just written */
        if (ts->dt[k] == t || ts->dh[k] == h || h == NULL) return 0;
        if (!sp_tir_emit_neguard(ir, t, ts->dt[k])) return 0;
    }
    for (unsigned k = 0U; k < ts->n; k++) if (ts->t[k] == t && ts->key[k] == key) { *e = ts->e[k]; *base = ts->base[k]; return 1; }
    for (int64_t j = 0; j < h->nent && j < 4096 && at < 0; j++) if (h->ents[j].key.type == T_STRING && AS_STR(h->ents[j].key) == key) at = j;
    if (at < 0 || ts->n >= 48U || !sp_tir_emit_tents(ir, t, (uint32_t)at, (uint64_t)(uintptr_t)key, base)) return 0;
    ts->t[ts->n] = t; ts->key[ts->n] = key; ts->e[ts->n] = (uint32_t)at; ts->base[ts->n] = *base; ts->n++;
    *e = (uint32_t)at;
    return 1;
}
#endif

/* A call of a pure numeric builtin (math.sin(x), floor(x), clamp(x, 0, 255)) as IR. The callee was settled by the caller. The result's IR value goes to
 * *out; a reason comes back when it cannot be done, NULL otherwise. */
static int trace_libm1(const NativeDesc *nd) {
    double o;
    return math_fast1(nd, 1.0, &o) != 0;
}
static double trace_atan2(double y, double x) { return atan2(y, x); }
static double trace_pow(double x, double y) { return pow(x, y); }
static int trace_is_atan2(const NativeDesc *nd) { return strcmp(nd->name, "atan2") == 0 && math_pure_native(nd); }
_Static_assert((int)TIR_TAG_INT == (int)T_INT && (int)TIR_TAG_FLOAT == (int)T_FLOAT && (int)TIR_TAG_LAST == (int)T_UNINIT, "trace_ir.h");
static _Thread_local int g_split;              /* a table got a STable.list while the path was walked: once more from the start */
static _Thread_local int g_filling;            /* the recording adds a name that is not known to a table: a later turn may find it there */
static _Thread_local int g_ranges, g_no_range;   /* index checks were moved to the loop's entry; set to leave them where they are */
static _Thread_local int g_walks, g_no_walks;   /* reads and checks were moved to the loop's entry; set to do without (they may take more registers than there are) */
static int trace_const_i64(const SpTraceIR *ir, SpTIRValue v, int64_t *out);
static const char *trace_math_call(SpTraceIR *ir, const NativeDesc *nd, const SpTIRValue *args, unsigned n, SpTIRValue *out) {
    const char *nm = nd->name;
    SpTIRValue x = args[0], y = n > 1U ? args[1] : 0U;
    if (n == 2U && g_tvm->lua && ir->value_types[x] != ir->value_types[y]) {   /* Lua has one kind of number */
        if (ir->value_types[x] == SP_TIR_T_I64 && ir->value_types[y] == SP_TIR_T_F64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, x, &x)) return "native call: operands";
        if (ir->value_types[y] == SP_TIR_T_I64 && ir->value_types[x] == SP_TIR_T_F64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, y, &y)) return "native call: operands";
    }
    const SpTIRType tx = ir->value_types[x], ty = n > 1U ? ir->value_types[y] : tx;
    double (*lf)(double) = NULL;
    SpTIROp op = SP_TIR_FCALL1;
    unsigned mode = 0U;
    if (n == 2U && nd->fn != NULL && trace_is_atan2(nd)) {
        if (ir->value_types[x] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, x, &x)) return "native call: operands";
        if (ir->value_types[y] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, y, &y)) return "native call: operands";
        return ir->value_types[x] == SP_TIR_T_F64 && ir->value_types[y] == SP_TIR_T_F64 && sp_tir_emit_ffcall(ir, SP_TIR_T_F64, (uint64_t)(uintptr_t)trace_atan2, 2U | 4U | 8U, x, y, out) ? NULL : "native call: operands";
    }
    if (!math_pure_native(nd) && nd->fn != NULL && !(n == 1U && trace_libm1(nd))) return "native call: function not supported";
    if (tx != ty || (tx != SP_TIR_T_I64 && tx != SP_TIR_T_F64)) return "native call: argument type";
    if (n == 2U) {
        const int mx = strcmp(nm, "max") == 0 || strcmp(nm, "max2") == 0;
        if (!mx && strcmp(nm, "min") != 0 && strcmp(nm, "min2") != 0) return "native call: function not supported";
        return trace_minmax(ir, mx, x, y, out) ? NULL : "native call: operands";
    }
    if (n == 3U) {   /* clamp(x, lo, hi) with lo <= hi known now */
        double lo = 0.0, hi = 0.0;
        int have = 0;
        if (strcmp(nm, "clamp") != 0 || ir->value_types[args[2]] != tx) return "native call: function not supported";
        for (size_t k = 0U; k < ir->count; k++) {
            const SpTIRInst *d = &ir->inst[k];
            for (unsigned q = 1U; q < 3U; q++) {
                double c;
                if (d->dst != args[q] || (d->op != SP_TIR_CONST_I64 && d->op != SP_TIR_CONST_F64)) continue;
                if (d->op == SP_TIR_CONST_I64) c = (double)(int64_t)d->imm; else memcpy(&c, &d->imm, sizeof c);
                if (q == 1U) lo = c; else hi = c;
                have |= (int)q;
            }
        }
        if (have != 3 || !(lo <= hi) || lo < -9e15 || hi > 9e15) return "clamp: bounds not constant";
        return trace_minmax(ir, 1, x, y, out) && trace_minmax(ir, 0, *out, args[2], out) ? NULL : "native call: operands";
    }
    if (n != 1U) return "native call: function not supported";
    if (strcmp(nm, "sin") == 0) lf = sin; else if (strcmp(nm, "cos") == 0) lf = cos; else if (strcmp(nm, "exp") == 0) lf = exp;
    else if (strcmp(nm, "tan") == 0) lf = tan; else if (strcmp(nm, "atan") == 0) lf = atan;
    else if (strcmp(nm, "log") == 0) { lf = log; mode = 1U; }
    else if (strcmp(nm, "sqrt") == 0) op = SP_TIR_FSQRT;
    else if (strcmp(nm, "abs") == 0) {
        SpTIRValue zero, neg;
        if (tx == SP_TIR_T_I64)   /* max(x, 0 - x): the subtraction leaves on overflow */
            return sp_tir_emit_const_i64(ir, 0, &zero) && sp_tir_emit_binary(ir, SP_TIR_ISUB, zero, x, &neg) && trace_minmax(ir, 1, x, neg, out) ? NULL : "native call: operands";
        op = SP_TIR_FABS;
    } else {
        if (strcmp(nm, "floor") == 0) mode = 0U; else if (strcmp(nm, "ceil") == 0) mode = 1U; else if (strcmp(nm, "$trunc") == 0 || strcmp(nm, "trunc") == 0) mode = 2U;
        else if (strcmp(nm, "round") == 0) mode = 3U; else return "native call: function not supported";
        if (tx == SP_TIR_T_I64) { *out = x; return NULL; }   /* floor of an int is the int */
        op = SP_TIR_FFLOOR;
    }
    if (tx == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, x, &x)) return "native call: operands";
    return sp_tir_emit_fcall(ir, op, (uint64_t)(uintptr_t)lf, mode, x, out) ? NULL : "native call: operands";
}
/* the functions of Lua's math table that trace_math_call knows, by name (n: the number of arguments) */
static const NativeDesc *trace_lua_math(const NativeDesc *d, unsigned n) {
    static const NativeDesc one[] = {{"abs", 1, 1, NULL}, {"sqrt", 1, 1, NULL}, {"sin", 1, 1, NULL}, {"cos", 1, 1, NULL}, {"tan", 1, 1, NULL}, {"exp", 1, 1, NULL}, {"atan", 1, 1, NULL}},
                            two[] = {{"max", 2, 2, NULL}, {"min", 2, 2, NULL}};
    const NativeDesc *const t = n == 1U ? one : two;
    for (size_t k = 0U; k < (n == 1U ? sizeof one / sizeof *one : sizeof two / sizeof *two); k++) if (strcmp(t[k].name, d->name) == 0) return &t[k];
    return NULL;
}
/* a float as the key of a table: the integer it is, checked */
static int trace_int_key(SpTraceIR *ir, SpTIRValue *b, uint32_t exit) {
    SpTIRValue k, f, c;
    for (size_t q = 0U; q < ir->count; q++) if (ir->inst[q].dst == *b && ir->inst[q].op == SP_TIR_I2F) { *b = ir->inst[q].a; return 1; }
    if (!sp_tir_emit_fcall(ir, SP_TIR_FFLOOR, 0U, 2U, *b, &k) || !sp_tir_emit_unary(ir, SP_TIR_I2F, k, &f) || !sp_tir_emit_binary(ir, SP_TIR_FCMP_EQ, f, *b, &c) ||
        !sp_tir_emit_guard(ir, c, exit, SP_TIR_GUARD_DEOPT)) return 0;
    *b = k;
    return 1;
}
/* is the value one that a 32-bit operation gave: an integer that fits in 32 bits, with its sign? */
static int trace_is_i32(const SpTraceIR *ir, SpTIRValue v, unsigned depth) {
    const SpTIRInst *d = NULL;
    int64_t k = 0;
    if (trace_const_i64(ir, v, &k)) return k >= INT32_MIN && k <= INT32_MAX;
    for (size_t q = ir->count; q > 0U && d == NULL; q--) if (ir->inst[q - 1U].dst == v) d = &ir->inst[q - 1U];
    if (d == NULL || depth > 4U) return 0;
    if (d->op == SP_TIR_ISHR && d->aux == 2U) return 1;
    if (d->op == SP_TIR_ISHR && d->aux == 0U && trace_const_i64(ir, d->b, &k)) return k >= 32 || trace_is_i32(ir, d->a, depth + 1U);
    if (d->op == SP_TIR_IAND && ((trace_const_i64(ir, d->b, &k) && k >= 0 && k <= INT32_MAX) || (trace_const_i64(ir, d->a, &k) && k >= 0 && k <= INT32_MAX))) return 1;
    return (d->op == SP_TIR_IAND || d->op == SP_TIR_IOR || d->op == SP_TIR_IXOR) && trace_is_i32(ir, d->a, depth + 1U) && trace_is_i32(ir, d->b, depth + 1U);
}
static int trace_to_i32(SpTraceIR *ir, SpTIRValue v, SpTIRValue *out) {
    SpTIRValue k;
    if (trace_is_i32(ir, v, 0U)) { *out = v; return 1; }
    if (!sp_tir_emit_const_i64(ir, 32, &k) || !sp_tir_emit_binary(ir, SP_TIR_ISHR, v, k, out)) return 0;
    ir->inst[ir->count - 1U].aux = 2U;
    return 1;
}
/* LuaJIT's bit library on integers (what: see lua_trace_native) */
static const char *trace_lua_byte(SpTraceIR *ir, SpTIRValue str, SpTIRValue at, SpTIRValue *out) {   /* s:byte(i) of a character that is there, from the front */
    SpTIRValue one;
    if (ir->value_types[str] != SP_TIR_T_REF || trace_ir_runtime_type(ir, str) != (uint8_t)T_STRING || ir->value_types[at] != SP_TIR_T_I64) return "string byte: operands";
    return sp_tir_emit_const_i64(ir, 1, &one) && sp_tir_emit_binary(ir, SP_TIR_ISUB, at, one, &at) && sp_tir_emit_sload(ir, str, at, out) ? NULL : "string byte";
}
/* are two integers the same, being computed the same way (j + 1 written twice)? */
static int trace_same_int(const SpTraceIR *ir, SpTIRValue a, SpTIRValue b, unsigned deep) {
    if (a == b) return 1;
    const SpTIRInst *const x = trace_def(ir, a), *const y = trace_def(ir, b);
    if (deep == 0U || x == NULL || y == NULL || x->op != y->op) return 0;
    if (x->op == SP_TIR_CONST_I64) return x->imm == y->imm;
    return (x->op == SP_TIR_IADD || x->op == SP_TIR_ISUB || x->op == SP_TIR_IMUL) && trace_same_int(ir, x->a, y->a, deep - 1U) && trace_same_int(ir, x->b, y->b, deep - 1U);
}
/* s:sub(i, i) of a character that is there: its byte picks one of the 256 strings */
static const char *trace_lua_ch(SpTraceIR *ir, SpTIRValue str, SpTIRValue at, SpTIRValue to, SpTIRValue *out) {
    SArray *const t = g_tvm->lua_ch;
    int64_t i = 0, j = 0;
    SpTIRValue b, ar;
    if (t == NULL || (!trace_same_int(ir, at, to, 3U) && !(trace_const_i64(ir, at, &i) && trace_const_i64(ir, to, &j) && i == j))) return "string sub: not one character";
    const char *const why = trace_lua_byte(ir, str, at, &b);
    if (why != NULL) return why;
    return sp_tir_emit_const_ref(ir, (uint8_t)T_ARRAY, (uint64_t)(uintptr_t)t, &ar) && sp_tir_emit_aload(ir, SP_TIR_T_REF, (uint8_t)T_STRING, ar, b, out) ? NULL : "string sub";
}
#if SP_JIT_X86
/* the value (or the values, a list) of a call of one of the functions of strings, res: what it was when it was recorded; id: of a guard there. 0: *why */
static int trace_text_value(SpTraceIR *ir, const NativeDesc *d, const SpTIRValue *a, unsigned n, const SpValue *res, unsigned id, VObj *vobj, unsigned *nvobj, int *stored, SpTIRValue *out, const char **why) {
    const int what = lua_text_native(d);
    SpTIRValue r, zero, c, k32, m32, inst, three[3], two = 0U;
    struct TraceCall *call = NULL;
    for (unsigned k = 0U; k < n; k++) if (*nvobj != 0U && trace_vobj_find(vobj, *nvobj, a[k]) != NULL) { *why = "string function: of a sunk object"; return 0; }
    if (what == 5 && n == 1U && ir->value_types[a[0]] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a[0]) == (uint8_t)T_STRING) { *out = a[0]; return 1; }
    if (lua_trace_native(d) == 7 && n == 3U && (res == NULL || res->type != T_STRING || AS_STR(*res)->len == 1U) && trace_lua_ch(ir, a[0], a[1], a[2], out) == NULL) return 1;
    if (lua_trace_native(d) == -1 && n == 1U && ir->value_types[a[0]] == SP_TIR_T_I64) {   /* string.char(b): one of the 256 */
        *why = "string.char";
        const SArray *const chars = lua_chars(g_tvm);
        if (!sp_tir_emit_const_ref(ir, (uint8_t)T_ARRAY, (uint64_t)(uintptr_t)chars, &c) || !sp_tir_emit_aload(ir, SP_TIR_T_REF, (uint8_t)T_STRING, c, a[0], out)) return 0;
        *why = NULL;
        return 1;
    }
    if (what == 8 && n == 1U && ir->value_types[a[0]] != SP_TIR_T_REF && ir->value_types[a[0]] != SP_TIR_T_BOOL) { *out = a[0]; return 1; }
    if (what >= 6) {
        const unsigned many = res == NULL ? 0U : res->type == T_NIL ? 0U : res->type == T_ARRAY ? (unsigned)(AS_ARRAY(*res)->len < TC_RES ? AS_ARRAY(*res)->len : 0) : 1U;
        *why = "string.match: its result";
        if (res == NULL || (what == 8 ? res->type != T_INT && res->type != T_FLOAT && res->type != T_NIL : res->type != T_NIL && res->type != T_STRING && (res->type != T_ARRAY || many < 2U || *nvobj >= VOBJ_MAX))) return 0;
        if (res->type == T_ARRAY) for (unsigned k = 0U; k < many; k++) if (array_get(AS_ARRAY(*res), k).type != T_STRING) return 0;
        if (what == 7) {   /* the state { text, pattern, how far } is read, and written with the iteration's other stores */
            SpTIRValue k0, k1;
            *why = "gmatch: its state";
            if (n < 1U || stored == NULL || *stored || ir->value_types[a[0]] != SP_TIR_T_REF || trace_ir_runtime_type(ir, a[0]) != (uint8_t)T_ARRAY || !sp_tir_emit_const_i64(ir, 0, &k0) || !sp_tir_emit_const_i64(ir, 1, &k1) ||
                !sp_tir_emit_const_i64(ir, 2, &two) || !sp_tir_emit_aload(ir, SP_TIR_T_REF, (uint8_t)T_STRING, a[0], k0, &three[0]) || !sp_tir_emit_aload(ir, SP_TIR_T_REF, (uint8_t)T_STRING, a[0], k1, &three[1]) ||
                !sp_tir_emit_aload(ir, SP_TIR_T_I64, (uint8_t)T_INT, a[0], two, &three[2])) return 0;
        } else if (what == 6) {
            if (n < 2U || n > 3U) return 0;
            three[0] = a[0]; three[1] = a[1];
            if (n == 3U) three[2] = a[2]; else if (!sp_tir_emit_const_i64(ir, 1, &three[2])) return 0;
        }
        if ((*why = trace_text_call(ir, g_tvm, d, what == 8 ? a : three, what == 8 ? n : 3U, &r, &call)) != NULL) return 0;
        *why = "string.match: its result";
        const int whole = what == 8 && res->type == T_INT && (n > 1U || (g_tvm->num_hist & 0xffffU) == 0U || res->as.i > 1LL << 53 || res->as.i < -(1LL << 53));
        call->mixed = what == 8 && res->type != T_NIL && !whole;
        if (!sp_tir_emit_const_i64(ir, 0, &zero) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, r, zero, &c) || !sp_tir_emit_guard(ir, c, id, SP_TIR_GUARD_DEOPT | (res->type == T_NIL ? SP_TIR_GUARD_INVERT : 0U))) return 0;
#define RESULT(K, TY, OUT) sp_tir_emit_ffcall(ir, TY, (uint64_t)(uintptr_t)&call->res[K].as, 1U | SP_TIR_FF_CALL | SP_TIR_FF_RES, r, 0U, OUT)
        if (what == 7) {
            if (!RESULT(TC_RES, SP_TIR_T_I64, &c) || !sp_tir_emit_astore(ir, a[0], two, c)) return 0;
            *stored = 1;
        }
        if (res->type == T_NIL) { *why = NULL; return sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, out); }
        if (what == 8 ? !sp_tir_emit_const_i64(ir, whole ? 1 : 2, &zero) : !sp_tir_emit_const_i64(ir, (int64_t)many, &zero)) return 0;
        if ((what == 8 || many > 1U) && (!sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, r, zero, &c) || !sp_tir_emit_guard(ir, c, id, SP_TIR_GUARD_DEOPT))) return 0;
        if (many <= 1U) {
            if (!RESULT(0, what == 8 ? (whole ? SP_TIR_T_I64 : SP_TIR_T_F64) : SP_TIR_T_REF, out)) return 0;
            *why = NULL;
            return 1;
        }
        if (!sp_tir_emit_newinst(ir, (1ULL << 63) | many, &inst) || !sp_tir_mark_virtual(ir, inst, 0U)) return 0;
        memset(&vobj[*nvobj], 0, sizeof vobj[*nvobj]);
        vobj[*nvobj].id = inst; vobj[*nvobj].arr = 1; vobj[*nvobj].nf = (uint8_t)many;
        for (unsigned k = 0U; k < many; k++) if (!RESULT(k, SP_TIR_T_REF, &vobj[*nvobj].fv[k])) return 0;
#undef RESULT
        ++*nvobj;
        *out = inst;
        *why = NULL;
        return 1;
    }
    if ((*why = trace_text_call(ir, g_tvm, d, a, n, &r, &call)) != NULL) return 0;
    if (what != 4) { *out = r; return 1; }
    *why = "string.find: its result";
    if (res == NULL || (res->type != T_NIL && (res->type != T_ARRAY || AS_ARRAY(*res)->len != 2 || *nvobj >= VOBJ_MAX)) || !sp_tir_emit_const_i64(ir, 0, &zero)) return 0;
    if (res->type == T_NIL) {
        *why = NULL;
        return sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, r, zero, &c) && sp_tir_emit_guard(ir, c, id, SP_TIR_GUARD_DEOPT | SP_TIR_GUARD_INVERT) && sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, out);
    }
    if (!sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, r, zero, &c) || !sp_tir_emit_guard(ir, c, id, SP_TIR_GUARD_DEOPT) || !sp_tir_emit_const_i64(ir, 32, &k32) || !sp_tir_emit_const_i64(ir, INT64_C(0xffffffff), &m32) ||
        !sp_tir_emit_binary(ir, SP_TIR_ISHR, r, k32, &k32) || !sp_tir_emit_binary(ir, SP_TIR_IAND, r, m32, &m32) || !sp_tir_emit_newinst(ir, (1ULL << 63) | 2U, &inst) || !sp_tir_mark_virtual(ir, inst, 0U)) return 0;
    memset(&vobj[*nvobj], 0, sizeof vobj[*nvobj]);
    vobj[*nvobj].id = inst; vobj[*nvobj].arr = 1; vobj[*nvobj].nf = 2U; vobj[*nvobj].fv[0] = k32; vobj[*nvobj].fv[1] = m32;
    ++*nvobj;
    *out = inst;
    *why = NULL;
    return 1;
}
#endif
/* the byte of a string that is one character: read from another string (above) or a text of the program. 0: longer or unknown; -1: a known text that is not one character */
static int trace_char_of(SpTraceIR *ir, SpTIRValue v, const SString *text, SpTIRValue *byte) {
    if (text != NULL) return text->len != 1 ? -1 : sp_tir_emit_const_i64(ir, (int64_t)(uint8_t)text->dp[0], byte);
    for (size_t k = ir->count; k > 0U; k--) {
        const SpTIRInst *const d = &ir->inst[k - 1U];
        if (d->dst != v) continue;
        if (d->op != SP_TIR_ALOAD || g_tvm->lua_ch == NULL) return 0;
        for (size_t q = k - 1U; q > 0U; q--)
            if (ir->inst[q - 1U].dst == d->a) {
                if (ir->inst[q - 1U].op != SP_TIR_CONST_REF || ir->inst[q - 1U].imm != (uint64_t)(uintptr_t)g_tvm->lua_ch) return 0;
                *byte = d->b;
                return 1;
            }
        return 0;
    }
    return 0;
}
static const char *trace_lua_bit(SpTraceIR *ir, int what, SpTIRValue x, SpTIRValue y, SpTIRValue *out) {
    static const char *const bad = "bit operation: operands";
    const int one = what >= 18;
    SpTIRValue k, m, l;
    int64_t n = 0;
    if (ir->value_types[x] != SP_TIR_T_I64 || (!one && ir->value_types[y] != SP_TIR_T_I64)) return bad;
    if (what == 19) return trace_to_i32(ir, x, out) ? NULL : bad;
    if (what == 18) return sp_tir_emit_const_i64(ir, -1, &k) && sp_tir_emit_binary(ir, SP_TIR_IXOR, x, k, &x) && trace_to_i32(ir, x, out) ? NULL : bad;
    if (what <= 12) return sp_tir_emit_binary(ir, what == 10 ? SP_TIR_IAND : what == 11 ? SP_TIR_IOR : SP_TIR_IXOR, x, y, &x) && trace_to_i32(ir, x, out) ? NULL : bad;
    const int fixed = trace_const_i64(ir, y, &n);
    if (fixed) { n &= 31; if (!sp_tir_emit_const_i64(ir, n, &y)) return bad; if (n == 0) return trace_to_i32(ir, x, out) ? NULL : bad; }
    else if (!sp_tir_emit_const_i64(ir, 31, &k) || !sp_tir_emit_binary(ir, SP_TIR_IAND, y, k, &y)) return bad;
    if (what == 13) return sp_tir_emit_binary(ir, SP_TIR_ISHL, x, y, &x) && trace_to_i32(ir, x, out) ? NULL : bad;
    if (what == 15) return trace_to_i32(ir, x, &x) && sp_tir_emit_binary(ir, SP_TIR_ISHR, x, y, out) ? NULL : bad;
    if (!sp_tir_emit_const_i64(ir, INT64_C(0xffffffff), &m) || !sp_tir_emit_binary(ir, SP_TIR_IAND, x, m, &x)) return bad;
    if (what == 14) {
        if (!sp_tir_emit_binary(ir, SP_TIR_ISHR, x, y, &x)) return bad;
        if (fixed) { *out = x; return NULL; }   /* by 1 .. 31: below 2^31 */
        return trace_to_i32(ir, x, out) ? NULL : bad;
    }
    /* a rotation: the bits twice, then a shift */
    if (what == 16 && !(sp_tir_emit_const_i64(ir, 32, &k) && sp_tir_emit_binary(ir, SP_TIR_ISUB, k, y, &y))) return bad;   /* left by n is right by 32 - n */
    if (!sp_tir_emit_const_i64(ir, 32, &k) || !sp_tir_emit_binary(ir, SP_TIR_ISHL, x, k, &l) || !sp_tir_emit_binary(ir, SP_TIR_IOR, l, x, &x) ||
        !sp_tir_emit_binary(ir, SP_TIR_ISHR, x, y, &x)) return bad;
    return trace_to_i32(ir, x, out) ? NULL : bad;
}
/* v stays alive from here on: a trace holds its address */
static int trace_pin(SpValue v) {
    VM *vm = g_tvm;
    if (vm->trace_pins == NULL) vm->trace_pins = vm_new_array(vm, 16);
    for (int64_t i = 0; i < vm->trace_pins->len; i++) if (array_get(vm->trace_pins, i).as.o == v.as.o) return 1;
    if (vm->trace_pins->len >= 2048) return 0;
    array_push(vm, vm->trace_pins, v);
    return 1;
}
typedef struct { SpTIRValue t[8], l[8]; unsigned n; } ListState;   /* tables that keep their list apart, and that list */
/* *a, a table about to be asked for an integer key: the list it keeps apart takes its place */
static int trace_ints(SpTraceIR *ir, ListState *ls, const STable **thint, uint32_t lim, SpTIRValue *a) {
    SpTIRValue l;
    if (*a >= lim || thint[*a] == NULL || thint[*a]->list == NULL) return 1;
    for (unsigned k = 0U; k < ls->n; k++) if (ls->t[k] == *a) { *a = ls->l[k]; return 1; }
    if (ls->n >= 8U || !sp_tir_emit_tcheck(ir, *a, TIR_TAB_LIST, &l) || l >= lim) return 0;
    thint[l] = thint[*a]->list;
    ls->t[ls->n] = *a; ls->l[ls->n] = l; ls->n++;
    *a = l;
    return 1;
}
typedef struct { const STable *h[8]; SpTIRValue v[8], o[16]; const STable *oh[16]; unsigned n, no; } MetaState;
#if SP_JIT_X86
static int shape_has(uint64_t shape, uint64_t key) {
    const struct TraceShape *const s = (const struct TraceShape *)(uintptr_t)shape;
    for (unsigned j = 0U; j < s->n; j++) if ((uint64_t)(uintptr_t)s->key[j] == key) return 1;
    return 0;
}
static const struct TraceShape *trace_shape(const STable *h) {
    struct TraceShape *s;
    for (int64_t j = 0; j < h->nent; j++) if (h->ents[j].key.type != T_STRING) return NULL;
    for (s = g_tvm->trace_shapes; s != NULL; s = s->next) {
        int same = !s->built && s->n == (unsigned)h->nent;
        for (unsigned j = 0U; same && j < s->n; j++) same = s->key[j] == AS_STR(h->ents[j].key);
        if (same) return s;
    }
    for (int64_t j = 0; j < h->nent; j++) if (!trace_pin(h->ents[j].key)) return NULL;
    if ((s = (struct TraceShape *)calloc(1U, sizeof *s)) == NULL) return NULL;
    s->n = (unsigned)h->nent;
    for (unsigned j = 0U; j < s->n; j++) s->key[j] = AS_STR(h->ents[j].key);
    s->next = g_tvm->trace_shapes;
    g_tvm->trace_shapes = s;
    return s;
}
/* the table t does not have the key: a small one is compared with the list of its keys, a bigger one is searched */
/* Metatables: an object is guarded to have the very metatable it had when the path was recorded, which then stands as a constant: what is looked
 * up in it is the same for every object and every trip. */
static int trace_metatable(SpTraceIR *ir, GuardSet *g, const VObj *vo, const STable *h, SpTIRValue t, MetaState *ms, STable **mh, SpTIRValue *mv) {
    SpTIRValue m, c;
    unsigned k;
    int known = 0;
    STable *mt = vo != NULL ? vo->metah : h != NULL ? h->meta : NULL;
    if (mt == NULL) return 0;
    *mh = mt;
    if (vo == NULL) {
        for (k = 0U; k < ms->no; k++) if (ms->o[k] == t && ms->oh[k] == mt) known = 1;
        if (!known) {
            if (!sp_tir_emit_tcheck(ir, t, TIR_TAB_META, &m) || !trace_guard_once(ir, g, 1, m, (uint64_t)(uintptr_t)mt)) return 0;
            if (ms->no < 16U) { ms->o[ms->no] = t; ms->oh[ms->no] = mt; ms->no++; }
        }
    }
    for (k = 0U; k < ms->n; k++) if (ms->h[k] == mt) { *mv = ms->v[k]; return 1; }
    if (!trace_pin(v_obj(T_TABLE, mt)) || !sp_tir_emit_const_ref(ir, (uint8_t)T_TABLE, (uint64_t)(uintptr_t)mt, &c)) return 0;
    if (ms->n < 8U) { ms->h[ms->n] = mt; ms->v[ms->n] = c; ms->n++; }
    *mv = c;
    return 1;
}
static int trace_lacks(SpTraceIR *ir, TentState *ts, const STable *h, SpTIRValue t, const SString *key) {
    SpTIRValue r;
    for (unsigned k = 0U; k < ts->nd; k++) {   /* it must not be the table that has just got this key */
        if (ts->dk[k] != key) continue;
        if (ts->dt[k] == t || !sp_tir_emit_neguard(ir, t, ts->dt[k])) return 0;
    }
    for (unsigned k = 0U; k < ts->nl; k++) if (ts->lt[k] == t && ts->lk[k] == key) return 1;
    if (ts->nl >= 16U || key->h.xt != 1U || table_find_sstr(h, key) >= 0) return 0;
    const struct TraceShape *const s = h->nent <= SP_TABLE_SMALL && h->idx == NULL ? trace_shape(h) : NULL;
    if (s != NULL) {   /* (a small table that has no shape, such as an emptied stack with its index: just this name) */
        int done = 0;
        for (unsigned k = 0U; k < ts->nl; k++) if (ts->lt[k] == t) done = 1;   /* the whole list was compared before */
        if (!done) {
            if (!sp_tir_emit_tcheck(ir, t, (uint64_t)(uintptr_t)s | TIR_TAB_SHAPE, &r)) return 0;
            for (unsigned j = 0U; j < s->n && ts->n < 48U; j++) {   /* its keys are where they are: no further check */
                int have = 0;
                for (unsigned k = 0U; k < ts->n; k++) if (ts->t[k] == t && ts->key[k] == s->key[j]) have = 1;
                if (have) continue;
                ts->t[ts->n] = t; ts->key[ts->n] = s->key[j]; ts->e[ts->n] = j; ts->base[ts->n] = r; ts->n++;
            }
        }
    } else if (!sp_tir_emit_tcheck(ir, t, (uint64_t)(uintptr_t)key | TIR_TAB_LACKS, &r)) return 0;
    ts->lt[ts->nl] = t; ts->lk[ts->nl] = key; ts->nl++;
    return 1;
}
#if SP_JIT_X86
/* the Lua function that t's metatable has for the operator `name`, which the recorded path went into (its prototype is `callee`): 1 and *hf, *fv;
 * 0: this operand has none; -1: it cannot be used */
static int trace_metamethod(SpTraceIR *ir, GuardSet *g, TentState *ts, FieldState *fs, MetaState *ms, const VObj *vo, const STable *h, SpTIRValue t, const SString *name,
                            const Proto *callee, const SFunc **hf, SpTIRValue *fv) {
    STable *mh;
    SpTIRValue mv, mb;
    uint32_t me;
    if (!trace_metatable(ir, g, vo, h, t, ms, &mh, &mv)) return 0;
    if (table_find_sstr(mh, name) < 0) return trace_lacks(ir, ts, mh, mv, name) ? 0 : -1;
    if (!trace_tent(ir, ts, mh, mv, name, &me, &mb) || mh->ents[me].val.type != T_FUNCTION ||
        !trace_field_access(ir, fs, 0, mb, me * (uint32_t)sizeof(TEntry) + (uint32_t)offsetof(TEntry, val), 0U, SP_TIR_T_REF, (uint8_t)T_FUNCTION, fv)) return -1;
    const SFunc *const f = AS_FUNC(mh->ents[me].val);
    if (f->proto != callee || !trace_guard_fn(ir, g, *fv, f, 1)) return -1;
    *hf = f;
    return 1;
}
#endif
#endif

/* ---- ffi views: a[i] / p[i] on Arr / Ptr and s.x on Struct become guarded raw loads and stores (x86-64; the AArch64 emitter does not take them yet) ---- */
#if SP_JIT_RAW
typedef struct { SpTIRValue obj[8]; int64_t off[8]; int sz[8]; unsigned n; SpTIRValue ea[8], ei[8], ev[8], ad[8]; int64_t etc[8]; SpTIRValue pa[16], pb[16]; unsigned np; } RawStores;   /* the iteration's raw stores: object value (0: an array / pointer element), offset, size */
static int trace_ffi_tc(int64_t tc, SpTIRType *t, int *size) {
    static const int sz[12] = {0, 1, 1, 2, 2, 4, 4, 8, 8, 4, 8, 8};
    if (tc < 1 || tc > 11) return 0;
    *t = (tc == 9 || tc == 10) ? SP_TIR_T_F64 : SP_TIR_T_I64;
    *size = sz[tc];
    return 1;
}
/* a raw read after a raw write of the same iteration: only a different field of the same struct object is known not to overlap */
static int trace_raw_conflict(const RawStores *rs, SpTIRValue obj, int64_t off, int size) {
    for (unsigned k = 0U; k < rs->n; k++) {
        if (rs->obj[k] == 0U || obj == 0U || rs->obj[k] != obj) return 1;
        if (off < rs->off[k] + rs->sz[k] && rs->off[k] < off + size) return 1;
    }
    return 0;
}
static int trace_ffi_slot(SpTraceIR *ir, SpTIRValue obj, uint32_t off, SpTIRValue *out);
/* an element read after element writes of other arrays / indexes: not known to be disjoint at record time, so each write's bytes are
 * guarded not to overlap the read's (a failing guard deoptimises). Refused when a write hits the very same element (it would be forwarded)
 * or when a struct field was written. */
/* one guard that the buffers of two ffi views do not overlap (once per pair and iteration): 1 = guarded (or already was), 0 = not a pair of
 * views this can handle, -1 = error */
static int trace_pair_guard(SpTraceIR *ir, RawStores *rs, const SInstance *const *ihint, SpTIRValue va, SpTIRValue vb, uint32_t exit_pc) {
    FfiViewInfo fi, fb;
    SpTIRValue bA, sA, nA, bB, sB, nB, lA, lB, eA, eB, c1, c2, i1, i2, o, z, ok;
    unsigned q;
    if (va == vb || ihint[va] == NULL || ihint[vb] == NULL) return 0;
    for (q = 0U; q < rs->np; q++)
        if ((rs->pa[q] == va && rs->pb[q] == vb) || (rs->pa[q] == vb && rs->pb[q] == va)) return 1;
    if (!ffi_view_info(ihint[va], &fi) || !ffi_view_info(ihint[vb], &fb) || rs->np >= 16U) return 0;
    if (!trace_ffi_slot(ir, va, fi.n_off, &nA) || !trace_ffi_slot(ir, va, fi.esize_off, &sA) || !sp_tir_emit_binary(ir, SP_TIR_IMUL, nA, sA, &lA) ||
        !trace_ffi_slot(ir, va, fi.base_off, &bA) || !sp_tir_emit_binary(ir, SP_TIR_IADD, bA, lA, &eA) ||
        !trace_ffi_slot(ir, vb, fb.base_off, &bB) ||
        !trace_ffi_slot(ir, vb, fb.n_off, &nB) || !trace_ffi_slot(ir, vb, fb.esize_off, &sB) || !sp_tir_emit_binary(ir, SP_TIR_IMUL, nB, sB, &lB) ||
        !sp_tir_emit_binary(ir, SP_TIR_IADD, bB, lB, &eB) ||
        !sp_tir_emit_binary(ir, SP_TIR_ICMP_LE, eA, bB, &c1) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_LE, eB, bA, &c2) ||
        !sp_tir_emit_unary(ir, SP_TIR_B2I, c1, &i1) || !sp_tir_emit_unary(ir, SP_TIR_B2I, c2, &i2) || !sp_tir_emit_binary(ir, SP_TIR_IOR, i1, i2, &o) ||
        !sp_tir_emit_const_i64(ir, 0, &z) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, o, z, &ok) || !sp_tir_emit_guard(ir, ok, exit_pc, SP_TIR_GUARD_DEOPT)) return -1;
    rs->pa[rs->np] = va;
    rs->pb[rs->np] = vb;
    rs->np++;
    return 1;
}
/* x == y + d for a constant d, looking through `+ const` / `- const`; 0 if the two are not known to differ by a constant */
static int trace_index_delta(const SpTraceIR *ir, SpTIRValue x, SpTIRValue y, int64_t *d) {
    int64_t dx = 0, dy = 0;
    for (int pass = 0; pass < 2; pass++) {
        SpTIRValue *v = pass == 0 ? &x : &y;
        int64_t *dd = pass == 0 ? &dx : &dy;
        for (size_t i = 0U; i < ir->count; i++) {
            const SpTIRInst *in = &ir->inst[i];
            const SpTIRInst *ca = NULL, *cb = NULL;
            if (in->dst != *v || (in->op != SP_TIR_IADD && in->op != SP_TIR_ISUB)) continue;
            for (size_t k = 0U; k < ir->count; k++) {
                if (ir->inst[k].op != SP_TIR_CONST_I64) continue;
                if (ir->inst[k].dst == in->a) ca = &ir->inst[k];
                if (ir->inst[k].dst == in->b) cb = &ir->inst[k];
            }
            if (cb != NULL) { *dd = in->op == SP_TIR_IADD ? (int64_t)cb->imm : -(int64_t)cb->imm; *v = in->a; }
            else if (ca != NULL && in->op == SP_TIR_IADD) { *dd = (int64_t)ca->imm; *v = in->b; }
            break;
        }
    }
    if (x != y) return 0;
    *d = dx - dy;
    return 1;
}
static int trace_raw_disjoint(SpTraceIR *ir, RawStores *rs, const SInstance *const *ihint, SpTIRValue a, SpTIRValue b, SpTIRValue raddr, int rsz, uint32_t exit_pc) {
    for (unsigned k = 0U; k < rs->n; k++) {
        SpTIRValue c, t, c1, c2, i1, i2, o, z, ok, sbase, sesz, soff, saddr;
        FfiViewInfo fi;
        if (rs->obj[k] != 0U || (rs->ea[k] == a && rs->ei[k] == b) || ihint[rs->ea[k]] == NULL || !ffi_view_info(ihint[rs->ea[k]], &fi)) return 0;
        {   /* the same view, an index that differs by a constant (a[i] written, a[i + 1] read): the elements cannot overlap, no guard */
            int64_t dl = 0;
            if (rs->ea[k] == a && rs->sz[k] == rsz && fi.esize == rsz && trace_index_delta(ir, b, rs->ei[k], &dl) && dl != 0) continue;
        }
        if (rs->ea[k] != a && ihint[a] != NULL) {   /* two views: one guard that their whole buffers do not overlap, per pair and iteration (instead of one per element) */
            const int pg = trace_pair_guard(ir, rs, ihint, rs->ea[k], a, exit_pc);
            if (pg < 0) return 0;
            if (pg > 0) continue;
        }
        /* the written element's address again (short-lived values instead of one held to the end of the iteration) */
        if (!trace_ffi_slot(ir, rs->ea[k], fi.base_off, &sbase) || !trace_ffi_slot(ir, rs->ea[k], fi.esize_off, &sesz) ||
            !sp_tir_emit_binary(ir, SP_TIR_IMUL, rs->ei[k], sesz, &soff) || !sp_tir_emit_binary(ir, SP_TIR_IADD, sbase, soff, &saddr)) return 0;
        if (!sp_tir_emit_const_i64(ir, rsz, &c) || !sp_tir_emit_binary(ir, SP_TIR_IADD, raddr, c, &t) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_LE, t, saddr, &c1) ||
            !sp_tir_emit_const_i64(ir, rs->sz[k], &c) || !sp_tir_emit_binary(ir, SP_TIR_IADD, saddr, c, &t) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_LE, t, raddr, &c2) ||
            !sp_tir_emit_unary(ir, SP_TIR_B2I, c1, &i1) || !sp_tir_emit_unary(ir, SP_TIR_B2I, c2, &i2) || !sp_tir_emit_binary(ir, SP_TIR_IOR, i1, i2, &o) ||
            !sp_tir_emit_const_i64(ir, 0, &z) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, o, z, &ok) || !sp_tir_emit_guard(ir, ok, exit_pc, SP_TIR_GUARD_DEOPT)) return 0;
    }
    return 1;
}
/* a read of what was just written (same Arr / Ptr value and index value, or same struct object and field; same type): the stored value, wrapped
 * to the type. Newer stores in between must be known not to overlap (other fields of the same struct); anything else fails the lookup. */
static int trace_raw_forward(SpTraceIR *ir, const RawStores *rs, SpTIRValue obj, int64_t off, int size, SpTIRValue a, SpTIRValue b, int64_t tc, int lax, SpTIRValue *out) {
    SpTIRValue v, k, t;
    unsigned sh = 0U;
    uint64_t mask = 0U;
    unsigned l = rs->n;
    while (l > 0U) {
        l--;
        if (obj != 0U && rs->obj[l] == obj && rs->off[l] == off && rs->etc[l] == tc) break;
        if (obj == 0U && rs->obj[l] == 0U && rs->ea[l] == a && rs->ei[l] == b && rs->etc[l] == tc) break;
        if (obj != 0U && rs->obj[l] == obj && !(off < rs->off[l] + rs->sz[l] && rs->off[l] < off + size)) continue;
        if (lax) continue;   /* the caller has guarded every store in between not to overlap */
        return 0;
    }
    if (rs->n == 0U || l >= rs->n || (rs->etc[l] != tc)) return 0;
    if (!((obj != 0U && rs->obj[l] == obj && rs->off[l] == off) || (obj == 0U && rs->obj[l] == 0U && rs->ea[l] == a && rs->ei[l] == b))) return 0;
    v = rs->ev[l];
    switch (tc) {
    case 7: case 8: case 10: case 11: *out = v; return 1;
    case 1: sh = 56U; break;
    case 3: sh = 48U; break;
    case 5: sh = 32U; break;
    case 2: mask = 0xffU; break;
    case 4: mask = 0xffffU; break;
    case 6: mask = 0xffffffffU; break;
    default: return 0;
    }
    if (sh != 0U)
        return sp_tir_emit_const_i64(ir, (int64_t)sh, &k) && sp_tir_emit_binary(ir, SP_TIR_ISHL, v, k, &t) && sp_tir_emit_binary(ir, SP_TIR_ISHR, t, k, out);
    return sp_tir_emit_const_i64(ir, (int64_t)mask, &k) && sp_tir_emit_binary(ir, SP_TIR_IAND, v, k, out);
}
/* a read of an element written earlier in the iteration with stores of other elements / views in between: every one of them is first shown not to
 * overlap (the same view and an index a constant apart: statically; another view: one guard on the two buffers), then the stored value is used */
static int trace_raw_forward_across(SpTraceIR *ir, RawStores *rs, const SInstance *const *ihint, SpTIRValue a, SpTIRValue b, int esz, int64_t tc, uint32_t exit_pc, SpTIRValue *out) {
    unsigned l = rs->n, m;
    FfiViewInfo fi;
    while (l > 0U) {
        l--;
        if (rs->obj[l] == 0U && rs->ea[l] == a && rs->ei[l] == b && rs->etc[l] == tc) break;
        if (l == 0U) return 0;
    }
    if (rs->n == 0U || rs->obj[l] != 0U || rs->ea[l] != a || rs->ei[l] != b || rs->etc[l] != tc) return 0;
    for (m = l + 1U; m < rs->n; m++) {
        int64_t dl = 0;
        if (rs->obj[m] != 0U) return 0;
        if (rs->ea[m] == a) {
            if (ihint[a] == NULL || !ffi_view_info(ihint[a], &fi) || rs->sz[m] != esz || fi.esize != esz || !trace_index_delta(ir, b, rs->ei[m], &dl) || dl == 0) return 0;
            continue;
        }
        if (trace_pair_guard(ir, rs, ihint, rs->ea[m], a, exit_pc) <= 0) return 0;
    }
    return trace_raw_forward(ir, rs, 0U, 0, esz, a, b, tc, 1, out);
}
/* instance slot read as an I64 (a view's base, length, element size or type code) */
static int trace_ffi_slot(SpTraceIR *ir, SpTIRValue obj, uint32_t off, SpTIRValue *out) {
    return sp_tir_emit_fload(ir, SP_TIR_T_I64, (uint8_t)T_INT, obj, off, out);
}
/* `slot == k` is a property of this trace: a guard that deoptimises */
static int trace_ffi_slot_is(SpTraceIR *ir, SpTIRValue obj, uint32_t off, int64_t k, uint32_t exit_pc) {
    SpTIRValue sv, kv, eq;
    return trace_ffi_slot(ir, obj, off, &sv) && sp_tir_emit_const_i64(ir, k, &kv) && sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, sv, kv, &eq) &&
           sp_tir_emit_guard(ir, eq, exit_pc, SP_TIR_GUARD_DEOPT);
}
/* Address of element idx of the Arr / Ptr h: the class, the element type and (Arr) the bounds are guarded. Returns 1 and sets *addr / *tc,
 * 0 for an error, -1 when this is not a view the trace can take. */
static int trace_ffi_elem(SpTraceIR *ir, GuardSet *gs, const SInstance *h, SpTIRValue obj, SpTIRValue idx, uint32_t exit_pc, SpTIRValue *addr, int64_t *tc, int *size, SpTIRType *vt) {
    FfiViewInfo fi;
    SpTIRValue base, esz, zero, cmp, off;
    if (!ffi_view_info(h, &fi) || fi.kind == 3 || !trace_ffi_tc(fi.tc, vt, size)) return -1;
    *tc = fi.tc;
    if (!trace_guard_once(ir, gs, 0, obj, (uint64_t)(uintptr_t)h->cls) || !trace_ffi_slot_is(ir, obj, fi.tc_off, fi.tc, exit_pc) ||
        !trace_ffi_slot(ir, obj, fi.base_off, &base) || !trace_ffi_slot(ir, obj, fi.esize_off, &esz) || !sp_tir_emit_const_i64(ir, 0, &zero)) return 0;
    if (fi.kind == 1) {
        SpTIRValue n;
        if (!trace_ffi_slot(ir, obj, fi.n_off, &n) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_GE, idx, zero, &cmp) || !sp_tir_emit_guard(ir, cmp, exit_pc, SP_TIR_GUARD_DEOPT) ||
            !sp_tir_emit_binary(ir, SP_TIR_ICMP_LT, idx, n, &cmp) || !sp_tir_emit_guard(ir, cmp, exit_pc, SP_TIR_GUARD_DEOPT)) return 0;
    } else if (!sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, base, zero, &cmp) || !sp_tir_emit_guard(ir, cmp, exit_pc, SP_TIR_GUARD_DEOPT)) return 0;
    if (!sp_tir_emit_binary(ir, SP_TIR_IMUL, idx, esz, &off) || !sp_tir_emit_binary(ir, SP_TIR_IADD, base, off, addr)) return 0;
    return 1;
}
/* Address of field `name` of the Struct h: the class and the layout (its table of numeric fields) are guarded. */
static int trace_ffi_field(SpTraceIR *ir, GuardSet *gs, const SInstance *h, SpTIRValue obj, const SString *name, SpTIRValue *addr, int64_t *tc, int64_t *foff, int *size, SpTIRType *vt) {
    FfiViewInfo fi;
    SpTIRValue base, fast, kv;
    if (!ffi_view_info(h, &fi) || fi.kind != 3 || !ffi_view_field(&fi, name, foff, tc) || !trace_ffi_tc(*tc, vt, size)) return -1;
    if (!trace_guard_once(ir, gs, 0, obj, (uint64_t)(uintptr_t)h->cls) || !sp_tir_emit_fload(ir, SP_TIR_T_REF, (uint8_t)T_TABLE, obj, fi.fast_off, &fast) ||
        !trace_guard_once(ir, gs, 1, fast, (uint64_t)(uintptr_t)fi.fast) || !trace_ffi_slot(ir, obj, fi.base_off, &base)) return 0;
    if (*foff == 0) { *addr = base; return 1; }
    return sp_tir_emit_const_i64(ir, *foff, &kv) && sp_tir_emit_binary(ir, SP_TIR_IADD, base, kv, addr);
}
#endif

/* Which way did the recorded run go at the branch at `pc` of function `wp` (target = where a jump goes, fall = the next instruction)?
 * 1 = jumped, 0 = fell through, -1 = cannot tell.  The loop's own function: the smallest recorded pc after the branch; a callee: the
 * first step of that function after the cursor that lands on one of the two (the cursor then moves there). */
static int walk_dir(const TraceStep *steps, unsigned count, unsigned *cur, const Proto *root, const Proto *wp,
                    uint32_t pc, uint32_t target, uint32_t fall) {
    if (wp == root) {
        uint32_t next = UINT32_MAX;
        for (unsigned k = 0U; k < count; k++)
            if (steps[k].proto == root && steps[k].pc > pc && steps[k].pc < next) next = steps[k].pc;
        if (next == target) return 1;
        return next == fall ? 0 : -1;
    }
    for (unsigned j = *cur; j < count; j++) {
        if (steps[j].proto != wp || steps[j].pc <= pc) continue;
        if (steps[j].pc == target) { *cur = j; return 1; }
        if (steps[j].pc == fall) { *cur = j; return 0; }
    }
    return -1;
}

/* the same when the recorded steps are matched one by one (paths that run through a loop inside the traced one): `cur` is the next step not yet walked */
static int walk_dir_seq(const TraceStep *steps, unsigned count, unsigned cur, const Proto *wp, uint32_t pc, uint32_t target, uint32_t fall) {
    if (cur >= count || steps[cur].proto != wp) return -1;
    const uint32_t n = steps[cur].pc;
    if (n == target) return 1;
    if (n == fall) return 0;
    return n <= pc ? -1 : n > target;
}
/* turns of inner loops in one path (SPRINT_TRACE_UNROLL=N, 0: no trace runs through an inner loop) */
static unsigned unroll_max(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("SPRINT_TRACE_UNROLL"); v = e != NULL ? atoi(e) : 40; if (v < 0) v = 0; }
    return (unsigned)v;
}
/* a comparison of an SSA value with a constant that must come out as `truth`; nothing is emitted when an earlier guard says so already */
static int trace_guard_cmp_k(SpTraceIR *ir, SpTIROp op, SpTIRValue x, int64_t k, int truth, uint32_t exit_id) {
    SpTIRValue kc, cond;
    for (size_t q = 0U; q + 1U < ir->count; q++) {
        const SpTIRInst *c = &ir->inst[q], *g = &ir->inst[q + 1U];
        int64_t kk = 0;
        if (c->op != op || c->a != x || g->op != SP_TIR_GUARD_TRUE || g->a != c->dst || (g->imm & SP_TIR_GUARD_PRED) || !trace_const_i64(ir, c->b, &kk) || kk != k) continue;
        if (((g->imm & SP_TIR_GUARD_INVERT) == 0U) == (truth != 0)) return 1;
    }
    return sp_tir_emit_const_i64(ir, k, &kc) && sp_tir_emit_binary(ir, op, x, kc, &cond) &&
           sp_tir_emit_guard(ir, cond, exit_id, SP_TIR_GUARD_DEOPT | (truth ? 0U : (unsigned)SP_TIR_GUARD_INVERT));
}

/* a callee with branches that is a leaf predicate (jit_pure.c) is called natively from a trace; straight-line callees are walked */
static _Thread_local uint16_t g_mod_w;   /* module variables the path just built stores to (bit k) */
static _Thread_local int g_callee_loops;  /* 0: a loop in an inlined callee refuses the path (a leaf call of the whole function comes first) and sets this to 2; 1: such loops are unrolled */
static _Thread_local int g_tops;        /* 1: the values in the recorded steps are alive and may be looked at */
static _Thread_local uint32_t g_pred_at;       /* the branch of the conditional block being built (0: none); when the build fails inside one, the next try walks that branch as an ordinary one */
static _Thread_local uint32_t g_pred_fail;
static _Thread_local uint32_t g_pred_no[8];    /* branches whose block could not be built without a branch */
static _Thread_local unsigned g_npred_no;
static int pred_refused(uint32_t pc) {
    for (unsigned k = 0U; k < g_npred_no; k++) if (g_pred_no[k] == pc) return 1;
    return 0;
}
static _Thread_local int g_nopred;      /* 1: `if cond: <stores>` blocks are walked as ordinary branches (the predicated form could not be built) */
static _Thread_local int g_head_mode;   /* 1: the loop's head is marked explicitly (see trace_build_ir_path), so that the body may start with any work */
static _Thread_local int g_head_wanted; /* a build failed only because the body does not start with the loop's test */
static _Thread_local int g_leaf_mode;   /* 0: branchy callees are walked (guards on the recorded path); 1: they are called as native leaf predicates */
/* what the build under way asked for: a build that failed without asking for a mode fails in the same way with it */
enum { TRACE_ASKED_SINK = 1, TRACE_ASKED_LEAF = 2, TRACE_ASKED_PRED = 4 };
static _Thread_local unsigned g_asked;
static int sink_leaf_ok(Proto *cp, unsigned nargs) {
    if (!g_leaf_mode) { g_asked |= TRACE_ASKED_LEAF; return 0; }
    const uint8_t *code = cp->ocode ? cp->ocode : cp->code;
    int branchy = 0;
    if (nargs < 1U || nargs > 2U || (unsigned)cp->nparams != nargs) return 0;
    for (uint32_t pc = 0U; pc < cp->code_len;) {
        int op = code[pc], len = op_len(op);
        if (len <= 0) return 0;
        if (op == OP_JUMP || op == OP_JUMP_IF_FALSE || op == OP_JUMP_IF_TRUE || op == OP_JUMP_IF_FALSE_OR_POP || op == OP_JUMP_IF_TRUE_OR_POP) branchy = 1;
        pc += (uint32_t)len;
    }
    if (!branchy) return 0;
    if (!cp->leaf_tried) { cp->leaf_tried = 1U; cp->leaf = jit_leaf_compile(NULL, cp); }
    return cp->leaf != NULL;
}

/* a call that leaves out arguments whose defaults are numbers, booleans or nil: the interpreter stored them and entered cp past its default prologue.
 * In Lua every argument may be left out. */
static int trace_defaults_ok(const Proto *cp, int given, uint32_t entry_pc) {
    if (g_tvm->lua && cp->ndefaults == 0 && !cp->has_rest && entry_pc == 0U && given < cp->nparams) return 1;
    if (cp->defk_state != 1 || entry_pc == 0U || given < cp->nrequired || given >= cp->nparams) return 0;
    for (int i = given; i < cp->nparams; i++) {
        const uint8_t t = cp->defk[i - cp->nrequired].type;
        if (t != T_INT && t != T_FLOAT && t != T_BOOL && t != T_NIL) return 0;
    }
    return 1;
}
static int trace_fill_defaults(SpTraceIR *ir, const Proto *cp, unsigned given, SpTIRValue *locals, SpTIRValue *nv, uint8_t *nk, unsigned *nn) {
    for (int i = (int)given; i < cp->nparams; i++) {
        const SpValue v = i >= cp->nrequired && cp->defk != NULL ? cp->defk[i - cp->nrequired] : v_nil();   /* Lua: a missing argument is nil */
        if (v.type == T_NIL) {
            if (*nn >= 32U || !sp_tir_emit_const_i64(ir, 0, &locals[i])) return 0;
            nv[*nn] = locals[i]; nk[(*nn)++] = 2U;
            continue;
        }
        if (!(v.type == T_INT ? sp_tir_emit_const_i64(ir, v.as.i, &locals[i]) : v.type == T_FLOAT ? sp_tir_emit_const_f64(ir, v.as.f, &locals[i]) :
              v.type == T_BOOL && sp_tir_emit_const_bool(ir, v.as.b != 0, &locals[i]))) return 0;
    }
    return 1;
}

/* f(a, ...rest) called with n arguments: the rest is an array nobody builds, its elements are values of the trace */
static int trace_rest_list(SpTraceIR *ir, const Proto *cp, const SpTIRValue *args, unsigned n, SpTIRValue *locals, VObj *vobj, unsigned *nvobj) {
    const unsigned np = (unsigned)cp->nparams, nf = n > np ? n - np : 0U;
    SpTIRValue inst;
    if (nf > 8U || *nvobj >= VOBJ_MAX) return 0;
    for (unsigned k = 0U; k < nf; k++) if (trace_vobj_find(vobj, *nvobj, args[np + k]) != NULL) return 0;
    if (!sp_tir_emit_newinst(ir, (1ULL << 63) | nf, &inst) || !sp_tir_mark_virtual(ir, inst, 0U)) return 0;
    memset(&vobj[*nvobj], 0, sizeof vobj[*nvobj]);
    vobj[*nvobj].id = inst; vobj[*nvobj].arr = 1; vobj[*nvobj].nf = nf;
    for (unsigned k = 0U; k < nf; k++) vobj[*nvobj].fv[k] = args[np + k];
    (*nvobj)++;
    locals[np] = inst;
    return 1;
}

/* ---- liveness of the frame's locals at a loop header ----------------------------------------------------------------------------
 * A local that every path from the header writes before reading (the `let` variables of the loop body, the loop variable) has no value worth
 * keeping at the start of an iteration: the trace needs no entry guard, no PHI and no store at an exit for it. This is the backward dataflow
 * over the whole function (locals can be read after the loop too). Anything not understood (try / defer, unknown opcodes) makes every local
 * live. Returns 1 when dead[] (nlocals bytes: 1 = dead at the header) is valid. */
static struct { const uint32_t *idx_of; const uint64_t *live; unsigned words; } g_live;   /* the whole answer of the last trace_dead_slots, for trace_live_at */
static void trace_live_drop(void) {
    g_live.idx_of = NULL; g_live.live = NULL;
}
/* may local s be read from pc on? */
static int trace_live_at(uint32_t pc, unsigned s) {
    if (g_live.live == NULL || g_live.idx_of[pc] == 0U) return 1;
    return (int)(g_live.live[(size_t)(g_live.idx_of[pc] - 1U) * g_live.words + s / 64U] >> (s % 64U) & 1U);
}
static int trace_live_build(const Proto *p) {
    const uint8_t *code = p->ocode ? p->ocode : p->code;
    const unsigned nl = (unsigned)p->nlocals, W = (nl + 63U) / 64U;
    uint32_t n = 0U;
    uint32_t *at = NULL, *idx_of = NULL;
    uint64_t *use = NULL, *def = NULL, *live = NULL;
    uint32_t tr[16][2];   /* try blocks: the instructions [begin, handler) */
    unsigned ntr = 0U;
    int ok = 0;
    if (nl == 0U || nl > 512U || g_tvm == NULL || g_tvm->prog == NULL || p->jit == NULL || p->jit->live_bad) return 0;
    if (p->jit->live_bits != NULL) return 1;
    p->jit->live_bad = 1U;
    idx_of = (uint32_t *)calloc((size_t)p->code_len + 1U, sizeof *idx_of);
    at = (uint32_t *)malloc(((size_t)p->code_len + 1U) * sizeof *at);
    if (!idx_of || !at) goto done;
    for (uint32_t pc = 0U; pc < p->code_len;) {
        const int len = op_len(code[pc]);
        if (len <= 0 || pc + (uint32_t)len > p->code_len) goto done;
        at[n] = pc;
        idx_of[pc] = n + 1U;
        n++;
        pc += (uint32_t)len;
    }
    use = (uint64_t *)calloc((size_t)n * W, sizeof *use);
    def = (uint64_t *)calloc((size_t)n * W, sizeof *def);
    live = (uint64_t *)calloc(((size_t)n + 1U) * W, sizeof *live);
    if (!use || !def || !live) goto done;
#define BIT(arr, k, s) ((arr)[(size_t)(k) * W + (s) / 64U] |= UINT64_C(1) << ((s) % 64U))
    for (uint32_t k = 0U; k < n; k++) {
        const uint32_t pc = at[k];
        const int op = code[pc];
        const int oplen = op_len(op);
        const unsigned s = oplen >= 3 ? (unsigned)rd16(code + pc + 1U) : 0U;
        switch (op) {
        case OP_LOAD_LOCAL: case OP_LOAD_CELL: case OP_STORE_CELL:
            if (s >= nl) goto done;
            BIT(use, k, s);
            break;
        case OP_STORE_LOCAL:
            if (s >= nl) goto done;
            BIT(def, k, s);
            break;
        case OP_MAKE_CELL:
            if (s >= nl) goto done;
            BIT(use, k, s); BIT(def, k, s);
            break;
        case OP_RANGE_PREP: case OP_FOR_PREP:
            if (s + 2U >= nl) goto done;
            for (unsigned q = 0U; q < 3U; q++) BIT(def, k, s + q);
            break;
        case OP_RANGE_NEXT: case OP_FOR_NEXT:
            if (s + 2U >= nl) goto done;
            for (unsigned q = 0U; q < 3U; q++) BIT(use, k, s + q);
            break;
        case OP_TRY_BEGIN: case OP_FINALLY_BEGIN: {
            const int64_t h = (int64_t)pc + 5 + rd32s(code + pc + 1U);
            if (h <= (int64_t)pc || h >= (int64_t)p->code_len || idx_of[h] == 0U || ntr >= sizeof tr / sizeof tr[0]) goto done;
            tr[ntr][0] = k; tr[ntr][1] = idx_of[h] - 1U;
            ntr++;
            break;
        }
        case OP_CLOSURE: {
            const uint32_t pi = (uint32_t)rd32s(code + pc + 1U);
            if (pi >= (uint32_t)g_tvm->prog->nprotos) goto done;
            const Proto *cp = g_tvm->prog->protos[pi];
            for (int u = 0; u < cp->nupvals; u++)
                if (cp->upvals[u].from_local) {
                    if (cp->upvals[u].index >= nl) goto done;
                    BIT(use, k, cp->upvals[u].index);
                }
            break;
        }
        case OP_RETHROW_WITH: case OP_RUN_DEFERS:
            if (s >= nl) goto done;
            BIT(use, k, s);
            break;
        case OP_DEFER_SCOPE:
            if (s >= nl) goto done;
            BIT(def, k, s);
            break;
        default:
            break;
        }
    }
#undef BIT
    for (int changed = 1; changed;) {
        changed = 0;
        for (uint32_t k = n; k > 0U; k--) {
            const uint32_t ki = k - 1U, pc = at[ki];
            const int op = code[pc], len = op_len(op);
            uint32_t succ[2];
            unsigned ns = 0U;
            if (op == OP_RETURN || op == OP_RETURN_NIL || op == OP_THROW || op == OP_RETHROW_WITH || op == OP_PANIC || op == OP_ASSERT_FAIL || op == OP_MATCH_FAIL) {
                ns = 0U;
            } else if (op == OP_JUMP) {
                succ[ns++] = (uint32_t)((int64_t)pc + 5 + rd32s(code + pc + 1U));
            } else if (op == OP_JUMP_IF_FALSE || op == OP_JUMP_IF_TRUE || op == OP_JUMP_IF_FALSE_OR_POP || op == OP_JUMP_IF_TRUE_OR_POP) {
                succ[ns++] = pc + 5U;
                succ[ns++] = (uint32_t)((int64_t)pc + 5 + rd32s(code + pc + 1U));
            } else if (op == OP_RANGE_NEXT) {
                succ[ns++] = pc + 7U;
                succ[ns++] = (uint32_t)((int64_t)pc + 7 + rd32s(code + pc + 3U));
            } else if (op == OP_FOR_NEXT) {
                succ[ns++] = pc + 8U;
                succ[ns++] = (uint32_t)((int64_t)pc + 8 + rd32s(code + pc + 4U));
            } else {
                succ[ns++] = pc + (uint32_t)len;
            }
            for (unsigned w = 0U; w < W; w++) {
                uint64_t out = 0U, in;
                for (unsigned q = 0U; q < ns; q++) {
                    if (succ[q] > p->code_len) goto done;
                    if (succ[q] == p->code_len) continue;
                    if (idx_of[succ[q]] == 0U) goto done;
                    out |= live[(size_t)(idx_of[succ[q]] - 1U) * W + w];
                }
                in = use[(size_t)ki * W + w] | (out & ~def[(size_t)ki * W + w]);
                for (unsigned q = 0U; q < ntr; q++)   /* an error may take any instruction of a try block to the handler */
                    if (ki >= tr[q][0] && ki < tr[q][1]) in |= live[(size_t)tr[q][1] * W + w];
                if (in != live[(size_t)ki * W + w]) { live[(size_t)ki * W + w] = in; changed = 1; }
            }
        }
    }
    ok = 1;
    p->jit->live_bad = 0U;
    p->jit->live_idx = idx_of; p->jit->live_bits = live;
    idx_of = NULL; live = NULL;
done:
    free(idx_of); free(at); free(use); free(def); free(live);
    return ok;
}
static int trace_dead_slots(const Proto *p, uint32_t header, uint8_t *dead) {
    trace_live_drop();
    if (!trace_live_build(p) || header >= p->code_len || p->jit->live_idx[header] == 0U) return 0;
    g_live.idx_of = p->jit->live_idx; g_live.live = p->jit->live_bits; g_live.words = ((unsigned)p->nlocals + 63U) / 64U;
    for (unsigned s = 0U; s < (unsigned)p->nlocals; s++) dead[s] = (uint8_t)!trace_live_at(header, s);
    return 1;
}
/* one compilation builds its path several times over: the answer is the same (jit_trace_compile forgets it) */
static struct { const Proto *p; uint32_t header; int ok; uint8_t dead[512]; } g_dead;
static int trace_dead_slots_once(const Proto *p, uint32_t header, uint8_t *dead) {
    const size_t nl = (size_t)p->nlocals;
    if (nl > sizeof g_dead.dead) return 0;
    if (g_dead.p != p || g_dead.header != header) {
        memset(g_dead.dead, 0, nl);
        trace_live_drop();
        g_dead.ok = trace_dead_slots(p, header, g_dead.dead);
        g_dead.p = p; g_dead.header = header;
    }
    memcpy(dead, g_dead.dead, nl);
    return g_dead.ok;
}

static int trace_const_i64(const SpTraceIR *ir, SpTIRValue v, int64_t *out) {
    return ta_const_i64(ir, v, out);
}

/* SpTIRInst.d of a table with other entries before those under integers */
static int32_t trace_near(const STable *t) {
    if (t == NULL || t->nent == 0 || (t->idx == NULL && t->ents[0].key.type == T_INT)) return 0;
    for (int64_t j = 0; j < t->nent && j < 16; j++)
        if (t->ents[j].key.type == T_INT) {
            const int64_t k = t->ents[j].key.as.i, m = t->nent - 1;
            if (k < -1000 || k > 1000) return 0;
            return m > j && t->ents[m].key.type == T_INT && t->ents[m].key.as.i - k != m - j ? 0 : (int32_t)(j - k) * 2 + 1;
        }
    return 0;
}
enum { TRACE_LONG_BODY = 200 };   /* bytes of bytecode */
enum { PATH_OPS_MAX = 1024 };   /* (g_before has one more) */   /* bytecode instructions of one recorded iteration, callees included */
#if SP_JIT_X86
/* ---- tables that are runs (consecutive integer keys: table_run) and are the same for the whole loop -------------------------------------
 * The check that such a table is one moves to the loop's entry, together with the address its entries are counted from (TIR_TAB_RUN); an index that
 * stays between the loop counter's first and last value is checked there too (CGUARD 10, 11). What could make a run another kind of table, or move its
 * entries, is only the long way of a table write (the helper): behind it the entry's checks are made again (SpTraceIR.recheck). */
typedef struct { uint8_t type; uint64_t w; const STable *ents; } RunVal;   /* a value of the trace as it is now; ents: w is the address of that table's entries */
static int trace_now(const SpTraceIR *ir, const uint32_t *def, const SpValue *slotv, uint32_t nslots, SpTIRValue v, unsigned depth, RunVal *out) {
    const SpTIRInst *in;
    RunVal a, b;
    if (v == 0U || v > ir->nvalues || def[v] == UINT32_MAX || depth > 8U) return 0;
    in = &ir->inst[def[v]];
    memset(out, 0, sizeof *out);
    if (in->op == SP_TIR_PHI) { if (def[in->a] == UINT32_MAX) return 0; in = &ir->inst[def[in->a]]; }
    if (in->op == SP_TIR_PARAM) {
        if (in->a != 0U || in->imm >= nslots) return 0;
        out->type = (uint8_t)slotv[in->imm].type; out->w = (uint64_t)slotv[in->imm].as.i;
        return 1;
    }
    if (in->op == SP_TIR_CONST_I64) { out->type = (uint8_t)T_INT; out->w = in->imm; return 1; }
    if (in->op == SP_TIR_CONST_REF) { out->type = (uint8_t)in->aux; out->w = in->imm; return 1; }
    if (!trace_now(ir, def, slotv, nslots, in->a, depth + 1U, &a)) return 0;
    if (in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_IMUL) {
        if (!trace_now(ir, def, slotv, nslots, in->b, depth + 1U, &b) || a.type != T_INT || b.type != T_INT) return 0;
        out->type = (uint8_t)T_INT;
        out->w = in->op == SP_TIR_IADD ? a.w + b.w : in->op == SP_TIR_ISUB ? a.w - b.w : a.w * b.w;
        return 1;
    }
    if (in->op == SP_TIR_UCELL && in->imm == 0U && a.type == T_FUNCTION && a.w != 0U) {
        const SFunc *f = (const SFunc *)(uintptr_t)a.w;
        if (f->proto == NULL || in->aux >= (uint32_t)f->nup) return 0;
        out->type = (uint8_t)T_CELL; out->w = (uint64_t)(uintptr_t)f->up[in->aux];
        return 1;
    }
    if (in->op == SP_TIR_UCELL && in->imm == TIR_TAB_LIST && a.type == T_TABLE && a.w != 0U) {
        const STable *const l = ((const STable *)(uintptr_t)a.w)->list;
        if (l == NULL) return 0;
        out->type = (uint8_t)T_TABLE; out->w = (uint64_t)(uintptr_t)l;
        return 1;
    }
    if (in->op == SP_TIR_UCELL && in->imm > 7U && (in->imm & 7U) == 0U && a.type == T_TABLE && a.w != 0U) {
        out->ents = (const STable *)(uintptr_t)a.w; out->w = (uint64_t)(uintptr_t)out->ents->ents;
        return 1;
    }
    if (in->op == SP_TIR_FLOAD && !(in->imm & TIR_RAW)) {
        SpValue x;
        if (a.ents != NULL) {
            if (in->aux % sizeof(TEntry) != offsetof(TEntry, val) || (int64_t)(in->aux / sizeof(TEntry)) >= a.ents->nent) return 0;
            x = a.ents->ents[in->aux / sizeof(TEntry)].val;
        } else if (a.type == T_CELL && in->aux == (uint32_t)offsetof(SCell, v) && a.w != 0U) x = ((const SCell *)(uintptr_t)a.w)->v;
        else return 0;
        out->type = (uint8_t)x.type; out->w = (uint64_t)x.as.i;
        return 1;
    }
    if (in->op == SP_TIR_ALOAD && (in->aux & (8U | 16U | 64U | TIR_AL_BASE)) == 8U && a.type == T_TABLE && a.w != 0U && trace_now(ir, def, slotv, nslots, in->b, depth + 1U, &b) && b.type == T_INT) {
        const STable *t = (const STable *)(uintptr_t)a.w;
        const int64_t ix = table_find_int(t, (int64_t)b.w);
        if (ix < 0) return 0;
        out->type = (uint8_t)t->ents[ix].val.type; out->w = (uint64_t)t->ents[ix].val.as.i;
        return 1;
    }
    return 0;
}
/* does the run t hold the key v, as things are now? */
static int trace_run_has(const SpTraceIR *ir, const SpValue *slotv, uint32_t nslots, const STable *t, SpTIRValue v) {
    uint32_t *def = (uint32_t *)malloc(((size_t)ir->nvalues + 1U) * sizeof *def);
    RunVal x;
    int yes = 0;
    if (def == NULL) return 0;
    for (uint32_t i = 0U; i <= ir->nvalues; i++) def[i] = UINT32_MAX;
    for (size_t i = 0U; i < ir->count; i++) if (ir->inst[i].dst != 0U) def[ir->inst[i].dst] = (uint32_t)i;
    if (trace_now(ir, def, slotv, nslots, v, 0U, &x) && x.type == T_INT) yes = (int64_t)x.w >= t->ents[0].key.as.i && (int64_t)x.w - t->ents[0].key.as.i < t->nent;
    free(def);
    return yes;
}
typedef struct { SpTIRValue t, base; int64_t first; uint32_t guard; const STable *now; } RunTab;
/* v = *root + *c with constants taken off */
static SpTIRValue trace_off_const(const SpTraceIR *ir, const uint32_t *def, SpTIRValue v, int64_t *c) {
    *c = 0;
    for (unsigned hop = 0U; hop < 4U; hop++) {
        const SpTIRInst *d = v != 0U && v <= ir->nvalues && def[v] != UINT32_MAX ? &ir->inst[def[v]] : NULL, *k;
        if (d == NULL || (d->op != SP_TIR_IADD && d->op != SP_TIR_ISUB) || def[d->b] == UINT32_MAX) break;
        k = &ir->inst[def[d->b]];
        if (k->op != SP_TIR_CONST_I64 || (int64_t)k->imm < -4096 || (int64_t)k->imm > 4096) break;
        *c += d->op == SP_TIR_IADD ? (int64_t)k->imm : -(int64_t)k->imm;
        v = d->a;
    }
    return v;
}
static int trace_range_guard(SpTIRInst *g, unsigned *ng, unsigned kind, SpTIRValue t, SpTIRValue v, int64_t imm) {   /* of several on the same values the hardest */
    for (unsigned k = 0U; k < *ng; k++)
        if (g[k].aux == kind && g[k].a == t && g[k].b == v) {
            if (kind == 11U || (kind == 10U && v == 0U) ? imm > (int64_t)g[k].imm : kind == 10U ? imm < (int64_t)g[k].imm : 0) g[k].imm = (uint64_t)imm;
            if (kind != 9U || imm == (int64_t)g[k].imm) return 1;
        }
    if (*ng >= 24U) return 0;
    memset(&g[*ng], 0, sizeof g[0]);
    g[*ng].op = SP_TIR_CGUARD; g[*ng].type = kind == 11U ? SP_TIR_T_I64 : SP_TIR_T_REF; g[*ng].a = t; g[*ng].b = v; g[*ng].aux = kind; g[*ng].imm = (uint64_t)imm;
    (*ng)++;
    return 1;
}
#define RUN_SMALL(x) ((x) >= -1000000 && (x) <= 1000000)
/* returns how many accesses were made cheaper, -1 on error; *ranges: some index check moved to the entry */
static int trace_table_runs(SpTraceIR *ir, const SpValue *slotv, uint32_t nslots, int norange, int *ranges) {
    const size_t n = ir->count;
    size_t fc = n, last_phi = 0U, out = 0U;
    uint32_t *def = NULL;
    uint8_t *drop = NULL;
    SpTIRInst *copy = NULL, eg[24], lg;
    RunTab rt[4];
    unsigned nrt = 0U, neg = 0U;
    int did = 0, rc = -1, store = 0, up = 0, down = 0, strict = 0;
    SpTIRValue cur = 0U, stop = 0U;
    struct { SpTIRValue base, key, dst; } ad_[8];
    unsigned nad = 0U;
    size_t adi;
    for (size_t i = 0U; i < n; i++) {
        const SpTIROp o = ir->inst[i].op;
        if (o == SP_TIR_PHI) last_phi = i;
        if (fc == n && o >= SP_TIR_ICMP_EQ && o <= SP_TIR_FCMP_GE && !ta_is_entry_cmp(ir, i)) fc = i;
        if (o == SP_TIR_LEAFCALL || o == SP_TIR_FFCALL) return 0;
        if (o == SP_TIR_ASTORE && (ir->inst[i].imm & 3U) == 3U) store = 1;
    }
    if (fc + 1U >= n || last_phi == 0U) return 0;
    def = (uint32_t *)malloc(((size_t)ir->nvalues + 24U) * sizeof *def);
    drop = (uint8_t *)calloc(n, 1U);
    if (!def || !drop) goto done;
    for (size_t i = 0U; i < (size_t)ir->nvalues + 24U; i++) def[i] = UINT32_MAX;
    for (size_t i = 0U; i < n; i++) if (ir->inst[i].dst != 0U) def[ir->inst[i].dst] = (uint32_t)i;
#define RUN_INV(v) (def[(v)] < fc && (ir->inst[def[(v)]].op == SP_TIR_PHI ? ir->inst[def[(v)]].b == (v) && ir->inst[def[(v)]].aux == 0U : \
                    def[(v)] > last_phi && ir->inst[def[(v)]].op != SP_TIR_ALEN && ir->inst[def[(v)]].op != SP_TIR_PARAM))
    for (size_t i = last_phi + 1U; i < n; i++) {   /* the tables */
        const SpTIRInst *in = &ir->inst[i];
        unsigned k = 0U;
        RunVal v;
        if (in->op != SP_TIR_CGUARD || in->aux != 7U || !RUN_INV(in->a)) continue;
        while (k < nrt && rt[k].t != in->a) k++;
        if (k < nrt) { if (rt[k].first == (int64_t)in->imm) drop[i] = 1U; continue; }
        if (nrt >= 4U || (int64_t)in->imm < 0 || (int64_t)in->imm > 100) continue;
        rt[nrt] = (RunTab){in->a, 0U, (int64_t)in->imm, (uint32_t)i, NULL};
        if (trace_now(ir, def, slotv, nslots, in->a, 0U, &v) && v.type == T_TABLE && v.w != 0U) {
            const STable *t = (const STable *)(uintptr_t)v.w;
            if (t->run == (uint32_t)rt[nrt].first + 1U && t->nent > 0) rt[nrt].now = t;
        }
        drop[i] = 1U;
        nrt++;
    }
    if (nrt == 0U) { rc = 0; goto done; }
    {   /* the loop's counter: from its value at the entry up to (down to) `stop` */
        const SpTIRInst *t = &ir->inst[fc];
        const SpTIRInst *ph = def[t->a] != UINT32_MAX ? &ir->inst[def[t->a]] : NULL, *ad = ph != NULL && ph->op == SP_TIR_PHI && ph->type == SP_TIR_T_I64 && def[ph->b] != UINT32_MAX ? &ir->inst[def[ph->b]] : NULL;
        if (!norange && t->op >= SP_TIR_ICMP_LT && t->op <= SP_TIR_ICMP_GE && ir->inst[fc + 1U].op == SP_TIR_GUARD_TRUE && ir->inst[fc + 1U].a == t->dst && !(ir->inst[fc + 1U].imm & (SP_TIR_GUARD_INVERT | SP_TIR_GUARD_PRED)) &&
            ad != NULL && (ad->op == SP_TIR_IADD || ad->op == SP_TIR_ISUB) && ad->a == t->a && def[ad->b] != UINT32_MAX && RUN_INV(t->b)) {
            const SpTIRInst *st = &ir->inst[def[ad->b]];
            int sign = 0;
            if (st->op == SP_TIR_CONST_I64) sign = (int64_t)st->imm > 0 ? 1 : (int64_t)st->imm < 0 ? -1 : 0;
            else if (st->op == SP_TIR_PHI && st->b == st->dst)
                for (size_t k = last_phi + 1U; k < fc; k++)   /* the step's sign, checked at the entry */
                    if (ir->inst[k].a == st->dst && ir->inst[k].op >= SP_TIR_ICMP_EQ && ir->inst[k].op <= SP_TIR_ICMP_GE && ta_is_entry_cmp(ir, k) && !(ir->inst[k + 1U].imm & SP_TIR_GUARD_INVERT) &&
                        def[ir->inst[k].b] != UINT32_MAX && ir->inst[def[ir->inst[k].b]].op == SP_TIR_CONST_I64) {
                        const int64_t c = (int64_t)ir->inst[def[ir->inst[k].b]].imm;
                        const SpTIROp o = ir->inst[k].op;
                        if ((o == SP_TIR_ICMP_GT && c >= 0) || ((o == SP_TIR_ICMP_EQ || o == SP_TIR_ICMP_GE) && c > 0)) sign = 1;
                        if ((o == SP_TIR_ICMP_LT && c <= 0) || ((o == SP_TIR_ICMP_EQ || o == SP_TIR_ICMP_LE) && c < 0)) sign = -1;
                    }
            if (ad->op == SP_TIR_ISUB) sign = -sign;
            cur = t->a; stop = t->b;
            strict = t->op == SP_TIR_ICMP_LT || t->op == SP_TIR_ICMP_GT;
            up = sign > 0 && (t->op == SP_TIR_ICMP_LT || t->op == SP_TIR_ICMP_LE);
            down = sign < 0 && (t->op == SP_TIR_ICMP_GT || t->op == SP_TIR_ICMP_GE);
        }
    }
    copy = (SpTIRInst *)malloc((n * 2U + 48U) * sizeof *copy);
    if (!copy) goto done;
    for (unsigned k = 0U; k < nrt; k++) {   /* the address the entries are counted from */
        if (!sp_tir_emit_tcheck(ir, rt[k].t, TIR_TAB_RUN, &rt[k].base)) goto done;
        ir->inst[ir->count - 1U].aux = (uint32_t)rt[k].first;
    }
    adi = ir->count;
    for (size_t i = fc; i < n && !norange; i++) {   /* the address of an entry whose key stays the same (used when that is inside) */
        const SpTIRInst *in = &ir->inst[i];
        unsigned k = 0U, q = 0U;
        int64_t c;
        if (!(in->op == SP_TIR_ALOAD && (in->aux & 8U) && (in->aux & 128U)) && !(in->op == SP_TIR_ASTORE && (in->imm & 0x1003U) == 3U)) continue;
        while (k < nrt && rt[k].t != in->a) k++;
        const SpTIRValue x = trace_off_const(ir, def, in->b, &c);
        if (k == nrt || nad >= 8U || x == cur || def[x] == UINT32_MAX || ir->inst[def[x]].op == SP_TIR_CONST_I64 || !RUN_INV(x)) continue;
        while (q < nad && !(ad_[q].base == rt[k].base && ad_[q].key == x)) q++;
        if (q < nad) continue;
        ad_[nad].base = rt[k].base; ad_[nad].key = x;
        if (!sp_tir_emit_tcheck(ir, rt[k].base, TIR_TAB_ADDR, &ad_[nad].dst)) goto done;
        ir->inst[ir->count - 1U].b = x;
        nad++;
    }
    for (size_t i = 0U; i < fc; i++) if (!drop[i]) copy[out++] = ir->inst[i];
    for (unsigned k = 0U; k < nrt; k++) copy[out++] = ir->inst[n + k];
    {
        const size_t gat = out;   /* the entry's index checks go here */
        SpTIRInst *body = copy + gat + 32U;
        unsigned adu = 0U;
        int wrote = 0;   /* an earlier write of the iteration may have gone to the helper: the entries can have moved */
        size_t nb = 0U;
        for (size_t i = fc; i < n; i++) {
            SpTIRInst in = ir->inst[i];
            const int ld = in.op == SP_TIR_ALOAD && (in.aux & 8U) && (in.aux & 128U) && !(in.aux & TIR_AL_BASE), st = in.op == SP_TIR_ASTORE && (in.imm & 0x1003U) == 3U;
            unsigned k = 0U;
            int64_t c, first, lo = 0, hi = 0;
            SpTIRValue x;
            int settled = 0;
            const uint8_t vt = st && in.type == SP_TIR_T_REF ? trace_ir_runtime_type(ir, in.aux) : (uint8_t)T_INT;
            if (drop[i]) continue;
            while ((ld || st) && k < nrt && rt[k].t != in.a) k++;
            if ((!ld && !st) || k == nrt || (ld && (int64_t)((in.aux & 0x7fffffffU) >> 8) != rt[k].first)) { wrote |= st; body[nb++] = in; continue; }
            const int plain = vt == (uint8_t)T_INT || (vt >= (uint8_t)T_STRING && vt <= (uint8_t)T_CELL && ir->inst[def[rt[k].t]].op == SP_TIR_PHI);   /* (nil is no value to keep) */
            const int fixed = !norange && !(st && (wrote || !plain));
            first = rt[k].first;
            x = trace_off_const(ir, def, in.b, &c);
            if (def[x] != UINT32_MAX && ir->inst[def[x]].op == SP_TIR_CONST_I64) {
                const int64_t key = (int64_t)ir->inst[def[x]].imm + c;
                if (key >= first && key <= 1000 && fixed && (rt[k].now == NULL ? ld : key - first < rt[k].now->nent) && trace_range_guard(eg, &neg, 10U, rt[k].t, 0U, key - first + 1)) settled = 1;
            } else if (fixed && rt[k].now != NULL && (x == cur ? up || down : RUN_INV(x))) {
                RunVal cv, sv;
                if (trace_now(ir, def, slotv, nslots, x, 0U, &cv) && cv.type == T_INT && RUN_SMALL((int64_t)cv.w)) {
                    if (x != cur) {
                        lo = (int64_t)cv.w + c;
                        if (lo >= first && lo - first < rt[k].now->nent) settled = trace_range_guard(eg, &neg, 9U, rt[k].t, x, first - c);
                    } else if (trace_now(ir, def, slotv, nslots, stop, 0U, &sv) && sv.type == T_INT && RUN_SMALL((int64_t)sv.w)) {
                        lo = (up ? (int64_t)cv.w : (int64_t)sv.w + strict) + c;
                        hi = (up ? (int64_t)sv.w - strict : (int64_t)cv.w) + c;
                        if (lo >= first && (hi - first < rt[k].now->nent) && neg + 2U <= 24U)
                            settled = up ? trace_range_guard(eg, &neg, 11U, cur, 0U, first - c) && trace_range_guard(eg, &neg, 10U, rt[k].t, stop, first - c - !strict) :
                                           trace_range_guard(eg, &neg, 10U, rt[k].t, cur, first - c - 1) && trace_range_guard(eg, &neg, 11U, stop, 0U, first - c - strict);
                    }
                }
            }
            if (settled) *ranges = 1;
            for (unsigned q = 0U; q < nad && settled; q++)
                if (ad_[q].base == rt[k].base && ad_[q].key == x) {
                    in.a = ad_[q].dst; in.b = 0U; in.d = (int32_t)c;
                    if (ld) in.aux = 8U | 32U | 128U | TIR_AL_BASE; else in.imm |= TIR_ST_BASE;
                    adu |= 1U << q;
                }
            if (in.b == 0U) { did++; body[nb++] = in; continue; }
            if (ld) {
                if (!settled) {
                    memset(&lg, 0, sizeof lg);
                    lg.op = SP_TIR_CGUARD; lg.type = SP_TIR_T_REF; lg.a = rt[k].t; lg.b = x; lg.aux = 9U; lg.imm = (uint64_t)(first - c); lg.at = in.at;
                    for (size_t q = 0U; q < nb && lg.op == SP_TIR_CGUARD; q++) if (body[q].op == SP_TIR_CGUARD && body[q].aux == 9U && body[q].a == lg.a && body[q].b == x && body[q].imm == lg.imm) lg.op = SP_TIR_LOOP;
                    if (lg.op == SP_TIR_CGUARD) body[nb++] = lg;
                }
                in.a = rt[k].base; in.b = x; in.d = (int32_t)c;
                in.aux = 8U | 32U | 128U | TIR_AL_BASE;
            } else if (settled) {
                in.a = rt[k].base; in.b = x; in.d = (int32_t)c;
                in.imm |= TIR_ST_BASE;
            } else { in.imm |= TIR_ST_RUN | (uint64_t)first << 16; wrote = 1; }
            did++;
            body[nb++] = in;
        }
        for (unsigned k = 0U; k < neg; k++) copy[out++] = eg[k];
        for (unsigned q = 0U; q < nad; q++) if (adu >> q & 1U) copy[out++] = ir->inst[adi + q];
        memmove(copy + out, body, nb * sizeof *copy);
        out += nb;
    }
    for (int again = 1; again;) {   /* sums that were nothing but such an index */
        uint8_t *used = (uint8_t *)calloc((size_t)ir->nvalues + 1U, 1U);
        again = 0;
        if (!used) goto done;
        for (size_t i = 0U; i < out; i++) {
            used[copy[i].a <= ir->nvalues ? copy[i].a : 0U] = 1U; used[copy[i].b <= ir->nvalues ? copy[i].b : 0U] = 1U;
            if (copy[i].op == SP_TIR_ASTORE || copy[i].op == SP_TIR_FSTORE) used[copy[i].aux] = 1U;
        }
        for (size_t i = 0U; i < n; i++) {
            const SpTIRInst *in = &ir->inst[i];
            int64_t c;
            if (!((in->op == SP_TIR_ALOAD && (in->aux & 8U) && (in->aux & 128U)) || (in->op == SP_TIR_ASTORE && (in->imm & 0x1003U) == 3U))) continue;
            if (trace_off_const(ir, def, in->b, &c) == in->b) continue;
            for (SpTIRValue v = in->b; v != 0U && !used[v];) {
                const SpTIRInst *d = &ir->inst[def[v]];
                size_t q = 0U;
                if (d->op != SP_TIR_IADD && d->op != SP_TIR_ISUB) break;
                while (q < out && copy[q].dst != v) q++;
                if (q < out) { memmove(copy + q, copy + q + 1U, (out - q - 1U) * sizeof *copy); out--; again = 1; }
                v = d->a;
                if (again) break;
            }
        }
        free(used);
    }
    if (out > ir->capacity) {
        SpTIRInst *g = (SpTIRInst *)realloc(ir->inst, (out + 16U) * sizeof *g);
        if (!g) goto done;
        ir->inst = g; ir->capacity = out + 16U;
    }
    {   /* the values are numbered in the order they are made */
        SpTIRValue *remap = (SpTIRValue *)calloc((size_t)ir->nvalues + 1U, sizeof *remap), next = 0U;
        SpTIRType *types = (SpTIRType *)calloc(ir->type_capacity, sizeof *types);
        if (!remap || !types) { free(remap); free(types); goto done; }
        for (size_t k = 0U; k < out; k++) if (copy[k].dst != 0U) remap[copy[k].dst] = ++next;
        for (size_t k = 0U; k < out; k++) {
            SpTIRInst *q = &copy[k];
            if (q->dst != 0U) { types[remap[q->dst]] = ir->value_types[q->dst]; q->dst = remap[q->dst]; }
            q->a = remap[q->a];
            q->b = remap[q->b];
            if (q->op == SP_TIR_ASTORE || q->op == SP_TIR_FSTORE) q->aux = remap[q->aux];
        }
        memcpy(ir->value_types, types, ir->type_capacity * sizeof *types);
        ir->nvalues = next;
        free(remap); free(types);
    }
    memcpy(ir->inst, copy, out * sizeof *copy);
    ir->count = out;
    if (store) ir->recheck = neg != 0U ? 1 : 2;
    rc = did + 1;
done:
    free(def); free(drop); free(copy);
    return rc;
#undef RUN_INV
}
#endif
/* What the builder knows about its values: nine arrays, all null. They are kept from one build to the next, and only what the last one wrote is
 * cleared (its values are numbered from 1 on; trace_hints_done says how many there were). */
static void **trace_hint_arrays(size_t n) {
    VM *const vm = g_tvm;
    if (vm->trace_hint_cap < n) {
        free(vm->trace_hints);
        vm->trace_hint_cap = 0U;
        n = (n + 511U) / 512U * 512U;
        if ((vm->trace_hints = (void **)calloc(n * 9U, sizeof(void *))) == NULL) return NULL;
        vm->trace_hint_cap = n;
    } else for (unsigned k = 0U; k < 9U; k++) memset(vm->trace_hints + k * vm->trace_hint_cap, 0, vm->trace_hint_used * sizeof(void *));
    vm->trace_hint_used = 0U;
    return vm->trace_hints;
}
static void trace_hints_done(uint32_t nvalues) {
    const size_t n = (size_t)nvalues + 1U < g_tvm->trace_hint_cap ? (size_t)nvalues + 1U : g_tvm->trace_hint_cap;
    if (n > g_tvm->trace_hint_used) g_tvm->trace_hint_used = n;
}
static int trace_build_ir_path_impl(Proto *p, const SpValue *locals, const SpValue *mslots, uint32_t stack_depth, uint32_t header,
                               const TraceStep *steps, unsigned count, SpTraceIR *ir,
                               int32_t **phi_local_out, uint32_t *exit_pc_out, uint32_t *backedge_pc_out,
                               unsigned *nmod_out, uint16_t *mod_idx_out, int sink, unsigned nmod_seed, const uint16_t *mod_seed) {
    const uint8_t *code = p->ocode ? p->ocode : p->code;
    PathOp *path = NULL;   /* PATH_OPS_MAX of them */
    unsigned np = 0U;
    if (g_split) return 0;
    uint8_t *used = NULL, *dead = NULL;
    SpTIRValue *param = NULL, *phi = NULL, *current = NULL, *stack = NULL, *kmask = NULL, *at_skip = NULL;
    int32_t *phi_local = NULL;
    uint32_t slot_count, backedge = 0U, exit_pc = 0U;
    size_t stack_capacity;
    unsigned depth;
    const LuaRng *rng_g = NULL;   /* ... of this generator */
    SpTIRValue rng_pos = 0U;      /* math.random: the position after the calls so far */
    int have_exit = 0, stored = 0, array_stored = 0, ast_other = 0, fwd_done = 0, ok = 0;
    SpTIRValue ast_a[16], ast_b[16], ast_v[16], ag_x[48], ag_y[48];
    uint8_t ag_k[48];
    unsigned nag = 0U;
    unsigned nast = 0U;
    SpTIRValue pcond = 0U;   /* the condition of the conditional block being built */
    int psettled = 0;   /* a conditional block whose condition is known: 1 = it runs, 2 = it does not */
    size_t pop_at = 0U;               /* 1 + the index of the setlen store of an array.pop() (0: none) */
    /* Module variables: the trace keeps them in scratch slots just above the frame's operand stack (slot_count + k); jit_trace_site
     * copies them in from vm->slots before the trace runs and back afterwards. LOAD_MODULE / STORE_MODULE become local accesses
     * of those scratch slots. */
    uint16_t mod_idx[TRACE_MODS];
    unsigned nmod = 0U, slot_total;
#define SLOTV(I) ((I) < slot_count ? locals[(I)] : mslots[mod_idx[(I) - slot_count]])
    const SModule **mhint = NULL;     /* per SSA value: the module object a module variable held (math.sin(x) calls) */
    const SString **nhint = NULL;  /* per SSA value: a string it was when the iteration was recorded */
    const SString **skey = NULL;   /* per SSA value: the string constant a placeholder stands for (only a sunk table literal's keys and reads look at it) */
    const STable **thint = NULL;   /* per SSA value: the table it held at recording time */
    const SArray **vhint = NULL;   /* per SSA value: the array object it held when the trace was recorded (element types come from it) */
    const Proto *leafp[4];            /* callees called as native leaf predicates: their recorded steps are not walked */
    unsigned nleafp = 0U;
    FieldState fs;
    MetaState mts;
    ListState lists = {0};
    SpTIRValue tst_a[TRACE_TST_MAX], tst_b[TRACE_TST_MAX], tst_v[TRACE_TST_MAX];   /* t[integer] = v of this iteration */
    SpTIRValue ins_v = 0U, ins_a = 0U;   /* table.insert(ins_a, ins_v) under way: the length is read, then t[#t + 1] = v like any other write */
    int skip_pop = 0;
    struct { SpTIRValue t, k, addr, v; SpTIRType ty; } sent[4];   /* entries found under a name that is not known (v: what the iteration has written there, 0: nothing) */
    unsigned nsent = 0U, nsw = 0U;                  /* ... and how many of them have been written */
    unsigned ntst = 0U;
    SpTIRValue len_t = 0U, len_v = 0U;   /* the last table whose length was read, the length, and how many of the writes (tst) into it that takes in */
    unsigned len_own = 0U;
    SpTIRValue tsw_a[8];   /* t.name = v of this iteration: a later read under a string that is not known has to be of another entry */
    const SString *tsw_k[8];
    unsigned ntsw = 0U;
    static _Thread_local TentState tes;   /* not on the C stack: this frame is big enough */
    GuardSet gs;
#if SP_JIT_RAW
    RawStores rs;
#endif
    VObj vobj[VOBJ_MAX];
    unsigned nvobj = 0U;
    SpTIRValue tg_v[32];    /* results of table reads (tg_k: 1 = expected present, 2 = expected absent) */
    uint8_t tg_k[32];
    unsigned ntg = 0U;
    uint32_t early[8], early_pc[8];    /* the first tests of `while a and b`: guards that leave the loop, if its exit is where they lead */
    unsigned nearly = 0U;
    SpTIRValue known_v[64];           /* values a guard has settled ... */
    uint8_t known_t[64];              /* ... to true (1) or false (2) */
    unsigned nknown = 0U;
    int cmp_op = 0;
    int flip_next = 0;
    uint8_t *cand = NULL;             /* sink mode: slots that hold a sunk instance across the loop */
    SpTIRValue (*fpar)[8] = NULL;     /* ... their field parameters (entry values) */
    SpTIRValue (*fphi)[8] = NULL;     /* ... and field phis */
    const SClass **chint = NULL;      /* per SSA value: the class a T_CLASS value held (constructor calls) */
    const SClass **khint = NULL;      /* per SSA value: the class of an instance allocated by the trace itself */
    SpTIRValue fctor[TRACE_LVL_MAX + 1U];              /* constructor frames: the instance under construction */
    uint8_t fdrop[TRACE_LVL_MAX + 1U];                 /* __setindex frames: the result is dropped */
    const SFunc **fhint = NULL;       /* per SSA value: the closure it held at recording time (identity guarded when called) */
    SpTIRValue fl[TRACE_LVL_MAX + 1U][64];             /* locals of the inlined frames (index = inlining depth) */
    const SFunc *ffh[TRACE_LVL_MAX + 1U];
    SpTIRValue ffn[TRACE_LVL_MAX + 1U];
    unsigned fbase[TRACE_LVL_MAX + 1U], blvl = 0U;
    struct { SpTIRValue fn, cell; uint32_t idx; } ucm[16];
    unsigned nucm = 0U;
    uint32_t ipairs_at = 0U;          /* the FOR_PREP that gets ipairs(t) */
    int inrange = 0;                  /* the array read being built is an inner loop's: its index was settled when the loop began */
    const SInstance **ihint = NULL;   /* per SSA value: the instance it held at recording time (its class is guarded in the trace) */
    const char *why = "path builder: unsupported";
    unsigned why_op = 0U;             /* the bytecode being built (the debug output names it) */
    unsigned ntry = 0U;   /* try blocks the walked path is inside */
    SpTIRValue tinv_args[16];   /* the arguments of o.f(args) while o.f is read */
    unsigned ntinv = 0U;
    if (mod_seed != NULL) { for (unsigned k = 0U; k < nmod_seed && k < TRACE_MODS; k++) mod_idx[k] = mod_seed[k]; nmod = nmod_seed < TRACE_MODS ? nmod_seed : TRACE_MODS; }

    if (!p || !locals || !code || !steps || count < 2U || count > PATH_OPS_MAX || p->nlocals <= 0 || p->nlocals > 512 ||
        stack_depth > UINT16_MAX - (uint32_t)p->nlocals || steps[0].proto != p) return 0;
    slot_count = (uint32_t)p->nlocals + stack_depth;
    path = (PathOp *)malloc(PATH_OPS_MAX * sizeof *path);
    if (path == NULL) return 0;
    unsigned nback = 0U;
    int seq = 0;   /* the path goes through a loop inside the traced one: the recorded steps are matched one by one */
    {
        uint32_t last_root = 0U;
        int have_root = 0;
        for (unsigned i = 0U; i < count; i++) {   /* steps of inlined callees are checked when the path is walked */
            if (steps[i].proto != p) continue;
            if (i > 0U && steps[i - 1U].proto == p && steps[i - 1U].pc == steps[i].pc) continue;   /* a re-dispatched call */
            if (steps[i].pc < header || steps[i].pc >= p->code_len) goto done;
            if (have_root && steps[i].pc <= last_root) seq = 1;
            last_root = steps[i].pc; have_root = 1;
        }
        if (steps[count - 1U].proto != p) goto done;
    }

    /* 1. follow the executed path through the bytecode */
walk:
    np = 0U; nleafp = 0U; ntry = 0U; nback = 0U;
    {
        uint32_t pc = header, saved_pc[TRACE_LVL_MAX + 1U];
        Proto *wp = p, *saved_p[TRACE_LVL_MAX + 1U];
        const uint8_t *wc = code;
        unsigned lvl = 0U, cur = 0U;
        uint32_t pend = 0U;   /* end of the conditional block being walked (0: none) */
        for (;;) {
            int op, len;
            PathOp *po;
            if (pc >= wp->code_len || np >= PATH_OPS_MAX) { why = "path too long"; goto done; }
            op = wc[pc];
            len = op_len(op);
            if (len <= 0 || pc + (uint32_t)len > wp->code_len) { why = "bad instruction"; goto done; }
            if (pend != 0U && pc >= pend) pend = 0U;
            po = &path[np++];
            po->pc = pc; po->op = (uint8_t)op; po->lvl = (uint8_t)lvl; po->mod = 0U; po->leaf = 0U; po->pred = (pend != 0U && pc < pend) ? 2U : 0U; po->native = 0U; po->nvars = 0U; po->tinv = 0U; po->inner = 0U; po->skip = 0U; po->proto = wp; po->callee = NULL; po->arg = 0U; po->taken = 0U; po->target = 0U;
            while (seq && op != OP_CALL && op != OP_CALL_SPREAD && op != OP_INVOKE && op != OP_INVOKE_SPREAD && op != OP_INVOKE_NAMED && cur < count && steps[cur].proto == wp && steps[cur].pc == pc) cur++;   /* (some are dispatched twice) */
            switch (op) {
            case OP_JUMP: {
                int32_t off = rd32s(wc + pc + 1U);
                int64_t t = (int64_t)pc + 5 + off;
                if (off < 0) {
                    if (lvl == 0U && t == (int64_t)header) { backedge = pc; goto walked; }
                    if (!seq) { seq = 1; goto walk; }
                    if (lvl > 0U && g_callee_loops != 1) { g_callee_loops = 2; why = "a loop in an inlined callee"; goto done; }
                    if (t < 0 || (lvl == 0U && t < (int64_t)header) || pend != 0U || ++nback > unroll_max()) { why = "too many turns of an inner loop"; goto done; }
                    pc = (uint32_t)t;
                    continue;
                }
                if (t >= (int64_t)wp->code_len) goto done;
                pc = (uint32_t)t;
                continue;
            }
            case OP_JUMP_IF_FALSE: case OP_JUMP_IF_TRUE: case OP_JUMP_IF_FALSE_OR_POP: case OP_JUMP_IF_TRUE_OR_POP: {
                int32_t off = rd32s(wc + pc + 1U);
                int64_t t = (int64_t)pc + 5 + off;
                int dir;
                if (off <= 0 || t >= (int64_t)wp->code_len) goto done;
                if (op == OP_JUMP_IF_FALSE && !g_nopred && !pred_refused(pc)) {   /* `if cond: a[i] = v` and nothing else: one trace for both directions */
                    uint32_t bq = pc + 5U, jq = 0U;
                    int nst = 0, nsl = 0, nar = 0, shape = 1;
                    while (bq < (uint32_t)t) {
                        const int bop = wc[bq], bl = op_len(bop);
                        if (bl <= 0) { shape = 0; break; }
                        if (bop == OP_LOAD_LOCAL || bop == OP_SMALLINT || bop == OP_LOAD_MODULE) {}
                        else if ((bop == OP_ADD || bop == OP_SUB) && ++nar <= 3) {}
                        else if (bop == OP_SET_INDEX) nst++;
                        else if (bop == OP_STORE_LOCAL || bop == OP_STORE_MODULE) nsl++;
                        else if (bop == OP_JUMP && bq + 5U == (uint32_t)t) { jq = bq; break; }
                        else { shape = 0; break; }
                        bq += (uint32_t)bl;
                    }
                    if (shape && jq == 0U && nst + nsl >= 1 && nst + nsl <= 4 && bq == (uint32_t)t) {   /* the block falls through to the join point */
                        po->taken = 0U; po->target = (uint32_t)t; po->pred = 1U; pend = (uint32_t)t; g_asked |= TRACE_ASKED_PRED;
                        pc += 5U;
                        continue;
                    }
                    if (shape && jq != 0U && nst + nsl >= 1 && nst + nsl <= 4) {
                        const int64_t xt = (int64_t)jq + 5 + rd32s(wc + jq + 1U);
                        const int conv = xt == t || (wc[t] == OP_JUMP && (int64_t)t + 5 + rd32s(wc + t + 1U) == xt);
                        if (conv && xt > t && xt < (int64_t)wp->code_len) {
                            po->taken = 0U; po->target = (uint32_t)t; po->pred = 1U; pend = (uint32_t)t; g_asked |= TRACE_ASKED_PRED;
                            pc += 5U;
                            continue;
                        }
                    }
                }
                dir = seq ? walk_dir_seq(steps, count, cur, wp, pc, (uint32_t)t, pc + 5U) : walk_dir(steps, count, &cur, p, wp, pc, (uint32_t)t, pc + 5U);
                if (dir < 0) { why = "cannot tell the branch direction"; goto done; }
                po->taken = (uint8_t)dir;
                po->target = (uint32_t)t;
                if (op == OP_JUMP_IF_FALSE && dir == 0 && lvl == 0U && np >= 6U && wc[t] == OP_JUMP && t + 5 + rd32s(wc + t + 1U) == (int64_t)header &&
                    path[np - 2U].op == OP_NE && path[np - 3U].op == OP_NIL && path[np - 4U].op == OP_LOAD_LOCAL && path[np - 5U].op == OP_STORE_LOCAL &&
                    path[np - 4U].arg == path[np - 5U].arg && path[np - 6U].op == OP_GET_INDEX) po->skip = 1U;
                pc = po->taken ? (uint32_t)t : pc + 5U;
                continue;
            }
            case OP_LOAD_LOCAL: case OP_STORE_LOCAL:
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                if (po->arg >= (unsigned)wp->nlocals) goto done;
                break;
            case OP_LOAD_MODULE: case OP_STORE_MODULE: {
                unsigned idx = rd16(wc + pc + 1U), k;
                if (mslots == NULL) goto done;
                for (k = 0U; k < nmod && mod_idx[k] != idx; k++) {}
                if (k == nmod) {
                    if (nmod >= TRACE_MODS) { why = "too many module variables"; goto done; }
                    mod_idx[nmod++] = (uint16_t)idx;
                }
                po->op = op == OP_LOAD_MODULE ? (uint8_t)OP_LOAD_LOCAL : (uint8_t)OP_STORE_LOCAL;
                po->arg = (uint16_t)(slot_count + k);
                po->mod = 1U;
                break;
            }
            case OP_RANGE_PREP: case OP_FOR_PREP:
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                if ((unsigned)po->arg + 2U >= (unsigned)wp->nlocals) goto done;
                if (!seq) { seq = 1; goto walk; }
                break;
            case OP_RANGE_NEXT: {   /* for i in range(...): state in locals arg, arg+1, arg+2 = cur, stop, step */
                int32_t off = rd32s(wc + pc + 3U);
                int64_t t = (int64_t)pc + 7 + off;
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                if (off <= 0 || t >= (int64_t)wp->code_len || (unsigned)po->arg + 2U >= (unsigned)wp->nlocals) goto done;
                po->target = (uint32_t)t;
                if (lvl > 0U || pc != header) {
                    const int dir = seq ? walk_dir_seq(steps, count, cur, wp, pc, (uint32_t)t, pc + 7U) : -1;
                    if (dir < 0) { why = "inner loop: cannot tell whether it goes on"; goto done; }
                    po->inner = 1U; po->taken = (uint8_t)dir;
                    pc = dir ? (uint32_t)t : pc + 7U;
                    continue;
                }
                break;
            }
            case OP_FOR_NEXT: {   /* for x in array: state in locals arg (the array) and arg + 1 (the next index) */
                int32_t off = rd32s(wc + pc + 4U);
                int64_t t = (int64_t)pc + 8 + off;
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                po->nvars = wc[pc + 3U];
                if (off <= 0 || t >= (int64_t)wp->code_len || (unsigned)po->arg + 2U >= (unsigned)wp->nlocals || (po->nvars != 1U && po->nvars != 2U)) goto done;
                po->target = (uint32_t)t;
                if (lvl > 0U || pc != header) {
                    const int dir = seq ? walk_dir_seq(steps, count, cur, wp, pc, (uint32_t)t, pc + 8U) : -1;
                    if (dir < 0) { why = "inner loop: cannot tell whether it goes on"; goto done; }
                    po->inner = 1U; po->taken = (uint8_t)dir;
                    pc = dir ? (uint32_t)t : pc + 8U;
                    continue;
                }
                break;
            }
            case OP_SMALLINT: case OP_NEW_ARRAY: case OP_NEW_TABLE:
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                break;
            case OP_DEFER_CHECK:
                po->arg = wc[pc + 1U];
                break;
            case OP_DEFER_MEMBER:
                po->arg = wc[pc + 3U];
                po->target = rd16(wc + pc + 1U);
                if (po->target >= (unsigned)wp->nconsts || wp->consts[po->target].type != T_STRING) goto done;
                break;
            case OP_LOAD_LINK:
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                if (g_tvm == NULL || po->arg >= (unsigned)g_tvm->prog->nlinks || g_tvm->links[po->arg].type != T_FUNCTION ||
                    AS_FUNC(g_tvm->links[po->arg])->nat == NULL) goto done;
                break;
            case OP_CONST:
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                if (po->arg >= (unsigned)wp->nconsts || (wp->consts[po->arg].type != T_INT && wp->consts[po->arg].type != T_FLOAT && wp->consts[po->arg].type != T_STRING)) goto done;
                break;
            case OP_GET_MEMBER: case OP_SET_MEMBER:
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                if (po->arg >= (unsigned)wp->nconsts || wp->consts[po->arg].type != T_STRING) goto done;
                break;
            case OP_LOAD_UPVAL: case OP_STORE_UPVAL:
                po->arg = (uint16_t)rd16(wc + pc + 1U);
#if !SP_JIT_X86
                if (lvl == 0U) goto done;
#endif
                break;
            case OP_CALL: case OP_CALL_SPREAD: case OP_INVOKE: case OP_INVOKE_SPREAD: case OP_INVOKE_NAMED: {
                const int inv = op != OP_CALL && op != OP_CALL_SPREAD;
                unsigned k = cur;
                Proto *cp;
                uint32_t entry_pc = 0U;
                const unsigned clen = op == OP_INVOKE_NAMED ? 6U : op == OP_INVOKE || op == OP_INVOKE_SPREAD ? 4U : 2U;
                if (lvl >= TRACE_LVL_MAX || pc + clen > wp->code_len) { why = "call nesting"; goto done; }
                po->arg = (uint16_t)wc[pc + (inv ? 3U : 1U)];
                if (inv) {
                    po->target = rd16(wc + pc + 1U);
                    if (po->target >= (unsigned)wp->nconsts || wp->consts[po->target].type != T_STRING) goto done;
                }
                while (k < count && !(steps[k].proto == wp && steps[k].pc == pc)) k++;
                while (k < count && steps[k].proto == wp && steps[k].pc == pc) k++;
                {   /* a callee with defaults entered with every argument given starts after its default prologue */
                    const Proto *ep = k < count ? (const Proto *)(uintptr_t)steps[k].proto : NULL;
                    if (ep != NULL && ep != wp && ep->ndefaults > 0 && ep->default_pcs != NULL && !ep->has_rest && steps[k].pc == ep->default_pcs[ep->ndefaults]) entry_pc = steps[k].pc;
                }
                if (k >= count || (steps[k].pc != 0U && steps[k].pc != entry_pc)) {
                    if ((op == OP_CALL_SPREAD || op == OP_INVOKE_SPREAD) && k < count && steps[k].proto == wp && steps[k].pc == pc + clen) {   /* the builder counts the arguments */
                        po->native = 1U;
                        cur = k;
                        pc += clen;
                        continue;
                    }
                    if (op != OP_INVOKE_NAMED && ((SP_JIT_X86 && g_tvm->lua && po->arg <= 10U) || po->arg == 1U || (op == OP_CALL && (po->arg == 0U || po->arg == 2U || po->arg == 3U)) || (op == OP_INVOKE && (po->arg == 0U || po->arg == 2U || (SP_JIT_X86 && po->arg == 3U && AS_STR(wp->consts[po->target])->len == 3U && memcmp(AS_STR(wp->consts[po->target])->dp, "ext", 3U) == 0)))) && k < count && steps[k].proto == wp && steps[k].pc == pc + clen) {
                        po->native = 1U;   /* math.sin(x) and the like: the builder turns it into an IR call */
                        cur = k;
                        pc += clen;
                        continue;
                    }
                    why = "call did not enter a function"; goto done;
                }
                cp = (Proto *)(uintptr_t)steps[k].proto;
                if (lvl >= 3U) {   /* recursion: every depth would want a trace of its own */
                    int again = cp == wp;
                    for (unsigned q = 0U; q < lvl && !again; q++) again = cp == saved_p[q];
                    if (again) { why = "call nesting"; goto done; }
                }
                if (op == OP_INVOKE_SPREAD) { why = "spread call of a method"; goto done; }
                if (op == OP_CALL_SPREAD) {   /* the builder counts the arguments */
                    if (cp == NULL || cp->nlocals > 64 || cp->ndefaults != 0 || cp->nlocals < cp->nparams + (cp->has_rest ? 1 : 0)) { why = "callee shape"; goto done; }
                    po->callee = cp;
                    saved_pc[lvl] = pc + clen; saved_p[lvl] = wp;
                    lvl++;
                    wp = cp; wc = cp->ocode ? cp->ocode : cp->code; pc = 0U; cur = k;
                    continue;
                }
                const int infield = op == OP_INVOKE && cp != NULL && cp->nparams == (int)po->arg && cp->ndefaults == 0;   /* no `self`: a function in a field */
                const int rest = (op == OP_CALL || op == OP_INVOKE) && cp != NULL && cp->has_rest && cp->ndefaults == 0 && cp->nrequired == cp->nparams && cp->nlocals > cp->nparams &&   /* ...rest: a list that is never built */
                                 (cp->nparams <= (int)po->arg + inv || (g_tvm != NULL && g_tvm->lua)) && (int)po->arg + inv - cp->nparams <= 8;
                if (rest && cp->nlocals <= 64) {
                    po->callee = cp;
                    saved_pc[lvl] = pc + clen; saved_p[lvl] = wp;
                    lvl++;
                    wp = cp; wc = cp->ocode ? cp->ocode : cp->code; pc = 0U; cur = k;
                    continue;
                }
                const int more = op == OP_CALL && cp != NULL && g_tvm->lua && !cp->has_rest && cp->nparams < (int)po->arg;   /* Lua: arguments nobody asked for are dropped */
                if (cp == NULL || cp->nlocals > 64 || (!infield && !more && cp->nparams != (int)(po->arg + (inv ? 1U : 0U)) && (inv || cp->nparams != (int)po->arg + 1) && !trace_defaults_ok(cp, (int)po->arg + (inv ? 1 : 0), entry_pc)) || cp->has_rest || (cp->ndefaults != 0 && entry_pc == 0U) ||
                    (cp->nrequired != cp->nparams && entry_pc == 0U) || cp->nlocals < cp->nparams) { why = "callee shape"; goto done; }
                if (op == OP_INVOKE_NAMED && !named_match(cp, AS_STR(wp->consts[rd16(wc + pc + 4U)]), (int)po->arg)) { why = "named call: other parameters"; goto done; }
                if (infield) {
                    if (po->arg > 15U || np >= PATH_OPS_MAX) { why = "path too long"; goto done; }
                    path[np] = *po;
                    po->op = (uint8_t)OP_GET_MEMBER;
                    po->tinv = (uint8_t)(po->arg + 1U);
                    po->arg = (uint16_t)po->target;
                    po->target = 0U;
                    po = &path[np++];
                    po->op = (uint8_t)OP_CALL;
                    po->tinv = 1U;
                    po->target = 0U;
                }
                po->callee = cp;
                if (op == OP_CALL && sink_leaf_ok(cp, (unsigned)po->arg)) {   /* a branchy integer predicate: one native call, its steps are skipped */
                    po->leaf = 1U;
                    if (nleafp < 4U) leafp[nleafp++] = cp; else { why = "too many leaf predicates"; goto done; }
                    while (k < count && steps[k].proto != wp) k++;
                    cur = k;
                    pc += clen;
                    continue;
                }
                saved_pc[lvl] = pc + clen; saved_p[lvl] = wp;
                lvl++;
                wp = cp; wc = cp->ocode ? cp->ocode : cp->code; pc = entry_pc; cur = k;
                continue;
            }
            case OP_RETURN: case OP_RETURN_NIL:
                if (lvl == 0U) goto done;
                lvl--;
                if (saved_p[lvl] != wp) while (cur < count && steps[cur].proto != saved_p[lvl]) cur++;   /* the recorded steps after the call */
                wp = saved_p[lvl]; wc = wp->ocode ? wp->ocode : wp->code; pc = saved_pc[lvl];
                continue;
            case OP_GET_INDEX: case OP_SET_INDEX:
            case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_FLOOR_DIV: case OP_MOD: case OP_NEG: {
                const int hp = op == OP_SET_INDEX ? 3 : 2;
                unsigned k = cur;   /* did the recorded path go from this function into another one here?  Then an operator method was called */
                Proto *cp;
                while (!seq && k < count && steps[k].proto == wp && steps[k].pc <= pc) k++;
                if ((!seq && k == cur) || k >= count || steps[k].proto == wp || steps[k].pc != 0U) break;
                cp = (Proto *)(uintptr_t)steps[k].proto;
                if (lvl > 0U && cp == saved_p[lvl - 1U]) break;   /* back in the caller */
                if (lvl >= TRACE_LVL_MAX) { why = "call nesting"; goto done; }
                const int one = op == OP_NEG && cp->nparams == 1 && cp->nrequired == 1;   /* __unm gets the operand twice; most take it once */
                if (cp->nlocals > 64 || (cp->nparams != hp && !one) || cp->has_rest || cp->ndefaults != 0 || (cp->nrequired != hp && !one)) { why = "callee shape"; goto done; }
                po->callee = cp;
                po->arg = 1U;
                saved_pc[lvl] = pc + 1U; saved_p[lvl] = wp;
                lvl++;
                wp = cp; wc = cp->ocode ? cp->ocode : cp->code; pc = 0U; cur = k;
                continue;
            }
            case OP_TRY_BEGIN: case OP_FINALLY_BEGIN:
                /* The handler is not pushed: whatever could throw leaves the trace instead, and the interpreter then runs the iteration again from
                 * its start, before the `try` (the effects of an iteration are held back to its end). */
                ntry++;
                po->op = (uint8_t)OP_NOP;
                break;
            case OP_TRY_END:
                if (ntry-- == 0U) { why = "try block entered outside the loop"; goto done; }
                po->op = (uint8_t)OP_NOP;
                break;
            case OP_NOP: case OP_POP: case OP_DUP: case OP_DUP2:
            case OP_POW:
            case OP_BAND: case OP_BOR: case OP_BXOR: case OP_BNOT: case OP_SHL: case OP_SHR: case OP_NOT:
            case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
            case OP_TRUE: case OP_FALSE: case OP_NIL:
                break;
            case OP_TEST_ARRAY: case OP_TEST_HAS:
                po->arg = (uint16_t)rd16(wc + pc + 1U);
                if (op == OP_TEST_HAS && (po->arg >= (unsigned)wp->nconsts || wp->consts[po->arg].type != T_STRING)) goto done;
                break;
            default:
                { static _Thread_local char opwhy[40]; (void)snprintf(opwhy, sizeof opwhy, "unsupported bytecode 0x%02x", (unsigned)op); why = opwhy; }
                goto done;
            }
            pc += (uint32_t)len;
        }
    }
walked:
    g_turns = nback;
    /* the recorded values: instruction i's result is on top of the stack when the next one begins, if that one was recorded (not fused with it) */
    {
        unsigned k = 0U;
        for (unsigned i = 0U; i < np; i++) path[i].next = -1;
        for (unsigned i = 0U; i < np && g_tops; i++) {
            for (;;) {   /* the steps of leaf predicates are not walked */
                int leaf = 0;
                for (unsigned q = 0U; q < nleafp && k < count; q++) leaf |= leafp[q] == steps[k].proto;
                if (!leaf) break;
                k++;
            }
            if (k >= count) break;
            if (path[i].pc != steps[k].pc || path[i].proto != steps[k].proto) continue;
            if (i > 0U) path[i - 1U].next = (int32_t)k;
            while (k < count && path[i].pc == steps[k].pc && path[i].proto == steps[k].proto) k++;
        }
    }
    {   /* the branches, for the links between variants */
        uint64_t h = UINT64_C(1469598103934665603);
        g_nbr = 0U;
        for (unsigned k = 0U; k < np && k < 65535U; k++) {
            PathOp *const o = &path[k];
            const uint8_t rt = o->native && (o->op == OP_CALL || o->op == OP_INVOKE) && o->next >= 0 ? (uint8_t)steps[o->next].top.type : (uint8_t)T_INT;   /* (string.find: found or not) */
            if (rt == (uint8_t)T_NIL) o->taken = 1U;
            const int branch = o->pred == 0U && (rt == (uint8_t)T_NIL || rt == (uint8_t)T_ARRAY || o->op == OP_JUMP_IF_FALSE || o->op == OP_JUMP_IF_TRUE || o->op == OP_JUMP_IF_FALSE_OR_POP || o->op == OP_JUMP_IF_TRUE_OR_POP || o->inner);
            h = ((h ^ (o->pc + 1U)) * UINT64_C(1099511628211) ^ (uint64_t)(uintptr_t)o->proto >> 4) * UINT64_C(1099511628211);
            if (k < 1024U) g_before[k + 1U] = h;
            if (branch && g_nbr < TRACE_LINKS) g_br[g_nbr++] = (TraceBranch){h, (uint16_t)(k + 1U), o->taken};
            h = (h ^ o->taken) * UINT64_C(1099511628211);
        }
    }
    if (ntry != 0U) { why = "the path leaves a try block open"; goto done; }
    /* the walk must be the recorded path: every recorded step is an instruction of it, and the last one is the back edge */
    if (steps[count - 1U].pc != backedge) { why = "path does not end at the back edge"; goto done; }
    for (unsigned k = 0U, at = 0U; k < count; k++) {
        int found = 0;
        if (path[at].pc == steps[k].pc && path[at].proto == steps[k].proto) { if (++at == np) at = 0U; continue; }
        for (unsigned i = 0U; i < np && !found; i++) {   /* nearly always right behind the one before */
            found = path[at].pc == steps[k].pc && path[at].proto == steps[k].proto;
            at = at + 1U < np ? at + 1U : 0U;
        }
        for (unsigned i = 0U; i < nleafp && !found; i++) found = leafp[i] == steps[k].proto;   /* steps of a leaf predicate: not walked */
        if (!found) { why = "walked path differs from the recorded one"; goto done; }
    }

#define SEEN(PO) ((PO)->next >= 0 ? &steps[(PO)->next].top : NULL)   /* what the instruction left on the stack when it was recorded, or NULL */

    /* 2. which slots are loop-carried */
    stack_capacity = (size_t)stack_depth + (size_t)np + 4U;
    slot_total = slot_count + nmod;
    used = (uint8_t *)calloc((size_t)slot_total, sizeof *used);
    param = (SpTIRValue *)calloc((size_t)slot_total, sizeof *param);
    phi = (SpTIRValue *)calloc((size_t)slot_total, sizeof *phi);
    current = (SpTIRValue *)calloc((size_t)slot_total, sizeof *current);
    kmask = (SpTIRValue *)calloc((size_t)slot_total, sizeof *kmask);
    stack = (SpTIRValue *)calloc(stack_capacity, sizeof *stack);
    {
        void **const h = trace_hint_arrays((size_t)slot_total * 2U + (size_t)np * 8U + 16U);
        const size_t hc = g_tvm->trace_hint_cap;
        if (h == NULL) goto done;
        chint = (const SClass **)h; khint = (const SClass **)(h + hc); fhint = (const SFunc **)(h + 2U * hc); ihint = (const SInstance **)(h + 3U * hc); thint = (const STable **)(h + 4U * hc);
        vhint = (const SArray **)(h + 5U * hc); nhint = (const SString **)(h + 6U * hc); skey = (const SString **)(h + 7U * hc); mhint = (const SModule **)(h + 8U * hc);
    }
    if (!used || !param || !phi || !current || !kmask || !stack) goto done;
    memset(&fs, 0, sizeof fs);
    memset(&tes, 0, sizeof tes);
    memset(vobj, 0, sizeof vobj);
    memset(&mts, 0, sizeof mts);
    memset(&gs, 0, sizeof gs);
#if SP_JIT_RAW
    memset(&rs, 0, sizeof rs);
#endif
    memset(fl, 0, sizeof fl);
    memset(fctor, 0, sizeof fctor);
    memset(fdrop, 0, sizeof fdrop);
    if (p->nlocals > 0 && (dead = (uint8_t *)calloc((size_t)p->nlocals, 1U)) != NULL && !trace_dead_slots_once(p, header, dead)) { free(dead); dead = NULL; }
    for (uint32_t i = 0U; i < stack_depth; i++) {
        SpTIRType t;
        if (!trace_value_type((SpType)locals[(uint32_t)p->nlocals + i].type, &t)) goto done;
        used[(uint32_t)p->nlocals + i] = 1U;
    }
    for (unsigned i = 0U; i < np; i++) {
        if ((path[i].lvl == 0U || path[i].mod) && (path[i].op == OP_LOAD_LOCAL || path[i].op == OP_STORE_LOCAL)) {
            SpTIRType t;
            if (dead != NULL && path[i].lvl == 0U && !path[i].mod && path[i].arg < (uint32_t)p->nlocals && dead[path[i].arg]) continue;
            if (!trace_value_type((SpType)SLOTV(path[i].arg).type, &t)) goto done;
            used[path[i].arg] = 1U;
        }
        if ((path[i].op == OP_RANGE_PREP || path[i].op == OP_FOR_PREP) && path[i].lvl == 0U) {
            for (unsigned k = 0U; k < 3U; k++) {
                SpTIRType t;
                if (dead != NULL && dead[path[i].arg + k]) continue;
                if (!trace_value_type((SpType)locals[path[i].arg + k].type, &t)) { why = "inner loop: state"; goto done; }
                used[path[i].arg + k] = 1U;
            }
        }
        if (path[i].inner) continue;
        if (path[i].op == OP_FOR_NEXT) {
#if SP_JIT_X86
            if (locals[path[i].arg].type == T_TABLE && locals[path[i].arg + 1U].type == T_INT && locals[path[i].arg + 2U].type == T_INT) used[path[i].arg + 2U] = 1U;
            else
#endif
            if ((locals[path[i].arg].type != T_ARRAY && locals[path[i].arg].type != T_STRING) || locals[path[i].arg + 1U].type != T_INT || locals[path[i].arg + 1U].as.i < 0) { why = "for-in state is not (array, index)"; goto done; }
            used[path[i].arg] = 1U;
            used[path[i].arg + 1U] = 1U;
        }
        if (path[i].op == OP_RANGE_NEXT) {
            for (unsigned k = 0U; k < 3U; k++) {
                if (locals[path[i].arg + k].type != T_INT) { why = "range state is not an int"; goto done; }
                used[path[i].arg + k] = 1U;
            }
            if (locals[path[i].arg + 2U].as.i == 0) goto done;
        }
    }

    if (g_head_mode) {   /* an integer is needed to mark the loop's head with (below): any other one of the function will do */
        int any = 0;
        for (uint32_t i = 0U; i < slot_total && !any; i++) any = used[i] && SLOTV(i).type == T_INT;
        for (uint32_t i = 0U; i < (uint32_t)p->nlocals && !any; i++)
            if (locals[i].type == T_INT && (dead == NULL || !dead[i])) any = used[i] = 1U;
    }

    /* sunk allocation: an instance held in a slot the loop stores to, whose class has the constructor fast shape and a few numeric
     * fields, can live as SSA fields; whether the stored values really are such objects is checked at the end of the body */
    if (sink) {
        int any = 0;
        cand = (uint8_t *)calloc((size_t)slot_total, 1U);
        fpar = (SpTIRValue (*)[8])calloc((size_t)slot_total, sizeof *fpar);
        fphi = (SpTIRValue (*)[8])calloc((size_t)slot_total, sizeof *fphi);
        if (!cand || !fpar || !fphi) goto done;
        for (unsigned i = 0U; i < np; i++) {
            const uint32_t sl = path[i].arg;
            const SInstance *ia;
#if SP_JIT_X86
            if (path[i].op == OP_STORE_LOCAL && (path[i].lvl == 0U || path[i].mod) && sl < slot_total && SLOTV(sl).type == T_TABLE && !cand[sl] && used[sl] && trace_sink_table(AS_TABLE(SLOTV(sl)))) {
                cand[sl] = 1U;
                any = 1;
                continue;
            }
#endif
            if (path[i].op != OP_STORE_LOCAL || !(path[i].lvl == 0U || path[i].mod) || sl >= slot_total ||
                SLOTV(sl).type != T_INSTANCE || cand[sl]) continue;
            ia = AS_INSTANCE(SLOTV(sl));
            if (ia->cls->fast != 1 || ia->cls->init == NULL || ia->cls->nfields < 1 || ia->cls->nfields > 8 ||
                ia->nslots != ia->cls->nfields || !used[sl]) continue;
            {
                int numeric = 1;
                SpTIRType tt;
                for (int f = 0; f < ia->nslots; f++) numeric &= trace_tag_type((uint8_t)ia->slots[f].type, &tt);
                if (!numeric) continue;
            }
            cand[sl] = 1U;
            any = 1;
        }
        for (unsigned i = 0U; i < np && !any; i++)   /* a temporary object made and dropped within the iteration */
            any = path[i].op == OP_CALL && path[i].callee != NULL && path[i].callee->nparams == (int)path[i].arg + 1;
        if (any) g_asked |= TRACE_ASKED_SINK;
        else { free(cand); free(fpar); free(fphi); cand = NULL; fpar = NULL; fphi = NULL; }   /* no sinkable object: built the ordinary way at once */
    }

    /* 3. parameters, phis, then the body in path order */
    sp_tir_init(ir);
    for (uint32_t i = 0U; i < slot_total; i++) {
        SpTIRType t;
        if (!used[i]) continue;
        if (!trace_value_type((SpType)SLOTV(i).type, &t) ||
            !sp_tir_emit_param_ex(ir, t, i, t == SP_TIR_T_REF ? SLOTV(i).type : 0U, &param[i])) goto done;
    }
    if (cand != NULL) {
        for (uint32_t i = 0U; i < slot_total; i++) {
            const SInstance *ia;
            if (!cand[i]) continue;
            if (SLOTV(i).type == T_TABLE) {
                const STable *th = AS_TABLE(SLOTV(i));
                const struct TraceShape *s = trace_sink_shape(th);
                if (s == NULL) goto done;
                for (unsigned f = 0U; f < s->n; f++) {
                    SpTIRType tt;
                    if (!trace_tag_type((uint8_t)th->ents[f].val.type, &tt) || !sp_tir_emit_fparam(ir, tt, param[i], f, (uint64_t)(uintptr_t)s | 1U, &fpar[i][f])) goto done;
                }
                continue;
            }
            ia = AS_INSTANCE(SLOTV(i));
            for (int f = 0; f < ia->nslots; f++) {
                SpTIRType tt;
                if (!trace_tag_type((uint8_t)ia->slots[f].type, &tt) ||
                    !sp_tir_emit_fparam(ir, tt, param[i], (uint32_t)(offsetof(SInstance, slots) + (size_t)f * sizeof(SpValue)),
                                        (uint64_t)(uintptr_t)ia->cls, &fpar[i][f])) goto done;
            }
        }
    }
    for (uint32_t i = 0U; i < slot_total; i++) {
        if (!used[i]) continue;
        if (!sp_tir_emit_phi(ir, ir->value_types[param[i]], param[i], &phi[i])) goto done;
        current[i] = phi[i];
        if (cand != NULL && cand[i] && SLOTV(i).type == T_TABLE) {
            STable *th = AS_TABLE(SLOTV(i));
            const struct TraceShape *s = trace_sink_shape(th);
            if (s == NULL || nvobj >= VOBJ_MAX || !sp_tir_mark_virtual(ir, phi[i], (uint64_t)(uintptr_t)s | 1U)) goto done;
            memset(&vobj[nvobj], 0, sizeof vobj[nvobj]);
            for (unsigned f = 0U; f < s->n; f++) {
                if (!sp_tir_emit_phi(ir, ir->value_types[fpar[i][f]], fpar[i][f], &fphi[i][f])) goto done;
                vobj[nvobj].fv[f] = fphi[i][f];
                vobj[nvobj].key[f] = s->key[f];
            }
            vobj[nvobj].id = phi[i]; vobj[nvobj].arr = 2; vobj[nvobj].nf = s->n; vobj[nvobj].metah = th->meta; vobj[nvobj].phi = 1;
            nvobj++;
            continue;
        }
        if (cand != NULL && cand[i]) {
            const SInstance *ia = AS_INSTANCE(SLOTV(i));
            if (nvobj >= 8U || !sp_tir_mark_virtual(ir, phi[i], (uint64_t)(uintptr_t)ia->cls)) goto done;
            for (int f = 0; f < ia->nslots; f++) {
                if (!sp_tir_emit_phi(ir, ir->value_types[fpar[i][f]], fpar[i][f], &fphi[i][f])) goto done;
                vobj[nvobj].fv[f] = fphi[i][f];
                vobj[nvobj].tag[f] = (uint8_t)ia->slots[f].type;
            }
            vobj[nvobj].id = phi[i]; vobj[nvobj].cls = ia->cls; vobj[nvobj].nf = (unsigned)ia->nslots;
            nvobj++;
            continue;
        }
        if (SLOTV(i).type == T_ARRAY) vhint[phi[i]] = AS_ARRAY(SLOTV(i));
        if (SLOTV(i).type == T_TABLE) thint[phi[i]] = AS_TABLE(SLOTV(i));
        if (SLOTV(i).type == T_MODULE) mhint[phi[i]] = AS_MODULE(SLOTV(i));
        if (SLOTV(i).type == T_INSTANCE) ihint[phi[i]] = AS_INSTANCE(SLOTV(i));
        if (SLOTV(i).type == T_FUNCTION) fhint[phi[i]] = AS_FUNC(SLOTV(i));
        if (SLOTV(i).type == T_CLASS) chint[phi[i]] = AS_CLASS(SLOTV(i));
    }
    /* identity / class guards on values the loop never reassigns are done once, on entry (before the first comparison) */
    for (uint32_t i = 0U; i < slot_total; i++) {
        int stored_here = 0;
        if (!used[i] || (cand != NULL && cand[i])) continue;
        if (SLOTV(i).type != T_INSTANCE && SLOTV(i).type != T_CLASS && SLOTV(i).type != T_FUNCTION && SLOTV(i).type != T_INT) continue;
        for (unsigned k = 0U; k < np; k++)
            if (path[k].op == OP_STORE_LOCAL && path[k].arg == i && (path[k].lvl == 0U || path[k].mod)) stored_here = 1;
        if (stored_here) continue;
        if (SLOTV(i).type == T_INSTANCE) {
            if (!trace_guard_once(ir, &gs, 0, phi[i], (uint64_t)(uintptr_t)AS_INSTANCE(SLOTV(i))->cls)) goto done;
        } else if (SLOTV(i).type == T_CLASS) {
            if (!trace_guard_once(ir, &gs, 1, phi[i], (uint64_t)(uintptr_t)AS_CLASS(SLOTV(i)))) goto done;
        } else if (SLOTV(i).type == T_FUNCTION) {
            if (!trace_guard_fn(ir, &gs, phi[i], AS_FUNC(SLOTV(i)), i < slot_count)) goto done;
        } else if (SLOTV(i).type == T_INT && SLOTV(i).as.i >= 0xff && (SLOTV(i).as.i & (SLOTV(i).as.i + 1)) == 0 && SLOTV(i).as.i < ((int64_t)1 << 62)) {
            /* a bit mask (2^k - 1) the loop only reads: it becomes a constant, checked once on entry, so that `x & mask` can be folded
             * and the mask needs no register (hash and checksum loops) */
            SpTIRValue kc, eq;
            if (!sp_tir_emit_const_i64(ir, SLOTV(i).as.i, &kc) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, phi[i], kc, &eq) ||
                !sp_tir_emit_guard(ir, eq, 1U, SP_TIR_GUARD_DEOPT | SP_TIR_GUARD_ENTRY)) goto done;
            kmask[i] = 1U;
        }
    }
    if (g_head_mode) {   /* v == v on a loop-carried integer: always true, no code; everything after it is the loop's body */
        SpTIRValue m = 0U, t;
        for (uint32_t i = 0U; i < slot_total; i++) {
            if (!used[i] || SLOTV(i).type != T_INT || kmask[i]) continue;
            for (unsigned k = 0U; k < np && m == 0U; k++)
                if (path[k].op == OP_STORE_LOCAL && path[k].arg == i && (path[k].lvl == 0U || path[k].mod)) m = phi[i];
        }
        for (uint32_t i = 0U; i < slot_total && m == 0U; i++) if (used[i] && SLOTV(i).type == T_INT && !kmask[i]) m = phi[i];
        if (m == 0U) { why = "no integer to mark the loop's head with"; goto done; }
        if (!sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, m, m, &t) || !sp_tir_emit_guard(ir, t, 1U, SP_TIR_GUARD_DEOPT)) goto done;
    }
    depth = stack_depth;
    for (uint32_t i = 0U; i < stack_depth; i++) stack[i] = phi[(uint32_t)p->nlocals + i];
    for (uint32_t i = 0U; i < slot_total; i++) if (used[i] && phi[i] < TRACE_LIM && SLOTV(i).type == T_STRING) nhint[phi[i]] = AS_STR(SLOTV(i));

    for (unsigned i = 0U; i < np; i++) {
        const PathOp *po = &path[i];
        PathOp plain;
        ir->at = i + 1U;
        if (i > 0U && depth > 0U && SEEN(po - 1) != NULL && SEEN(po - 1)->type == T_STRING && stack[depth - 1U] < TRACE_LIM && nhint[stack[depth - 1U]] == NULL) nhint[stack[depth - 1U]] = AS_STR(*SEEN(po - 1));
        if (po->pred != 2U) psettled = 0;
        else if (psettled == 2) continue;
        else if (psettled == 1) { plain = *po; plain.pred = 0U; po = &plain; }
        SpTIRValue a = 0U, b = 0U, r = 0U;
        if (po->native && (po->op == OP_CALL_SPREAD || po->op == OP_INVOKE_SPREAD)) {   /* a list whose length is known: the call with its elements */
            const VObj *lv = depth > 0U && nvobj != 0U ? trace_vobj_find(vobj, nvobj, stack[depth - 1U]) : NULL;
            const unsigned n = lv != NULL && lv->arr == 1 ? po->arg + lv->nf : 0U;
            if (n < 1U || n > (po->op == OP_CALL_SPREAD ? 3U : 2U) || depth - 1U + lv->nf > stack_capacity) { why = "spread call of a native function"; goto done; }
            depth--;
            for (unsigned k = 0U; k < lv->nf; k++) stack[depth++] = lv->fv[k];
            plain = *po;
            plain.op = (uint8_t)(po->op == OP_CALL_SPREAD ? OP_CALL : OP_INVOKE);
            plain.arg = (uint16_t)n;
            po = &plain;
        }
        unsigned bop = po->op;
        if (bop == OP_JUMP_IF_FALSE || bop == OP_JUMP_IF_TRUE || bop == OP_JUMP_IF_FALSE_OR_POP || bop == OP_JUMP_IF_TRUE_OR_POP || bop == OP_NOT) {
            /* a value that is no bool: its type settles its truth */
            const SpTIRValue c = depth > 0U ? stack[depth - 1U] : 0U;
            if (c != 0U && ir->value_types[c] != SP_TIR_T_BOOL && trace_ir_runtime_type(ir, c) != UINT8_MAX) {
                int truth = trace_ir_runtime_type(ir, c) != (uint8_t)T_NIL;
                for (unsigned k = 0U; k < ntg; k++) if (tg_v[k] == c && tg_k[k] == 2U) truth = 0;
                if (bop == OP_NOT) {
                    if (nknown >= 64U || !sp_tir_emit_const_bool(ir, !truth, &r)) goto done;
                    known_v[nknown] = r; known_t[nknown] = (uint8_t)(truth ? 2 : 1); nknown++;
                    stack[depth - 1U] = r;
                    continue;
                }
                {
                    const int orpop = bop == OP_JUMP_IF_FALSE_OR_POP || bop == OP_JUMP_IF_TRUE_OR_POP;
                    const int jumps = (bop == OP_JUMP_IF_TRUE || bop == OP_JUMP_IF_TRUE_OR_POP) ? truth : !truth;
                    if (flip_next) { why = "conditional block: settled condition"; goto done; }
                    if (po->pred == 1U) { psettled = jumps ? 2 : 1; depth--; continue; }
                    if (jumps != (po->taken != 0U)) { why = "branch contradicts an earlier guard"; goto done; }
                    if (!orpop || !po->taken) depth--;
                    continue;
                }
            }
        }
        if (po->tinv != 0U) {
            if (bop == OP_GET_MEMBER) {
                ntinv = po->tinv - 1U;
                if (depth < ntinv + 1U) goto done;
                for (unsigned k = ntinv; k > 0U; k--) tinv_args[k - 1U] = stack[--depth];
            } else {
                if (depth + ntinv > stack_capacity) goto done;
                for (unsigned k = 0U; k < ntinv; k++) stack[depth++] = tinv_args[k];
            }
        }
        if (bop == OP_GET_MEMBER || bop == OP_SET_MEMBER) {   /* t.name of a table is t["name"] */
            const unsigned at = bop == OP_SET_MEMBER ? 2U : 1U;
            const SpTIRValue o = depth >= at ? stack[depth - at] : 0U;
            const VObj *vo = o != 0U && nvobj != 0U ? trace_vobj_find(vobj, nvobj, o) : NULL;
            if (o != 0U && ((vo != NULL && vo->arr == 2) || (vo == NULL && ir->value_types[o] == SP_TIR_T_REF && trace_ir_runtime_type(ir, o) == (uint8_t)T_TABLE))) {
                const SpValue nmv = po->proto->consts[po->arg];
                if (depth >= stack_capacity || !trace_pin(nmv) || !sp_tir_emit_const_ref(ir, (uint8_t)T_STRING, (uint64_t)(uintptr_t)AS_STR(nmv), &r) ||
                    r >= (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) goto done;
                skey[r] = AS_STR(nmv);
                if (at == 2U) { stack[depth] = stack[depth - 1U]; stack[depth - 1U] = r; } else stack[depth] = r;
                depth++;
                bop = at == 2U ? OP_SET_INDEX : OP_GET_INDEX;
            }
        }
        if (po->callee != NULL && (bop == OP_GET_INDEX || bop == OP_SET_INDEX)) {   /* o[k] / o[k] = v through the class's hook: as INVOKE */
            const unsigned hn = bop == OP_SET_INDEX ? 3U : 2U;
            const uint32_t vlim = (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U;
            const SInstance *h;
            const SClass *kc;
            const SFunc *hf;
            if (depth < hn) goto done;
            depth -= hn;
            a = stack[depth];
#if SP_JIT_X86
            if (hn == 3U && g_tvm->lua && ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE) {   /* the function a metatable has in __newindex */
                const SFunc *nf = NULL;
                SpTIRValue ff = 0U;
                b = stack[depth + 1U];
                if (blvl >= TRACE_LVL_MAX || a >= TRACE_LIM || b >= TRACE_LIM || thint[a] == NULL || skey[b] == NULL || trace_vobj_find(vobj, nvobj, a) != NULL || !trace_lacks(ir, &tes, thint[a], a, skey[b]) ||
                    trace_metamethod(ir, &gs, &tes, &fs, &mts, NULL, thint[a], a, g_tvm->lua_names[1], po->callee, &nf, &ff) <= 0) { why = "__newindex function: of what"; goto done; }
                blvl++;
                ffn[blvl] = ff; ffh[blvl] = nf; fbase[blvl] = depth; fctor[blvl] = 0U; fdrop[blvl] = 1U;
                memset(fl[blvl], 0, sizeof fl[blvl]);
                for (unsigned k = 0U; k < hn; k++) fl[blvl][k] = stack[depth + k];
                continue;
            }
#endif
            h = a < vlim ? ihint[a] : NULL;
            kc = h != NULL ? h->cls : (a < vlim ? khint[a] : NULL);
            { const VObj *vo = trace_vobj_find(vobj, nvobj, a); if (vo != NULL) kc = vo->cls; }
            hf = kc != NULL ? class_op_hook(kc, (int)bop) : NULL;
            if (blvl >= TRACE_LVL_MAX || hf == NULL || hf->proto != po->callee || ir->value_types[a] != SP_TIR_T_REF || trace_ir_runtime_type(ir, a) != (uint8_t)T_INSTANCE) {
                why = "index hook of an unknown class"; goto done;
            }
            if (h != NULL && !trace_guard_once(ir, &gs, 0, a, (uint64_t)(uintptr_t)h->cls)) goto done;
            blvl++;
            ffn[blvl] = 0U; ffh[blvl] = hf; fbase[blvl] = depth; fctor[blvl] = 0U; fdrop[blvl] = (uint8_t)(hn == 3U);
            memset(fl[blvl], 0, sizeof fl[blvl]);
            for (unsigned k = 0U; k < hn; k++) fl[blvl][k] = stack[depth + k];
            continue;
        }
        inrange = 0;
        if (po->inner || bop == OP_RANGE_PREP || bop == OP_FOR_PREP) {   /* an inner loop, unrolled as often as it went round */
#define LSLOT(Q) (*(blvl > 0U ? &fl[blvl][(Q)] : &current[(Q)]))
            const unsigned sl = po->arg;
            int64_t c0 = 0, c1 = 0, c2 = 0;
            for (size_t k = 0U; k < ir->count && bop != OP_RANGE_PREP && bop != OP_RANGE_NEXT; k++)
                if (ir->inst[k].op == SP_TIR_ASTORE && ((ir->inst[k].imm & 3U) == 1U || (ir->inst[k].imm & 0x1000U))) { why = "inner for-in after the length of an array changed"; goto done; }
            if (bop == OP_RANGE_PREP || bop == OP_FOR_PREP) {
                unsigned turns = 0U, ended = 0U;
                for (unsigned j = i + 1U; j < np && path[j].lvl >= po->lvl && !ended; j++) {
                    if (path[j].lvl != po->lvl || path[j].arg != po->arg) continue;
                    if (path[j].op == po->op) break;
                    if (!path[j].inner) continue;
                    if (path[j].taken) ended = 1U; else turns++;
                }
                if (bop == OP_RANGE_PREP) {
                    if (depth < 3U) goto done;
                    depth -= 3U;
                    for (unsigned k = 0U; k < 3U; k++)
                        if (ir->value_types[stack[depth + k]] != SP_TIR_T_I64 || trace_ir_runtime_type(ir, stack[depth + k]) != (uint8_t)T_INT) { why = "inner range: arguments"; goto done; }
                    if (!trace_const_i64(ir, stack[depth + 2U], &c2) || c2 == 0) { why = "inner range: step"; goto done; }
                    for (unsigned k = 0U; k < 3U; k++) LSLOT(sl + k) = stack[depth + k];
                    if (trace_const_i64(ir, stack[depth], &c0) && c0 > -(INT64_C(1) << 40) && c0 < (INT64_C(1) << 40) && c2 > -(INT64_C(1) << 20) && c2 < (INT64_C(1) << 20)) {
                        /* from a constant: the whole loop is settled by at most two comparisons of its end */
                        const int64_t last = c0 + ((int64_t)turns - 1) * c2, end = c0 + (int64_t)turns * c2;
                        const SpTIRValue stop = stack[depth + 1U];
                        const SpTIROp cmp = c2 > 0 ? SP_TIR_ICMP_GT : SP_TIR_ICMP_LT;
                        if (trace_const_i64(ir, stop, &c1)) {
                            if ((turns != 0U && !(c2 > 0 ? last < c1 : last > c1)) || (ended && (c2 > 0 ? end < c1 : end > c1))) { why = "inner range: turns"; goto done; }
                        } else if ((turns != 0U && !trace_guard_cmp_k(ir, cmp, stop, last, 1, i + 1U)) || (ended && !trace_guard_cmp_k(ir, cmp, stop, end, 0, i + 1U))) goto done;
                    }
                } else {
                    const VObj *av;
                    if (depth < 1U) goto done;
                    a = stack[--depth];
#if SP_JIT_X86
                    if (ipairs_at == i) {   /* t[1] .. t[turns], and nothing behind them */
                        SpTIRValue cnt;
                        const VObj *const lv = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a) : NULL;
                        if (lv != NULL) {   /* a list this iteration made: its length is known */
                            if (lv->arr != 3 || turns > lv->nf || (ended && turns != lv->nf) || !sp_tir_emit_const_i64(ir, 0, &b) || !sp_tir_emit_const_i64(ir, LUA_FOR_IPAIRS, &r)) { why = "inner ipairs: turns"; goto done; }
                        } else if (tes.grown || (ended ? thint[a]->nent != (int64_t)turns : thint[a]->nent < (int64_t)turns)) { why = "inner ipairs: other entries"; goto done; }
                        else if (!sp_tir_emit_tcount(ir, a, &cnt) || !trace_guard_cmp_k(ir, ended ? SP_TIR_ICMP_EQ : SP_TIR_ICMP_GE, cnt, (int64_t)turns, 1, i + 1U) ||
                            !sp_tir_emit_const_i64(ir, 0, &b) || !sp_tir_emit_const_i64(ir, LUA_FOR_IPAIRS, &r)) goto done;
                        LSLOT(sl) = a; LSLOT(sl + 1U) = b; LSLOT(sl + 2U) = r;
                        goto prepared;
                    }
#endif
                    if (ir->value_types[a] != SP_TIR_T_REF || trace_ir_runtime_type(ir, a) != (uint8_t)T_ARRAY) { why = "inner for-in: not an array"; goto done; }
                    if (!sp_tir_emit_const_i64(ir, 0, &b)) goto done;
                    av = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a) : NULL;
                    if (av != NULL) {
                        if (av->arr != 1 || turns > av->nf || (ended && turns != av->nf)) { why = "inner for-in: turns"; goto done; }
                    } else {
                        SpTIRValue ln = 0U;
                        for (size_t k = 0U; k < ir->count && ln == 0U; k++) if (ir->inst[k].op == SP_TIR_ALEN && ir->inst[k].a == a && ir->inst[k].aux == 0U) ln = ir->inst[k].dst;
                        if (ln == 0U && !sp_tir_emit_alen(ir, a, &ln)) goto done;
                        if (ended ? !trace_guard_cmp_k(ir, SP_TIR_ICMP_EQ, ln, (int64_t)turns, 1, i + 1U)
                                  : (turns != 0U && !trace_guard_cmp_k(ir, SP_TIR_ICMP_GE, ln, (int64_t)turns, 1, i + 1U))) goto done;
                    }
                    LSLOT(sl) = a; LSLOT(sl + 1U) = b; LSLOT(sl + 2U) = b;
                }
#if SP_JIT_X86
            prepared:
#endif
                for (unsigned k = 0U; k < 3U && blvl == 0U; k++)
                    if (used[sl + k] && (ir->value_types[current[sl + k]] != ir->value_types[phi[sl + k]] || trace_ir_runtime_type(ir, current[sl + k]) != SLOTV(sl + k).type || kmask[sl + k])) { why = "inner loop: a state slot changes type"; goto done; }
                stored = 1;
                continue;
            }
            if (!LSLOT(sl) || !LSLOT(sl + 1U) || !LSLOT(sl + 2U)) { why = "inner loop: entered before the traced iteration"; goto done; }
            if (bop == OP_RANGE_NEXT) {
                const SpTIRValue cv = LSLOT(sl), stop = LSLOT(sl + 1U);
                if (!trace_const_i64(ir, LSLOT(sl + 2U), &c2)) goto done;
                if (trace_const_i64(ir, cv, &c0)) {
                    if (po->taken) continue;
                    stack[depth++] = cv;
                    if (__builtin_add_overflow(c0, c2, &c1) || !sp_tir_emit_const_i64(ir, c1, &r)) goto done;
                } else {
                    if (!sp_tir_emit_binary(ir, c2 > 0 ? SP_TIR_ICMP_LT : SP_TIR_ICMP_GT, cv, stop, &r) ||
                        !sp_tir_emit_guard(ir, r, i + 1U, SP_TIR_GUARD_DEOPT | (po->taken ? (unsigned)SP_TIR_GUARD_INVERT : 0U))) goto done;
                    if (po->taken) continue;
                    if (depth >= stack_capacity) goto done;
                    stack[depth++] = cv;
                    if (!sp_tir_emit_binary(ir, SP_TIR_IADD, cv, LSLOT(sl + 2U), &r)) goto done;
                    if (c2 == 1 || c2 == -1) ir->inst[ir->count - 1U].aux = 1U;   /* inside the bounds just tested: no overflow */
                }
                LSLOT(sl) = r;
                continue;
            }
            const int tab = trace_ir_runtime_type(ir, LSLOT(sl)) == (uint8_t)T_TABLE;
            if (tab && tes.grown && (nvobj == 0U || trace_vobj_find(vobj, nvobj, LSLOT(sl)) == NULL)) { why = "inner ipairs: after a write"; goto done; }
            if (po->taken) continue;
            if (!trace_const_i64(ir, LSLOT(sl + 1U), &c0) || !sp_tir_emit_const_i64(ir, c0 + 1, &r) || depth + 3U > stack_capacity) goto done;
            b = LSLOT(sl + 1U);
            LSLOT(sl + 1U) = r;
            if (po->nvars == 2U) {   /* (a constant of its own: the one that indexes may move out of the loop) */
                if (!sp_tir_emit_const_i64(ir, c0 + tab, &r)) goto done;
                stack[depth++] = r;
            }
            stack[depth++] = LSLOT(sl);
            if (tab && !sp_tir_emit_const_i64(ir, c0 + 1, &b)) goto done;
            stack[depth++] = b;
            bop = OP_GET_INDEX;
            inrange = !tab;
#undef LSLOT
        }
        why_op = bop;
        switch (bop) {
        case OP_JUMP: case OP_NOP: break;
        case OP_LOAD_LOCAL:
            if (blvl > 0U && !po->mod) {
                if (depth >= stack_capacity) goto done;
                if (!fl[blvl][po->arg]) {
                    /* a callee's own local that nothing has set yet is nil: when only its truth is asked (`if flag:`, the constructor's
                     * "super called twice" guard) it is a false constant */
                    if (i + 1U >= np || (path[i + 1U].op != OP_JUMP_IF_FALSE && path[i + 1U].op != OP_JUMP_IF_TRUE) ||
                        !sp_tir_emit_const_bool(ir, 0, &r)) goto done;
                    stack[depth++] = r;
                    break;
                }
                stack[depth++] = fl[blvl][po->arg];
                break;
            }
            if (depth >= stack_capacity || !current[po->arg]) goto done;
            if (kmask[po->arg]) {   /* the constant is made where it is used: a constant before the loop label would have to survive in its register */
                if (!sp_tir_emit_const_i64(ir, SLOTV(po->arg).as.i, &r)) goto done;
                stack[depth++] = r;
                break;
            }
            stack[depth++] = current[po->arg];
            break;
        case OP_STORE_LOCAL:
            if (depth == 0U) goto done;
            if (po->pred == 2U) {   /* `if cond: x = v`: x = x + (v - x) * cond, no branch */
                const int own = blvl > 0U && !po->mod;   /* a local of the inlined callee */
                const SpTIRValue old = own ? fl[blvl][po->arg] : current[po->arg], nv = stack[depth - 1U];
                SpTIRValue diff, bi, prod, sel;
                if (!old || (po->mod && !used[po->arg]) || ir->value_types[old] != SP_TIR_T_I64 || ir->value_types[nv] != SP_TIR_T_I64 ||
                    trace_ir_runtime_type(ir, old) != (uint8_t)T_INT || trace_ir_runtime_type(ir, nv) != (uint8_t)T_INT ||
                    (nvobj != 0U && trace_vobj_find(vobj, nvobj, nv) != NULL)) { why = "conditional local update: not an integer"; goto done; }
                const SpTIRInst *last = &ir->inst[ir->count - 1U];
                if (last->dst == nv && nv == ir->nvalues && (last->op == SP_TIR_IADD || last->op == SP_TIR_ISUB) && last->a == old && last->b != old) {   /* x += k: x = x + k * cond */
                    const SpTIROp aop = last->op;
                    const SpTIRValue k = last->b;
                    int one = 0;
                    for (size_t q = ir->count; q-- > 0U;) if (ir->inst[q].dst == k) { one = ir->inst[q].op == SP_TIR_CONST_I64 && ir->inst[q].imm == 1U; break; }
                    ir->count--; ir->nvalues--;
                    if (!sp_tir_emit_unary(ir, SP_TIR_B2I, pcond, &bi)) goto done;
                    prod = bi;
                    if ((!one && !sp_tir_emit_binary(ir, SP_TIR_IMUL, k, bi, &prod)) || !sp_tir_emit_binary(ir, aop, old, prod, &sel)) goto done;
                } else
                if (!sp_tir_emit_binary(ir, SP_TIR_ISUB, nv, old, &diff) || !sp_tir_emit_unary(ir, SP_TIR_B2I, pcond, &bi) ||
                    !sp_tir_emit_binary(ir, SP_TIR_IMUL, diff, bi, &prod) || !sp_tir_emit_binary(ir, SP_TIR_IADD, old, prod, &sel)) goto done;
                stack[depth - 1U] = sel;
            }
            if (blvl > 0U && !po->mod) { fl[blvl][po->arg] = stack[--depth]; stored = 1; break; }
            if (nvobj != 0U && trace_vobj_find(vobj, nvobj, stack[depth - 1U]) != NULL && !(cand != NULL && cand[po->arg])) {
                if ((po->mod || used[po->arg]) && !trace_vobj_real(ir, vobj, nvobj, stack[depth - 1U])) { why = "a sunk object escapes into a slot"; goto done; }   /* a body-local slot may hold one: it is dead at the header, and no exit stores it */
            }
            current[po->arg] = stack[--depth];
            if (!used[po->arg]) { stored = 1; break; }   /* a body-local slot: dead at the header, nothing to keep */
            if (ir->value_types[current[po->arg]] != ir->value_types[phi[po->arg]] ||
                trace_ir_runtime_type(ir, current[po->arg]) != SLOTV(po->arg).type) { why = "a local changes type"; goto done; }
            stored = 1;
            break;
        case OP_SMALLINT:
            if (depth >= stack_capacity || !sp_tir_emit_const_i64(ir, (int64_t)(int16_t)po->arg, &r)) goto done;
            stack[depth++] = r;
            break;
        case OP_CONST:
            if (depth >= stack_capacity) goto done;
            if (po->proto->consts[po->arg].type == T_STRING) {
                if (!trace_pin(po->proto->consts[po->arg]) || !sp_tir_emit_const_ref(ir, (uint8_t)T_STRING, (uint64_t)(uintptr_t)AS_STR(po->proto->consts[po->arg]), &r) || r >= (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) goto done;
                skey[r] = AS_STR(po->proto->consts[po->arg]);
                stack[depth++] = r;
                break;
            }
            if (po->proto->consts[po->arg].type == T_FLOAT ? !sp_tir_emit_const_f64(ir, po->proto->consts[po->arg].as.f, &r)
                                                           : !sp_tir_emit_const_i64(ir, po->proto->consts[po->arg].as.i, &r)) goto done;
            stack[depth++] = r;
            break;
        case OP_NIL:
            if (depth >= stack_capacity || !sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done;
            stack[depth++] = r;
            break;
        case OP_DEFER_CHECK: case OP_DEFER_MEMBER: {   /* what registering a deferred call checks: the function and the number of its arguments */
            const unsigned lim = (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U;
            const SFunc *df = NULL;
            uint8_t rt;
            int nargs = (int)po->arg;
            if (depth < (unsigned)po->arg + 1U || depth >= stack_capacity) goto done;
            a = stack[depth - 1U - po->arg];
            rt = trace_ir_runtime_type(ir, a);
            why = "defer: callee";
            if (po->op == OP_DEFER_CHECK) {
                df = a < lim ? fhint[a] : NULL;
                if (df == NULL || !sp_callable_ok(df, nargs)) goto done;
                if (ir->value_types[a] == SP_TIR_T_REF && (rt != (uint8_t)T_FUNCTION || !trace_guard_fn(ir, &gs, a, df, 1))) goto done;
                break;
            }
            const SString *mn = AS_STR(po->proto->consts[po->target]);
            if (ir->value_types[a] != SP_TIR_T_REF) goto done;
            if (rt == (uint8_t)T_INSTANCE) {
                const SInstance *h = a < lim ? ihint[a] : NULL;
                const SClass *kc = h != NULL ? h->cls : a < lim ? khint[a] : NULL;
                SpValue mv;
                { const VObj *vo = trace_vobj_find(vobj, nvobj, a); if (vo != NULL) kc = vo->cls; }
                if (kc == NULL || table_get_sstr(kc->fields, mn, &mv) || !table_get_sstr(kc->methods, mn, &mv) || mv.type != T_FUNCTION ||
                    !sp_callable_ok(AS_FUNC(mv), nargs + 1)) goto done;
                if (h != NULL && !trace_guard_once(ir, &gs, 0, a, (uint64_t)(uintptr_t)h->cls)) goto done;
            } else if ((rt != (uint8_t)T_ARRAY && rt != (uint8_t)T_STRING) || !sp_invoke_method_exists(rt, mn->dp, mn->len)) goto done;
            why = NULL;
            if (!sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done;
            stack[depth++] = r;
            break;
        }
        case OP_LOAD_LINK:   /* a builtin function: a placeholder value that remembers which one */
            if (depth >= stack_capacity || !sp_tir_emit_const_i64(ir, 0, &r) || r >= (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) goto done;
            fhint[r] = AS_FUNC(g_tvm->links[po->arg]);
            stack[depth++] = r;
            break;
        case OP_TRUE: case OP_FALSE:
            if (depth >= stack_capacity || !sp_tir_emit_const_bool(ir, po->op == OP_TRUE, &r)) goto done;
            stack[depth++] = r;
            break;
        case OP_POP:
            if (skip_pop) { skip_pop = 0; break; }
            if (depth == 0U) goto done;
            depth--;
            break;
        case OP_DUP:
            if (depth == 0U || depth >= stack_capacity) goto done;
            stack[depth] = stack[depth - 1U]; depth++;
            break;
        case OP_DUP2:
            if (depth < 2U || (size_t)depth + 2U > stack_capacity) goto done;
            stack[depth] = stack[depth - 2U]; stack[depth + 1U] = stack[depth - 1U]; depth += 2U;
            break;
        case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_FLOOR_DIV: case OP_MOD: case OP_NEG: {
            SpTIRType ta, tb;
            int isf;
            if (depth < (po->op == OP_NEG ? 1U : 2U)) goto done;
            b = stack[--depth];
            a = po->op == OP_NEG ? b : stack[--depth];
            if (po->op == OP_NEG && po->callee == NULL) {
                if (ir->value_types[a] != SP_TIR_T_F64 && ir->value_types[a] != SP_TIR_T_I64) { why = "negation operand"; goto done; }
                if (!sp_tir_emit_unary(ir, ir->value_types[a] == SP_TIR_T_F64 ? SP_TIR_FNEG : SP_TIR_INEG, a, &r)) goto done;
                stack[depth++] = r;
                break;
            }
#if SP_JIT_X86
            if (po->callee != NULL && g_tvm->lua && po->callee->lua != 0U) {   /* a metatable's __add ... */
                const SFunc *hf = NULL;
                SpTIRValue fv;
                for (int side = 0; side < 2 && hf == NULL; side++) {
                    const SpTIRValue o = side ? b : a;
                    if (ir->value_types[o] != SP_TIR_T_REF || trace_ir_runtime_type(ir, o) != (uint8_t)T_TABLE) continue;
                    const int m = trace_metamethod(ir, &gs, &tes, &fs, &mts, trace_vobj_find(vobj, nvobj, o), o < TRACE_LIM ? thint[o] : NULL, o, lua_op_name(g_tvm, po->op), po->callee, &hf, &fv);
                    if (m < 0) break;
                }
                if (hf != NULL && blvl >= TRACE_LVL_MAX) hf = NULL;
                if (hf != NULL) { blvl++; ffn[blvl] = fv; ffh[blvl] = hf; fbase[blvl] = depth; fctor[blvl] = 0U; }
                if (hf == NULL) { why = "operator of a metatable"; goto done; }
                memset(fl[blvl], 0, sizeof fl[blvl]);
                fl[blvl][0] = a;
                if (po->callee->nparams > 1) fl[blvl][1] = b;
                break;
            }
#endif
            if (po->callee != NULL) {   /* the operator method of a's class: as INVOKE */
                const SInstance *h = a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? ihint[a] : NULL;
                const SClass *kc = h != NULL ? h->cls : (a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? khint[a] : NULL);
                const VObj *vo = trace_vobj_find(vobj, nvobj, a);
                const SFunc *hf;
                if (vo != NULL) kc = vo->cls;
                hf = kc != NULL ? class_op_hook(kc, po->op) : NULL;
                if (blvl >= TRACE_LVL_MAX || hf == NULL || hf->proto != po->callee || ir->value_types[a] != SP_TIR_T_REF || trace_ir_runtime_type(ir, a) != (uint8_t)T_INSTANCE) {
                    why = "operator method of an unknown class"; goto done;
                }
                if (h != NULL && !trace_guard_once(ir, &gs, 0, a, (uint64_t)(uintptr_t)h->cls)) goto done;
                blvl++;
                ffn[blvl] = 0U; ffh[blvl] = hf; fbase[blvl] = depth; fctor[blvl] = 0U;
                memset(fl[blvl], 0, sizeof fl[blvl]);
                fl[blvl][0] = a; fl[blvl][1] = b;
                break;
            }
            ta = ir->value_types[a]; tb = ir->value_types[b];
            if ((ta != SP_TIR_T_I64 && ta != SP_TIR_T_F64) || (tb != SP_TIR_T_I64 && tb != SP_TIR_T_F64)) { why = "non-numeric operands"; goto done; }
            if (po->op == OP_MOD && (ta == SP_TIR_T_F64 || tb == SP_TIR_T_F64)) {   /* num_fmod */
                SpTIRValue zero, q;
                if (ta == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, a, &a)) goto done;
                if (tb == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, b, &b)) goto done;
                if (!sp_tir_emit_const_f64(ir, 0.0, &zero)) goto done;
                if (g_tvm->lua) {   /* a - floor(a / b) * b; + 0.0: the sign of a zero, which the integer in between loses */
                    if (!sp_tir_emit_binary(ir, SP_TIR_FDIV, a, b, &q) || !sp_tir_emit_fcall(ir, SP_TIR_FFLOOR, 0U, 0U, q, &q) || !sp_tir_emit_unary(ir, SP_TIR_I2F, q, &q) ||
                        !sp_tir_emit_binary(ir, SP_TIR_FMUL, q, b, &q) || !sp_tir_emit_binary(ir, SP_TIR_FSUB, a, q, &r) || !sp_tir_emit_binary(ir, SP_TIR_FADD, r, zero, &r)) goto done;
                } else if (!sp_tir_emit_binary(ir, SP_TIR_FCMP_NE, b, zero, &q) || !sp_tir_emit_guard(ir, q, i + 1U, SP_TIR_GUARD_DEOPT) ||
                           !sp_tir_emit_ffcall(ir, SP_TIR_T_F64, (uint64_t)(uintptr_t)trace_fmod, 2U | 4U | 8U, a, b, &r)) goto done;
                stack[depth++] = r;
                break;
            }
            if (ta != tb || (po->op == OP_DIV && ta == SP_TIR_T_I64)) {
                /* an int mixed with a float (and int / int, which is a float division) is converted to double first, as the interpreter does */
                if (po->op != OP_ADD && po->op != OP_SUB && po->op != OP_MUL && po->op != OP_DIV) { why = "mixed int/float floor division"; goto done; }
                if (ta == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, a, &a)) goto done;
                if (tb == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, b, &b)) goto done;
                ta = tb = SP_TIR_T_F64;
            }
            isf = ta == SP_TIR_T_F64;
            if (po->op == OP_DIV ? !isf : (po->op == OP_FLOOR_DIV || po->op == OP_MOD) ? isf : 0) goto done;
            if (!sp_tir_emit_binary(ir,
                    po->op == OP_ADD ? (isf ? SP_TIR_FADD : SP_TIR_IADD) :
                    po->op == OP_SUB ? (isf ? SP_TIR_FSUB : SP_TIR_ISUB) :
                    po->op == OP_MUL ? (isf ? SP_TIR_FMUL : SP_TIR_IMUL) :
                    po->op == OP_DIV ? SP_TIR_FDIV : po->op == OP_FLOOR_DIV ? SP_TIR_IDIV : SP_TIR_IMOD, a, b, &r)) goto done;
            stack[depth++] = r;
            break;
        }
        case OP_POW: {   /* only x ** 2 with a literal 2: the square is x * x (exact for a float; the int form deoptimises on overflow) */
            const SpTIRInst *def = NULL;
            if (depth < 2U) goto done;
            b = stack[--depth]; a = stack[--depth];
            for (size_t k = ir->count; k > 0U; k--)
                if (ir->inst[k - 1U].dst == b) { def = &ir->inst[k - 1U]; break; }
            if (!def || def->op != SP_TIR_CONST_I64 || def->imm != 2U) {
                if ((ir->value_types[a] != SP_TIR_T_F64 && ir->value_types[b] != SP_TIR_T_F64) || (ir->value_types[a] != SP_TIR_T_F64 && ir->value_types[a] != SP_TIR_T_I64) ||
                    (ir->value_types[b] != SP_TIR_T_F64 && ir->value_types[b] != SP_TIR_T_I64)) { why = "power other than ** 2"; goto done; }
                if ((ir->value_types[a] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, a, &a)) || (ir->value_types[b] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, b, &b)) ||
                    !sp_tir_emit_ffcall(ir, SP_TIR_T_F64, (uint64_t)(uintptr_t)trace_pow, 2U | 4U | 8U, a, b, &r)) goto done;
                stack[depth++] = r;
                break;
            }
            if (ir->value_types[a] != SP_TIR_T_I64 && ir->value_types[a] != SP_TIR_T_F64) { why = "non-numeric operands"; goto done; }
            if (!sp_tir_emit_binary(ir, ir->value_types[a] == SP_TIR_T_F64 ? SP_TIR_FMUL : SP_TIR_IMUL, a, a, &r)) goto done;
            stack[depth++] = r;
            break;
        }
        case OP_BAND: case OP_BOR: case OP_BXOR: case OP_SHL: case OP_SHR:
            if (depth < 2U) goto done;
            b = stack[--depth]; a = stack[--depth];
            if (ir->value_types[a] != SP_TIR_T_I64 || ir->value_types[b] != SP_TIR_T_I64) { why = "bit operation on a non-integer"; goto done; }
            if (!sp_tir_emit_binary(ir,
                    po->op == OP_BAND ? SP_TIR_IAND : po->op == OP_BOR ? SP_TIR_IOR : po->op == OP_BXOR ? SP_TIR_IXOR :
                    po->op == OP_SHL ? SP_TIR_ISHL : SP_TIR_ISHR, a, b, &r)) goto done;
            stack[depth++] = r;
            break;
        case OP_NOT:   /* `not c` feeding a branch: the branch tests the other direction */
            if (depth == 0U || ir->value_types[stack[depth - 1U]] != SP_TIR_T_BOOL) { why = "not of another type"; goto done; }
            if (i + 1U >= np || (path[i + 1U].op != OP_JUMP_IF_FALSE && path[i + 1U].op != OP_JUMP_IF_TRUE)) {   /* x = not x */
                if (!sp_tir_emit_unary(ir, SP_TIR_B2I, stack[depth - 1U], &a) || !sp_tir_emit_const_i64(ir, 0, &b) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, a, b, &r)) goto done;
                stack[depth - 1U] = r;
                break;
            }
            if (!SP_JIT_X86 && path[i + 1U].pred == 1U) { why = "not outside a plain branch"; goto done; }
            flip_next = 1;
            break;
        case OP_TEST_ARRAY: case OP_TEST_HAS: {   /* a pattern of `match`: is it an array of n elements, does it have a field / key */
            const uint32_t vlim = (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U;
            const VObj *vo;
            uint8_t rt;
            int has = 0;
            if (depth == 0U) goto done;
            a = stack[--depth];
            vo = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a) : NULL;
            rt = ir->value_types[a] == SP_TIR_T_REF ? trace_ir_runtime_type(ir, a) : (uint8_t)T_INT;
            if (vo != NULL) {
                if (po->op == OP_TEST_ARRAY) has = vo->arr == 1 && vo->nf == po->arg;
                else if (vo->arr == 0) has = table_find_sstr(vo->cls->fields, AS_STR(po->proto->consts[po->arg])) >= 0;
                else for (unsigned q = 0U; vo->arr == 2 && q < vo->nf; q++) has |= vo->key[q] == AS_STR(po->proto->consts[po->arg]);
            } else if (rt == UINT8_MAX) {
                why = "pattern test of an unknown type"; goto done;
            } else if (po->op == OP_TEST_ARRAY) {
                if (rt == (uint8_t)T_ARRAY) {
                    if (array_stored || !sp_tir_emit_alen(ir, a, &b) || !sp_tir_emit_const_i64(ir, po->arg, &r) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, b, r, &r)) { why = "array length after a write"; goto done; }
                    stack[depth++] = r;
                    break;
                }
            } else if (rt == (uint8_t)T_INSTANCE) {
                const SInstance *h = a < vlim ? ihint[a] : NULL;
                const SClass *kc = h != NULL ? h->cls : (a < vlim ? khint[a] : NULL);
                if (kc == NULL || (h != NULL && !trace_guard_once(ir, &gs, 0, a, (uint64_t)(uintptr_t)kc))) { why = "pattern test of an unknown class"; goto done; }
                has = table_find_sstr(kc->fields, AS_STR(po->proto->consts[po->arg])) >= 0;
            } else if (rt == (uint8_t)T_TABLE) {
#if SP_JIT_X86
                const SpValue kv = po->proto->consts[po->arg];
                const STable *th = a < vlim ? thint[a] : NULL;
                uint32_t te;
                if (th == NULL || !trace_pin(kv)) { why = "pattern test: unknown table"; goto done; }
                has = table_find_sstr(th, AS_STR(kv)) >= 0;
                if (has ? !trace_tent(ir, &tes, th, a, AS_STR(kv), &te, &b) : !trace_lacks(ir, &tes, th, a, AS_STR(kv))) { why = "pattern test: key"; goto done; }
#else
                why = "pattern test of a table"; goto done;
#endif
            }
            if (nknown >= 64U || !sp_tir_emit_const_bool(ir, has, &r)) goto done;
            known_v[nknown] = r; known_t[nknown] = (uint8_t)(has ? 1 : 2); nknown++;
            stack[depth++] = r;
            break;
        }
        case OP_BNOT: {
            SpTIRValue ones;
            if (depth == 0U) goto done;
            a = stack[--depth];
            if (ir->value_types[a] != SP_TIR_T_I64 || !sp_tir_emit_const_i64(ir, -1, &ones) ||
                !sp_tir_emit_binary(ir, SP_TIR_IXOR, a, ones, &r)) goto done;
            stack[depth++] = r;
            break;
        }
        case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
            cmp_op = po->op;
        compare: {
            SpTIROp cmp;
            SpTIRType ta, tb;
            if (depth < 2U) goto done;
            b = stack[--depth]; a = stack[--depth];
            ta = ir->value_types[a]; tb = ir->value_types[b];
            if (cmp_op == OP_EQ || cmp_op == OP_NE) {   /* `v == nil` where v came from a table read: settled by what the recording saw */
                int tk = 0;
                const int an = ta == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_NIL, bn = tb == SP_TIR_T_REF && trace_ir_runtime_type(ir, b) == (uint8_t)T_NIL;
                if (an || bn) {
                    const SpTIRValue o = an ? b : a;
                    for (unsigned k = 0U; k < ntg; k++) if (tg_v[k] == o) tk = tg_k[k];
                    if (tk == 0) { const uint8_t rt = trace_ir_runtime_type(ir, o); if (rt != UINT8_MAX) tk = rt == (uint8_t)T_NIL ? 2 : 1; }   /* its type was checked where it was loaded */
                    if (tk == 0) { why = "nil comparison of an unknown value"; goto done; }
                    {
                        const int isnil = tk == 2;
                        const int truth = cmp_op == OP_EQ ? isnil : !isnil;
                        if (!sp_tir_emit_const_bool(ir, truth, &r)) goto done;
                        if (nknown < 64U) { known_v[nknown] = r; known_t[nknown] = (uint8_t)(truth ? 1 : 2); nknown++; }
                        stack[depth++] = r;
                        break;
                    }
                }
            }
            if (ta == SP_TIR_T_REF && tb == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_STRING && trace_ir_runtime_type(ir, b) == (uint8_t)T_STRING) {   /* strings: a call, then a comparison of its result with 0 */
                const int eq = cmp_op == OP_EQ || cmp_op == OP_NE;
                SpTIRValue zero, c;
                if (eq && a < TRACE_LIM && b < TRACE_LIM && skey[a] != NULL && skey[b] != NULL) {   /* both texts are known: type(x) == "table" */
                    const int truth = value_eq(v_obj(T_STRING, (Obj *)(uintptr_t)skey[a]), v_obj(T_STRING, (Obj *)(uintptr_t)skey[b])) == (cmp_op == OP_EQ);
                    if (!sp_tir_emit_const_bool(ir, truth, &r)) goto done;
                    if (nknown < 64U) { known_v[nknown] = r; known_t[nknown] = (uint8_t)(truth ? 1 : 2); nknown++; }
                    stack[depth++] = r;
                    break;
                }
                if (a < TRACE_LIM && b < TRACE_LIM && (skey[a] == NULL || skey[b] == NULL)) {   /* single characters: their bytes */
                    SpTIRValue ca, cb;
                    const int ka = trace_char_of(ir, a, skey[a], &ca), kb = ka != 0 ? trace_char_of(ir, b, skey[b], &cb) : 0;
                    if (ka > 0 && kb > 0) {
                        if (!trace_cmp_ir(cmp_op, 0, &cmp) || !sp_tir_emit_binary(ir, cmp, ca, cb, &r)) goto done;
                        stack[depth++] = r;
                        break;
                    }
                    if (eq && ka != 0 && kb != 0) {   /* another length */
                        const int truth = cmp_op == OP_NE;
                        if (!sp_tir_emit_const_bool(ir, truth, &r)) goto done;
                        if (nknown < 64U) { known_v[nknown] = r; known_t[nknown] = (uint8_t)(truth ? 1 : 2); nknown++; }
                        stack[depth++] = r;
                        break;
                    }
                }
                if (!sp_tir_emit_ffcall(ir, SP_TIR_T_I64, eq ? (uint64_t)(uintptr_t)trace_streq : (uint64_t)(uintptr_t)trace_strcmp, 2U | SP_TIR_FF_REF | (eq ? SP_TIR_FF_STREQ : 0U), a, b, &c) ||
                    !sp_tir_emit_const_i64(ir, 0, &zero) || !trace_cmp_ir(eq ? (cmp_op == OP_EQ ? OP_NE : OP_EQ) : cmp_op, 0, &cmp) || !sp_tir_emit_binary(ir, cmp, c, zero, &r)) goto done;
                stack[depth++] = r;
                break;
            }
            if ((cmp_op == OP_EQ || cmp_op == OP_NE) && (ta == SP_TIR_T_REF || tb == SP_TIR_T_REF)) {   /* other types: never equal; the same: one object or not */
                const uint8_t ra = ta == SP_TIR_T_REF ? trace_ir_runtime_type(ir, a) : ta == SP_TIR_T_BOOL ? (uint8_t)T_BOOL : (uint8_t)T_INT,
                              rb = tb == SP_TIR_T_REF ? trace_ir_runtime_type(ir, b) : tb == SP_TIR_T_BOOL ? (uint8_t)T_BOOL : (uint8_t)T_INT;
                if (ra == UINT8_MAX || rb == UINT8_MAX) { why = "comparison: operand types"; goto done; }
                if (ra != rb) {
                    const int truth = cmp_op == OP_NE;
                    if (!sp_tir_emit_const_bool(ir, truth, &r)) goto done;
                    if (nknown < 64U) { known_v[nknown] = r; known_t[nknown] = (uint8_t)(truth ? 1 : 2); nknown++; }
                    stack[depth++] = r;
                    break;
                }
                if (trace_vobj_find(vobj, nvobj, a) != NULL || trace_vobj_find(vobj, nvobj, b) != NULL) { why = "comparison of an object made here"; goto done; }
                if (ra == (uint8_t)T_TABLE || ra == (uint8_t)T_INSTANCE || ra == (uint8_t)T_FUNCTION || ra == (uint8_t)T_ARRAY) {
                    SpTIRValue zero, k, d;
                    if (ra == (uint8_t)T_INSTANCE && !g_tvm->lua) { why = "comparison: operand types"; goto done; }
                    if (ra == (uint8_t)T_ARRAY) { why = "comparison: operand types"; goto done; }
                    int plain_eq = ra != (uint8_t)T_TABLE;   /* one object or not: nothing else decides */
#if SP_JIT_X86
                    if (!plain_eq && a < TRACE_LIM && b < TRACE_LIM && thint[a] != NULL && thint[b] != NULL && thint[a]->meta != NULL && thint[b]->meta != NULL)   /* two metatables: one without __eq settles it */
                        for (int side = 0; side < 2 && !plain_eq; side++) {
                            const SpTIRValue o = side ? b : a;
                            STable *mt;
                            SpTIRValue mv;
                            if (table_find_sstr(thint[o]->meta, lua_op_name(g_tvm, OP_EQ)) >= 0) continue;
                            if (!trace_metatable(ir, &gs, NULL, thint[o], o, &mts, &mt, &mv) || !trace_lacks(ir, &tes, mt, mv, lua_op_name(g_tvm, OP_EQ))) { why = "comparison: metatable"; goto done; }
                            plain_eq = 1;
                        }
                    if (plain_eq && a != b) {   /* the branch behind it says how it came out */
                        size_t q = i + 1U;
                        while (q < np && path[q].op == OP_RETURN) q++;
                        const unsigned bo = q < np ? path[q].op : (unsigned)OP_NOP;
                        const int on = bo == OP_JUMP_IF_TRUE || bo == OP_JUMP_IF_TRUE_OR_POP, off = bo == OP_JUMP_IF_FALSE || bo == OP_JUMP_IF_FALSE_OR_POP;
                        if ((on || off) && path[q].pred == 0U && po->pred == 0U && nknown < 64U) {
                            const int truth = on ? path[q].taken != 0U : path[q].taken == 0U;
                            if (!((cmp_op == OP_EQ) == truth ? sp_tir_emit_eqguard(ir, a, b) : sp_tir_emit_neguard(ir, a, b)) || !sp_tir_emit_const_bool(ir, truth, &r)) goto done;
                            known_v[nknown] = r; known_t[nknown] = (uint8_t)(truth ? 1 : 2); nknown++;
                            stack[depth++] = r;
                            break;
                        }
                    }
#endif
                    if (!sp_tir_emit_ffcall(ir, SP_TIR_T_I64, !plain_eq ? (uint64_t)(uintptr_t)trace_tab_eq : (uint64_t)(uintptr_t)trace_same, 2U | SP_TIR_FF_REF, a, b, &k) || !sp_tir_emit_const_i64(ir, 0, &zero)) goto done;
                    if (!plain_eq && (!sp_tir_emit_binary(ir, SP_TIR_ICMP_GE, k, zero, &d) || !sp_tir_emit_guard(ir, d, i + 1U, SP_TIR_GUARD_DEOPT))) goto done;   /* < 0: __eq decides */
                    if (!sp_tir_emit_binary(ir, cmp_op == OP_EQ ? SP_TIR_ICMP_NE : SP_TIR_ICMP_EQ, k, zero, &r)) goto done;
                    stack[depth++] = r;
                    break;
                }
            }
            size_t nx = i + 1U;   /* the branch the comparison is for, if it is one: `return a < b` of an inlined function comes to it through its caller */
            while (nx < np && path[nx].op == OP_RETURN) nx++;
            const int branch = nx < np && (path[nx].op == OP_JUMP_IF_FALSE || path[nx].op == OP_JUMP_IF_TRUE || path[nx].op == OP_JUMP_IF_FALSE_OR_POP || path[nx].op == OP_JUMP_IF_TRUE_OR_POP);
            if ((ta == SP_TIR_T_F64 && tb == SP_TIR_T_I64) || (ta == SP_TIR_T_I64 && tb == SP_TIR_T_F64)) {   /* an int beside a float: as floats, which is exact for a small int */
                SpTIRValue *const iv = ta == SP_TIR_T_I64 ? &a : &b, zero, c;
                int64_t k = 0;
                if (trace_const_i64(ir, *iv, &k)) {
                    if (k > (INT64_C(1) << 53) || k < -(INT64_C(1) << 53)) { why = "comparison of a float with a large integer"; goto done; }
                    if (!sp_tir_emit_const_f64(ir, (double)k, iv)) goto done;
                } else {
                    if (!sp_tir_emit_ffcall(ir, SP_TIR_T_I64, (uint64_t)(uint32_t)(-(INT32_C(1) << 30)) << 32 | (uint64_t)(uint32_t)INT32_MAX, 1U | SP_TIR_FF_RANGE, *iv, 0U, &c) ||
                        !sp_tir_emit_const_i64(ir, 0, &zero) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, c, zero, &c) || !sp_tir_emit_guard(ir, c, i + 1U, SP_TIR_GUARD_DEOPT) ||
                        !sp_tir_emit_unary(ir, SP_TIR_I2F, *iv, iv)) goto done;
                }
                ta = tb = SP_TIR_T_F64;
            }
            if (ta != tb || (ta != SP_TIR_T_I64 && ta != SP_TIR_T_F64) ||
                !trace_cmp_ir(cmp_op, ta == SP_TIR_T_F64, &cmp)) { why = "comparison: operand types"; goto done; }
            if (ta == SP_TIR_T_F64 && !branch) {   /* its value is wanted: the code generators only know a comparison of floats with a branch behind it */
                SpTIRValue zero, k;
                if (!sp_tir_emit_ffcall(ir, SP_TIR_T_I64, trace_fcmp_fn(cmp_op), 2U | 4U | 8U, a, b, &k) || !sp_tir_emit_const_i64(ir, 0, &zero) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, k, zero, &r)) goto done;
                stack[depth++] = r;
                break;
            }
            if (!sp_tir_emit_binary(ir, cmp, a, b, &r)) goto done;
            stack[depth++] = r;
            break;
        }
        case OP_GET_INDEX: {
            const SArray *h;
            SpTIRType ety;
            uint8_t etag;
            SpValue e0;
            if (depth < 2U) goto done;
            b = stack[--depth]; a = stack[--depth];
            {   /* a sunk array literal read at a constant index: the element itself */
                VObj *av = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a) : NULL;
                if (av != NULL && av->arr == 2) {   /* a sunk table literal read with a constant string key */
                    int64_t ci = -1;
                    const SString *kk = b < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? skey[b] : NULL;
                    for (unsigned q = 0U; kk != NULL && q < av->nf; q++)
                        if (av->key[q]->len == kk->len && memcmp(av->key[q]->dp, kk->dp, kk->len) == 0) ci = (int64_t)q;
                    if (ci < 0 && kk != NULL && g_tvm->lua) {   /* nil: L.miss looks further */
                        if (!sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done;
                        stack[depth++] = r;
                        break;
                    }
                    if (ci < 0) { why = "sunk table: key is not one of the literal's"; goto done; }
                    stack[depth++] = av->fv[ci];
                    break;
                }
                if (av != NULL && av->arr == 3) {
                    int64_t kn = 0;
                    if (!trace_const_i64(ir, b, &kn) || kn < 1 || kn > (int64_t)av->nf) { why = "sunk list: index is not a constant in range"; goto done; }
                    stack[depth++] = av->fv[kn - 1];
                    break;
                }
                if (av != NULL && av->arr) {
                    int64_t ci = -1;
                    for (size_t q = 0U; q < ir->count; q++)
                        if (ir->inst[q].dst == b && ir->inst[q].op == SP_TIR_CONST_I64) ci = (int64_t)ir->inst[q].imm;
                    if (ci < 0 || ci >= (int64_t)av->nf) { why = "sunk array: index is not a constant in range"; goto done; }
                    stack[depth++] = av->fv[ci];
                    break;
                }
                if (av == NULL && ir->value_types[b] == SP_TIR_T_F64 && ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE && !trace_int_key(ir, &b, i + 1U)) goto done;
            }
            if (ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_STRING && ir->value_types[b] == SP_TIR_T_I64) {
                if (!sp_tir_emit_sload(ir, a, b, &r)) goto done;   /* s[i]: the byte, a bounds check, strings are immutable */
                stack[depth++] = r;
                break;
            }
            if (g_tvm->lua && ir->value_types[a] == SP_TIR_T_REF && a < TRACE_LIM && b < TRACE_LIM && skey[b] != NULL && ihint[a] != NULL && trace_ir_runtime_type(ir, a) == (uint8_t)T_INSTANCE) {
                /* obj:method() in Lua code on an object of the host program: the method of its class, which never changes */
                const SpValue *const m = lua_method_peek(g_tvm, (SpValue){.w = (uint8_t)T_INSTANCE, .as.i = (int64_t)(uintptr_t)ihint[a]}, skey[b]);
                if (m == NULL || m->type != T_FUNCTION) { why = "object of the host: not a method"; goto done; }
                if (!trace_guard_once(ir, &gs, 0, a, (uint64_t)(uintptr_t)ihint[a]->cls) || !trace_pin(*m) || !sp_tir_emit_const_ref(ir, (uint8_t)T_FUNCTION, (uint64_t)(uintptr_t)m->as.o, &r) || r >= TRACE_LIM) goto done;
                fhint[r] = AS_FUNC(*m);
                stack[depth++] = r;
                break;
            }
#if SP_JIT_X86
            if (ir->value_types[a] == SP_TIR_T_REF && ir->value_types[b] == SP_TIR_T_REF && a < TRACE_LIM && b < TRACE_LIM && skey[b] == NULL && thint[a] != NULL && ntsw == 0U && ntst == 0U &&
                SEEN(po) != NULL && SEEN(po)->type == T_FUNCTION && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE && trace_ir_runtime_type(ir, b) == (uint8_t)T_STRING) {
                /* a function looked up by a changing name (states[o.state](o)): the trace is made for this very function anyhow, so the name is what it checks */
                const STable *const th = thint[a];
                const SString *key = NULL;
                unsigned nkey = 0U;
                for (int64_t e = 0; e < th->nent && e < 64; e++)
                    if (th->ents[e].key.type == T_STRING && th->ents[e].val.type == T_FUNCTION && th->ents[e].val.as.o == SEEN(po)->as.o) { key = AS_STR(th->ents[e].key); nkey++; }
                if (nkey == 1U && key->h.xt == 1U && th->nent <= 64) {
                    if (!sp_tir_emit_rguard(ir, b, (uint64_t)(uintptr_t)key)) goto done;
                    skey[b] = key;
                }
            }
            if (ir->value_types[a] == SP_TIR_T_REF && b < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U && skey[b] != NULL) {   /* t["name"] */
                uint32_t te;
                SpTIRValue eb;
                if (g_tvm->lua && g_tvm->lua_str != NULL && trace_ir_runtime_type(ir, a) == (uint8_t)T_STRING) {   /* s:byte(i): Lua's string library is the table to look in */
                    if (!sp_tir_emit_const_ref(ir, (uint8_t)T_TABLE, (uint64_t)(uintptr_t)g_tvm->lua_str, &a) || a >= (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) goto done;
                    thint[a] = g_tvm->lua_str;
                }
                const STable *th = a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? thint[a] : NULL;
                SpTIRType vty;
                if (th != NULL && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE && table_find_sstr(th, skey[b]) < 0) {   /* absent: nil (in Lua code L.miss looks further, below) */
                    if (!trace_lacks(ir, &tes, th, a, skey[b]) || !sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) { why = "table read: absent key"; goto done; }
                    stack[depth++] = r;
                    break;
                }
                if (th == NULL || trace_ir_runtime_type(ir, a) != (uint8_t)T_TABLE || !trace_tent(ir, &tes, th, a, skey[b], &te, &eb)) { why = "table read: key not at a known place"; goto done; }
                const SpValue ev = SEEN(po) != NULL ? *SEEN(po) : th->ents[te].val;
                if (!trace_value_type(ev.type, &vty)) goto done;
                fs.id = trace_sure(ir, a, th);
                if (!trace_field_access(ir, &fs, 0, eb, te * (uint32_t)sizeof(TEntry) + (uint32_t)offsetof(TEntry, val), 0U, vty, NUM_TAG(ev.type), &r)) { why = "table read may alias a pending write"; goto done; }
                if (vty == SP_TIR_T_REF && r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) {
                    if (ev.type == T_ARRAY) vhint[r] = AS_ARRAY(ev);
                    else if (ev.type == T_INSTANCE) ihint[r] = AS_INSTANCE(ev);
                    else if (ev.type == T_TABLE) thint[r] = AS_TABLE(ev);
                    else if (ev.type == T_FUNCTION) fhint[r] = AS_FUNC(ev);
                }
                stack[depth++] = r;
                break;
            }
#endif
            if (ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE && ir->value_types[b] == SP_TIR_T_REF &&
                trace_ir_runtime_type(ir, b) == (uint8_t)T_STRING && b < TRACE_LIM && skey[b] == NULL && SEEN(po) != NULL && a < TRACE_LIM && thint[a] != NULL) {   /* t[name] */
                const SpValue ev = *SEEN(po);
                SpTIRType vty = SP_TIR_T_REF;
                for (unsigned q = 0U; q < ntsw; q++) {
                    SpTIRValue ks, c, zero;
                    if (tsw_a[q] == 0U) { why = "table read under a string after such a write"; goto done; }
                    if (tsw_a[q] != a) {
                        if (tsw_a[q] >= TRACE_LIM || thint[tsw_a[q]] == NULL || thint[a] == thint[tsw_a[q]]) { why = "table read under a string after such a write"; goto done; }
                        if (!sp_tir_emit_neguard(ir, a, tsw_a[q])) goto done;
                        continue;
                    }
                    if (!sp_tir_emit_const_ref(ir, (uint8_t)T_STRING, (uint64_t)(uintptr_t)tsw_k[q], &ks) ||
                        !sp_tir_emit_ffcall(ir, SP_TIR_T_I64, (uint64_t)(uintptr_t)trace_streq, 2U | SP_TIR_FF_REF | SP_TIR_FF_STREQ, b, ks, &c) || !sp_tir_emit_const_i64(ir, 0, &zero) ||
                        !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, c, zero, &c) || !sp_tir_emit_guard(ir, c, i + 1U, SP_TIR_GUARD_DEOPT)) goto done;
                }
                {   /* what the iteration wrote under names that were not known either */
                    int done1 = 0;
                    for (unsigned q = nsent; q > 0U && !done1; q--) {
                        SpTIRValue c, zero;
                        if (sent[q - 1U].v == 0U) continue;
                        if (sent[q - 1U].t == a && sent[q - 1U].k == b) { stack[depth++] = sent[q - 1U].v; done1 = 1; break; }
                        if (sent[q - 1U].t != a) {
                            if (sent[q - 1U].t >= TRACE_LIM || thint[a] == thint[sent[q - 1U].t]) { why = "table read under a string after such a write"; goto done; }
                            if (!sp_tir_emit_neguard(ir, a, sent[q - 1U].t)) goto done;
                            continue;
                        }
                        if (!sp_tir_emit_ffcall(ir, SP_TIR_T_I64, (uint64_t)(uintptr_t)trace_streq, 2U | SP_TIR_FF_REF | SP_TIR_FF_STREQ, b, sent[q - 1U].k, &c) || !sp_tir_emit_const_i64(ir, 0, &zero) ||
                            !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, c, zero, &c) || !sp_tir_emit_guard(ir, c, i + 1U, SP_TIR_GUARD_DEOPT)) goto done;
                    }
                    if (done1) break;
                }
                if ((ev.type == T_INT || ev.type == T_FLOAT) && nsent < 4U && ntg < 32U) {   /* a write follows, perhaps to this entry (n[k] = n[k] + 1): its place is asked for */
                    int later = 0;
                    for (unsigned q = i + 1U; q < np; q++) later |= path[q].op == OP_SET_INDEX;
                    if (later) {
                        SpTIRValue ad, zero, c;
                        if (!sp_tir_emit_ffcall(ir, SP_TIR_T_I64, ev.type == T_INT ? (uint64_t)(uintptr_t)trace_sent_int : (uint64_t)(uintptr_t)trace_sent_flt, 2U | SP_TIR_FF_REF, a, b, &ad) ||
                            !sp_tir_emit_const_i64(ir, 0, &zero) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, ad, zero, &c) || !sp_tir_emit_guard(ir, c, i + 1U, SP_TIR_GUARD_DEOPT) ||
                            !sp_tir_emit_rload(ir, ev.type == T_INT ? SP_TIR_T_I64 : SP_TIR_T_F64, ev.type == T_INT ? 8U : 10U, ad, &r)) goto done;
                        sent[nsent].t = a; sent[nsent].k = b; sent[nsent].addr = ad; sent[nsent].v = 0U; sent[nsent].ty = ev.type == T_INT ? SP_TIR_T_I64 : SP_TIR_T_F64; nsent++;
                        tg_v[ntg] = r; tg_k[ntg++] = 1U;
                        stack[depth++] = r;
                        break;
                    }
                }
                if (ev.type != T_NIL && (tr_tget_str_helper((uint8_t)ev.type) == 0U || !trace_value_type(ev.type, &vty))) { why = "table read under a string: value type"; goto done; }
                if (ntg >= 32U || !sp_tir_emit_sget(ir, ev.type == T_NIL ? SP_TIR_T_I64 : vty, (uint8_t)(ev.type == T_NIL ? T_INT : ev.type), a, b, ev.type == T_NIL, &r)) goto done;
                if (r < TRACE_LIM) {
                    if (ev.type == T_ARRAY) vhint[r] = AS_ARRAY(ev);
                    else if (ev.type == T_INSTANCE) ihint[r] = AS_INSTANCE(ev);
                    else if (ev.type == T_TABLE) thint[r] = AS_TABLE(ev);
                    else if (ev.type == T_FUNCTION) fhint[r] = AS_FUNC(ev);
                }
                tg_v[ntg] = r; tg_k[ntg] = ev.type == T_NIL ? 2U : 1U; ntg++;
                stack[depth++] = r;
                break;
            }
            if (ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE && ir->value_types[b] == SP_TIR_T_I64) {
                int hit = 1;
                const SpValue *const sv0 = SEEN(po);
                if (!trace_ints(ir, &lists, thint, TRACE_LIM, &a)) { why = "table read: too many lists"; goto done; }
                /* what the iteration wrote under integer keys before: the same entry gives the value written, any other is first shown to be another one */
                int fwd_t = 0;
                for (unsigned q = ntst; q > 0U && !fwd_t; q--) {
                    int64_t kr = 0, kw = 0;
                    const unsigned w = q - 1U;
                    const int cr = trace_const_i64(ir, b, &kr), cw = trace_const_i64(ir, tst_b[w], &kw);
                    if (tst_a[w] == a) {
                        if (tst_b[w] == b || (cr && cw && kr == kw)) {
                            if (tst_v[w] == 0U) { why = "table read after a conditional write"; goto done; }
                            stack[depth++] = tst_v[w]; fwd_t = 1; break;
                        }
                        if (cr && cw) continue;
                        if (!sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, b, tst_b[w], &r) || !sp_tir_emit_guard(ir, r, i + 1U, SP_TIR_GUARD_DEOPT)) goto done;
                    } else {
                        if (a >= TRACE_LIM || tst_a[w] >= TRACE_LIM || thint[a] == NULL || thint[a] == thint[tst_a[w]]) { why = "table read after a write in the same iteration"; goto done; }
                        if (!sp_tir_emit_neguard(ir, a, tst_a[w])) goto done;
                    }
                }
                if (fwd_t) break;
                if (ntg >= 32U) goto done;
                if (sv0 != NULL) hit = sv0->type != T_NIL;
                for (unsigned j = i + 1U; sv0 == NULL && j + 2U < np && j < i + 12U; j++) {   /* `v == nil` / `v != nil` tested next: the recorded branch says which way it went */
                    if (path[j].op == OP_NIL && (path[j + 1U].op == OP_EQ || path[j + 1U].op == OP_NE) &&
                        (path[j + 2U].op == OP_JUMP_IF_FALSE || path[j + 2U].op == OP_JUMP_IF_TRUE)) {
                        const int cond = path[j + 2U].op == OP_JUMP_IF_FALSE ? !path[j + 2U].taken : path[j + 2U].taken != 0U;
                        hit = path[j + 1U].op == OP_EQ ? !cond : cond;
                        break;
                    }
                }
#if SP_JIT_X86
                {   /* a table of anything but integers under consecutive keys */
                    const STable *th = a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? thint[a] : NULL;
                    SpTIRType vty;
                    int64_t now = 0;   /* the entry the loop is at: its value is the one to expect */
                    if (hit && th != NULL && th->idx == NULL && th->nent > 0 && th->ents[0].key.type == T_INT) {
                        SpTIRValue x = b;
                        int64_t off = -th->ents[0].key.as.i;
                        for (unsigned hop = 0U; hop < 4U; hop++) {   /* b = a local plus constants */
                            const SpTIRInst *d = NULL;
                            int64_t c = 0;
                            int isc = 0;
                            for (uint32_t k = 0U; k < slot_total && hop < 8U; k++)
                                if (used[k] && phi[k] == x && SLOTV(k).type == T_INT && !__builtin_add_overflow(SLOTV(k).as.i, off, &now)) hop = 8U;
                            if (hop < 8U) d = trace_def(ir, x);
                            if (d == NULL || (d->op != SP_TIR_IADD && d->op != SP_TIR_ISUB)) break;
                            isc = trace_const_i64(ir, d->b, &c);
                            if (!isc || (d->op == SP_TIR_IADD ? __builtin_add_overflow(off, c, &off) : __builtin_sub_overflow(off, c, &off))) break;
                            x = d->a;
                        }
                        if (now < 0 || now >= th->nent) now = 0;
                    }
                    if (hit && th != NULL && th->idx == NULL && th->nent > 0 && th->ents[0].key.type == T_INT &&
                        ((sv0 != NULL ? sv0->type : th->ents[now].val.type) != T_INT || (th->run != 0U && th->run != SP_RUN_FAR))) {
                        const SpValue ev = sv0 != NULL ? *sv0 : th->ents[now].val;
                        const int64_t k0 = th->ents[0].key.as.i;
                        const int run = th->run != 0U && th->run != SP_RUN_FAR;
                        if (!trace_value_type(ev.type, &vty) || (run && !sp_tir_emit_runguard(ir, a, k0)) || !sp_tir_emit_aload(ir, vty, NUM_TAG(ev.type), a, b, &r)) goto done;
                        ir->inst[ir->count - 1U].aux = run ? 8U | 32U | 128U | (uint32_t)k0 << 8 : 8U | 32U;
                        if (r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) {
                            if (ev.type == T_ARRAY) vhint[r] = AS_ARRAY(ev);
                            else if (ev.type == T_INSTANCE) ihint[r] = AS_INSTANCE(ev);
                            else if (ev.type == T_TABLE) thint[r] = AS_TABLE(ev);
                            else if (ev.type == T_FUNCTION) fhint[r] = AS_FUNC(ev);
                        }
                        stack[depth++] = r;
                        break;
                    }
                }
#endif
                if (hit) {   /* the value read when this was recorded, else the entry the loop is at, else any other one, says what type to expect */
                    const STable *th = a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? thint[a] : NULL;
                    SpValue ev = v_int(0);
                    SpTIRType vty = SP_TIR_T_I64;
                    int64_t ix = -1;
                    for (uint32_t k = 0U; th != NULL && k < slot_total; k++) if (used[k] && phi[k] == b && SLOTV(k).type == T_INT) ix = table_find_int(th, SLOTV(k).as.i);
                    if (th != NULL && ix < 0) for (int64_t j = 0; j < th->nent && j < 64 && ix < 0; j++) if (th->ents[j].key.type == T_INT && th->ents[j].val.type != T_NIL) ix = j;
                    if (sv0 != NULL) ev = *sv0; else if (ix >= 0) ev = th->ents[ix].val;
                    if (ev.type != T_INT && ev.type != T_NIL) {
                        if (tr_tget_helper((uint8_t)ev.type) == 0U || !trace_value_type(ev.type, &vty) || !sp_tir_emit_aload(ir, vty, (uint8_t)ev.type, a, b, &r)) goto done;
                        ir->inst[ir->count - 1U].aux = 8U;
                        ir->inst[ir->count - 1U].d = trace_near(th);
                        if (r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) {
                            if (ev.type == T_ARRAY) vhint[r] = AS_ARRAY(ev);
                            else if (ev.type == T_INSTANCE) ihint[r] = AS_INSTANCE(ev);
                            else if (ev.type == T_TABLE) thint[r] = AS_TABLE(ev);
                            else if (ev.type == T_FUNCTION) fhint[r] = AS_FUNC(ev);
                        }
                        tg_v[ntg] = r; tg_k[ntg] = 1U; ntg++;
                        stack[depth++] = r;
                        break;
                    }
                }
                if (!sp_tir_emit_aload(ir, SP_TIR_T_I64, (uint8_t)T_INT, a, b, &r)) goto done;
                ir->inst[ir->count - 1U].aux = hit ? 8U : 24U;
                if (hit) ir->inst[ir->count - 1U].d = trace_near(a < TRACE_LIM ? thint[a] : NULL);
                tg_v[ntg] = r; tg_k[ntg] = hit ? 1U : 2U; ntg++;
                stack[depth++] = r;
                break;
            }
#if SP_JIT_RAW
            if (ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_INSTANCE && ir->value_types[b] == SP_TIR_T_I64 &&
                a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U && ihint[a] != NULL) {   /* a[i] / p[i] on an ffi Arr / Ptr */
                SpTIRValue eaddr;
                int64_t etc;
                int esz;
                SpTIRType evt;
                const int rc = trace_ffi_elem(ir, &gs, ihint[a], a, b, i + 1U, &eaddr, &etc, &esz, &evt);
                if (rc == 0) goto done;
                if (rc > 0) {
                    if (trace_raw_forward(ir, &rs, 0U, 0, esz, a, b, etc, 0, &r)) { stack[depth++] = r; break; }
                    if (trace_raw_forward_across(ir, &rs, ihint, a, b, esz, etc, i + 1U, &r)) { stack[depth++] = r; break; }
                    if (trace_raw_conflict(&rs, 0U, 0, esz) && !trace_raw_disjoint(ir, &rs, ihint, a, b, eaddr, esz, i + 1U)) { why = "ffi read after an ffi write in the same iteration"; goto done; }
                    if (!sp_tir_emit_rload(ir, evt, (unsigned)etc, eaddr, &r)) goto done;
                    stack[depth++] = r;
                    break;
                }
            }
#endif
            h = (a <= ir->nvalues + 0U && a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) ? vhint[a] : NULL;
            if (ir->value_types[a] != SP_TIR_T_REF || trace_ir_runtime_type(ir, a) != (uint8_t)T_ARRAY ||
                ir->value_types[b] != SP_TIR_T_I64 || h == NULL || h->len <= 0) { why = "array read: unknown array or index type"; goto done; }
            if (array_stored && !ast_other) {   /* a read of the slot an earlier store of this iteration wrote: that value (nothing else may have written it since) */
                int64_t rc1 = 0, wc1 = 0;
                const int rconst = trace_const_i64(ir, b, &rc1);
                SpTIRType want = ir->value_types[b];
                for (unsigned q = nast; q > 0U; q--) {
                    const unsigned w = q - 1U;
                    if (ast_a[w] != a) break;
                    if (ast_b[w] == b || (rconst && trace_const_i64(ir, ast_b[w], &wc1) && wc1 == rc1)) {
                        SpTIRValue wv = ast_v[w];
                        const SpValue f0 = array_get(h, 0);
                        want = f0.type == T_INT ? SP_TIR_T_I64 : f0.type == T_FLOAT ? SP_TIR_T_F64 : f0.type == T_BOOL ? SP_TIR_T_BOOL : SP_TIR_T_REF;
                        if (want != SP_TIR_T_REF && ir->value_types[wv] == want) { stack[depth++] = wv; fwd_done = 1; }
                        break;
                    }
                    if (!trace_const_i64(ir, ast_b[w], &wc1) || !rconst) break;
                }
                if (fwd_done) { fwd_done = 0; break; }
            }
            if (array_stored) {   /* writes are performed at the iteration's end, so this read sees memory as the iteration began: fine when no pending write can cover its slot.
                                   * Distinct constant slots of one array are proven apart; otherwise the trace speculates (a guard: the interpreter re-runs the iteration
                                   * if it fails) that the other array is a different object, or that the two indices differ */
                int64_t rc0 = 0, wc0 = 0;
                const int rconst = trace_const_i64(ir, b, &rc0);
                if (ast_other || nast == 0U) { why = "array read after a write in the same iteration"; goto done; }
                for (unsigned q = 0U; q < nast; q++) {
                    unsigned g, known = 0U;
                    if (ast_a[q] == a) {
                        const int wconst = trace_const_i64(ir, ast_b[q], &wc0);
                        if (rconst && wconst && wc0 != rc0) continue;
                        if (ast_b[q] == b || (rconst && wconst)) { why = "array read after a write to the same slot"; goto done; }
                        for (g = 0U; g < nag; g++) if (ag_x[g] == b && ag_y[g] == ast_b[q] && ag_k[g] == 1U) known = 1U;
                        if (known) continue;
                        if (nag >= 48U) { why = "array read after a write in the same iteration"; goto done; }
                        if (!sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, b, ast_b[q], &r) || !sp_tir_emit_guard(ir, r, i + 1U, SP_TIR_GUARD_DEOPT)) goto done;
                        ag_x[nag] = b; ag_y[nag] = ast_b[q]; ag_k[nag] = 1U; nag++;
                    } else {
                        for (g = 0U; g < nag; g++) if (ag_x[g] == a && ag_y[g] == ast_a[q] && ag_k[g] == 2U) known = 1U;
                        if (known) continue;
                        if (nag >= 48U || !sp_tir_emit_neguard(ir, a, ast_a[q])) { why = "array read after a write in the same iteration"; goto done; }
                        ag_x[nag] = a; ag_y[nag] = ast_a[q]; ag_k[nag] = 2U; nag++;
                    }
                }
            }
            e0 = array_get(h, 0);
            if (SEEN(po) != NULL && (!array_packed(h) || SEEN(po)->type == e0.type)) e0 = *SEEN(po);
            switch (e0.type) {
            case T_INT: ety = SP_TIR_T_I64; break;
            case T_FLOAT: ety = SP_TIR_T_F64; break;
            case T_BOOL: ety = SP_TIR_T_BOOL; break;
            case T_ARRAY: case T_INSTANCE: case T_TABLE: case T_STRING: case T_FUNCTION: case T_NIL: ety = SP_TIR_T_REF; break;
            case T_CLASS: case T_MODULE:
            case T_ITERATOR: case T_COROUTINE: case T_ERROR: case T_NATIVE: case T_CELL: case T_UNINIT:
                why = "array element type"; goto done;
            default: why = "array element type"; goto done;
            }
            etag = (uint8_t)e0.type;
            if (!sp_tir_emit_aload(ir, ety, etag, a, b, &r)) goto done;
            if (inrange) ir->inst[ir->count - 1U].aux |= 1U;
            if (array_packed(h)) ir->inst[ir->count - 1U].aux |= 4U;   /* the sample is a packed array: payload loads guarded by its note */
            if (e0.type == T_ARRAY && r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) vhint[r] = AS_ARRAY(e0);
            if (e0.type == T_INSTANCE && r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) ihint[r] = AS_INSTANCE(e0);
            if (e0.type == T_TABLE && r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) thint[r] = AS_TABLE(e0);
            if (e0.type == T_FUNCTION && r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) fhint[r] = AS_FUNC(e0);
            stack[depth++] = r;
            break;
        }
        case OP_NEW_TABLE: {   /* {"k": v, ...} with distinct constant string keys, read only with constant keys: never built */
            const unsigned n = po->arg;
            SpTIRValue inst;
            if ((n < 1U && !g_tvm->lua) || n > TRACE_LIT_MAX || nvobj >= VOBJ_MAX || depth < 2U * n || depth - 2U * n + 1U > stack_capacity) { why = "table literal"; goto done; }
            memset(&vobj[nvobj], 0, sizeof vobj[nvobj]);
            unsigned list = 0U;
#if SP_JIT_X86
            while (g_tvm->lua && list < n) {   /* {a, b, c}: 1, 2, 3 under their numbers */
                const SpTIRValue ev = stack[depth - 2U * n + 2U * list + 1U];
                const VObj *const eo = trace_vobj_find(vobj, nvobj, ev);
                int64_t kn = 0;
                if (!trace_const_i64(ir, stack[depth - 2U * n + 2U * list], &kn) || kn != (int64_t)list + 1 || (eo != NULL && eo->arr != 2 && eo->arr != 3) ||
                    (eo == NULL && trace_ir_runtime_type(ir, ev) == (uint8_t)T_NIL)) break;
                vobj[nvobj].fv[list++] = ev;
            }
            if (list != n) list = 0U;
#endif
            for (unsigned k = 0U; k < n && list == 0U; k++) {
                const SpTIRValue kv = stack[depth - 2U * n + 2U * k], ev = stack[depth - 2U * n + 2U * k + 1U];
                const SString *ks = kv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? skey[kv] : NULL;
                if (ks == NULL || (trace_vobj_find(vobj, nvobj, ev) != NULL && trace_vobj_find(vobj, nvobj, ev)->arr != 2 && trace_vobj_find(vobj, nvobj, ev)->arr != 3)) { why = "table literal: key or value type"; goto done; }
                for (unsigned q = 0U; q < k; q++)
                    if (vobj[nvobj].key[q]->len == ks->len && memcmp(vobj[nvobj].key[q]->dp, ks->dp, ks->len) == 0) { why = "table literal: repeated key"; goto done; }
                vobj[nvobj].key[k] = ks;
                vobj[nvobj].fv[k] = ev;
            }
            if (!sp_tir_emit_newinst(ir, (1ULL << 63) | (1ULL << 62) | n, &inst) || !sp_tir_mark_virtual(ir, inst, 0U)) goto done;
            vobj[nvobj].id = inst; vobj[nvobj].arr = list != 0U ? 3 : 2; vobj[nvobj].nf = n;
            nvobj++;
            depth -= 2U * n;
            stack[depth++] = inst;
            break;
        }
        case OP_NEW_ARRAY: {   /* [a, b, c] whose elements are only read at constant indexes: never built (a literal that anything else uses fails the trace) */
            const unsigned n = po->arg;
            SpTIRValue inst;
            if (n < 1U || n > TRACE_LIT_MAX || nvobj >= VOBJ_MAX || depth < n || depth - n + 1U > stack_capacity) { why = "array literal"; goto done; }
            for (unsigned k = 0U; k < n; k++) {
                const SpTIRValue ev = stack[depth - n + k];
                if (trace_vobj_find(vobj, nvobj, ev) != NULL) { why = "array literal: element type"; goto done; }
            }
            if (!sp_tir_emit_newinst(ir, (1ULL << 63) | n, &inst) || !sp_tir_mark_virtual(ir, inst, 0U)) goto done;
            memset(&vobj[nvobj], 0, sizeof vobj[nvobj]);
            vobj[nvobj].id = inst; vobj[nvobj].arr = 1; vobj[nvobj].nf = n;
            for (unsigned k = 0U; k < n; k++) vobj[nvobj].fv[k] = stack[depth - n + k];
            nvobj++;
            depth -= n;
            stack[depth++] = inst;
            break;
        }
        case OP_GET_MEMBER: case OP_SET_MEMBER: {
            const SInstance *h;
            const SClass *kc;
            const SpValue *ksl;
            SpValue sv;
            SpTIRValue v = 0U;
            SpTIRType fty = SP_TIR_T_I64;
            uint32_t foff;
            const int is_set = po->op == OP_SET_MEMBER;
            if (depth < (is_set ? 2U : 1U)) goto done;
            if (is_set) v = stack[--depth];
            a = stack[--depth];
            {
                VObj *vo = trace_vobj_find(vobj, nvobj, a);
                if (vo != NULL) {   /* a sunk object: its fields are SSA values */
                    SpValue fsv;
                    SpTIRType vt, want;
                    if (vo->arr) { why = "member of a sunk array"; goto done; }
                    if (!table_get_sstr(vo->cls->fields, AS_STR(po->proto->consts[po->arg]), &fsv) || fsv.as.i < 0 ||
                        fsv.as.i >= (int64_t)vo->nf) { why = "sunk object: not a field"; goto done; }
                    if (is_set) {
                        const uint8_t vtag = ir->value_types[v] == SP_TIR_T_I64 ? (uint8_t)T_INT :
                                             ir->value_types[v] == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : ir->value_types[v] == SP_TIR_T_BOOL ? (uint8_t)T_BOOL : UINT8_MAX;
                        if (vtag == UINT8_MAX) { why = "sunk object: stored value is a reference"; goto done; }
                        /* the object the variable held when the turn began may (in the first turn) have other names, which must see the write */
                        for (uint32_t q = 0U; q < slot_total; q++) if (used[q] && vo->id == phi[q]) { why = "sunk object: write to the previous turn's object"; goto done; }
                        vo->fv[fsv.as.i] = v;
                        vo->tag[fsv.as.i] = vtag;
                    } else {
                        if (!trace_vobj_get(ir, vo, (unsigned)fsv.as.i, &r)) { why = "sunk object: unset field"; goto done; }
                        vt = ir->value_types[r]; want = vt;
                        (void)want;
                        stack[depth++] = r;
                    }
                    break;
                }
            }
            if (!is_set && g_tvm->lua && a < TRACE_LIM && mhint[a] != NULL && ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_MODULE) {   /* L.eq that called an __eq (see CALL) */
                SpValue mfv;
                if (!table_get_sstr(mhint[a]->exports, AS_STR(po->proto->consts[po->arg]), &mfv) || mfv.type != T_FUNCTION || AS_FUNC(mfv)->nat == NULL) { why = "member access: not a function of a module"; goto done; }
                if (!trace_guard_once(ir, &gs, 1, a, (uint64_t)(uintptr_t)mhint[a]) || !trace_pin(mfv) || !sp_tir_emit_const_ref(ir, (uint8_t)T_FUNCTION, (uint64_t)(uintptr_t)AS_FUNC(mfv), &r) || r >= TRACE_LIM) goto done;
                fhint[r] = AS_FUNC(mfv);
                stack[depth++] = r;
                break;
            }
            if (!is_set && a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U && chint[a] != NULL && ir->value_types[a] == SP_TIR_T_REF &&
                trace_ir_runtime_type(ir, a) == (uint8_t)T_CLASS) {
                /* `super.method` / `Class.method`: a method of a class the loop holds (its methods never change). The function is a constant:
                 * a placeholder I64 value that only the CALL looks at (fhint says which function), after the class itself is identity-checked. */
                SpValue mfv;
                if (!table_get_sstr(chint[a]->methods, AS_STR(po->proto->consts[po->arg]), &mfv) || mfv.type != T_FUNCTION) { why = "member access: not a class method"; goto done; }
                if (!trace_guard_once(ir, &gs, 1, a, (uint64_t)(uintptr_t)chint[a]) || !sp_tir_emit_const_i64(ir, 0, &r)) goto done;
                if (r >= (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) goto done;
                fhint[r] = AS_FUNC(mfv);
                stack[depth++] = r;
                break;
            }
            h = a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? ihint[a] : NULL;
            kc = h != NULL ? h->cls : (a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? khint[a] : NULL);
            ksl = h != NULL ? h->slots : (kc != NULL ? kc->dflt : NULL);
            if (kc == NULL || ir->value_types[a] != SP_TIR_T_REF || trace_ir_runtime_type(ir, a) != (uint8_t)T_INSTANCE) {
                why = "member access: receiver is not a known instance"; goto done;
            }
#if SP_JIT_RAW
            if (h != NULL) {   /* s.x on an ffi Struct: a raw load / store at the field's offset */
                SpTIRValue faddr, wv = v;
                int64_t ftc, foffs;
                int fsz;
                SpTIRType fvt;
                const int rc = trace_ffi_field(ir, &gs, h, a, AS_STR(po->proto->consts[po->arg]), &faddr, &ftc, &foffs, &fsz, &fvt);
                if (rc == 0) goto done;
                if (rc > 0) {
                    if (is_set) {
                        if (po->pred == 2U || rs.n >= 8U) { why = "ffi write under a predicate / too many"; goto done; }
                        if (fvt == SP_TIR_T_F64 && ir->value_types[wv] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, wv, &wv)) goto done;
                        if (ir->value_types[wv] != fvt) { why = "ffi write: value type"; goto done; }
                        if (!sp_tir_emit_rstore(ir, faddr, (unsigned)ftc, wv)) goto done;
                        rs.obj[rs.n] = a; rs.off[rs.n] = foffs; rs.sz[rs.n] = fsz; rs.ev[rs.n] = wv; rs.etc[rs.n] = ftc; rs.n++;
                        array_stored = 1; ast_other = 1;
                    } else {
                        if (trace_raw_forward(ir, &rs, a, foffs, fsz, 0U, 0U, ftc, 0, &r)) { stack[depth++] = r; break; }
                        if (trace_raw_conflict(&rs, a, foffs, fsz)) { why = "ffi read after an ffi write in the same iteration"; goto done; }
                        if (!sp_tir_emit_rload(ir, fvt, (unsigned)ftc, faddr, &r)) goto done;
                        stack[depth++] = r;
                    }
                    break;
                }
            }
#endif
            if (!table_get_sstr(kc->fields, AS_STR(po->proto->consts[po->arg]), &sv) || sv.as.i < 0 || sv.as.i >= kc->nfields) {
                why = "member access: not a field"; goto done;
            }
            foff = (uint32_t)(offsetof(SInstance, slots) + (size_t)sv.as.i * sizeof(SpValue));
            if (h != NULL && !trace_guard_once(ir, &gs, 0, a, (uint64_t)(uintptr_t)h->cls)) goto done;
            if (is_set) {
                if (ir->value_types[v] == SP_TIR_T_REF && !trace_ref_storable(ir, vobj, nvobj, v)) { why = "member write of a reference"; goto done; }
                fs.id = trace_sure(ir, a, h);
                if (!trace_field_access(ir, &fs, 1, a, foff, v, fty, 0U, NULL)) { why = "field write"; goto done; }
                array_stored = 1; ast_other = 1;
            } else {
                const SpValue *const fv0 = SEEN(po) != NULL ? SEEN(po) : ksl != NULL ? &ksl[sv.as.i] : NULL;
                {
                    unsigned fk;
                    int fwd = 0;
                    for (fk = 0U; fk < fs.n; fk++) if (fs.obj[fk] == a && fs.off[fk] == foff) fwd = 1;
                    if (fv0 == NULL && !fwd) { why = "member read: unknown field type"; goto done; }
                    switch (fv0 != NULL ? fv0->type : (unsigned)T_INT) {
                    case T_INT: fty = SP_TIR_T_I64; break;
                    case T_FLOAT: fty = SP_TIR_T_F64; break;
                    case T_BOOL: fty = SP_TIR_T_BOOL; break;
                    case T_INSTANCE:   /* an object held in a field (composition): loaded as a reference, its class is checked where it is used */
                        if (fv0 == NULL) { why = "member read: unknown field type"; goto done; }
                        fty = SP_TIR_T_REF;
                        break;
                    case T_ARRAY:   /* an array held in a field: the one it holds now says what the elements are */
                        if (h == NULL && SEEN(po) == NULL) { why = "member read: array field of a new object"; goto done; }
                        fty = SP_TIR_T_REF;
                        break;
                    case T_STRING: case T_TABLE: case T_NIL: case T_FUNCTION:   /* s[i], len(s), t[k] on it; the tag is checked when it is loaded */
                        fty = SP_TIR_T_REF;
                        break;
                    default: why = "member read: field type"; goto done;
                    }
                }
                fs.id = trace_sure(ir, a, h);
                if (!trace_field_access(ir, &fs, 0, a, foff, 0U, fty, fv0 != NULL ? (uint8_t)fv0->type : (uint8_t)T_INT, &r)) {
                    why = "member read may alias a pending write"; goto done;
                }
                if (fty == SP_TIR_T_REF && fv0 != NULL && r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) {
                    if (fv0->type == T_ARRAY) vhint[r] = AS_ARRAY(*fv0);
                    else if (fv0->type == T_INSTANCE) ihint[r] = AS_INSTANCE(*fv0);
                    else if (fv0->type == T_TABLE) thint[r] = AS_TABLE(*fv0);
                    else if (fv0->type == T_FUNCTION) fhint[r] = AS_FUNC(*fv0);
                }
                stack[depth++] = r;
            }
            break;
        }
        case OP_LOAD_UPVAL: case OP_STORE_UPVAL: {
            const SCell *cell;
            SpTIRValue cv = 0U, v = 0U;
            SpTIRType fty = SP_TIR_T_I64;
            unsigned k;
            const int is_set = po->op == OP_STORE_UPVAL;
            const SFunc *const uf = blvl == 0U ? g_tvm->frames[g_tvm->nframes - 1].fn : ffh[blvl];   /* the loop's own function: the frame on top while the trace runs */
            const SpTIRValue ufn = blvl == 0U ? 0U : ffn[blvl];
            if ((blvl != 0U && ufn == 0U) || uf == NULL || po->arg >= (unsigned)uf->nup) goto done;
            cell = uf->up[po->arg];
            if (cell == NULL) goto done;
            for (k = 0U; k < nucm; k++) if (ucm[k].fn == ufn && ucm[k].idx == po->arg) { cv = ucm[k].cell; break; }
            if (cv == 0U) {
                if (nucm >= 16U || !sp_tir_emit_ucell(ir, ufn, po->arg, &cv)) goto done;
                ucm[nucm].fn = ufn; ucm[nucm].idx = po->arg; ucm[nucm].cell = cv; nucm++;
            }
            if (is_set) {
                if (depth == 0U) goto done;
                v = stack[--depth];
                if (ir->value_types[v] == SP_TIR_T_REF && !trace_ref_storable(ir, vobj, nvobj, v)) { why = "upvalue write of a reference"; goto done; }
                fs.id = cell;
                if (!trace_field_access(ir, &fs, 1, cv, (uint32_t)offsetof(SCell, v), v, fty, 0U, NULL)) { why = "upvalue write"; goto done; }
                array_stored = 1; ast_other = 1;
            } else {
                if (depth >= stack_capacity) goto done;
                const SpValue cv0 = SEEN(po) != NULL ? *SEEN(po) : cell->v;
                switch (cv0.type) {
                case T_INT: fty = SP_TIR_T_I64; break;
                case T_FLOAT: fty = SP_TIR_T_F64; break;
                case T_BOOL: fty = SP_TIR_T_BOOL; break;
                case T_ARRAY: case T_STRING: case T_TABLE: case T_INSTANCE: case T_NIL: case T_FUNCTION: fty = SP_TIR_T_REF; break;
                default: why = "upvalue type"; goto done;
                }
                fs.id = cell;
                if (!trace_field_access(ir, &fs, 0, cv, (uint32_t)offsetof(SCell, v), 0U, fty, (uint8_t)cv0.type, &r)) {
                    why = "upvalue read may alias a pending write"; goto done;
                }
                if (fty == SP_TIR_T_REF && r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) {
                    if (cv0.type == T_ARRAY) vhint[r] = AS_ARRAY(cv0);
                    else if (cv0.type == T_INSTANCE) ihint[r] = AS_INSTANCE(cv0);
                    else if (cv0.type == T_TABLE) thint[r] = AS_TABLE(cv0);
                    else if (cv0.type == T_FUNCTION) fhint[r] = AS_FUNC(cv0);
                }
                stack[depth++] = r;
            }
            break;
        }
        case OP_CALL_SPREAD:
        case OP_CALL: {
            SpTIRValue args[16], fv;
            const SFunc *fh;
            unsigned n = po->arg;
            if (po->op == OP_CALL_SPREAD) {   /* f(a, ...list) with a list whose length is known: the call it stands for */
                const VObj *lv = depth > 0U && nvobj != 0U ? trace_vobj_find(vobj, nvobj, stack[depth - 1U]) : NULL;
                const unsigned most = po->callee->has_rest ? 16U : (unsigned)po->callee->nparams;
                if (lv == NULL || lv->arr != 1) { why = "spread call: a list of unknown length"; goto done; }
                depth--;
                if (!g_tvm->lua && (n + lv->nf < (unsigned)po->callee->nparams || (n + lv->nf > (unsigned)po->callee->nparams && !po->callee->has_rest))) { why = "spread call: wrong number of arguments"; goto done; }
                if (po->callee->has_rest && n + lv->nf > 16U) { why = "spread call: too many arguments"; goto done; }
                for (unsigned k = 0U; k < lv->nf && n < most; k++, n++) {
                    if (depth >= stack_capacity) goto done;
                    stack[depth++] = lv->fv[k];
                }
                if (n > most) { depth -= n - most; n = most; }
            }
            if (n > 16U || depth < n + 1U || blvl >= TRACE_LVL_MAX) goto done;
            for (unsigned k = n; k > 0U; k--) args[k - 1U] = stack[--depth];
            fv = stack[--depth];
            if (po->native) {   /* len(array) */
                const SFunc *nf = fv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? fhint[fv] : NULL;
#if SP_JIT_X86
                if (nf != NULL && nf->nat != NULL && g_tvm->lua && lua_text_native(nf->nat) != 0) {   /* s:upper(), string.format kept in a variable */
                    if (ir->value_types[fv] == SP_TIR_T_REF && !trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)nf)) goto done;
                    const int before = array_stored;
                    if (!trace_text_value(ir, nf->nat, args, n, SEEN(po), i + 1U, vobj, &nvobj, po->pred != 0U ? NULL : &array_stored, &r, &why)) goto done;
                    if (array_stored != before) ast_other = 1;
                    stack[depth++] = r;
                    break;
                }
#endif
#if SP_JIT_RAW
                if (nf != NULL && nf->nat != NULL && g_tvm->lua && lua_trace_native(nf->nat) == -3) {   /* math.random and love.math.random: the position in the ring is read once, and written back with the iteration's other stores */
                    SpTIRValue ga, pa, one;
                    const SpTIRValue lo = n != 0U ? args[0] : 0U;
                    LuaRng *const rg = lua_rng_of(g_tvm, nf->nat);
                    if (n > 2U || po->pred != 0U || rg == NULL || (rng_pos != 0U && rng_g != rg)) { why = "math.random: where"; goto done; }
                    if (ir->value_types[fv] == SP_TIR_T_REF && !trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)nf)) goto done;
                    for (unsigned k = 0U; k < n; k++) {
                        if (ir->value_types[args[k]] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, args[k], &args[k])) goto done;
                        if (ir->value_types[args[k]] != SP_TIR_T_F64 || (n == 2U && ir->value_types[lo] != SP_TIR_T_I64)) { why = "math.random: argument"; goto done; }
                    }
                    if (!sp_tir_emit_const_i64(ir, (int64_t)(uintptr_t)rg, &ga) || !sp_tir_emit_const_i64(ir, (int64_t)(uintptr_t)&rg->pos, &pa) || !sp_tir_emit_const_i64(ir, 1, &one)) goto done;
                    rng_g = rg;
                    if (rng_pos == 0U && !sp_tir_emit_rload(ir, SP_TIR_T_I64, 8U, pa, &rng_pos)) goto done;
                    if (!sp_tir_emit_ffcall(ir, SP_TIR_T_F64, (uint64_t)(uintptr_t)lua_rng_at, 2U, ga, rng_pos, &r) || !sp_tir_emit_binary(ir, SP_TIR_IADD, rng_pos, one, &rng_pos)) goto done;
                    if (!sp_tir_emit_rstore(ir, pa, 8U, rng_pos)) goto done;
                    stored = 1;
                    if (n != 0U) {
                        static const NativeDesc fln = {"floor", 1, 1, NULL};
                        SpTIRValue f1, w = args[0];
                        const double o1 = 1.0;
                        if (!sp_tir_emit_const_f64(ir, o1, &f1)) goto done;
                        if (n == 2U && (!sp_tir_emit_binary(ir, SP_TIR_FSUB, args[1], args[0], &w) || !sp_tir_emit_binary(ir, SP_TIR_FADD, w, f1, &w))) goto done;
                        if (!sp_tir_emit_binary(ir, SP_TIR_FMUL, r, w, &r)) goto done;
                        if ((why = trace_math_call(ir, &fln, &r, 1U, &r)) != NULL) goto done;
                        if (!sp_tir_emit_binary(ir, SP_TIR_IADD, r, n == 1U ? one : lo, &r)) goto done;
                    }
                    stack[depth++] = r;
                    break;
                }
#endif
                if (n == 0U) { why = "native call: function not supported"; goto done; }
                if (nf != NULL && nf->nat != NULL && n == 1U && strcmp(nf->nat->name, "to_float") == 0 &&
                    (ir->value_types[args[0]] == SP_TIR_T_I64 || ir->value_types[args[0]] == SP_TIR_T_F64)) {   /* to_float(number) */
                    r = args[0];
                    if (ir->value_types[r] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, r, &r)) goto done;
                    stack[depth++] = r;
                    break;
                }
                if (nf != NULL && nf->nat != NULL && (math_pure_native(nf->nat) || (n == 1U && trace_libm1(nf->nat))) && !ffi_jit_safe(nf->nat)) {   /* floor(x), from `from math import floor` or a variable */
                    if (ir->value_types[fv] == SP_TIR_T_REF && !trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)nf)) goto done;
                    if ((why = trace_math_call(ir, nf->nat, args, n, &r)) != NULL) goto done;
                    stack[depth++] = r;
                    break;
                }
                if (nf != NULL && nf->nat != NULL && g_tvm->lua && n == 3U && lua_trace_native(nf->nat) == 7) {   /* s:sub(i, i) */
                    if (ir->value_types[fv] == SP_TIR_T_REF && !trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)nf)) goto done;
                    if ((why = trace_lua_ch(ir, args[0], args[1], args[2], &r)) != NULL) goto done;
                    stack[depth++] = r;
                    break;
                }
                if (nf != NULL && nf->nat != NULL && g_tvm->lua && (n == 1U || n == 2U) && lua_trace_native(nf->nat) != 7 && lua_trace_native(nf->nat) >= 6 && (n == 2U) == (lua_trace_native(nf->nat) < 18)) {   /* s:byte(i), bit.band kept in a variable */
                    const int lk = lua_trace_native(nf->nat);
                    if (ir->value_types[fv] == SP_TIR_T_REF && !trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)nf)) goto done;
                    if ((why = lk == 6 ? trace_lua_byte(ir, args[0], args[1], &r) : trace_lua_bit(ir, lk, args[0], n == 2U ? args[1] : args[0], &r)) != NULL) goto done;
                    stack[depth++] = r;
                    break;
                }
                if (nf != NULL && nf->nat != NULL && g_tvm->lua && n >= 1U && ir->value_types[fv] == SP_TIR_T_REF && lua_pure_native(nf->nat) && trace_lua_math(nf->nat, n) != NULL) {   /* a math function found in a table */
                    const NativeDesc *const md = trace_lua_math(nf->nat, n);
                    if (!trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)nf)) goto done;
                    r = args[0];
                    if (n == 1U) { if ((why = trace_math_call(ir, md, args, n, &r)) != NULL) goto done; }
                    else for (unsigned k = 1U; k < n; k++) {
                        const SpTIRValue two[2] = {r, args[k]};
                        if ((why = trace_math_call(ir, md, two, 2U, &r)) != NULL) goto done;
                    }
                    stack[depth++] = r;
                    break;
                }
                if (nf != NULL && nf->nat != NULL && n == 3U && ir->value_types[fv] == SP_TIR_T_I64 && strcmp(nf->nat->name, "$inrange") == 0) {   /* a match pattern lo..hi of numbers */
                    int64_t lo = 0, hi = 0;
                    SpTIRValue zero, c;
                    const SpTIRType tx = ir->value_types[args[0]];
                    if (tx == SP_TIR_T_I64 && trace_const_i64(ir, args[1], &lo) && trace_const_i64(ir, args[2], &hi) && lo <= hi && lo > INT32_MIN && hi < INT32_MAX && hi - lo < INT32_MAX) {
                        if (!sp_tir_emit_ffcall(ir, SP_TIR_T_I64, (uint64_t)(uint32_t)(int32_t)lo << 32 | (uint64_t)(hi - lo), 1U | SP_TIR_FF_RANGE, args[0], 0U, &c) ||
                            !sp_tir_emit_const_i64(ir, 0, &zero) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, c, zero, &r)) goto done;
                    } else if (tx == SP_TIR_T_F64 && ir->value_types[args[1]] == SP_TIR_T_F64 && ir->value_types[args[2]] == SP_TIR_T_F64) {   /* min(max(x, lo), hi) == x */
                        if (!trace_minmax(ir, 1, args[0], args[1], &c) || !trace_minmax(ir, 0, c, args[2], &c) || !sp_tir_emit_binary(ir, SP_TIR_FCMP_EQ, c, args[0], &r)) goto done;
                    } else { why = "range pattern: operands"; goto done; }
                    stack[depth++] = r;
                    break;
                }
                if (nf != NULL && nf->nat != NULL && n == 1U && strcmp(nf->nat->name, "to_int") == 0 && ir->value_types[fv] == SP_TIR_T_I64) {
                    static const NativeDesc tr = {"$trunc", 1, 1, NULL};
                    if ((why = trace_math_call(ir, &tr, args, n, &r)) != NULL) goto done;
                    stack[depth++] = r;
                    break;
                }
                if (nf != NULL && nf->nat != NULL && n == 1U && ffi_jit_safe(nf->nat)) {   /* a prepared libm sqrt(double): the instruction */
                    FfiJit fi;
                    if (ffi_jit_info(nf->nat, &fi) && fi.nargs == 1 && fi.cls[0] == 'd' && fi.ret == FFJ_F64 &&
                        fi.fn == (void *)(uintptr_t)(double (*)(double))sqrt && ir->value_types[fv] == SP_TIR_T_REF &&
                        trace_ir_runtime_type(ir, fv) == (uint8_t)T_FUNCTION) {
                        SpTIRValue av = args[0];
                        if (ir->value_types[av] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, av, &av)) goto done;
                        if (ir->value_types[av] != SP_TIR_T_F64) { why = "native call: argument type"; goto done; }
                        if (!trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)nf) || !sp_tir_emit_fcall(ir, SP_TIR_FSQRT, 0U, 0U, av, &r)) goto done;
                        stack[depth++] = r;
                        break;
                    }
                }
                if (nf != NULL && nf->nat != NULL && (n == 1U || n == 2U) && ffi_jit_safe(nf->nat) && ir->value_types[fv] == SP_TIR_T_REF &&
                    trace_ir_runtime_type(ir, fv) == (uint8_t)T_FUNCTION) {   /* a prepared pure C function of up to two numbers: one instruction */
                    FfiJit fi;
                    if (ffi_jit_info_f(nf->nat, &fi, 1) && (unsigned)fi.nargs == n && trace_ffi_pure(fi.fn) && fi.ret != FFJ_VOID) {
                        SpTIRValue av[2] = {args[0], n == 2U ? args[1] : 0U};
                        unsigned aux = n, ext = 0U;
                        int okargs = 1;
                        for (unsigned k = 0U; k < n && okargs; k++) {
                            if (fi.cls[k] == 'd' || fi.cls[k] == 'f') {
                                if (ir->value_types[av[k]] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, av[k], &av[k])) goto done;
                                if (ir->value_types[av[k]] != SP_TIR_T_F64) okargs = 0;
                                aux |= 4U << k;
                                if (fi.cls[k] == 'f') aux |= 16U << k;
                            } else if (ir->value_types[av[k]] != SP_TIR_T_I64) okargs = 0;
                        }
                        if (!okargs) { why = "ffi call: argument type"; goto done; }
                        switch (fi.ret) {
                        case FFJ_I32: ext = 1U; break; case FFJ_U32: ext = 2U; break; case FFJ_I16: ext = 3U; break;
                        case FFJ_U16: ext = 4U; break; case FFJ_I8: ext = 5U; break; case FFJ_U8: ext = 6U; break;
                        default: break;
                        }
                        aux |= ext << 8;
                        if (fi.ret == FFJ_F32) aux |= 64U;
                        if (!trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)nf) ||
                            !sp_tir_emit_ffcall(ir, (fi.ret == FFJ_F64 || fi.ret == FFJ_F32) ? SP_TIR_T_F64 : SP_TIR_T_I64, (uint64_t)(uintptr_t)fi.fn, aux, av[0], av[1], &r)) { why = "ffi call operands"; goto done; }
                        stack[depth++] = r;
                        break;
                    }
                }
                if (nf != NULL && nf->nat != NULL && n == 1U && nvobj != 0U && strcmp(nf->nat->name, "len") == 0) {   /* len of a sunk array literal */
                    VObj *lv = trace_vobj_find(vobj, nvobj, args[0]);
                    if (lv != NULL && lv->arr) {
                        if (!sp_tir_emit_const_i64(ir, (int64_t)lv->nf, &r)) goto done;
                        stack[depth++] = r;
                        break;
                    }
                }
                if (nf != NULL && nf->nat != NULL && n == 1U && strcmp(nf->nat->name, "len") == 0 && ir->value_types[args[0]] == SP_TIR_T_REF &&
                    trace_ir_runtime_type(ir, args[0]) == (uint8_t)T_STRING) {   /* a string's length: 32 bits, where an array keeps 64 */
                    SpTIRValue l, m;
                    _Static_assert(offsetof(SString, len) == offsetof(SArray, len), "alen reads the length of a string too");
                    if (!sp_tir_emit_alen(ir, args[0], &l) || !sp_tir_emit_const_i64(ir, INT64_C(0xffffffff), &m) || !sp_tir_emit_binary(ir, SP_TIR_IAND, l, m, &r)) goto done;
                    stack[depth++] = r;
                    break;
                }
                if (nf == NULL || nf->nat == NULL || n != 1U || strcmp(nf->nat->name, "len") != 0 ||
                    ir->value_types[args[0]] != SP_TIR_T_REF || trace_ir_runtime_type(ir, args[0]) != (uint8_t)T_ARRAY) { why = "native call: not len(array)"; goto done; }
                if (array_stored) { why = "len after an append / array write in the same iteration"; goto done; }   /* writes are deferred to the iteration's end */
                if (!sp_tir_emit_alen(ir, args[0], &r)) goto done;
                stack[depth++] = r;
                break;
            }
            if (po->leaf) {   /* a native leaf predicate: identity guard, integer arguments, one call */
                const SFunc *lh = fv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? fhint[fv] : NULL;
                if (lh == NULL || ir->value_types[fv] != SP_TIR_T_REF || trace_ir_runtime_type(ir, fv) != (uint8_t)T_FUNCTION ||
                    lh->proto != po->callee || lh->proto->leaf == NULL || (n != 1U && n != 2U)) { why = "call: leaf predicate callee"; goto done; }
                {
                    int by_proto = 0;
                    for (uint32_t q = 0U; q < slot_count; q++) if (used[q] && phi[q] == fv) by_proto = 1;
                    if (!trace_guard_fn(ir, &gs, fv, lh, by_proto)) goto done;
                }
                {
                    void *lfn = jit_leaf_fn(lh->proto->leaf);
                    if (!sp_tir_emit_leafcall(ir, jit_leaf_is_bool(lh->proto->leaf) ? SP_TIR_T_BOOL : SP_TIR_T_I64,
                                              (uint64_t)(uintptr_t)lfn, args[0], n == 2U ? args[1] : 0U, n, &r)) { why = "leaf call operands"; goto done; }
                }
                stack[depth++] = r;
                break;
            }
            if (fv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U && chint[fv] != NULL &&
                ir->value_types[fv] == SP_TIR_T_REF && trace_ir_runtime_type(ir, fv) == (uint8_t)T_CLASS) {
                const SClass *kc = chint[fv];
                SpTIRValue inst;
                if (kc->fast != 1 || kc->init == NULL || kc->init->proto != po->callee || po->callee->nparams != (int)n + 1 ||
                    kc->nfields > 30) { why = "constructor: class is not in the fast shape"; goto done; }
                if (!trace_guard_once(ir, &gs, 1, fv, (uint64_t)(uintptr_t)kc) ||
                    !sp_tir_emit_newinst(ir, (uint64_t)(uintptr_t)kc, &inst)) goto done;
                if (inst < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) khint[inst] = kc; else goto done;
                if (cand != NULL) {   /* sunk: the allocation exists only as a name for its fields */
                    if (nvobj >= 8U || kc->nfields > 8 || !sp_tir_mark_virtual(ir, inst, 0U)) { why = "too many sunk objects"; goto done; }
                    vobj[nvobj].id = inst; vobj[nvobj].cls = kc; vobj[nvobj].nf = (unsigned)kc->nfields;
                    for (int f = 0; f < kc->nfields; f++) { vobj[nvobj].fv[f] = 0U; vobj[nvobj].tag[f] = (uint8_t)(kc->dflt != NULL ? kc->dflt[f].type : T_NIL); }
                    nvobj++;
                }
                blvl++;
                ffn[blvl] = 0U; ffh[blvl] = NULL; fbase[blvl] = depth; fctor[blvl] = inst;
                memset(fl[blvl], 0, sizeof fl[blvl]);
                fl[blvl][0] = inst;
                for (unsigned k = 0U; k < n; k++) fl[blvl][k + 1U] = args[k];
                break;
            }
            fh = fv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? fhint[fv] : NULL;
#if SP_JIT_X86
            if (g_tvm->lua && fh != NULL && fh->nat != NULL && n == 2U && lua_trace_native(fh->nat) == 22) {   /* L.eq(a, b) that called the __eq both tables have: they are not the same one */
                const SFunc *hf = NULL, *hg = NULL;
                SpTIRValue ff = 0U, fg = 0U;
                int have = 1;
                for (unsigned k = 0U; k < 2U; k++) have = have && ir->value_types[args[k]] == SP_TIR_T_REF && trace_ir_runtime_type(ir, args[k]) == (uint8_t)T_TABLE;
                if (!have || po->callee->nparams != 2 || po->callee->has_rest || po->callee->lua != 3 || args[0] == args[1] ||
                    trace_metamethod(ir, &gs, &tes, &fs, &mts, trace_vobj_find(vobj, nvobj, args[0]), args[0] < TRACE_LIM ? thint[args[0]] : NULL, args[0], lua_op_name(g_tvm, OP_EQ), po->callee, &hf, &ff) <= 0 ||
                    trace_metamethod(ir, &gs, &tes, &fs, &mts, trace_vobj_find(vobj, nvobj, args[1]), args[1] < TRACE_LIM ? thint[args[1]] : NULL, args[1], lua_op_name(g_tvm, OP_EQ), po->callee, &hg, &fg) <= 0 ||
                    hf != hg || ff != fg) { why = "comparison by __eq"; goto done; }
                if (trace_vobj_find(vobj, nvobj, args[0]) == NULL && trace_vobj_find(vobj, nvobj, args[1]) == NULL && !sp_tir_emit_neguard(ir, args[0], args[1])) goto done;
                blvl++;
                ffn[blvl] = ff; ffh[blvl] = hf; fbase[blvl] = depth; fctor[blvl] = 0U;
                memset(fl[blvl], 0, sizeof fl[blvl]);
                fl[blvl][0] = args[0]; fl[blvl][1] = args[1];
                break;
            }
#if SP_JIT_X86
            if (g_tvm->lua && fh != NULL && fh->nat != NULL && n == 2U && lua_trace_native(fh->nat) == 4) {   /* L.miss(t, name) that called a function in __index */
                const SString *const mk = args[1] < TRACE_LIM ? skey[args[1]] : NULL;
                const VObj *mo = trace_vobj_find(vobj, nvobj, args[0]);
                const STable *mh = args[0] < TRACE_LIM ? thint[args[0]] : NULL;
                const SFunc *hf = NULL;
                SpTIRValue ff = 0U, self = args[0], mv, mb;
                if (mk == NULL || po->callee->nparams != 2 || po->callee->has_rest || (mo == NULL ? mh == NULL : mo->arr != 2)) { why = "__index function: of what"; goto done; }
                for (unsigned lvl2 = 0U; lvl2 < 6U && hf == NULL; lvl2++) {
                    const SString *const ik = g_tvm->lua_names[0];
                    STable *mt;
                    uint32_t me;
                    if (mo != NULL ? mo->metah == NULL : mh->meta == NULL) break;
                    if ((mo == NULL && !trace_lacks(ir, &tes, mh, self, mk)) || !trace_metatable(ir, &gs, mo, mh, self, &mts, &mt, &mv)) break;
                    if (table_find_sstr(mt, ik) < 0 || !trace_tent(ir, &tes, mt, mv, ik, &me, &mb)) break;
                    const SpValue hv = mt->ents[me].val;
                    const uint32_t at = me * (uint32_t)sizeof(TEntry) + (uint32_t)offsetof(TEntry, val);
                    if (hv.type == T_FUNCTION) {
                        if (AS_FUNC(hv)->proto != po->callee || !trace_field_access(ir, &fs, 0, mb, at, 0U, SP_TIR_T_REF, (uint8_t)T_FUNCTION, &ff) || !trace_guard_fn(ir, &gs, ff, AS_FUNC(hv), 1)) break;
                        hf = AS_FUNC(hv);
                    } else {
                        if (hv.type != T_TABLE || !trace_field_access(ir, &fs, 0, mb, at, 0U, SP_TIR_T_REF, (uint8_t)T_TABLE, &self)) break;
                        mo = NULL;
                        mh = AS_TABLE(hv);
                        if (self < TRACE_LIM) thint[self] = mh;
                    }
                }
                if (hf == NULL) { why = "__index function: not found"; goto done; }
                blvl++;
                ffn[blvl] = ff; ffh[blvl] = hf; fbase[blvl] = depth; fctor[blvl] = 0U;
                memset(fl[blvl], 0, sizeof fl[blvl]);
                fl[blvl][0] = self; fl[blvl][1] = args[1];
                break;
            }
#endif
            if (g_tvm->lua && ir->value_types[fv] == SP_TIR_T_REF && trace_ir_runtime_type(ir, fv) == (uint8_t)T_TABLE) {   /* a table with __call: it becomes the first argument */
                const SFunc *hf = NULL;
                SpTIRValue ff = 0U;
                if (n >= 16U || trace_metamethod(ir, &gs, &tes, &fs, &mts, trace_vobj_find(vobj, nvobj, fv), fv < TRACE_LIM ? thint[fv] : NULL, fv, lua_op_name(g_tvm, OP_CALL), po->callee, &hf, &ff) <= 0) {
                    why = "call of a table"; goto done;
                }
                for (unsigned k = n; k > 0U; k--) args[k] = args[k - 1U];
                args[0] = fv;
                n++;
                blvl++;
                ffn[blvl] = ff; ffh[blvl] = hf; fbase[blvl] = depth; fctor[blvl] = 0U;
                memset(fl[blvl], 0, sizeof fl[blvl]);
                if (n > (unsigned)po->callee->nparams && !po->callee->has_rest) n = (unsigned)po->callee->nparams;
                for (unsigned k = 0U; k < n; k++) fl[blvl][k] = args[k];
                if (!trace_fill_defaults(ir, po->callee, n, fl[blvl], tg_v, tg_k, &ntg)) goto done;
                if (po->callee->has_rest && !trace_rest_list(ir, po->callee, args, n, fl[blvl], vobj, &nvobj)) { why = "rest parameter"; goto done; }
                break;
            }
#endif
            if (fh != NULL && ir->value_types[fv] == SP_TIR_T_I64) {   /* a class method (see GET_MEMBER): nothing to guard, the class was */
                if (fh->proto != po->callee) { why = "call: callee is not the class method"; goto done; }
                blvl++;
                ffn[blvl] = 0U; ffh[blvl] = fh; fbase[blvl] = depth; fctor[blvl] = 0U;
                memset(fl[blvl], 0, sizeof fl[blvl]);
                for (unsigned k = 0U; k < n; k++) fl[blvl][k] = args[k];
                if (!trace_fill_defaults(ir, po->callee, n, fl[blvl], tg_v, tg_k, &ntg)) goto done;
                if (po->callee->has_rest && !trace_rest_list(ir, po->callee, args, n, fl[blvl], vobj, &nvobj)) { why = "rest parameter"; goto done; }
                break;
            }
            if (fh == NULL || ir->value_types[fv] != SP_TIR_T_REF || trace_ir_runtime_type(ir, fv) != (uint8_t)T_FUNCTION ||
                fh->proto != po->callee) { why = "call: callee is not a known closure"; goto done; }
            {   /* a closure read from an array differs per iteration, and one held in a local variable is made anew each time its expression
                 * runs (xs.map(x => x + r)): only its prototype is guarded, the upvalue cells are read through it */
                int by_proto = po->tinv != 0U;
                for (uint32_t q = 0U; q < slot_count; q++) if (used[q] && phi[q] == fv) by_proto = 1;
                for (size_t q = 0U; q < ir->count; q++) if (ir->inst[q].dst == fv && (ir->inst[q].op == SP_TIR_ALOAD || ir->inst[q].op == SP_TIR_FLOAD)) by_proto = 1;   /* (objects made by one constructor each have a closure of their own) */
                if (!trace_guard_fn(ir, &gs, fv, fh, by_proto)) goto done;
            }
            blvl++;
            ffn[blvl] = fv; ffh[blvl] = fh; fbase[blvl] = depth; fctor[blvl] = 0U;
            memset(fl[blvl], 0, sizeof fl[blvl]);
            if (g_tvm->lua && n > (unsigned)po->callee->nparams && !po->callee->has_rest) n = (unsigned)po->callee->nparams;
            for (unsigned k = 0U; k < n; k++) fl[blvl][k] = args[k];
            if (!trace_fill_defaults(ir, po->callee, n, fl[blvl], tg_v, tg_k, &ntg)) goto done;
            if (po->callee->has_rest && !trace_rest_list(ir, po->callee, args, n, fl[blvl], vobj, &nvobj)) { why = "rest parameter"; goto done; }
            break;
        }
        case OP_INVOKE: case OP_INVOKE_NAMED: if (po->native && po->arg == 0U) {   /* array.pop(): the last element, and the length drops at the iteration's end */
            const SpValue *nmv = &po->proto->consts[po->target];
            const SArray *h;
            SpTIRValue recv, alen, one, idx, pv;
            SpTIRType ety;
            if (depth < 1U) goto done;
            recv = stack[--depth];
            h = recv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? vhint[recv] : NULL;
            if (nmv->type != T_STRING || AS_STR(*nmv)->len != 3U || memcmp(AS_STR(*nmv)->dp, "pop", 3U) != 0 ||
                ir->value_types[recv] != SP_TIR_T_REF || trace_ir_runtime_type(ir, recv) != (uint8_t)T_ARRAY || h == NULL || h->len <= 0) {
                why = "array method not supported"; goto done;
            }
            if (array_stored || pop_at != 0U) { why = "pop after another array write"; goto done; }
            { const SpValue e0 = array_get(h, 0);
              switch (e0.type) { case T_INT: ety = SP_TIR_T_I64; break; case T_FLOAT: ety = SP_TIR_T_F64; break; case T_BOOL: ety = SP_TIR_T_BOOL; break;
                                 default: why = "pop: element type"; goto done; }
              if (!sp_tir_emit_alen(ir, recv, &alen) || !sp_tir_emit_const_i64(ir, 1, &one) || !sp_tir_emit_binary(ir, SP_TIR_ISUB, alen, one, &idx) ||
                  !sp_tir_emit_aload(ir, ety, (uint8_t)e0.type, recv, idx, &pv)) goto done;
              if (array_packed(h)) ir->inst[ir->count - 1U].aux |= 4U;
              if (!sp_tir_emit_astore(ir, recv, idx, idx)) goto done;
              ir->inst[ir->count - 1U].imm = 0x1000U;   /* the length becomes idx */
              pop_at = ir->count;
              array_stored = 1; ast_other = 1;
              stack[depth++] = pv;
            }
            break;
        } else if (po->native) {
            SpTIRValue arg, recv;
            const SModule *md;
            SpValue fvn;
            const char *nm = NULL;
#if SP_JIT_X86
            if (po->arg >= 1U && g_tvm->lua && depth > po->arg) {   /* L.cat(a, b), string.format(f, x) */
                const SpTIRValue mv = stack[depth - po->arg - 1U];
                const SModule *const mh = mv < TRACE_LIM ? mhint[mv] : NULL;
                SpValue fnv;
                if (mh != NULL && ir->value_types[mv] == SP_TIR_T_REF && trace_ir_runtime_type(ir, mv) == (uint8_t)T_MODULE &&
                    table_get_sstr(mh->exports, AS_STR(po->proto->consts[po->target]), &fnv) && fnv.type == T_FUNCTION && AS_FUNC(fnv)->nat != NULL && lua_text_native(AS_FUNC(fnv)->nat) != 0) {
                    if (!trace_guard_once(ir, &gs, 1, mv, (uint64_t)(uintptr_t)mh)) goto done;
                    const int before = array_stored;
                    if (!trace_text_value(ir, AS_FUNC(fnv)->nat, &stack[depth - po->arg], po->arg, SEEN(po), i + 1U, vobj, &nvobj, po->pred != 0U ? NULL : &array_stored, &r, &why)) goto done;
                    if (array_stored != before) ast_other = 1;
                    depth -= po->arg + 1U;
                    stack[depth++] = r;
                    break;
                }
            }
#endif
            if (po->arg > 3U) { why = "native call: function not supported"; goto done; }
#if SP_JIT_X86
            if (po->arg == 3U) {   /* {a, b, ...} and {f(x)}: the values of a list whose length is known, behind the ones the constructor has */
                if (depth < 4U) goto done;
                depth -= 4U;
                recv = stack[depth];
                const VObj *const tv = nvobj != 0U ? trace_vobj_find(vobj, nvobj, stack[depth + 1U]) : NULL, *const xv = nvobj != 0U ? trace_vobj_find(vobj, nvobj, stack[depth + 3U]) : NULL;
                int64_t at = 0;
                SpTIRValue inst;
                md = recv < TRACE_LIM ? mhint[recv] : NULL;
                if (md == NULL || !g_tvm->lua || ir->value_types[recv] != SP_TIR_T_REF || trace_ir_runtime_type(ir, recv) != (uint8_t)T_MODULE || !table_get_sstr(md->exports, AS_STR(po->proto->consts[po->target]), &fvn) ||
                    fvn.type != T_FUNCTION || AS_FUNC(fvn)->nat == NULL || lua_trace_native(AS_FUNC(fvn)->nat) != 28) { why = "native call of three arguments"; goto done; }
                if (tv == NULL || tv->metah != NULL || tv->phi || !(tv->arr == 3 || (tv->arr == 2 && tv->nf == 0U)) || !trace_const_i64(ir, stack[depth + 2U], &at) || at != (int64_t)tv->nf + 1) { why = "L.ext: which table"; goto done; }
                if (xv == NULL || xv->arr != 1 || tv->nf + xv->nf > TRACE_LIT_MAX || nvobj >= VOBJ_MAX) { why = "L.ext: which values"; goto done; }
                if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) goto done;
                if (xv->nf == 0U) { stack[depth] = stack[depth + 1U]; depth++; break; }
                const unsigned have = tv->nf, all = have + xv->nf;
                for (unsigned k = 0U; k < xv->nf; k++) {
                    const VObj *const eo = trace_vobj_find(vobj, nvobj, xv->fv[k]);
                    if (eo != NULL ? eo->arr != 2 && eo->arr != 3 : trace_ir_runtime_type(ir, xv->fv[k]) == (uint8_t)T_NIL || trace_ir_runtime_type(ir, xv->fv[k]) == UINT8_MAX) { why = "L.ext: value type"; goto done; }
                }
                memset(&vobj[nvobj], 0, sizeof vobj[nvobj]);
                for (unsigned k = 0U; k < all; k++) vobj[nvobj].fv[k] = k < have ? tv->fv[k] : xv->fv[k - have];
                if (!sp_tir_emit_newinst(ir, (1ULL << 63) | (1ULL << 62) | all, &inst) || !sp_tir_mark_virtual(ir, inst, 0U)) goto done;
                vobj[nvobj].id = inst; vobj[nvobj].arr = 3; vobj[nvobj].nf = all;
                nvobj++;
                stack[depth++] = inst;
                break;
            }
#endif
            if (po->arg == 2U) {   /* math.max(a, b) / math.min(a, b) */
                SpTIRValue a2, b2;
                if (depth < 3U) goto done;
                b2 = stack[--depth];
                a2 = stack[--depth];
                recv = stack[--depth];
                md = recv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? mhint[recv] : NULL;
                if (md == NULL || ir->value_types[recv] != SP_TIR_T_REF || trace_ir_runtime_type(ir, recv) != (uint8_t)T_MODULE ||
                    !table_get_sstr(md->exports, AS_STR(po->proto->consts[po->target]), &fvn) || fvn.type != T_FUNCTION || AS_FUNC(fvn)->nat == NULL) {
                    why = "native call: not a module function"; goto done;
                }
#if SP_JIT_X86
                if (lua_trace_native(AS_FUNC(fvn)->nat) == 4) {   /* the key b2 that the table a2 lacks: through __index */
                    const SString *mk = b2 < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? skey[b2] : NULL;
                    const VObj *mo = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a2) : NULL;
                    const STable *mh = a2 < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? thint[a2] : NULL;
                    SpTIRValue mv = a2, mb;
                    uint32_t me;
                    int got = 0;
                    if (mo != NULL ? mo->arr == 2 && mo->metah == NULL : mh != NULL && mh->meta == NULL) {   /* the table has just been found to lack the key, and there is nothing more to look in */
                        if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || (mo == NULL && !sp_tir_emit_nometa(ir, a2)) || !sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done;
                        stack[depth++] = r;
                        break;
                    }
                    if (mk == NULL || (mh == NULL && (mo == NULL || mo->arr != 2)) || !trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) { why = "L.miss: not a name in a table"; goto done; }
                    for (unsigned lvl2 = 0U; lvl2 < 6U && !got; lvl2++) {
                        const SString *ik = g_tvm->lua_names[0];
                        const STable *nh;
                        SpTIRType mty;
                        int64_t me2;
                        STable *mt;
                        if (mo == NULL ? mh->meta == NULL : mo->metah == NULL) {   /* nothing more to look in: nil */
                            if (mo == NULL && (!trace_lacks(ir, &tes, mh, mv, mk) || !sp_tir_emit_nometa(ir, mv))) { why = "L.miss: absent key"; goto done; }
                            if (!sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done;
                            got = 1;
                            break;
                        }
                        if ((mo == NULL && !trace_lacks(ir, &tes, mh, mv, mk)) || ik == NULL || !trace_metatable(ir, &gs, mo, mh, mv, &mts, &mt, &mv)) { why = "L.miss: no metatable"; goto done; }
                        mo = NULL;
                        mh = mt;
                        if (table_find_sstr(mh, ik) < 0) {   /* a metatable without __index */
                            if (!trace_lacks(ir, &tes, mh, mv, ik) || !sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) { why = "L.miss: absent key"; goto done; }
                            got = 1;
                            break;
                        }
                        if (!trace_tent(ir, &tes, mh, mv, ik, &me, &mb) || mh->ents[me].val.type != T_TABLE) { why = "L.miss: __index is no table"; goto done; }
                        nh = AS_TABLE(mh->ents[me].val);
                        if (!trace_field_access(ir, &fs, 0, mb, me * (uint32_t)sizeof(TEntry) + (uint32_t)offsetof(TEntry, val), 0U, SP_TIR_T_REF, (uint8_t)T_TABLE, &mv)) { why = "L.miss: pending write"; goto done; }
                        mh = nh;
                        me2 = table_find_sstr(mh, mk);
                        if (me2 < 0) continue;
                        if (!trace_tent(ir, &tes, mh, mv, mk, &me, &mb) || !trace_value_type(mh->ents[me].val.type, &mty) ||
                            !trace_field_access(ir, &fs, 0, mb, me * (uint32_t)sizeof(TEntry) + (uint32_t)offsetof(TEntry, val), 0U, mty, NUM_TAG(mh->ents[me].val.type), &r)) { why = "L.miss: key not at a known place"; goto done; }
                        if (mty == SP_TIR_T_REF && r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) {
                            const SpValue ev = mh->ents[me].val;
                            if (ev.type == T_ARRAY) vhint[r] = AS_ARRAY(ev);
                            else if (ev.type == T_INSTANCE) ihint[r] = AS_INSTANCE(ev);
                            else if (ev.type == T_TABLE) thint[r] = AS_TABLE(ev);
                            else if (ev.type == T_FUNCTION) fhint[r] = AS_FUNC(ev);
                        }
                        got = 1;
                    }
                    if (!got) { why = "L.miss: not found"; goto done; }
                    stack[depth++] = r;
                    break;
                }
#endif
#if SP_JIT_X86
                if (lua_trace_native(AS_FUNC(fvn)->nat) == 27) {   /* rawget(t, name) */
                    const SString *const mk = b2 < TRACE_LIM ? skey[b2] : NULL;
                    const STable *const mh = a2 < TRACE_LIM ? thint[a2] : NULL;
                    if (mk == NULL || mh == NULL || trace_vobj_find(vobj, nvobj, a2) != NULL || ir->value_types[a2] != SP_TIR_T_REF || trace_ir_runtime_type(ir, a2) != (uint8_t)T_TABLE ||
                        !trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) { why = "rawget: of what"; goto done; }
                    if (table_find_sstr(mh, mk) < 0) {
                        if (!trace_lacks(ir, &tes, mh, a2, mk) || !sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) { why = "rawget: absent key"; goto done; }
                    } else {
                        uint32_t me;
                        SpTIRValue mb;
                        SpTIRType mty;
                        if (!trace_tent(ir, &tes, mh, a2, mk, &me, &mb) || !trace_value_type(mh->ents[me].val.type, &mty) ||
                            !trace_field_access(ir, &fs, 0, mb, me * (uint32_t)sizeof(TEntry) + (uint32_t)offsetof(TEntry, val), 0U, mty, NUM_TAG(mh->ents[me].val.type), &r)) { why = "rawget: value"; goto done; }
                        if (mty == SP_TIR_T_REF && r < TRACE_LIM) {
                            const SpValue ev = mh->ents[me].val;
                            if (ev.type == T_ARRAY) vhint[r] = AS_ARRAY(ev);
                            else if (ev.type == T_INSTANCE) ihint[r] = AS_INSTANCE(ev);
                            else if (ev.type == T_TABLE) thint[r] = AS_TABLE(ev);
                            else if (ev.type == T_FUNCTION) fhint[r] = AS_FUNC(ev);
                        }
                    }
                    stack[depth++] = r;
                    break;
                }
#endif
                if (lua_trace_native(AS_FUNC(fvn)->nat) == 20) {   /* setmetatable({...}, M) */
                    VObj *so = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a2) : NULL;
                    STable *mh = b2 < TRACE_LIM ? (STable *)(uintptr_t)thint[b2] : NULL;
                    if (so != NULL && so->metah != NULL && so->arr == 2) {   /* another one takes its place (an object of a derived class): the first must not protect itself */
#if SP_JIT_X86
                        STable *ph;
                        SpTIRValue pv;
                        if (!trace_metatable(ir, &gs, so, NULL, a2, &mts, &ph, &pv) || !trace_lacks(ir, &tes, ph, pv, g_tvm->lua_names[17])) { why = "setmetatable: a protected metatable"; goto done; }
#else
                        why = "setmetatable: a second metatable";
                        goto done;
#endif
                    }
                    if (so == NULL || so->arr != 2 || so->real || mh == NULL || ir->value_types[b2] != SP_TIR_T_REF || trace_ir_runtime_type(ir, b2) != (uint8_t)T_TABLE ||
                        !trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || !trace_guard_once(ir, &gs, 1, b2, (uint64_t)(uintptr_t)mh) || !trace_pin(v_obj(T_TABLE, mh))) { why = "setmetatable: not of a new table"; goto done; }
                    so->metah = mh;
                    stack[depth++] = a2;
                    break;
                }
                {
                    const SpTIRValue av[2] = {a2, b2};
                    const int lk2 = lua_trace_native(AS_FUNC(fvn)->nat);
                    if (lk2 >= 5 && lk2 != 7) {
                        if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) goto done;
                        if (lk2 == 22) {   /* Lua's a == b */
                            stack[depth++] = a2;
                            stack[depth++] = b2;
                            cmp_op = OP_EQ;
                            goto compare;
                        }
#if SP_JIT_X86
                        if (lk2 == 24) {   /* table.insert(t, v) */
                            if (!path_pops(path, np, i) || po->pred != 0U) { why = "table.insert: where"; goto done; }
                            ins_a = arg = a2;
                            ins_v = b2;
                            goto lua_len;
                        }
#endif
                        if (lk2 == 23) {   /* select(n, ...) as one value: of a list whose values are known, or of one that is there */
                            const VObj *lv = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a2) : NULL;
                            const SArray *h = a2 < TRACE_LIM ? vhint[a2] : NULL;
                            int64_t k2 = 0;
                            const int kc2 = trace_const_i64(ir, b2, &k2);
                            if (lv != NULL) {
                                if (lv->arr != 1 || !kc2) { why = "L.pick: which"; goto done; }
                                if (k2 < 0) k2 += (int64_t)lv->nf + 1;
                                if (k2 < 1) { why = "L.pick: which"; goto done; }
                                if ((uint64_t)k2 <= lv->nf) r = lv->fv[k2 - 1];
                                else if (!sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done;
                            } else {
                                SpTIRValue one, ix;
                                SpTIRType ety;
                                SpValue e0;
                                if (h == NULL || h->len <= 0 || array_stored || ir->value_types[b2] != SP_TIR_T_I64 || (e0 = array_get(h, 0), e0.type != T_INT && e0.type != T_FLOAT) || !trace_value_type(e0.type, &ety)) { why = "L.pick: list"; goto done; }
                                if (kc2 ? k2 < 1 || !sp_tir_emit_const_i64(ir, k2 - 1, &ix) : !sp_tir_emit_const_i64(ir, 1, &one) || !sp_tir_emit_binary(ir, SP_TIR_ISUB, b2, one, &ix)) { why = "L.pick: which"; goto done; }
                                if (!sp_tir_emit_aload(ir, ety, (uint8_t)e0.type, a2, ix, &r)) goto done;
                                if (array_packed(h)) ir->inst[ir->count - 1U].aux |= 4U;
                            }
                        }
                        else if (lk2 >= 10) { if ((why = trace_lua_bit(ir, lk2, a2, b2, &r)) != NULL) goto done; }
                        else if (lk2 == 6) { if ((why = trace_lua_byte(ir, a2, b2, &r)) != NULL) goto done; }
                        else {   /* the k-th value a call gave */
                            const VObj *lv = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a2) : NULL;
                            int64_t k2 = -1;
                            const uint8_t rt = trace_ir_runtime_type(ir, a2);
                            if (!trace_const_i64(ir, b2, &k2) || k2 < 0) { why = "L.nth: which"; goto done; }
                            if (lv != NULL && lv->arr == 1) { if ((uint64_t)k2 < lv->nf) r = lv->fv[k2]; else if (!sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done; }
                            else if (lv != NULL || rt == (uint8_t)T_ARRAY || rt == UINT8_MAX) { why = "L.nth: a list"; goto done; }
                            else if (k2 == 0) r = a2;
                            else if (!sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done;
                        }
                        stack[depth++] = r;
                        break;
                    }
                    if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || (why = trace_math_call(ir, AS_FUNC(fvn)->nat, av, 2U, &r)) != NULL) goto done;
                }
                stack[depth++] = r;
                break;
            }
            if (depth < 2U) goto done;
            arg = stack[--depth];
            recv = stack[--depth];
            md = recv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? mhint[recv] : NULL;
            if (md == NULL && ir->value_types[recv] == SP_TIR_T_REF && trace_ir_runtime_type(ir, recv) == (uint8_t)T_ARRAY) {   /* array.append(v) */
                const SpValue *nmv = &po->proto->consts[po->target];
                SpTIRValue alen;
                if (nmv->type != T_STRING || AS_STR(*nmv)->len != 6U || memcmp(AS_STR(*nmv)->dp, "append", 6U) != 0) { why = "array method not supported"; goto done; }
                if (!path_pops(path, np, i)) { why = "append result is used"; goto done; }
                if (!trace_vobj_real(ir, vobj, nvobj, arg)) { why = "a sunk object escapes into an array"; goto done; }
                if (ir->value_types[arg] == SP_TIR_T_REF && !trace_ref_storable(ir, vobj, nvobj, arg)) { why = "append of a reference"; goto done; }
                if (!sp_tir_emit_alen(ir, recv, &alen) || !sp_tir_emit_aappend(ir, recv, alen, arg) || !sp_tir_emit_const_bool(ir, 0, &r)) goto done;
                array_stored = 1; ast_other = 1;
                stack[depth++] = r;   /* the call's value (nil), popped by the next instruction */
                break;
            }
            if (md == NULL || ir->value_types[recv] != SP_TIR_T_REF || trace_ir_runtime_type(ir, recv) != (uint8_t)T_MODULE ||
                !table_get_sstr(md->exports, AS_STR(po->proto->consts[po->target]), &fvn) || fvn.type != T_FUNCTION || AS_FUNC(fvn)->nat == NULL) {
                why = "native call: not a module function"; goto done;
            }
            {
                int lk;   /* (no initialiser: lua_len is jumped to) */
                lk = lua_trace_native(AS_FUNC(fvn)->nat);
                if (lk == 1 && nvobj != 0U && trace_vobj_find(vobj, nvobj, arg) != NULL) {
                    const VObj *lv = trace_vobj_find(vobj, nvobj, arg);
                    if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) goto done;
                    if (lv->arr != 1) { stack[depth++] = arg; break; }
                    stack[depth++] = lv->fv[0];
                    break;
                }
                if (lk == 18 || lk == 19) {
                    if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || (why = trace_lua_bit(ir, lk, arg, arg, &r)) != NULL) goto done;
                    stack[depth++] = r;
                    break;
                }
#if SP_JIT_X86
                if (lk == 29) {   /* getmetatable(t) */
                    const VObj *const mo = nvobj != 0U ? trace_vobj_find(vobj, nvobj, arg) : NULL;
                    const STable *const mh = arg < TRACE_LIM ? thint[arg] : NULL;
                    STable *mt;
                    SpTIRValue mv;
                    if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) goto done;
                    if (mo != NULL ? mo->arr != 2 && mo->arr != 3 : mh == NULL || trace_ir_runtime_type(ir, arg) != (uint8_t)T_TABLE) { why = "getmetatable: of what"; goto done; }
                    if (mo != NULL ? mo->metah == NULL : mh->meta == NULL) {
                        if ((mo == NULL && !sp_tir_emit_nometa(ir, arg)) || !sp_tir_emit_const_ref(ir, (uint8_t)T_NIL, 0U, &r)) goto done;
                    } else {
                        if (!trace_metatable(ir, &gs, mo, mh, arg, &mts, &mt, &mv) || !trace_lacks(ir, &tes, mt, mv, g_tvm->lua_names[17])) { why = "getmetatable: a protected one"; goto done; }
                        thint[mv] = mt;
                        r = mv;
                    }
                    stack[depth++] = r;
                    break;
                }
                if (lk == 8 && i + 1U < np && path[i + 1U].op == OP_FOR_PREP && path[i + 1U].lvl == po->lvl) {   /* for _, v in ipairs(t) inside the traced loop: FOR_PREP gets the table itself */
                    if (ir->value_types[arg] != SP_TIR_T_REF || trace_ir_runtime_type(ir, arg) != (uint8_t)T_TABLE || arg >= TRACE_LIM || (thint[arg] == NULL && (nvobj == 0U || trace_vobj_find(vobj, nvobj, arg) == NULL || trace_vobj_find(vobj, nvobj, arg)->arr != 3))) { why = "ipairs: not a table"; goto done; }
                    if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) goto done;
                    ipairs_at = i + 1U;
                    if (!trace_ints(ir, &lists, thint, TRACE_LIM, &arg)) { why = "ipairs: too many lists"; goto done; }
                    stack[depth++] = arg;
                    break;
                }
#endif
                if (lk == 21) {   /* the results of a call as a list, to be spread: only OP_CALL_SPREAD takes it */
                    const uint8_t rt = trace_ir_runtime_type(ir, arg);
                    const VObj *lv = nvobj != 0U ? trace_vobj_find(vobj, nvobj, arg) : NULL;
                    SpTIRValue inst;
                    if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) goto done;
                    if (lv != NULL && lv->arr == 1) { stack[depth++] = arg; break; }
                    if ((lv == NULL && (rt == (uint8_t)T_ARRAY || rt == (uint8_t)T_NIL || rt == UINT8_MAX)) || nvobj >= VOBJ_MAX) { why = "L.mv: a list"; goto done; }
                    if (!sp_tir_emit_newinst(ir, (1ULL << 63) | 1U, &inst) || !sp_tir_mark_virtual(ir, inst, 0U)) goto done;
                    memset(&vobj[nvobj], 0, sizeof vobj[nvobj]);
                    vobj[nvobj].id = inst; vobj[nvobj].arr = 1; vobj[nvobj].nf = 1U; vobj[nvobj].fv[0] = arg;
                    nvobj++;
                    stack[depth++] = inst;
                    break;
                }
                if (lk == 1) {   /* the first of a call's results: a value that is no list (several results come as one) is it */
                    const uint8_t rt = trace_ir_runtime_type(ir, arg);
                    if (rt == (uint8_t)T_ARRAY || rt == UINT8_MAX || (arg < TRACE_LIM && fhint[arg] != NULL && ir->value_types[arg] != SP_TIR_T_REF)) { why = "L.one: a list"; goto done; }
                    if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) goto done;
                    stack[depth++] = arg;
                    break;
                }
#if SP_JIT_X86
                if (lk == 2) {
                lua_len: ;
                    const VObj *const lv = nvobj != 0U ? trace_vobj_find(vobj, nvobj, arg) : NULL;
                    if (lv != NULL && lv->arr == 3) {
                        if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || !sp_tir_emit_const_i64(ir, (int64_t)lv->nf, &r)) goto done;
                        if (ins_v != 0U) goto lua_insert;
                        stack[depth++] = r;
                        break;
                    }
                    if (ins_v == 0U && ir->value_types[arg] == SP_TIR_T_REF && trace_ir_runtime_type(ir, arg) == (uint8_t)T_STRING) {   /* 32 bits, where an array keeps 64 */
                        SpTIRValue l, m;
                        if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || !sp_tir_emit_alen(ir, arg, &l) || !sp_tir_emit_const_i64(ir, INT64_C(0xffffffff), &m) ||
                            !sp_tir_emit_binary(ir, SP_TIR_IAND, l, m, &r)) goto done;
                        stack[depth++] = r;
                        break;
                    }
                    if (ir->value_types[arg] != SP_TIR_T_REF || trace_ir_runtime_type(ir, arg) != (uint8_t)T_TABLE || trace_vobj_find(vobj, nvobj, arg) != NULL) { why = "#t: not a table, or one that may grow"; goto done; }
                    if (!trace_ints(ir, &lists, thint, TRACE_LIM, &arg)) { why = "#t: too many lists"; goto done; }
                    {   /* after writes of this iteration: into other tables they change nothing; into this one, t[#t + 1] = v made it one longer, t[#t] = nil one shorter
                         * and t[i] = v with an index that was there leaves the length as it is */
                        unsigned own = 0U;
                        const STable *const lh = arg < TRACE_LIM ? thint[arg] : NULL;
                        for (unsigned w = 0U; w < ntst; w++) {
                            if (tst_a[w] == arg) { own++; continue; }
                            if (lh == NULL || tst_a[w] >= TRACE_LIM || lh == thint[tst_a[w]]) { why = "#t: not a table, or one that may grow"; goto done; }
                            if (!sp_tir_emit_neguard(ir, arg, tst_a[w])) goto done;
                        }
                        if (own != 0U) {
                            unsigned seen_w = 0U;
                            if (lh == NULL || lh->run == 0U || lh->run == SP_RUN_FAR || lh->nent == 0 || lh->ents[0].key.as.i > 1) { why = "#t: not a table, or one that may grow"; goto done; }
                            if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || !sp_tir_emit_runguard(ir, arg, lh->ents[0].key.as.i)) goto done;
                            if (len_t != arg) {   /* (the writes are performed at the iteration's end: this is the length it began with) */
                                if (!sp_tir_emit_tlen(ir, arg, &r)) goto done;
                                len_t = arg; len_v = r; len_own = 0U;
                            }
                            for (unsigned w = 0U; w < ntst; w++) {
                                const SpTIRInst *bd = NULL;
                                SpTIRValue one, c;
                                int64_t k = 0;
                                if (tst_a[w] != arg || seen_w++ < len_own) continue;
                                if (tst_v[w] == 0U) { why = "#t after a conditional write"; goto done; }
                                const int nil = trace_ir_runtime_type(ir, tst_v[w]) == (uint8_t)T_NIL;
                                for (size_t q = ir->count; q > 0U && bd == NULL; q--) if (ir->inst[q - 1U].dst == tst_b[w]) bd = &ir->inst[q - 1U];
                                if (bd == NULL || ir->value_types[tst_b[w]] != SP_TIR_T_I64) { why = "#t: not a table, or one that may grow"; goto done; }
                                if (nil) {
                                    if (tst_b[w] != len_v) { why = "#t: not a table, or one that may grow"; goto done; }
                                    if (!sp_tir_emit_const_i64(ir, 1, &one) || !sp_tir_emit_binary(ir, SP_TIR_ISUB, len_v, one, &len_v)) goto done;
                                } else if (bd->op == SP_TIR_IADD && bd->a == len_v && trace_const_i64(ir, bd->b, &k) && k == 1) len_v = tst_b[w];
                                else {
                                    if (tst_b[w] != len_v && (!sp_tir_emit_binary(ir, SP_TIR_ICMP_LE, tst_b[w], len_v, &c) || !sp_tir_emit_guard(ir, c, i + 1U, SP_TIR_GUARD_DEOPT))) goto done;
                                    if (!sp_tir_emit_const_i64(ir, 1, &one) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_GE, tst_b[w], one, &c) || !sp_tir_emit_guard(ir, c, i + 1U, SP_TIR_GUARD_DEOPT)) goto done;
                                }
                            }
                            len_own = own;
                            if (ins_v != 0U) { r = len_v; goto lua_insert; }
                            stack[depth++] = len_v;
                            break;
                        }
                    }
                    if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || !sp_tir_emit_tlen(ir, arg, &r)) goto done;
                    len_t = arg; len_v = r; len_own = 0U;
                    if (ins_v != 0U) goto lua_insert;
                    stack[depth++] = r;
                    break;
                }
#endif
                if (lk == 25) {   /* type(x): the trace knows what its values are */
                    const SpTIRType vt = ir->value_types[arg];
                    const VObj *const lv = nvobj != 0U ? trace_vobj_find(vobj, nvobj, arg) : NULL;
                    uint8_t rt = lv != NULL ? (uint8_t)(lv->arr == 1 ? T_ARRAY : T_TABLE) : vt == SP_TIR_T_REF ? trace_ir_runtime_type(ir, arg) : vt == SP_TIR_T_I64 ? (uint8_t)T_INT : vt == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : vt == SP_TIR_T_BOOL ? (uint8_t)T_BOOL : UINT8_MAX;
                    for (unsigned k = 0U; k < ntg; k++) if (tg_v[k] == arg && tg_k[k] == 2U) rt = (uint8_t)T_NIL;
                    if (vt == SP_TIR_T_I64 && arg < TRACE_LIM && fhint[arg] != NULL) rt = (uint8_t)T_FUNCTION;
                    if (lv != NULL && lv->arr == 0) rt = UINT8_MAX;
                    if (rt == UINT8_MAX || rt == (uint8_t)T_ARRAY || g_tvm->lua_types == NULL || (int64_t)rt >= g_tvm->lua_types->len) { why = "type(): not known"; goto done; }
                    const SpValue tn = array_get(g_tvm->lua_types, rt);
                    if (tn.type != T_STRING || !trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md) || !trace_pin(tn) || !sp_tir_emit_const_ref(ir, (uint8_t)T_STRING, (uint64_t)(uintptr_t)tn.as.o, &r) || r >= TRACE_LIM) goto done;
                    skey[r] = AS_STR(tn);
                    stack[depth++] = r;
                    break;
                }
                if (lk == 3) nm = "floor";
                else if (lk != 0) { why = "native call: function not supported"; goto done; }
            }
            if (!trace_guard_once(ir, &gs, 1, recv, (uint64_t)(uintptr_t)md)) goto done;
            if (nm != NULL) {   /* the Lua front end's floor */
                static const NativeDesc fl1 = {"floor", 1, 1, NULL};
                why = trace_math_call(ir, &fl1, &arg, 1U, &r);
            } else why = trace_math_call(ir, AS_FUNC(fvn)->nat, &arg, 1U, &r);
            if (why != NULL) goto done;
            stack[depth++] = r;
            break;
        } else {
            SpTIRValue args[16], recv;
            const SInstance *h;
            const SClass *kc;
            SpValue mv;
            unsigned n = po->arg;
            if (n > 15U || depth < n + 1U || blvl >= TRACE_LVL_MAX) goto done;
            for (unsigned k = n; k > 0U; k--) args[k - 1U] = stack[--depth];
            recv = stack[--depth];
            h = recv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? ihint[recv] : NULL;
            kc = h != NULL ? h->cls : (recv < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? khint[recv] : NULL);
            { VObj *vo = trace_vobj_find(vobj, nvobj, recv); if (vo != NULL) kc = vo->cls; }
            if (kc == NULL || ir->value_types[recv] != SP_TIR_T_REF || trace_ir_runtime_type(ir, recv) != (uint8_t)T_INSTANCE ||
                table_get_sstr(kc->fields, AS_STR(po->proto->consts[po->target]), &mv) ||
                !table_get_sstr(kc->methods, AS_STR(po->proto->consts[po->target]), &mv) || mv.type != T_FUNCTION ||
                AS_FUNC(mv)->proto != po->callee) { why = "invoke: not a plain instance method"; goto done; }
            if (h != NULL && !trace_guard_once(ir, &gs, 0, recv, (uint64_t)(uintptr_t)h->cls)) goto done;
            blvl++;
            ffn[blvl] = 0U; ffh[blvl] = AS_FUNC(mv); fbase[blvl] = depth; fctor[blvl] = 0U;
            memset(fl[blvl], 0, sizeof fl[blvl]);
            fl[blvl][0] = recv;
            for (unsigned k = 0U; k < n; k++) fl[blvl][k + 1U] = args[k];
            if (!trace_fill_defaults(ir, po->callee, n + 1U, fl[blvl], tg_v, tg_k, &ntg)) goto done;
            if (po->callee->has_rest) {
                if (n + 1U < (unsigned)po->callee->nparams) { why = "rest parameter"; goto done; }
                for (unsigned k = n; k > 0U; k--) args[k] = args[k - 1U];
                args[0] = recv;
                if (!trace_rest_list(ir, po->callee, args, n + 1U, fl[blvl], vobj, &nvobj)) { why = "rest parameter"; goto done; }
            }
            break;
        }
        case OP_RETURN_NIL:
            /* a constructor's value is the new instance; any other function returns nil, which is only allowed when the caller pops it */
            if (blvl == 0U || depth != fbase[blvl]) goto done;
            if (fdrop[blvl]) {
                fdrop[blvl] = 0U;
            } else if (fctor[blvl] != 0U) {
                stack[depth++] = fctor[blvl];
            } else {
                if (!sp_tir_emit_const_i64(ir, 0, &r)) goto done;
                if (!path_pops(path, np, i)) {
                    if (ntg >= 32U) { why = "return nil that is used"; goto done; }
                    tg_v[ntg] = r; tg_k[ntg++] = 2U;
                }
                stack[depth++] = r;
            }
            blvl--;
            break;
        case OP_RETURN:
            if (blvl == 0U || fctor[blvl] != 0U || depth == 0U || depth <= fbase[blvl]) goto done;
            r = stack[depth - 1U];
            depth = fbase[blvl];
            if (!fdrop[blvl]) stack[depth++] = r;
            fdrop[blvl] = 0U;
            blvl--;
            break;
        lua_insert: {   /* table.insert(t, v) once the length r is known (a raw write: a table with __newindex does not get past the checks below) */
            SpTIRValue one;
            if (!sp_tir_emit_const_i64(ir, 1, &one) || !sp_tir_emit_binary(ir, SP_TIR_IADD, r, one, &b)) goto done;
            a = ins_a;
            skip_pop = 1;
            goto set_index;
        }
        case OP_SET_INDEX: set_index: {
            SpTIRValue v;
            if (ins_v != 0U) { v = ins_v; ins_v = 0U; }
            else {
                if (depth < 3U) goto done;
                v = stack[--depth]; b = stack[--depth]; a = stack[--depth];
            }
            {   /* t.x = v on a table made in this iteration */
                VObj *wo = nvobj != 0U ? trace_vobj_find(vobj, nvobj, a) : NULL;
                if (wo == NULL && ir->value_types[b] == SP_TIR_T_F64 && ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE && !trace_int_key(ir, &b, i + 1U)) goto done;
#if SP_JIT_X86
                if (wo != NULL && wo->arr == 3) {   /* t[1] = v on a list made in this iteration */
                    int64_t kn = 0;
                    const VObj *ev = trace_vobj_find(vobj, nvobj, v);
                    if (!trace_const_i64(ir, b, &kn) || kn < 1 || kn > (int64_t)wo->nf + (wo->real || wo->nf >= TRACE_LIT_MAX ? 0 : 1) || po->pred == 2U ||
                        (ev != NULL ? ev->arr != 2 && ev->arr != 3 : trace_ir_runtime_type(ir, v) == (uint8_t)T_NIL)) { why = "sunk list write: key or value"; goto done; }
                    if (kn == (int64_t)wo->nf + 1) wo->nf++;
                    wo->fv[kn - 1] = v;
                    if (wo->real && (!trace_vobj_real(ir, vobj, nvobj, v) || !sp_tir_emit_fstore(ir, a, (uint32_t)(sizeof(STable) + (size_t)(kn - 1) * sizeof(TEntry) + offsetof(TEntry, val)), v))) { why = "sunk list write"; goto done; }
                    break;
                }
#endif
                if (wo != NULL && wo->arr == 2) {
                    if (wo->phi) { why = "write to a sunk table of the turn before"; goto done; }
                    const SString *kk = b < TRACE_LIM ? skey[b] : NULL;
                    unsigned q = 0U;
                    const VObj *ev = trace_vobj_find(vobj, nvobj, v);
                    if (kk == NULL || po->pred == 2U || trace_ir_runtime_type(ir, v) == (uint8_t)T_NIL || (ev != NULL && ev->arr != 2 && ev->arr != 3)) { why = "sunk table write: key or value"; goto done; }
                    while (q < wo->nf && !(wo->key[q]->len == kk->len && memcmp(wo->key[q]->dp, kk->dp, kk->len) == 0)) q++;
                    if (q == wo->nf) {
                        if (q >= 8U || (wo->real && !trace_vobj_grow(ir, wo, kk))) { why = "sunk table write: a new key"; goto done; }
                        if (wo->metah != NULL) {
#if SP_JIT_X86
                            STable *mh;
                            SpTIRValue mv;
                            if (!trace_metatable(ir, &gs, wo, NULL, a, &mts, &mh, &mv) || !trace_lacks(ir, &tes, mh, mv, g_tvm->lua_names[1])) { why = "sunk table write: __newindex"; goto done; }
#else
                            goto done;
#endif
                        }
                        wo->key[wo->nf++] = kk;
                    }
                    wo->fv[q] = v;
                    if (wo->real && (!trace_vobj_real(ir, vobj, nvobj, v) || !sp_tir_emit_fstore(ir, a, (uint32_t)(sizeof(STable) + q * sizeof(TEntry) + offsetof(TEntry, val)), v))) { why = "sunk table write"; goto done; }
                    break;
                }
            }
#if SP_JIT_RAW
            if (ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_INSTANCE && ir->value_types[b] == SP_TIR_T_I64 &&
                a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U && ihint[a] != NULL) {   /* a[i] = v / p[i] = v on an ffi Arr / Ptr */
                SpTIRValue eaddr, wv = v;
                int64_t etc;
                int esz;
                SpTIRType evt;
                const int rc = trace_ffi_elem(ir, &gs, ihint[a], a, b, i + 1U, &eaddr, &etc, &esz, &evt);
                if (rc == 0) goto done;
                if (rc > 0) {
                    if (po->pred == 2U || rs.n >= 8U) { why = "ffi write under a predicate / too many"; goto done; }
                    if (evt == SP_TIR_T_F64 && ir->value_types[wv] == SP_TIR_T_I64 && !sp_tir_emit_unary(ir, SP_TIR_I2F, wv, &wv)) goto done;
                    if (ir->value_types[wv] != evt) { why = "ffi write: value type"; goto done; }
                    if (!sp_tir_emit_rstore(ir, eaddr, (unsigned)etc, wv)) goto done;
                    rs.obj[rs.n] = 0U; rs.off[rs.n] = 0; rs.sz[rs.n] = esz; rs.ea[rs.n] = a; rs.ei[rs.n] = b; rs.ad[rs.n] = eaddr; rs.ev[rs.n] = wv; rs.etc[rs.n] = etc; rs.n++;
                    array_stored = 1; ast_other = 1;
                    break;
                }
            }
#endif
#if SP_JIT_X86
            if (ir->value_types[a] == SP_TIR_T_REF && b < TRACE_LIM && skey[b] != NULL && skey[b]->h.xt == 1U && g_tvm->lua && po->pred == 0U && po->next > 0 && steps[po->next - 1].fresh &&
                steps[po->next - 1].pc == po->pc && steps[po->next - 1].proto == po->proto && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE && a < TRACE_LIM && thint[a] != NULL) {   /* a name it does not have yet */
                STable *mh;
                SpTIRValue mv, k, c, zero;
                if (tes.nd >= 4U || (skey[b]->len >= 2U && skey[b]->dp[0] == '_' && skey[b]->dp[1] == '_')) { why = "table write: a new name"; goto done; }
                for (unsigned w = 0U; w < tes.nd; w++) if (tes.dt[w] == a && tes.dk[w] == skey[b]) { why = "table write: a new name twice"; goto done; }
                if (nsw != 0U) { why = "table write: a new name after a write under a string"; goto done; }
                if (!trace_vobj_real(ir, vobj, nvobj, v) || (ir->value_types[v] == SP_TIR_T_REF && trace_ir_runtime_type(ir, v) == UINT8_MAX) || trace_ir_runtime_type(ir, v) == (uint8_t)T_NIL) { why = "table write: a new name, value"; goto done; }
                for (unsigned q = 0U; q < ntg; q++) if (tg_v[q] == v && tg_k[q] == 2U) { why = "table write of an absent value"; goto done; }
                if (thint[a]->meta == NULL ? !sp_tir_emit_nometa(ir, a)
                                           : !trace_metatable(ir, &gs, NULL, thint[a], a, &mts, &mh, &mv) || !trace_lacks(ir, &tes, mh, mv, g_tvm->lua_names[1])) { why = "table write: __newindex"; goto done; }
                if (!trace_pin(v_obj(T_STRING, (void *)(uintptr_t)skey[b])) || !sp_tir_emit_const_ref(ir, (uint8_t)T_STRING, (uint64_t)(uintptr_t)skey[b], &k) ||
                    !sp_tir_emit_ffcall(ir, SP_TIR_T_I64, (uint64_t)(uintptr_t)trace_name_absent, 2U | SP_TIR_FF_REF, a, k, &c) || !sp_tir_emit_const_i64(ir, 0, &zero) ||
                    !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, c, zero, &c) || !sp_tir_emit_guard(ir, c, i + 1U, SP_TIR_GUARD_DEOPT) ||
                    ((uint64_t)(uintptr_t)skey[b] >> 47) != 0U || !sp_tir_emit_astore(ir, a, zero, v)) goto done;
                ir->inst[ir->count - 1U].b = 0U;
                ir->inst[ir->count - 1U].imm = 3U | TIR_ST_NAME | (uint64_t)(uintptr_t)skey[b] << 16;
                tes.dt[tes.nd] = a; tes.dh[tes.nd] = NULL; tes.dk[tes.nd] = skey[b]; tes.nd++;
                tes.grown = 1;
                if (ntsw < 8U) { tsw_a[ntsw] = a; tsw_k[ntsw] = skey[b]; ntsw++; } else tsw_a[7] = 0U;
                array_stored = 1; ast_other = 1;
                break;
            }
            if (ir->value_types[a] == SP_TIR_T_REF && b < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U && skey[b] != NULL) {   /* t["name"] = number: the entry is there */
                uint32_t te;
                SpTIRValue eb;
                const STable *th = a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? thint[a] : NULL;
                if (th == NULL || trace_ir_runtime_type(ir, a) != (uint8_t)T_TABLE || po->pred == 2U || (ir->value_types[v] == SP_TIR_T_REF ? !trace_ref_storable(ir, vobj, nvobj, v) : v < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U && fhint[v] != NULL) ||
                    !trace_tent(ir, &tes, th, a, skey[b], &te, &eb)) { why = "table write: value, or a key that is not there"; goto done; }
                fs.id = trace_sure(ir, a, th);
                if (!trace_field_access(ir, &fs, 1, eb, te * (uint32_t)sizeof(TEntry) + (uint32_t)offsetof(TEntry, val), v, SP_TIR_T_I64, 0U, NULL)) { why = "table write"; goto done; }
                if (ntsw < 8U) { tsw_a[ntsw] = a; tsw_k[ntsw] = skey[b]; ntsw++; } else tsw_a[7] = 0U;
                array_stored = 1; ast_other = 1;
                break;
            }
#endif
#if SP_JIT_X86
            if (ir->value_types[a] == SP_TIR_T_REF && ir->value_types[b] == SP_TIR_T_REF && a < TRACE_LIM && b < TRACE_LIM && v < TRACE_LIM) {   /* t[name] = number where the entry holds a number of that kind */
                unsigned q = nsent;
                while (q > 0U && (sent[q - 1U].t != a || sent[q - 1U].k != b)) q--;
                int missing = 0;   /* the iteration has found that it is not there */
                for (size_t k = 0U; k < ir->count; k++) missing |= ir->inst[k].op == SP_TIR_ALOAD && (ir->inst[k].aux & (64U | 16U)) == (64U | 16U) && ir->inst[k].a == a && ir->inst[k].b == b;
                if (q == 0U && !missing && nsent < 4U && nhint[b] != NULL && skey[b] == NULL && thint[a] != NULL && fhint[v] == NULL && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE &&
                    trace_ir_runtime_type(ir, b) == (uint8_t)T_STRING && (ir->value_types[v] == SP_TIR_T_I64 || ir->value_types[v] == SP_TIR_T_F64)) {   /* not read before: its place is looked up now */
                    const int64_t at = table_find_sstr(thint[a], nhint[b]);
                    const int flt = ir->value_types[v] == SP_TIR_T_F64;
                    if (at >= 0 && thint[a]->ents[at].val.type == (flt ? T_FLOAT : T_INT)) {
                        SpTIRValue ad, zero, c;
                        if (!sp_tir_emit_ffcall(ir, SP_TIR_T_I64, flt ? (uint64_t)(uintptr_t)trace_sent_flt : (uint64_t)(uintptr_t)trace_sent_int, 2U | SP_TIR_FF_REF, a, b, &ad) ||
                            !sp_tir_emit_const_i64(ir, 0, &zero) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_NE, ad, zero, &c) || !sp_tir_emit_guard(ir, c, i + 1U, SP_TIR_GUARD_DEOPT)) goto done;
                        sent[nsent].t = a; sent[nsent].k = b; sent[nsent].addr = ad; sent[nsent].v = 0U; sent[nsent].ty = ir->value_types[v];
                        q = ++nsent;
                    }
                }
                if (q > 0U && po->pred == 0U) {
                    int fits = sent[q - 1U].ty == ir->value_types[v] && fhint[v] == NULL;
                    for (unsigned k = 0U; k < ntg; k++) if (tg_v[k] == v && tg_k[k] == 2U) fits = 0;
                    if (!fits || a >= TRACE_LIM || thint[a] == NULL || tes.nd >= 4U) { why = "table write under a string: value type"; goto done; }
                    for (unsigned w = 0U; w < ntst; w++)   /* writes under integers may move the entries */
                        if (tst_a[w] == a || tst_a[w] >= TRACE_LIM || thint[tst_a[w]] == thint[a] || !sp_tir_emit_neguard(ir, a, tst_a[w])) { why = "table write under a string: a table that grows"; goto done; }
                    if (!sp_tir_emit_estore(ir, sent[q - 1U].addr, v)) goto done;
                    sent[q - 1U].v = v;
                    nsw++;
                    tes.dt[tes.nd] = a; tes.dh[tes.nd] = thint[a]; tes.dk[tes.nd] = NULL; tes.nd++;
                    array_stored = 1; ast_other = 1;
                    break;
                }
            }
#endif
            if (ir->value_types[a] == SP_TIR_T_REF && trace_ir_runtime_type(ir, a) == (uint8_t)T_TABLE) {
                if (nsw != 0U) for (unsigned w = 0U; w < nsent; w++)
                    if (sent[w].v != 0U && (sent[w].t == a || a >= TRACE_LIM || thint[a] == NULL || thint[a] == thint[sent[w].t] || !sp_tir_emit_neguard(ir, a, sent[w].t))) { why = "table write: a table written under a string"; goto done; }
                tes.grown = 1;
                if (ir->value_types[b] != SP_TIR_T_I64 || (!SP_JIT_X86 && ir->value_types[v] != SP_TIR_T_I64) ||
                    (ir->value_types[v] == SP_TIR_T_REF && trace_ir_runtime_type(ir, v) == UINT8_MAX)) {
                    if (ir->value_types[b] == SP_TIR_T_REF && b < TRACE_LIM && skey[b] == NULL && trace_ir_runtime_type(ir, b) == (uint8_t)T_STRING) g_filling = 1;
                    why = "table write: key or value type"; goto done;
                }
                if (!trace_vobj_real(ir, vobj, nvobj, v)) { why = "a sunk object escapes into a table"; goto done; }
                if (g_tvm->lua) {   /* __newindex */
                    const STable *th = a < TRACE_LIM ? thint[a] : NULL;
                    const SpTIRValue whole = a;
                    int seen = 0;
                    if (th == NULL) { why = "table write: unknown table"; goto done; }
#if SP_JIT_X86
                    if (th->list == NULL && th->run == 0U && th->idx == NULL && p->jit != NULL && p->jit->nsplit < 4U && trace_ir_runtime_type(ir, v) != (uint8_t)T_NIL && table_split_early(g_tvm, (STable *)(uintptr_t)th)) { p->jit->nsplit++; g_split = 1; goto done; }
#endif
                    if (!trace_ints(ir, &lists, thint, TRACE_LIM, &a)) { why = "table write: too many lists"; goto done; }
                    for (unsigned k = 0U; k < ntst; k++) seen |= tst_a[k] == a;
                    if (!seen && th->meta == NULL && !sp_tir_emit_nometa(ir, whole)) goto done;
                    if (!seen && th->meta != NULL) {
#if SP_JIT_X86
                        STable *mh;
                        SpTIRValue mv;
                        if (!trace_metatable(ir, &gs, NULL, th, whole, &mts, &mh, &mv) || !trace_lacks(ir, &tes, mh, mv, g_tvm->lua_names[1])) { why = "table write: __newindex"; goto done; }
#else
                        why = "table write: __newindex";
                        goto done;
#endif
                    }
                }
                for (unsigned k = 0U; k < ntg; k++) if (tg_v[k] == v && tg_k[k] == 2U) { why = "table write of an absent value"; goto done; }
                if (po->pred == 2U && !sp_tir_emit_guard(ir, pcond, i + 1U, SP_TIR_GUARD_PRED)) goto done;
                if (ntst >= TRACE_TST_MAX) { why = "too many table writes"; goto done; }
#if SP_JIT_X86
                int run_known = 0;
                if (!g_no_walks && a < TRACE_LIM && thint[a] != NULL && thint[a]->run != 0U && thint[a]->run != SP_RUN_FAR && thint[a]->nent > 0) {
                    SpValue *now = (SpValue *)malloc((slot_total + 1U) * sizeof *now);
                    if (now == NULL) goto done;
                    for (uint32_t k = 0U; k < slot_total; k++) now[k] = SLOTV(k);
                    const int in_run = trace_run_has(ir, now, slot_total, thint[a], b);
                    free(now);
                    if (in_run && !sp_tir_emit_runguard(ir, a, thint[a]->ents[0].key.as.i)) goto done;
                    run_known = in_run;
                }
                /* the tables read under a name are others than this one: their checks can then be made once, at the entry */
                if (!g_no_walks && !run_known && tes.n != 0U && a < TRACE_LIM && thint[a] != NULL && (thint[a]->run != 0U || thint[a]->nent == 0) && !sp_tir_emit_listguard(ir, a)) goto done;
#endif
                tst_a[ntst] = a; tst_b[ntst] = b; tst_v[ntst] = po->pred == 2U ? 0U : v; ntst++;
                if (!sp_tir_emit_astore(ir, a, b, v)) goto done;
                ir->inst[ir->count - 1U].imm = 3U;
                /* (a small table whose first entry is gone is a queue: it will be a run, written to at its end) */
                if (!(a < TRACE_LIM && thint[a] != NULL && thint[a]->idx == NULL && thint[a]->nent > 0 && thint[a]->ents[0].key.type == T_NIL)) ir->inst[ir->count - 1U].d = trace_near(a < TRACE_LIM ? thint[a] : NULL);
                array_stored = 1; ast_other = 1;
                break;
            }
            if (ir->value_types[a] != SP_TIR_T_REF || trace_ir_runtime_type(ir, a) != (uint8_t)T_ARRAY ||
                ir->value_types[b] != SP_TIR_T_I64) { why = "array write: array or index type"; goto done; }
            if (ir->value_types[v] == SP_TIR_T_REF && trace_ir_runtime_type(ir, v) == UINT8_MAX) goto done;
            if (!trace_vobj_real(ir, vobj, nvobj, v)) { why = "a sunk object escapes into an array"; goto done; }
            {
                const SArray *sh = (a <= ir->nvalues + 0U && a < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) ? vhint[a] : NULL;
                if (sh == NULL) { why = "array write: unknown array layout"; goto done; }
                if (po->pred == 2U && !sp_tir_emit_guard(ir, pcond, i + 1U, SP_TIR_GUARD_PRED)) goto done;
                if (!sp_tir_emit_astore(ir, a, b, v)) goto done;
                if (array_packed(sh)) {
                    const SpTIRType vt2 = ir->value_types[v];
                    const uint8_t vtag = vt2 == SP_TIR_T_I64 ? (uint8_t)T_INT : vt2 == SP_TIR_T_F64 ? (uint8_t)T_FLOAT : vt2 == SP_TIR_T_BOOL ? (uint8_t)T_BOOL : 0U;
                    if (vtag != sh->h.xt) { why = "array write: a packed array takes only its own element type"; goto done; }
                    ir->inst[ir->count - 1U].imm = 2U;
                }
            }
            array_stored = 1;
            if (nast < 16U && po->pred != 2U) { ast_a[nast] = a; ast_b[nast] = b; ast_v[nast] = v; nast++; } else ast_other = 1;
            break;
        }
        case OP_RANGE_NEXT: {
            const int64_t stepv = locals[po->arg + 2U].as.i;
            SpTIRValue cur = current[po->arg], stop = current[po->arg + 1U], step = current[po->arg + 2U], kstep, eq, nx, cond;
            unsigned flags = SP_TIR_GUARD_DEOPT;
            if (depth >= stack_capacity || !cur || !stop || !step) goto done;
            /* continue while cur < stop (step > 0) or cur > stop (step < 0); the sign of the step is a property of this trace,
             * so the step itself is checked below. The test leaves the loop, hence the loop exit when it is the iteration's
             * first guard */
            /* the step is a property of this trace: checked once on entry (the guard is loop-invariant), after which the counter
             * advances by a constant */
            if (!sp_tir_emit_const_i64(ir, stepv, &kstep) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, step, kstep, &eq) ||
                !sp_tir_emit_guard(ir, eq, i + 1U, SP_TIR_GUARD_DEOPT | SP_TIR_GUARD_ENTRY)) goto done;
            if (!sp_tir_emit_binary(ir, stepv > 0 ? SP_TIR_ICMP_LT : SP_TIR_ICMP_GT, cur, stop, &cond)) goto done;
            if (!have_exit && !stored && !array_stored && blvl == 0U && depth == stack_depth && po->target > backedge) {
                flags = 0U;
                exit_pc = po->target;
                have_exit = 1;
            }
            if (!sp_tir_emit_guard(ir, cond, i + 1U, flags)) goto done;
            stack[depth++] = cur;
            if (!sp_tir_emit_binary(ir, SP_TIR_IADD, cur, kstep, &nx)) goto done;
            if (stepv == 1 || stepv == -1) ir->inst[ir->count - 1U].aux = 1U;   /* cur is strictly inside the bounds just tested: no overflow */
            /* an overflow otherwise deoptimises: the interpreter ends the loop */
            current[po->arg] = nx;
            stored = 1;
            break;
        }
        case OP_FOR_NEXT: {
            SpTIRValue arr = current[po->arg], cur = current[po->arg + 1U], alen, cond, nx, one, ev = 0U;
            const SArray *sh;
            SpValue e0;
            SpTIRType ety;
            unsigned flags = SP_TIR_GUARD_DEOPT;
            int64_t ci;
            if (!arr || !cur || depth + po->nvars > stack_capacity) goto done;
#if SP_JIT_X86
            if (SLOTV(po->arg).type == T_TABLE) {   /* the entries in order: key and value are fields of entry `cur` */
                const STable *ht = arr < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? thint[arr] : NULL;
                const int64_t mode = SLOTV(po->arg + 2U).as.i;
                const SpTIRValue vs = current[po->arg + 2U];
                SpTIRValue eb, kv2;
                SpTIRType kty;
                SpValue kk, kval;
                ci = SLOTV(po->arg + 1U).as.i;
                ci = ci > 0 ? ci - 1 : ci;
                if (mode == LUA_FOR_PAIRS_LIST) { why = "for-in: a table that keeps its list apart"; goto done; }
                if (ht == NULL || !vs || ci >= ht->nent || trace_ir_runtime_type(ir, arr) != (uint8_t)T_TABLE) { why = "for-in: no entry to sample"; goto done; }
                kk = ht->ents[ci].key; kval = ht->ents[ci].val;
                if (!trace_value_type(kk.type, &kty) || !trace_value_type(kval.type, &ety) || (mode == LUA_FOR_IPAIRS && (kk.type != T_INT || kk.as.i != ci + 1))) { why = "for-in: key or value type"; goto done; }
                if (array_stored) { why = "for-in after a write in the same iteration"; goto done; }
                /* the kind of loop is part of the trace: a Lua loop has its mark (compared first: the end of the names is not the end of a table that keeps its
                 * list apart), another one the table's version */
                const int marked = mode == LUA_FOR_PAIRS || mode == LUA_FOR_IPAIRS;
                if (marked && (!sp_tir_emit_const_i64(ir, mode, &r) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, vs, r, &cond) || !sp_tir_emit_guard(ir, cond, i + 1U, SP_TIR_GUARD_DEOPT))) goto done;
                if (!sp_tir_emit_tcount(ir, arr, &alen) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_LT, cur, alen, &cond)) goto done;
                if (!have_exit && !stored && blvl == 0U && depth == stack_depth && po->target > backedge) { flags = 0U; exit_pc = po->target; have_exit = 1; }
                if (!sp_tir_emit_guard(ir, cond, i + 1U, flags)) goto done;
                if (!marked && (!sp_tir_emit_tcheck(ir, arr, TIR_TAB_VERSION, &r) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, vs, r, &cond) || !sp_tir_emit_guard(ir, cond, i + 1U, SP_TIR_GUARD_DEOPT))) goto done;
                if (!sp_tir_emit_const_i64(ir, 1, &one) || !sp_tir_emit_binary(ir, SP_TIR_IADD, cur, one, &nx)) goto done;
                ir->inst[ir->count - 1U].aux = 1U;   /* cur < count: no overflow */
                if (!sp_tir_emit_tentry(ir, arr, cur, &eb) || !sp_tir_emit_fload(ir, kty, (uint8_t)kk.type, eb, 0U, &kv2)) goto done;
                if (mode == LUA_FOR_IPAIRS) {
                    if (!sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, kv2, nx, &cond) || !sp_tir_emit_guard(ir, cond, i + 1U, SP_TIR_GUARD_DEOPT)) goto done;
                    kv2 = nx;
                }
                if (kk.type == T_STRING && kv2 < TRACE_LIM) nhint[kv2] = AS_STR(kk);
                stack[depth++] = kv2;
                if (po->nvars == 2U) {
                    if (!sp_tir_emit_fload(ir, ety, (uint8_t)kval.type, eb, (uint32_t)offsetof(TEntry, val), &ev)) goto done;
                    if (ety == SP_TIR_T_REF && ev < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) {
                        if (kval.type == T_ARRAY) vhint[ev] = AS_ARRAY(kval);
                        else if (kval.type == T_INSTANCE) ihint[ev] = AS_INSTANCE(kval);
                        else if (kval.type == T_TABLE) thint[ev] = AS_TABLE(kval);
                        else if (kval.type == T_FUNCTION) fhint[ev] = AS_FUNC(kval);
                    }
                    stack[depth++] = ev;
                }
                current[po->arg + 1U] = nx;
                stored = 1;
                break;
            }
#endif
            if (SLOTV(po->arg).type == T_STRING) {   /* the code points; only ASCII stays in the trace */
                if (po->nvars != 1U || trace_ir_runtime_type(ir, arr) != (uint8_t)T_STRING) { why = "for-in: string"; goto done; }
                if (!sp_tir_emit_alen(ir, arr, &alen) || !sp_tir_emit_const_i64(ir, INT64_C(0xffffffff), &nx) || !sp_tir_emit_binary(ir, SP_TIR_IAND, alen, nx, &alen) ||
                    !sp_tir_emit_binary(ir, SP_TIR_ICMP_LT, cur, alen, &cond)) goto done;
                if (!have_exit && !stored && !array_stored && blvl == 0U && depth == stack_depth && po->target > backedge) { flags = 0U; exit_pc = po->target; have_exit = 1; }
                if (!sp_tir_emit_guard(ir, cond, i + 1U, flags) || !sp_tir_emit_sload(ir, arr, cur, &ev) || !sp_tir_emit_const_i64(ir, 128, &one) ||
                    !sp_tir_emit_binary(ir, SP_TIR_ICMP_LT, ev, one, &cond) || !sp_tir_emit_guard(ir, cond, i + 1U, SP_TIR_GUARD_DEOPT)) goto done;
                stack[depth++] = ev;
                if (!sp_tir_emit_const_i64(ir, 1, &one) || !sp_tir_emit_binary(ir, SP_TIR_IADD, cur, one, &nx)) goto done;
                ir->inst[ir->count - 1U].aux = 1U;   /* cur < len: no overflow */
                current[po->arg + 1U] = nx;
                stored = 1;
                break;
            }
            sh = arr < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U ? vhint[arr] : NULL;
            ci = SLOTV(po->arg + 1U).as.i;
            if (sh == NULL || ci >= sh->len) { why = "for-in: no element to sample"; goto done; }
            /* the locals are those at the end of the recorded iteration: the element it read is the one before the next index */
            e0 = array_get(sh, ci > 0 ? ci - 1 : ci);
            switch (e0.type) {
            case T_INT: ety = SP_TIR_T_I64; break;
            case T_FLOAT: ety = SP_TIR_T_F64; break;
            case T_BOOL: ety = SP_TIR_T_BOOL; break;
            case T_ARRAY: case T_INSTANCE: case T_FUNCTION: case T_TABLE: case T_STRING: ety = SP_TIR_T_REF; break;
            case T_NIL: case T_CLASS: case T_MODULE:
            case T_ITERATOR: case T_COROUTINE: case T_ERROR: case T_NATIVE: case T_CELL: case T_UNINIT:
            default: why = "for-in: element type"; goto done;
            }
            if (array_stored) { why = "for-in after an array write in the same iteration"; goto done; }
            if (!sp_tir_emit_alen(ir, arr, &alen) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_LT, cur, alen, &cond)) goto done;
            if (!have_exit && !stored && !array_stored && blvl == 0U && depth == stack_depth && po->target > backedge) {
                flags = 0U;   /* the end of the array leaves the loop */
                exit_pc = po->target;
                have_exit = 1;
            }
            if (!sp_tir_emit_guard(ir, cond, i + 1U, flags)) goto done;
            if (!sp_tir_emit_aload(ir, ety, (uint8_t)e0.type, arr, cur, &ev)) goto done;
            ir->inst[ir->count - 1U].aux |= 1U;   /* the index was just tested against the length */
            if (array_packed(sh)) ir->inst[ir->count - 1U].aux |= 4U;
            if (e0.type == T_ARRAY && ev < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) vhint[ev] = AS_ARRAY(e0);
            if (e0.type == T_INSTANCE && ev < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) ihint[ev] = AS_INSTANCE(e0);
            if (e0.type == T_FUNCTION && ev < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) fhint[ev] = AS_FUNC(e0);
            if (e0.type == T_TABLE && ev < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U) thint[ev] = AS_TABLE(e0);
            if (po->nvars == 2U) stack[depth++] = cur;
            stack[depth++] = ev;
            if (!sp_tir_emit_const_i64(ir, 1, &one) || !sp_tir_emit_binary(ir, SP_TIR_IADD, cur, one, &nx)) goto done;
            ir->inst[ir->count - 1U].aux = 1U;   /* cur < len: no overflow */
            current[po->arg + 1U] = nx;
            stored = 1;
            break;
        }
        case OP_JUMP_IF_FALSE_OR_POP: case OP_JUMP_IF_TRUE_OR_POP: {
            /* `a and b` / `a or b`: the recorded direction becomes a guard; when the value stays (the jump was taken) its truth is known */
            SpTIRValue cond;
            int need_true, kn = 0;
            unsigned flags = SP_TIR_GUARD_DEOPT;
            if (depth == 0U || ir->count == 0U) goto done;
            cond = stack[depth - 1U];
            if (ir->value_types[cond] != SP_TIR_T_BOOL) { why = "and/or on a non-boolean"; goto done; }
            need_true = (po->op == OP_JUMP_IF_FALSE_OR_POP) != (po->taken != 0U);
            for (unsigned k = 0U; k < nknown; k++) if (known_v[k] == cond) kn = known_t[k];
            if (kn == 0) { const SpTIRInst *const cd = trace_def(ir, cond); if (cd != NULL && cd->op == SP_TIR_CONST_BOOL) kn = cd->imm != 0U ? 1 : 2; }
            if (kn != 0) {
                if ((kn == 1) != (need_true != 0)) { why = "branch contradicts an earlier guard"; goto done; }
            } else {
                if (!need_true) flags |= SP_TIR_GUARD_INVERT;
                if (!po->taken && !array_stored && rng_pos == 0U && blvl == 0U && depth == stack_depth + 1U && dead != NULL && nearly < sizeof early / sizeof early[0]) {
                    /* `while a and b`: the first test fails, the value goes to the branch behind the second one, which leaves the loop */
                    const int truth = po->op == OP_JUMP_IF_TRUE_OR_POP;
                    uint32_t leave = po->target;
                    for (unsigned hop = 0U; hop < 8U && leave + 5U <= p->code_len; hop++) {
                        const uint8_t t = code[leave];
                        if (t == (uint8_t)po->op) { leave = (uint32_t)((int64_t)leave + 5 + rd32s(code + leave + 1U)); continue; }
                        if (t == OP_JUMP_IF_FALSE || t == OP_JUMP_IF_TRUE) {
                            leave = (t == OP_JUMP_IF_TRUE) == truth ? (uint32_t)((int64_t)leave + 5 + rd32s(code + leave + 1U)) : leave + 5U;
                            for (hop = 0U; hop < 8U && leave < p->code_len && (code[leave] == OP_JUMP || code[leave] == OP_NOP); hop++)
                                leave = code[leave] == OP_NOP ? leave + 1U : (uint32_t)((int64_t)leave + 5 + rd32s(code + leave + 1U));
                            int same = leave > backedge;
                            for (uint32_t s = 0U; s < slot_total && same; s++)
                                if (current[s] != phi[s] && (s >= (uint32_t)p->nlocals || trace_live_at(leave, s))) same = 0;
                            for (uint32_t s = 0U; s < stack_depth && same; s++) if (stack[s] != phi[(uint32_t)p->nlocals + s]) same = 0;
                            if (same) { flags |= SP_TIR_GUARD_LEAVE; early[nearly] = (uint32_t)ir->count; early_pc[nearly++] = leave; }   /* if the loop's exit turns out to be there */
                        }
                        break;
                    }
                }
                if (!sp_tir_emit_guard(ir, cond, i + 1U, flags)) goto done;
                if (nknown >= 64U) goto done;
                known_v[nknown] = cond; known_t[nknown] = (uint8_t)(need_true ? 1 : 2); nknown++;
            }
            if (!po->taken) depth--;   /* continuing pops the value; a taken jump leaves it for the code at the target */
            break;
        }
        case OP_JUMP_IF_FALSE: case OP_JUMP_IF_TRUE: {
            SpTIRValue cond;
            int need_true, kn = 0, negf;
            unsigned flags = SP_TIR_GUARD_DEOPT;
            uint32_t leave;
            if (depth == 0U || ir->count == 0U) goto done;
            cond = stack[--depth];
            negf = flip_next; flip_next = 0;
            if (po->pred == 1U) {   /* the stores of the block that follows happen only when the condition holds */
                g_pred_at = po->pc;
                for (unsigned k = 0U; k < nknown; k++) if (known_v[k] == cond) kn = known_t[k];
                if (kn == 0) { const SpTIRInst *const cd = trace_def(ir, cond); if (cd != NULL && cd->op == SP_TIR_CONST_BOOL) kn = cd->imm != 0U ? 1 : 2; }
                if (kn != 0) { psettled = (kn == 1) != negf ? 1 : 2; break; }
                {   /* a bool that was read from somewhere: it is in a register as 0 or 1 */
                    const SpTIRInst *dc = NULL;
                    for (size_t k = ir->count; k > 0U && dc == NULL; k--) if (ir->inst[k - 1U].dst == cond) dc = &ir->inst[k - 1U];
                    if (SP_JIT_X86 && dc != NULL && ir->value_types[cond] == SP_TIR_T_BOOL && (dc->op == SP_TIR_ALOAD || (dc->op == SP_TIR_FLOAD && !(dc->imm & TIR_RAW)))) {
                        if (negf) {
                            SpTIRValue zero;
                            if (!sp_tir_emit_unary(ir, SP_TIR_B2I, cond, &cond) || !sp_tir_emit_const_i64(ir, 0, &zero) || !sp_tir_emit_binary(ir, SP_TIR_ICMP_EQ, cond, zero, &cond)) goto done;
                        }
                        pcond = cond;
                        break;
                    }
                }
                if (negf || ir->inst[ir->count - 1U].dst != cond || ir->value_types[cond] != SP_TIR_T_BOOL ||
                    ir->inst[ir->count - 1U].op < SP_TIR_ICMP_EQ || ir->inst[ir->count - 1U].op > SP_TIR_ICMP_GE) { why = "conditional block: not an integer comparison"; goto done; }
                pcond = cond;
                break;
            }
            for (unsigned k = 0U; k < nknown; k++) if (known_v[k] == cond) kn = known_t[k];
            if (kn == 0) { const SpTIRInst *const cd = trace_def(ir, cond); if (cd != NULL && cd->op == SP_TIR_CONST_BOOL) kn = cd->imm != 0U ? 1 : 2; }
            int sunk = 0;   /* (a sunk object's fields are carried too, by another account) */
            for (uint32_t k = 0U; po->skip && cand != NULL && k < slot_total; k++) sunk |= cand[k];
            if (po->skip && kn == 1 && !negf && !sunk && at_skip == NULL) {   /* mark the read of v: the last read there was, with only constants behind it */
                at_skip = (SpTIRValue *)malloc((size_t)slot_total * sizeof *at_skip);   /* what every variable holds at the branch */
                if (at_skip == NULL) goto done;
                memcpy(at_skip, current, (size_t)slot_total * sizeof *at_skip);
                for (size_t k = ir->count; k > 0U; k--) {
                    SpTIRInst *const rd = &ir->inst[k - 1U];
                    if (rd->op >= SP_TIR_CONST_I64 && rd->op <= SP_TIR_CONST_REF) continue;
                    if (rd->op == SP_TIR_ALOAD && (rd->aux & (8U | 16U | 32U | 64U | 128U | TIR_SKIPNIL | TIR_AL_BASE)) == 8U && rd->d == 0 &&
                        (rd->imm == (uint64_t)T_TABLE || rd->imm == (uint64_t)T_INSTANCE || rd->imm == (uint64_t)T_ARRAY)) rd->aux |= TIR_SKIPNIL;
                    break;
                }
            }
            if (kn != 0) {   /* the value's truth was settled by an earlier guard: nothing to test */
                if ((kn == 1) != (((po->op == OP_JUMP_IF_FALSE) != (po->taken != 0U)) != negf)) { why = "branch contradicts an earlier guard"; goto done; }
                break;
            }
            need_true = ((po->op == OP_JUMP_IF_FALSE) != (po->taken != 0U)) != negf;
            if (!need_true) flags |= SP_TIR_GUARD_INVERT;
            leave = po->taken ? po->pc + 5U : po->target;   /* where the other direction would go */
            if (!have_exit && !stored && !array_stored && blvl == 0U && depth == stack_depth && leave > backedge) {
                flags &= ~(unsigned)SP_TIR_GUARD_DEOPT;     /* the iteration's first test leaves the loop */
                exit_pc = leave;
                have_exit = 1;
            } else if (!array_stored && rng_pos == 0U && blvl == 0U && depth == stack_depth && dead != NULL) {   /* a `break` later on */
                for (unsigned hop = 0U; hop < 8U && leave < p->code_len && (code[leave] == OP_JUMP || code[leave] == OP_NOP); hop++)
                    leave = code[leave] == OP_NOP ? leave + 1U : (uint32_t)((int64_t)leave + 5 + rd32s(code + leave + 1U));
                int same = leave == (have_exit ? exit_pc : backedge + 5U);
                for (uint32_t s = 0U; s < slot_total && same; s++)
                    if (current[s] != phi[s] && (s >= (uint32_t)p->nlocals || trace_live_at(leave, s))) same = 0;
                for (uint32_t s = 0U; s < stack_depth && same; s++) if (stack[s] != phi[(uint32_t)p->nlocals + s]) same = 0;
                if (same) { flags |= SP_TIR_GUARD_LEAVE; if (!have_exit) { exit_pc = leave; have_exit = 1; } }
            }
            if (!sp_tir_emit_guard(ir, cond, i + 1U, flags) || nknown >= 64U) goto done;
            known_v[nknown] = cond; known_t[nknown] = (uint8_t)(need_true ? 1 : 2); nknown++;
            break;
        }
        default:
            goto done;
        }
    }
    if (depth != stack_depth) { why = "stack height changes"; goto done; }
    if (!have_exit) exit_pc = backedge + 5U;
    for (unsigned k = 0U; k < nearly; k++) if (early_pc[k] != exit_pc) ir->inst[early[k]].imm &= ~(uint64_t)SP_TIR_GUARD_LEAVE;
    for (uint32_t r = 1U; r < (uint32_t)slot_total * 2U + (uint32_t)np * 8U + 16U && r <= ir->nvalues; r++) {
        /* placeholders (an integer 0 for a builtin function or the value of an absent integer key): nothing may compute with them,
         * store them or keep them in a local */
        int ph = 0;
        if (fhint[r] != NULL) ph = ir->value_types[r] == SP_TIR_T_I64;
        for (unsigned k = 0U; k < ntg && !ph; k++) ph = tg_v[k] == r && tg_k[k] == 2U && ir->value_types[r] == SP_TIR_T_I64;
        if (!ph) continue;
        for (size_t k = 0U; k < ir->count; k++) {
            const SpTIRInst *u = &ir->inst[k];
            if (u->a == r || u->b == r || ((u->op == SP_TIR_ASTORE || u->op == SP_TIR_FSTORE) && u->aux == r)) { why = "a string, a function or nil is used as a value"; goto done; }
        }
        for (uint32_t k = 0U; k < slot_total; k++) if (used[k] && current[k] == r) { why = "a string, a function or nil in a local"; goto done; }
        for (unsigned q = 0U; q < nvobj; q++)
            for (unsigned f = 0U; f < sizeof vobj[q].fv / sizeof vobj[q].fv[0]; f++) if (vobj[q].fv[f] == r) { why = "a string, a function or nil in a new object"; goto done; }
    }
    for (unsigned q = 0U; q < nvobj; q++) {   /* a sunk array literal has no representation: any instruction that still uses it means it escaped */
        if (!vobj[q].arr || vobj[q].real) continue;
        for (size_t k = 0U; k < ir->count; k++) {
            const SpTIRInst *u = &ir->inst[k];
            if (u->op == SP_TIR_NEWINST) continue;
            if (u->a == vobj[q].id || u->b == vobj[q].id || ((u->op == SP_TIR_ASTORE || u->op == SP_TIR_FSTORE) && u->aux == vobj[q].id)) { why = "a sunk array escapes"; goto done; }
        }
    }

    for (uint32_t i = 0U; i < slot_total && nvobj != 0U; i++) {
        VObj *vo;
        if (!used[i]) continue;
        vo = trace_vobj_find(vobj, nvobj, current[i]);
        if (vo == NULL) {
            if (cand != NULL && cand[i]) { why = "a sunk slot ends the iteration with another value"; goto done; }
            continue;
        }
        if (vo->real && !(cand != NULL && cand[i])) continue;
        if (vo->real) { why = "a sunk slot ends the iteration with a table that is made"; goto done; }
        if (cand == NULL || !cand[i]) { why = "a sunk object escapes at the back edge"; goto done; }
        /* every turn must end with an object made in that turn, known by this one variable: one that outlives the turn, or that two
         * variables share, is an object other names may refer to, and an exit would replace it by a copy */
        for (uint32_t q = 0U; q < slot_total; q++) {
            if (!used[q]) continue;
            if (vo->id == phi[q]) { why = "a sunk object outlives its iteration"; goto done; }
            if (q != i && current[q] == current[i]) { why = "a sunk object with two names"; goto done; }
        }
        if (SLOTV(i).type == T_TABLE) {
            const STable *th = AS_TABLE(SLOTV(i));
            if (vo->arr != 2 || vo->nf != (unsigned)th->nent || vo->metah != th->meta) { why = "sunk table of another kind"; goto done; }
            for (unsigned f = 0U; f < vo->nf; f++) {
                SpTIRValue fvv = 0U;
                for (unsigned q = 0U; q < vo->nf; q++) if (vo->key[q] == AS_STR(th->ents[f].key)) fvv = vo->fv[q];
                if (fvv != 0U && ir->value_types[fvv] == SP_TIR_T_I64 && ir->value_types[fphi[i][f]] == SP_TIR_T_F64 && g_tvm->lua && !sp_tir_emit_unary(ir, SP_TIR_I2F, fvv, &fvv)) goto done;
                if (fvv == 0U || ir->value_types[fvv] != ir->value_types[fphi[i][f]] || !sp_tir_set_phi_backedge(ir, fphi[i][f], fvv) ||
                    !sp_tir_emit_vfield(ir, phi[i], fphi[i][f], (uint32_t)(sizeof(STable) + f * sizeof(TEntry) + offsetof(TEntry, val)), (uint8_t)th->ents[f].val.type)) { why = "sunk field type changes"; goto done; }
            }
        } else {
            const SInstance *ia = AS_INSTANCE(SLOTV(i));
            if (vo->cls != ia->cls || vo->nf != (unsigned)ia->nslots) { why = "sunk object of another class"; goto done; }
            for (unsigned f = 0U; f < vo->nf; f++) {
                SpTIRValue fvv;
                if (!trace_vobj_get(ir, vo, f, &fvv) || ir->value_types[fvv] != ir->value_types[fphi[i][f]] ||
                    !sp_tir_set_phi_backedge(ir, fphi[i][f], fvv) ||
                    !sp_tir_emit_vfield(ir, phi[i], fphi[i][f],
                        (uint32_t)(offsetof(SInstance, slots) + (size_t)f * sizeof(SpValue)), (uint8_t)ia->slots[f].type)) {
                    why = "sunk field type changes"; goto done;
                }
            }
        }
    }
    for (uint32_t i = 0U; i < slot_total; i++)
        if (used[i] && !sp_tir_set_phi_backedge(ir, phi[i], current[i])) goto done;
    for (uint32_t i = 0U; at_skip != NULL && i < slot_total; i++) {
        if (!used[i]) continue;
        for (size_t k = 0U; k < ir->count; k++)
            if (ir->inst[k].op == SP_TIR_PHI && ir->inst[k].dst == phi[i]) ir->inst[k].d = current[i] == at_skip[i] ? TIR_PHI_MOVES : at_skip[i] == phi[i] ? TIR_PHI_KEEPS : 0;
    }
    for (size_t k = pop_at; pop_at != 0U && k < ir->count; k++)
        if (ir->inst[k].op == SP_TIR_ALOAD || ir->inst[k].op == SP_TIR_ALEN || ir->inst[k].op == SP_TIR_ASTORE) { why = "array access after pop"; goto done; }
    trace_hints_done(ir->nvalues);   /* here: the passes below number the values anew, and there are fewer then */
    if (sp_tir_hoist_loads(ir) < 0 || sp_tir_elide_bounds(ir) < 0 || sp_tir_elide_tags(ir) < 0 || sp_tir_elide_store_checks(ir) < 0) goto done;
    if (sp_tir_narrow(ir) < 0) goto done;
    sp_tir_low32(ir);
    if (!g_no_walks) {
#if SP_JIT_X86
        ir->shape_has = shape_has;
#endif
        const int hw = sp_tir_hoist_walks(ir, 1);
        if (hw < 0) goto done;
        if (hw > 0) g_walks = 1;
    }
    /* the loop label is planted at the first comparison, and only its operands live across trips: that comparison must sit at the
     * start of the iteration, with nothing but its own constants before it */
    {
        size_t first_cmp = ir->count, last_phi = 0U;
        for (size_t i = 0U; i < ir->count; i++) {
            const SpTIROp o = ir->inst[i].op;
            if (o == SP_TIR_PHI) last_phi = i;
            if (first_cmp == ir->count && o >= SP_TIR_ICMP_EQ && o <= SP_TIR_FCMP_GE && !ta_is_entry_cmp(ir, i)) first_cmp = i;
        }
        if (first_cmp == ir->count) { g_head_wanted = 1; why = "no comparison"; goto done; }
        for (size_t i = last_phi + 1U; i < first_cmp; i++) {
            const SpTIRInst *in = &ir->inst[i];
            int entry_part = (in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_ICMP_GE && ta_is_entry_cmp(ir, i)) ||
                             (in->op == SP_TIR_GUARD_TRUE && (in->imm & SP_TIR_GUARD_ENTRY) != 0U) || in->op == SP_TIR_CGUARD || in->op == SP_TIR_ALOAD || in->op == SP_TIR_UCELL || in->op == SP_TIR_FLOAD || in->op == SP_TIR_CONST_REF ||
                             (in->op == SP_TIR_ALEN && in->dst == ir->inst[first_cmp].b);   /* for x in array: the length is read right before the test, every trip */
            if (!entry_part && ((in->op != SP_TIR_CONST_I64 && in->op != SP_TIR_CONST_F64) ||
                                (in->dst != ir->inst[first_cmp].a && in->dst != ir->inst[first_cmp].b) ) ) {
                /* a constant belonging to an entry guard is fine as well */
                int used_by_entry = 0;
                for (size_t k = last_phi + 1U; k < first_cmp; k++)
                    if (ir->inst[k].op >= SP_TIR_ICMP_EQ && ir->inst[k].op <= SP_TIR_ICMP_GE && ta_is_entry_cmp(ir, k) &&
                        (ir->inst[k].b == in->dst || ir->inst[k].a == in->dst)) used_by_entry = 1;
                if (!used_by_entry && in->op == SP_TIR_CONST_I64) {   /* the index of loads that were moved here, and of nothing else */
                    used_by_entry = 1;
                    for (size_t k = first_cmp; k < ir->count; k++)
                        if (ir->inst[k].a == in->dst || ir->inst[k].b == in->dst || ((ir->inst[k].op == SP_TIR_ASTORE || ir->inst[k].op == SP_TIR_FSTORE) && ir->inst[k].aux == in->dst)) used_by_entry = 0;
                }
                if (!used_by_entry || (in->op != SP_TIR_CONST_I64 && in->op != SP_TIR_CONST_F64)) { g_head_wanted = 1; why = "work before the first comparison"; if (getenv("SPRINT_TRACE_JIT_DUMP_FAIL")) (void)sp_tir_dump(ir, stderr); goto done; }
            }
        }
        for (int side = 0; side < 2; side++) {
            SpTIRValue v = side ? ir->inst[first_cmp].b : ir->inst[first_cmp].a;
            int def_ok = 0;
            for (size_t i = 0U; i < first_cmp && !def_ok; i++)
                def_ok = ir->inst[i].dst == v && (ir->inst[i].op == SP_TIR_PHI || ir->inst[i].op == SP_TIR_CONST_I64 ||
                                                  ir->inst[i].op == SP_TIR_CONST_F64 || (ir->inst[i].op == SP_TIR_ALEN && side == 1));
            if (!def_ok) { g_head_wanted = 1; why = "first comparison operand is computed"; goto done; }
        }
    }

#if SP_JIT_X86
    if (!g_no_walks) {
        SpValue *now = (SpValue *)malloc((slot_total + 1U) * sizeof *now);
        int tr_;
        if (now == NULL) goto done;
        for (uint32_t k = 0U; k < slot_total; k++) now[k] = SLOTV(k);
        tr_ = trace_table_runs(ir, now, slot_total, g_no_range, &g_ranges);
        free(now);
        if (tr_ < 0) { why = "table runs"; goto done; }
        if (tr_ > 0) g_walks = 1;
    }
#endif
    if (sp_tir_forward_fields(ir) < 0 || sp_tir_forward_arrays(ir) < 0) goto done;
    if (!sp_tir_emit_loop(ir)) goto done;
    if (!trace_finish_ir(ir, slot_total, &phi_local)) goto done;
    *phi_local_out = phi_local; phi_local = NULL;
    *nmod_out = nmod;
    for (unsigned k = 0U; k < nmod; k++) mod_idx_out[k] = mod_idx[k];
    g_mod_w = 0U;
    for (unsigned i = 0U; i < np; i++)
        if (path[i].mod && path[i].op == OP_STORE_LOCAL && path[i].arg >= slot_count && path[i].arg - slot_count < TRACE_MODS) g_mod_w = (uint16_t)(g_mod_w | (1U << (path[i].arg - slot_count)));
    *exit_pc_out = exit_pc;
    *backedge_pc_out = backedge;
    ok = 1;
    p->trace_any = 1;
done:
    trace_hints_done(ir->nvalues);
    if (!ok && trace_debug_env()) (void)fprintf(stderr, "trace-jit: path builder rejected %s@%u: %s (0x%x)\n", p->name ? p->name : "?", header, why, why_op);
    free(path); free(used); free(dead); free(param); free(phi); free(current); free(at_skip); free(kmask); free(stack); free(phi_local); free(cand); free(fpar); free(fphi);
    if (!ok) sp_tir_destroy(ir);
    return ok;
#undef SLOTV
}

/* Sunk allocations are tried first; a loop that cannot be built that way is built with real allocations. */
static int trace_build_ir_path_modes(Proto *p, const SpValue *locals, const SpValue *mslots, uint32_t stack_depth, uint32_t header,
                                     const TraceStep *steps, unsigned count, SpTraceIR *ir,
                                     int32_t **phi_local_out, uint32_t *exit_pc_out, uint32_t *backedge_pc_out,
                                     unsigned *nmod_out, uint16_t *mod_idx_out, unsigned nmod_seed, const uint16_t *mod_seed) {
    static int sink_on = -1;
    if (sink_on < 0) { const char *e = getenv("SPRINT_TRACE_SINK"); sink_on = !(e && e[0] == '0'); }
    g_leaf_mode = 0;
    g_pred_at = 0U;
    g_asked &= ~(unsigned)(TRACE_ASKED_SINK | TRACE_ASKED_LEAF);
    if (sink_on && trace_build_ir_path_impl(p, locals, mslots, stack_depth, header, steps, count, ir, phi_local_out,
                                            exit_pc_out, backedge_pc_out, nmod_out, mod_idx_out, 1, nmod_seed, mod_seed)) return 1;
    if (g_early) return 0;
    if (g_pred_at != 0U) { g_pred_fail = g_pred_at; return 0; }
    sp_tir_init(ir);
    if ((!sink_on || (g_asked & TRACE_ASKED_SINK)) && trace_build_ir_path_impl(p, locals, mslots, stack_depth, header, steps, count, ir, phi_local_out,
                                 exit_pc_out, backedge_pc_out, nmod_out, mod_idx_out, 0, nmod_seed, mod_seed)) return 1;
    if (g_early) return 0;
    if (g_pred_at != 0U) { g_pred_fail = g_pred_at; return 0; }
    if (!(g_asked & TRACE_ASKED_LEAF) || (g_head_wanted && !g_head_mode)) return 0;
    sp_tir_init(ir);
    g_leaf_mode = 1;   /* last resort: a branchy integer predicate that cannot be walked is called natively */
    {
        int ok = trace_build_ir_path_impl(p, locals, mslots, stack_depth, header, steps, count, ir, phi_local_out,
                                          exit_pc_out, backedge_pc_out, nmod_out, mod_idx_out, 0, nmod_seed, mod_seed);
        g_leaf_mode = 0;
        return ok;
    }
}

static int trace_build_ir_once(Proto *p, const SpValue *locals, const SpValue *mslots, uint32_t stack_depth, uint32_t header,
                               const TraceStep *steps, unsigned count, SpTraceIR *ir,
                               int32_t **phi_local_out, uint32_t *exit_pc_out, uint32_t *backedge_pc_out,
                               unsigned *nmod_out, uint16_t *mod_idx_out, unsigned nmod_seed, const uint16_t *mod_seed) {
    struct JitProto *const jp = p->jit;
    int ok = 0, known = 0;
    for (unsigned k = 0U; k < 4U && jp != NULL; k++) known |= jp->heads[k] == header + 1U;
    g_asked = 0U;
    g_nopred = 0;
    g_head_mode = 0;
    g_head_wanted = 0;
    if (g_callee_loops != 1) g_callee_loops = 0;
    g_npred_no = 0U;
    while (!known) {
        g_pred_fail = 0U;
        ok = trace_build_ir_path_modes(p, locals, mslots, stack_depth, header, steps, count, ir, phi_local_out, exit_pc_out, backedge_pc_out,
                                       nmod_out, mod_idx_out, nmod_seed, mod_seed);
        if (ok || g_head_wanted || g_pred_fail == 0U || g_npred_no >= 8U) break;
        g_pred_no[g_npred_no++] = g_pred_fail;
        sp_tir_init(ir);
    }
    if (!ok && !g_early && !g_head_wanted && (g_asked & TRACE_ASKED_PRED)) {   /* the predicated form of `if cond: <stores>` could not be built: walk it as a branch, as before */
        sp_tir_init(ir);
        g_nopred = 1;
        ok = trace_build_ir_path_modes(p, locals, mslots, stack_depth, header, steps, count, ir, phi_local_out, exit_pc_out, backedge_pc_out,
                                       nmod_out, mod_idx_out, nmod_seed, mod_seed);
        g_nopred = 0;
    }
    if (!ok && !g_early && (g_head_wanted || known)) {
        if (!known && jp != NULL) { memmove(jp->heads + 1, jp->heads, sizeof jp->heads - sizeof jp->heads[0]); jp->heads[0] = header + 1U; }
        g_head_mode = 1;
        g_asked = 0U;
        for (int np = 0; np < 2 && !ok && !g_early && (np == 0 || (g_asked & TRACE_ASKED_PRED)); np++) {
            sp_tir_init(ir);
            g_nopred = np;
            ok = trace_build_ir_path_modes(p, locals, mslots, stack_depth, header, steps, count, ir, phi_local_out, exit_pc_out, backedge_pc_out,
                                           nmod_out, mod_idx_out, nmod_seed, mod_seed);
        }
        g_nopred = 0;
        g_head_mode = 0;
    }
    if (!ok && !g_early && g_callee_loops == 2) {
        g_callee_loops = 1;
        sp_tir_init(ir);
        ok = trace_build_ir_once(p, locals, mslots, stack_depth, header, steps, count, ir, phi_local_out, exit_pc_out, backedge_pc_out, nmod_out, mod_idx_out, nmod_seed, mod_seed);
        g_callee_loops = 0;
    }
    return ok;
}
static int trace_build_ir_path(Proto *p, const SpValue *locals, const SpValue *mslots, uint32_t stack_depth, uint32_t header,
                               const TraceStep *steps, unsigned count, SpTraceIR *ir,
                               int32_t **phi_local_out, uint32_t *exit_pc_out, uint32_t *backedge_pc_out,
                               unsigned *nmod_out, uint16_t *mod_idx_out, unsigned nmod_seed, const uint16_t *mod_seed) {
    for (;;) {
        g_split = 0;
        const int ok = trace_build_ir_once(p, locals, mslots, stack_depth, header, steps, count, ir, phi_local_out, exit_pc_out, backedge_pc_out, nmod_out, mod_idx_out, nmod_seed, mod_seed);
        if (ok || !g_split) return ok;
        sp_tir_init(ir);   /* a table got its list on the way (table_split_early): what was built did not know of it */
    }
}

/* a recorded path the chain of variants of `parent` already has (the same pcs in the same order) */
static uint64_t trace_path_hash(const TraceStep *steps, unsigned count) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned i = 0U; i < count; i++) { h ^= (uint64_t)steps[i].pc + 1U; h *= 1099511628211ull; h ^= (uint64_t)(uintptr_t)steps[i].proto >> 4; h *= 1099511628211ull; }
    return h;
}
static uint64_t trace_type_hash(const SpTraceIR *ir) {
    uint64_t h = UINT64_C(1469598103934665603);
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        h = (h ^ (uint64_t)in->op ^ ((uint64_t)in->type << 8)) * UINT64_C(1099511628211);
        if ((in->op == SP_TIR_CGUARD && in->aux == 5U) || in->op == SP_TIR_FLOAD || in->op == SP_TIR_ALOAD || in->op == SP_TIR_UCELL) h = (h ^ in->imm) * UINT64_C(1099511628211);
    }
    return h;
}
static void trace_note_tags(TraceRegion *t, const SpTraceIR *ir, int lua) {
    unsigned n = 0U, heavy = 0U, eqs = 0U;
    uint64_t h = UINT64_C(1469598103934665603);
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        uint64_t k = (uint64_t)in->op;
        if (in->op >= SP_TIR_FCMP_EQ && in->op <= SP_TIR_FCMP_GE) k = (uint64_t)(in->op - SP_TIR_FCMP_EQ) + (uint64_t)SP_TIR_ICMP_EQ;
        else if (in->op == SP_TIR_GUARD_TRUE || in->op == SP_TIR_UCELL || in->op == SP_TIR_CGUARD) k |= in->imm << 8 ^ (uint64_t)in->aux << 40;
        else if (in->op == SP_TIR_FLOAD || in->op == SP_TIR_ALOAD) k |= (uint64_t)in->aux << 40;
        else if (in->op == SP_TIR_CONST_I64 || in->op == SP_TIR_CONST_F64) {   /* `kind == 3` and `kind == 4` are different paths; 3 and 3.0 are not */
            double d = 0.0;
            if (in->op == SP_TIR_CONST_I64) d = (double)(int64_t)in->imm; else memcpy(&d, &in->imm, sizeof d);
            memcpy(&k, &d, sizeof k);
            k = k * UINT64_C(0x9E3779B97F4A7C15) | 1U;
        } else if (in->op >= SP_TIR_PARAM && in->op <= SP_TIR_FNEG) k = 0U;   /* arithmetic follows from the path */
        if (k != 0U && in->op != SP_TIR_I2F) h = (h ^ k) * UINT64_C(1099511628211);
        if (in->op == SP_TIR_UCELL || in->op == SP_TIR_CGUARD || (in->op == SP_TIR_ALOAD && (in->aux & 8U))) heavy++;
        eqs += in->op == SP_TIR_FFCALL && (in->aux & SP_TIR_FF_STREQ) != 0U;
        if (in->op == SP_TIR_SLOAD) heavy += 4U;   /* so are characters */
        if ((in->op != SP_TIR_FLOAD && in->op != SP_TIR_ALOAD) || (in->imm & TIR_RAW)) continue;
        if (n < sizeof t->tags) t->tags[n] = (uint8_t)in->imm;
        n++;
    }
    t->ntags = n <= sizeof t->tags ? (uint8_t)n : UINT8_MAX;
    t->rich = (uint8_t)(lua && heavy >= 4U);
    t->eqs = (uint8_t)(eqs < 255U ? eqs : 255U);
    t->loads = (uint8_t)(n != 0U && eqs < 2U);   /* (a row of string comparisons is as short there) */
    t->shape = h;
}
/* does the new trace n take every iteration the trace o of the same path takes? */
static int trace_covers(const TraceRegion *n, const TraceRegion *o) {
    if (n->shape != o->shape || n->ntags != o->ntags || n->ntags == UINT8_MAX) return 0;
    for (unsigned k = 0U; k < n->ntags; k++)
        if (n->tags[k] != o->tags[k] && !(n->tags[k] == ((uint8_t)T_FLOAT | TIR_NUM) && o->tags[k] == (uint8_t)T_INT)) return 0;
    return 1;
}
/* do two traces that share the path up to `at` expect the same classes, prototypes and objects on it? */
static int trace_same_keys(const TraceRegion *a, const TraceRegion *b, uint16_t at) {
    for (unsigned c = 0U; c < b->nkg; c++) {
        const TraceGuard *const h = &b->kg[c];
        if (h->at > at) continue;
        for (unsigned d = 0U; d < a->nkg; d++) if (a->kg[d].at == h->at && a->kg[d].nth == h->nth && a->kg[d].aux == h->aux && a->kg[d].key != h->key) return 0;
    }
    return 1;
}
/* A chain's traces go on in one another when their guards fail, round and round; those a later one covers are passed by. */
static void trace_chain_link(TraceRegion *head) {
    TraceRegion *t[TRACE_SIDE_DEPTH_MAX + 2U];
    unsigned n = 0U, live = 0U;
    for (TraceRegion *x = head; x != NULL && n < sizeof t / sizeof t[0];) {
        TraceRegion *next = NULL;
        t[n++] = x;
        for (uint8_t i = 0U; i < x->side_count; i++) if (x->sides[i] != NULL && x->sides[i]->is_variant) next = x->sides[i];
        x = next;
    }
    for (unsigned i = 0U; i < n; i++) {
        t[i]->obsolete = 0U;
        for (unsigned k = i + 1U; k < n; k++) if (trace_covers(t[k], t[i])) t[i]->obsolete = 1U;
        if (!t[i]->obsolete) live++;
    }
    for (unsigned i = 0U; i < n; i++) {
        TraceEntry e = (TraceEntry)NULL;
        for (unsigned k = 1U; k < n && e == NULL; k++) if (!t[(i + k) % n]->obsolete) e = t[(i + k) % n]->entry;
        if (live == 1U && !t[i]->obsolete) e = (TraceEntry)NULL;   /* nobody else to ask: the host is */
        __atomic_store_n(&t[i]->runtime.deopt_entry, e, __ATOMIC_RELEASE);
        __atomic_store_n(&t[i]->runtime.round, (uint64_t)live + t[i]->obsolete, __ATOMIC_RELEASE);
        for (unsigned b = 0U; b < TRACE_LINKS; b++) {   /* the variant that shares the path up to this branch and then goes the other way */
            TraceEntry o = (TraceEntry)NULL;
            for (unsigned k = 1U; k < n && b < t[i]->nbr && o == NULL; k++) {
                const TraceRegion *const x = t[(i + k) % n];
                for (unsigned c = 0U; c < x->nbr && !x->obsolete; c++)
                    if (x->br[c].at == t[i]->br[b].at && x->br[c].before == t[i]->br[b].before && x->br[c].taken != t[i]->br[b].taken && trace_same_keys(t[i], x, x->br[c].at)) o = x->entry;
            }
            __atomic_store_n(&t[i]->runtime.links[b], o, __ATOMIC_RELEASE);
        }
        for (unsigned b = 0U; b < t[i]->nkg; b++) {   /* ... or that expects another class there */
            const TraceGuard *const g = &t[i]->kg[b];
            unsigned m = 0U;
            for (unsigned k = 1U; k < n; k++) {
                const TraceRegion *const x = t[(i + k) % n];
                unsigned same = 0U;
                uint64_t key = 0U;
                if (x->obsolete) continue;
                for (unsigned c = 0U; c < x->nkg; c++) {
                    const TraceGuard *const h = &x->kg[c];
                    if (h->at != g->at || h->before != g->before || h->nth > g->nth) continue;
                    if (h->nth == g->nth) { if (h->aux == g->aux && h->key != g->key) key = h->key; continue; }
                    for (unsigned d = 0U; d < t[i]->nkg; d++) if (t[i]->kg[d].at == h->at && t[i]->kg[d].nth == h->nth && t[i]->kg[d].aux == h->aux && t[i]->kg[d].key == h->key) same++;
                }
                if (key == 0U || same != g->nth) continue;
                for (unsigned d = 0U; d < m; d++) if (t[i]->runtime.keyed[b].to[d].key == key) key = 0U;
                if (key == 0U || m >= TRACE_KEYS) continue;
                t[i]->runtime.keyed[b].to[m].key = key;
                __atomic_store_n(&t[i]->runtime.keyed[b].to[m].entry, x->entry, __ATOMIC_RELEASE);
                m++;
            }
            for (; m < TRACE_KEYS; m++) { __atomic_store_n(&t[i]->runtime.keyed[b].to[m].entry, (TraceEntry)NULL, __ATOMIC_RELEASE); t[i]->runtime.keyed[b].to[m].key = 0U; }
        }
    }
#if SP_JIT_X86
    trace_sides_build(t, n);
#endif
}
static TraceRegion *trace_chain_head(TraceRegion *parent) {
    while (parent->is_variant && parent->parent != NULL) parent = parent->parent;
    return parent;
}
static int trace_chain_has_path(TraceRegion *parent, uint64_t ph, uint64_t th) {
    for (TraceRegion *t = parent; t != NULL; t = t->is_variant ? t->parent : NULL) if (t->path_hash == ph && t->type_hash == th) return 1;
    return 0;
}

int jit_trace_compile(VM *vm, Proto *p, uint32_t header, const TraceStep *steps, unsigned count,
                      uint32_t stack_depth, int is_side, uint8_t parent_slot, int tops) {
    g_tvm = vm;
    g_dead.p = NULL;
    g_tops = tops;
    struct JitProto *jp;
    TraceRegion *tr = NULL;
    TraceRegion *parent = NULL;
    SpTraceIR ir;
    int32_t *phi_local = NULL;
    uint32_t exit_pc = 0U, backedge_pc = 0U;
    unsigned nmod = 0U;
    uint16_t mod_idx[TRACE_MODS] = {0};
    TraceAsm *as = NULL;
    size_t frame_size = 0U, map_size = 0U, cache_bytes = 0U;
    uint8_t slot = 0U;
    void *mem = NULL;
    SpValue *trace_base = NULL;
    int ok = 0;
    const char *debug;
    const char *fail_reason = "unknown";
    int emitted = 0, ranged = 0;

    if (!vm || !p || !vm->jit_on || !steps || count == 0U || !p->ocode ||
        p->code_len > 0x7fffffffU || (is_side != 0 && is_side != 1)) return 0;
    jp = jit_proto(p);
    if (!jp) return 0;
    if (is_side) {
        if (parent_slot >= SP_JIT_SNAPSHOT_SLOT_COUNT) return 0;
        parent = jp->trace_slots[parent_slot];
        TraceRegion *tree_root = trace_root_region(parent);
        if (!parent || parent->header != header || parent->side_count >= TRACE_SIDE_MAX ||
            parent->depth >= TRACE_SIDE_DEPTH_MAX || tree_root == NULL ||
            trace_side_total(tree_root) >= TRACE_SIDE_MAX) return 0;
        trace_mark_used(jp, parent);
    } else if ((parent = trace_find(jp, header)) != NULL) {
        if (!parent->dead || !parent->again || !trace_cache_evict_slot(jp, parent->slot)) return 0;
        parent = NULL;
    }
    if (!trace_slot_candidate(jp, parent, &slot)) return 0;
    sp_tir_init(&ir);
    if (vm->nframes <= 0 || vm->frames[vm->nframes - 1].fn == NULL ||
        vm->frames[vm->nframes - 1].fn->proto != p) { fail_reason = "invalid active frame"; goto done; }
    trace_base = vm->frames[vm->nframes - 1].base;
    g_mod_w = 0U;
    g_nbr = 0U;
    g_turns = 0U;
    g_walks = 0;
    g_ranges = 0;
    g_filling = 0;
    g_early = 0;
    g_chain = is_side ? parent : NULL;
    g_path_hash = trace_path_hash(steps, count);
    if (!trace_build_ir(p, trace_base, stack_depth,
                        header, steps, count,
                        &ir, &phi_local, &exit_pc, &backedge_pc)) {
        /* the narrow builder refused (it destroyed its IR): try the general path builder */
        sp_tir_init(&ir);
        if (g_early || !trace_build_ir_path(p, trace_base, vm->slots, stack_depth, header, steps, count,
                                 &ir, &phi_local, &exit_pc, &backedge_pc, &nmod, mod_idx,
                                 is_side ? parent->nmod : 0U, is_side ? parent->mod_idx : NULL)) {
            if (g_early == 1 && g_ranges && !g_no_range) { fail_reason = "the path once more, index checks in the loop"; ranged = 1; goto done; }   /* the same path, left because an index went out of its range */
            /* the loop took a path the chain already has, with the same types, or its inner loops go round another number of times (a few numbers get a trace
             * of their own): the chain is complete, no more variants are asked for */
            if (g_early != 0) trace_chain_head(parent)->vtries = 7U;
            fail_reason = g_early == 1 ? "the chain has this path" : g_early == 2 ? "the inner loops go round another number of times" : "trace IR build rejected path"; goto done;
        }
    }
    if (is_side && parent->turns != g_turns && trace_chain_head(parent)->nturns++ >= TRACE_TURN_VARIANTS) {   /* an inner loop that goes round another number of times: a few numbers get a trace of their own */
        trace_chain_head(parent)->vtries = 7U;
        fail_reason = "the inner loops go round another number of times"; goto done;
    }
    as = (TraceAsm *)calloc(1U, sizeof *as);
    tr = (TraceRegion *)calloc(1U, sizeof *tr);
    if (!as || !tr) { fail_reason = "out of memory allocating trace"; goto done; }
    tr->runtime.clock = &jp->trace_clock;
    tr->slot = slot;
    tr->nmod = (uint8_t)nmod;
    for (unsigned k = 0U; k < nmod; k++) tr->mod_idx[k] = mod_idx[k];
    tr->mod_slot0 = (uint32_t)p->nlocals + stack_depth;
    tr->mod_w = g_mod_w;
    tr->turns = (uint8_t)g_turns;
    tr->size = (uint32_t)ir.count;
    for (size_t k = 0U; k < ir.count; k++) if (ir.inst[k].op == SP_TIR_FFCALL && (ir.inst[k].aux & SP_TIR_FF_CALL) != 0U && ir.inst[k].type == SP_TIR_T_REF) tr->size += TRACE_CALL_SIZE;
        else if (ir.inst[k].op == SP_TIR_FFCALL && (ir.inst[k].aux & SP_TIR_FF_CALL) != 0U) tr->size += TRACE_CALL_SIZE / 2U;
    memcpy(tr->br, g_br, sizeof tr->br);
    tr->nbr = (uint8_t)g_nbr;
    tr->path_hash = g_path_hash;
    tr->type_hash = g_type_hash;
    trace_note_tags(tr, &ir, p->lua != 0U);
#if SP_JIT_X86
    trace_mod_tests(&ir);
#endif
    for (size_t k = 0U; k < ir.count; k++) if (ir.inst[k].op == SP_TIR_NEWINST && ir.inst[k].aux == 1U && tr->sunk < 8U) tr->sunk++;
    tr->is_side = (uint8_t)(is_side != 0);
    tr->parent = parent;
    tr->depth = parent != NULL ? (uint8_t)(parent->depth + 1U) : 0U;
    if (!sp_jit_snapshot_set_init(&tr->snapshot_set, &ir, phi_local, trace_base,
                                  (uint32_t)p->nlocals, stack_depth,
                                  header, exit_pc, backedge_pc)) {
        fail_reason = "snapshot map construction failed"; goto done;
    }
    tr->signature_hash = trace_signature_hash(tr, trace_base, stack_depth);
    if (tr->signature_hash == 0U) { fail_reason = "invalid trace entry signature"; goto done; }
    if (is_side && !parent->variant_pending && trace_side_attempted(parent, tr->signature_hash) == 0) {
        fail_reason = "side trace signature was not requested"; goto done;
    }
    for (uint8_t k = 0U; k < (uint8_t)SP_JIT_SNAPSHOT_KIND_COUNT; k++) {
        if (!sp_jit_snapshot_validate(&tr->snapshot_set.snapshots[k], p)) {
            fail_reason = "snapshot verification failed"; goto done;
        }
    }
#if SP_JIT_X86
    as->off = (uint32_t *)malloc((ir.count ? ir.count : 1U) * sizeof *as->off);
    if (as->off != NULL) memset(as->off, 0xff, ir.count * sizeof *as->off);
#endif
    emitted = ta_emit_trace_ir(&ir, phi_local, nmod, &tr->snapshot_set, slot, &tr->runtime, as, &frame_size);
    memcpy(tr->kg, as->kg, sizeof tr->kg);
    tr->nkg = (uint8_t)as->nkg;
    if (emitted && getenv("SPRINT_TRACE_JIT_DUMP")) { (void)fprintf(stderr, "trace-jit: emitted IR (%zu instructions):\n", ir.count); (void)sp_tir_dump(&ir, stderr); }
    if (!emitted) {
            fail_reason = "native trace emission rejected IR";
            if (is_side) { uint8_t *const vt = &trace_chain_head(parent)->vtries; *vt = (uint8_t)(*vt > 4U ? 7U : *vt + 3U); }   /* (a long attempt) */
            if (trace_debug_env()) {
                unsigned phis = 0U;
                for (size_t k = 0U; k < ir.count; k++) phis += ir.inst[k].op == SP_TIR_PHI;
                (void)fprintf(stderr, "trace-jit: emission rejected: %zu instructions, %u values, %u loop-carried\n", ir.count, (unsigned)ir.nvalues, phis); (void)sp_tir_dump(&ir, stderr);
            }
            goto done; }
    (void)frame_size;
    if (as->len == 0U || as->len > sizeof as->bytes) { fail_reason = "invalid native trace size"; goto done; }
    {   /* developer aid: SPRINT_TRACE_JIT_DUMP=file appends every compiled trace's bytes (objdump -D -b binary -mi386:x86-64 -M intel) */
        const char *dump = getenv("SPRINT_TRACE_JIT_DUMP_FILE");   /* the machine code, appended to this file */
        FILE *df = dump ? fopen(dump, "ab") : NULL;
        if (df) { (void)fwrite(as->bytes, 1, as->len, df); (void)fclose(df); }
    }
    mem = jit_code_publish(as->bytes, as->len, &map_size);
    if (!mem) { fail_reason = "code publication failed"; goto done; }
    {   /* SPRINT_JIT_DUMPMAP: with address, length and name in front, as jit.c does for regions */
        const char *map = getenv("SPRINT_JIT_DUMPMAP");
        FILE *mf = map ? fopen(map, "ab") : NULL;
        if (mf) {
            const uint64_t hd[2] = {(uint64_t)(uintptr_t)mem, (uint64_t)as->len};
            char nm[40] = {0};
            (void)snprintf(nm, sizeof nm, "T:%s@%u", p->name ? p->name : "?", (unsigned)header);
            (void)fwrite(hd, sizeof hd, 1, mf); (void)fwrite(nm, sizeof nm, 1, mf); (void)fwrite(as->bytes, 1, as->len, mf); (void)fclose(mf);
        }
    }
    if (tr->snapshot_set.bytes < sizeof tr->snapshot_set ||
        tr->snapshot_set.bytes - sizeof tr->snapshot_set > SIZE_MAX - sizeof *tr) {
        fail_reason = "trace metadata size overflow"; goto done;
    }
    tr->meta_size = sizeof *tr + tr->snapshot_set.bytes - sizeof tr->snapshot_set;
    if (map_size > SIZE_MAX - tr->meta_size) { fail_reason = "trace metadata size overflow"; goto done; }
    cache_bytes = map_size + tr->meta_size;
    if (jp->trace_slots[slot] != NULL && !trace_cache_evict_slot(jp, slot)) {
        fail_reason = "snapshot slot admission failed"; goto done;
    }
    if (!trace_cache_make_room(jp, cache_bytes)) { fail_reason = "code cache admission failed"; goto done; }
    tr->header = header;
    tr->exit_pc = exit_pc;
    tr->backedge_pc = backedge_pc;
    tr->mem = mem;
    tr->msize = map_size;
#if SP_JIT_X86
    for (unsigned k = 0U; k < TRACE_LINKS + TRACE_KEYED; k++) tr->runtime.side[k] = (uint64_t)(uintptr_t)mem + as->cont[k];
    if (as->off != NULL && g_ra_regs != NULL && getenv("SPRINT_TRACE_NO_SIDE") == NULL) tr->side = trace_side_new(&ir, phi_local, g_ra_regs, g_ra_pinned, g_ra_last, as->off, as->body, (uint32_t)p->nlocals + stack_depth + 8U);
    if (tr->side != NULL)
        for (unsigned k = 0U; k < TRACE_LINKS + TRACE_KEYED; k++) if (as->cont[k] != 0U) { tr->side->cont[k] = as->cont[k]; tr->side->from[k] = as->from[k]; }
#endif
    if (sizeof tr->entry != sizeof mem) goto done;
    memcpy(&tr->entry, &mem, sizeof tr->entry);
    tr->next = jp->traces;
    jp->traces = tr;
    jp->trace_slots[slot] = tr;
    if (is_side) {
        if (!trace_side_attach(parent, tr)) {
            /* The code has not become externally reachable yet. Roll back the
             * just-inserted cache node without publishing a stale side link. */
            jp->traces = tr->next;
            jp->trace_slots[slot] = NULL;
            if (jp->trace_count > 0U) jp->trace_count--;
            jp->trace_gen++;
            if (jp->trace_bytes >= cache_bytes) jp->trace_bytes -= cache_bytes;
            fail_reason = "side trace attachment rejected";
            goto done;
        }
        trace_update_incoming_links(jp, parent, (TraceEntry)NULL);
        /* module variables this side trace added to the shared scratch list must also be in the lists of its ancestors: the host
         * copies in what the trace it enters (an ancestor) lists */
        for (TraceRegion *anc = parent; anc != NULL; anc = anc->parent) anc->mod_w = (uint16_t)(anc->mod_w | tr->mod_w);
        if (tr->nmod > parent->nmod)
            for (TraceRegion *anc = parent; anc != NULL; anc = anc->parent)
                if (anc->nmod < tr->nmod) {
                    for (unsigned k = anc->nmod; k < tr->nmod; k++) anc->mod_idx[k] = tr->mod_idx[k];
                    anc->nmod = tr->nmod;
                }
        if (parent->variant_pending) {   /* a path variant: the parent's deopt continues here */
            tr->is_variant = 1U;
            trace_chain_link(trace_chain_head(parent));
            /* `match` over strings: the region JIT compares as fast, and never goes from trace to trace */
            TraceRegion *const rr = trace_root_region(tr);
            unsigned nv = 0U, eqs = 0U;
            for (const TraceRegion *q = jp->traces; q != NULL; q = q->next) if (trace_root_region((TraceRegion *)(uintptr_t)q) == rr) { nv++; if (q->eqs > eqs) eqs = q->eqs; }
            if (rr != NULL && p->lua == 0U && nv >= 4U && eqs >= 3U && !rr->dead && !rr->hop_exempt) {
                rr->dead = 1; rr->dead_hops = 1; jp->trace_gen++;
                if (trace_debug_env()) (void)fprintf(stderr, "trace-jit: demoted %s@%u to the region JIT (%u paths, %u string comparisons)\n", p->name ? p->name : "?", rr->header, nv, eqs);
            }
        }
    } else if (!trace_index_insert(jp, tr)) {
        free(jp->trace_index);
        jp->trace_index = NULL;
    }
    jp->trace_count++;
    jp->trace_gen++;
    jp->trace_bytes += cache_bytes;
    trace_mark_used(jp, tr);
    debug = trace_debug_env();
    if (debug && debug[0] == '2') {   /* SPRINT_TRACE_JIT_DEBUG=2: raw code to /tmp/sprint_trace_<name>_<header>.bin (objdump -D -b binary -mi386:x86-64) */
        char path[160];
        FILE *df;
        (void)snprintf(path, sizeof path, "/tmp/sprint_trace_%s_%u_s%u.bin", p->name ? p->name : "x", header, (unsigned)slot);
        df = fopen(path, "wb");
        if (df != NULL) { (void)fwrite(mem, 1U, as->len, df); (void)fclose(df); }
    }
    mem = MAP_FAILED;
    tr = NULL;
    if (debug && debug[0] && debug[0] != '0') {
        (void)fprintf(stderr, "trace-jit: %s %s@%u depth=%u parent=%u body=%u exit=%u code=%zuB ir=%zu cache=%u/%zuB%s\n",
                      is_side ? "side-compiled" : "compiled", p->name ? p->name : "?",
                      header, is_side ? (unsigned)(parent->depth + 1U) : 0U,
                      is_side ? (unsigned)parent->slot : 0U, backedge_pc, exit_pc, as->len, ir.count,
                      jp->trace_count, jp->trace_bytes,
                      is_side ? " (alternate entry signature)" : "");
        (void)sp_tir_dump(&ir, stderr);
    }
    if (!is_side) jit_region_trace_ready(vm, p, header);   /* a region compiled earlier around this loop is rebuilt to call the trace */
    ok = 1;
done:
    if (!ok) {
        debug = trace_debug_env();
        if (debug && debug[0] && debug[0] != '0')
            (void)fprintf(stderr, "trace-jit: rejected %s@%u: %s\n", p->name ? p->name : "?", header, fail_reason);
    }
    const int again = !ok && g_walks && !g_no_walks && as != NULL && !emitted;
    g_dead.p = NULL;
    trace_live_drop();
    if (parent != NULL && !again && !ranged) parent->variant_pending = 0U;
    jit_code_unmap(mem, map_size);
    if (as) { free(as->off); free(as); }
    if (tr) { sp_jit_snapshot_set_destroy(&tr->snapshot_set); TRACE_SIDE_FREE(tr); }
    if (tr) free(tr);
    free(phi_local);
    sp_tir_destroy(&ir);
    if (ranged) {
        g_no_range = 1;
        ok = jit_trace_compile(vm, p, header, steps, count, stack_depth, is_side, parent_slot, tops);
        g_no_range = 0;
    }
    if (!ok && !is_side && !again && !ranged && g_filling && !proto_trace_blocked(p, header))
        for (unsigned k = 0U; k < sizeof jp->filling / sizeof jp->filling[0]; k++) {
            if (jp->filling[k].n != 0U && jp->filling[k].h != header) continue;
            if (jp->filling[k].n >= 16U) break;
            jp->filling[k].h = header;
            jp->filling[k].n++;
            return 2;
        }
    if (again) {
        g_no_walks = 1;
        ok = jit_trace_compile(vm, p, header, steps, count, stack_depth, is_side, parent_slot, tops);
        g_no_walks = 0;
    }
    return ok;
}

/* iterations the traces of loops nested in [header, here] have run: a region around a loop that spends its time in such traces
 * would swallow them (jit.c compile_region weighs this against the outer iteration count) */
uint64_t jit_trace_inner_ticks(const Proto *p, uint32_t header, uint32_t here) {
    const struct JitProto *jp = p->jit;
    uint64_t total = 0U;
    if (jp == NULL) return 0U;
    for (const TraceRegion *tr = jp->traces; tr != NULL; tr = tr->next)
        if (!tr->is_side && !tr->dead && tr->entry != NULL && tr->header > header && tr->header < here) total += tr->ticks + 1U;
    return total;
}

/* a loop with unrolled inner loops that runs enough turns per entry: compiled code of the function calls the trace, however short the loop */
int jit_trace_unrolled(const Proto *p, uint32_t header, uint32_t here) {
    const struct JitProto *jp = p->jit;
    if (jp == NULL) return 0;
    for (const TraceRegion *tr = jp->traces; tr != NULL; tr = tr->next)   /* ... or one that works on tables */
        if (!tr->is_side && !tr->dead && tr->entry != NULL && tr->header >= header && tr->header < here && tr->rich && tr->entries >= 8U && tr->entry_iters >= tr->entries * 8U) return 1;
    for (const TraceRegion *tr = jp->traces; tr != NULL; tr = tr->next)
        if (!tr->is_side && !tr->is_variant && !tr->dead && tr->entry != NULL && tr->header >= header && tr->header < here && tr->turns != 0U && tr->entries >= 4U &&
            tr->entry_iters * (1U + (uint64_t)tr->turns) >= tr->entries * 6U) return 1;
    return 0;
}

/* the region JIT cannot take a loop whose trace was demoted for variant hopping: the trace is better than the interpreter, bring it back */
int jit_trace_revive(const Proto *p, uint32_t header) {
    struct JitProto *jp = p->jit;
    if (jp == NULL) return 0;
    for (TraceRegion *tr = jp->traces; tr != NULL; tr = tr->next)
        if (!tr->is_side && !tr->is_variant && tr->dead && tr->dead_hops && tr->entry != NULL && tr->header == header) {
            tr->dead = 0; tr->hop_exempt = 1; tr->hops = 0U; tr->hop_iters = 0U; jp->trace_gen++;
            return 1;
        }
    return 0;
}

/* bit 0: the loop at `header` has or had a trace, bit 1: it has one that is ready to run */
static int trace_asked(const Proto *p, uint32_t header) {
    struct JitProto *const jp = p->jit;
    int known = 0, has = 0;
    if (jp == NULL) return 0;
    const unsigned c = (header ^ header >> 2 ^ header >> 4) & 3U;
    if (jp->tk[c].gen == jp->trace_gen + 1U && jp->tk[c].hdr == header) return jp->tk[c].known | jp->tk[c].has << 1;
    for (const TraceRegion *tr = jp->traces; tr != NULL; tr = tr->next) {
        if (tr->is_side || tr->header != header) continue;
        known = 1;
        if (!tr->is_variant && !tr->dead && tr->entry != NULL) has = 1;
    }
    jp->tk[c].hdr = header; jp->tk[c].gen = jp->trace_gen + 1U; jp->tk[c].has = (uint8_t)has; jp->tk[c].known = (uint8_t)known;
    return known | has << 1;
}
/* does the loop whose header is at `header` have a trace that is ready to run? (the region JIT calls it from an enclosing loop) */
/* a loop that has or had a trace (one that was demoted is left alone) */
int jit_trace_known(const Proto *p, uint32_t header) {
    return trace_asked(p, header) & 1;
}
int jit_trace_runs_long(const Proto *p, uint32_t header) {
    const struct JitProto *jp = p->jit;
    if (jp == NULL) return 0;
    for (const TraceRegion *tr = jp->traces; tr != NULL; tr = tr->next)
        if (!tr->is_side && !tr->is_variant && !tr->dead && tr->entry != NULL && tr->header == header) return tr->entries >= 4U && tr->entry_iters >= (uint64_t)tr->entries * 3U * (1U + (uint64_t)tr->turns);   /* (the turns of inner loops count too) */
    return 0;
}
int jit_trace_has(const Proto *p, uint32_t header) {
    return trace_asked(p, header) >> 1;
}

/* the chain of path variants of a loop: head (the trace that was recorded first) -> v1 -> v2 -> ... */
static TraceRegion *trace_variant_head(TraceRegion *t) {
    while (t->is_variant && t->parent != NULL) t = t->parent;
    return t;
}
static TraceRegion *trace_variant_tail(TraceRegion *t) {
    for (;;) {
        TraceRegion *next = NULL;
        for (uint8_t i = 0U; i < t->side_count; i++) if (t->sides[i] != NULL && t->sides[i]->is_variant) next = t->sides[i];
        if (next == NULL) return t;
        t = next;
    }
}

/* are all traces below this one path variants of it (one chain with one entry signature)? Then entering the first is always right */
static int trace_plain_chain(const TraceRegion *t) {
    while (t->side_count == 1U && t->sides[0] != NULL && t->sides[0]->is_variant) t = t->sides[0];
    return t->side_count == 0U;
}
/* the trace of the chain that starts with `first` which was left at the loop's own exit, if that is what the token says and there is nothing else to do about it */
static TraceRegion *trace_usual_exit(const VM *vm, const struct JitProto *jp, TraceRegion *first, uint32_t result, uint64_t iters) {
    uint8_t slot, kind;
    TraceRegion *t = first;
    if (result != first->fast_tok) {
        if (first->is_side || result == UINT32_MAX || !sp_jit_snapshot_decode_token(result, &slot, &kind) || kind != SP_JIT_SNAPSHOT_EXIT) return NULL;
        t = jp->trace_slots[slot];
        if (t == NULL || t->fast_tok != result || !t->is_variant || t->header != first->header || trace_root_region(t) != first) return NULL;
    }
    if (result == 0U) return NULL;
    if (vm->trace_hops != TRACE_HOPS_MAX) {   /* hops between variants are counted; the full path judges them */
        const uint64_t n = TRACE_HOPS_MAX - vm->trace_hops;
        if (first->is_side || first->hops + n >= 4096U) return NULL;
        first->hops += n;
        first->hop_iters += iters;
    }
    return t;
}

/* what happens after a trace has run: the completion token tells where it left. Shared by jit_trace_site and the bridge fast path. */
static int jit_trace_after(VM *vm, Proto *p, const uint8_t *hdr, SpValue *base, SpValue *sp, uint8_t *side_parent_slot_out,
                           struct JitProto *jp, TraceRegion *root, TraceRegion *first, uint32_t result, uint64_t budget_before,
                           Frame *fr, uint32_t stack_depth) {
    (void)sp;
    TraceRegion *next, *miss_parent;
    uint64_t requested_signature;
    uint8_t snapshot_slot, snapshot_kind;
    const char *debug = trace_debug_env();
    TraceRegion *const usual = first->link_gen == jp->trace_gen + 1U && !(debug && debug[0] && debug[0] != '0') ? trace_usual_exit(vm, jp, first, result, budget_before - vm->ileft) : NULL;
    if (usual != NULL) {   /* the usual end of a run: the loop's own exit, nothing else to account */
        fr->pc = p->code + usual->fast_pc;
        vm->sp = base + usual->fast_sp;
        if (vm->bytes >= vm->gc_next) vm_gc(vm);
        if (first == root && !root->is_side && trace_plain_chain(root) && root->entries < 4000U && !vm->jit_dbg && root->snapshot_set.loop_map.stack_depth == stack_depth) {
            root->sbc.jp = jp; root->sbc.tr = root; root->sbc.hdr_pc = (uint32_t)(hdr - p->code); root->sbc.depth = stack_depth; root->sbc.exit_pc = usual->fast_pc;
            root->sbc.gen = jp->trace_gen + 1U;
        }
        return 1;
    }
    if (result == UINT32_MAX ||
        !sp_jit_snapshot_decode_token(result, &snapshot_slot, &snapshot_kind)) return 0;
    TraceRegion *owner = jp->trace_slots[snapshot_slot];
    if (owner != NULL && vm->trace_hops < TRACE_HOPS_MAX) {   /* path-variant hops during this run: too many per iteration and the loop is better off in the region JIT */
        TraceRegion *hr = trace_root_region(owner);
        if (hr != NULL && budget_before >= vm->ileft) {
            hr->hops += TRACE_HOPS_MAX - vm->trace_hops;
            hr->hop_iters += budget_before - vm->ileft;
            if (hr->hop_exempt) { hr->hops = 0U; hr->hop_iters = 0U; }
            else if (hr->hops >= 4096U && hr->hop_iters * (1U + (uint64_t)hr->turns) >= (hr->rich || hr->loads ? hr->hops / 4U : hr->hops * TRACE_HOP_ITERS)) { hr->hops = 0U; hr->hop_iters = 0U; hr->hop_bad = 0U; }
            else if (hr->hops >= 4096U && !hr->dead && ++hr->hop_bad < 3U) { hr->hops = 0U; hr->hop_iters = 0U; }   /* a warm-up (paths still being recorded) is not a verdict */
            if (hr->hops >= 4096U && hr->hop_iters * (1U + (uint64_t)hr->turns) < (hr->rich || hr->loads ? hr->hops / 4U : hr->hops * TRACE_HOP_ITERS) && !hr->dead && !hr->hop_exempt) {
                hr->dead = 1; hr->dead_hops = 1; jp->trace_gen++;
                if (trace_debug_env())
                    (void)fprintf(stderr, "trace-jit: demoted %s@%u to the region JIT (%llu variant hops over %llu iterations)\n",
                                  p->name ? p->name : "?", hr->header, (unsigned long long)hr->hops, (unsigned long long)hr->hop_iters);
            }
        }
    }
    if (debug && debug[0] && debug[0] != '0')
        (void)fprintf(stderr, "trace-jit: result slot=%u kind=%u owner=%s@%u\n",
                      (unsigned)snapshot_slot, (unsigned)snapshot_kind,
                      owner && owner->is_side ? "side" : (p->name ? p->name : "?"),
                      owner ? owner->header : 0U);
    if (!owner || !owner->mem || owner->snapshot_set.snapshots[snapshot_kind].kind != snapshot_kind) return 0;
    if (snapshot_kind == SP_JIT_SNAPSHOT_DEOPT) {
        TraceRegion *rt = trace_root_region(owner);
        /* while path variants can still be recorded the deopts are the loop's way of asking for them: not yet counted against the trace */
        if (rt != NULL && (trace_variant_head(owner)->vtries >= 7U || trace_variant_tail(trace_variant_head(owner))->depth >= TRACE_SIDE_DEPTH_MAX || rt->dead)) {
            if (vm->trace_hops == 0U && rt->rich && budget_before - vm->ileft >= TRACE_HOPS_MAX / 2U) {   /* a run that hopped a lot and got on: the count above judges it */
            } else rt->deopts++;
            rt->deopt_iters += budget_before >= vm->ileft ? budget_before - vm->ileft : 0U;
            if (rt->deopts >= (uint64_t)TRACE_DEOPT_MIN && rt->deopt_iters * (rt->size > 32U ? rt->size : 32U) < rt->deopts * (uint64_t)(rt->size >= 90U ? TRACE_DEOPT_ITERS / 3 : TRACE_DEOPT_ITERS) * 32U) {
                rt->dead = 1; jp->trace_gen++;
                trace_second_chance(jp, p, rt);
                if (trace_debug_env())
                    (void)fprintf(stderr, "trace-jit: demoted %s@%u to the region JIT (%llu deopts, %llu iterations)\n",
                                  p->name ? p->name : "?", rt->header, (unsigned long long)rt->deopts,
                                  (unsigned long long)rt->deopt_iters);
            }
        }
    }
    miss_parent = owner;
    SpValue *restored_sp = NULL;
    const uint8_t *restored_pc = NULL;
    if (!sp_jit_snapshot_restore(&owner->snapshot_set.snapshots[snapshot_kind],
                                 p, fr, base, &restored_sp, &restored_pc)) return 0;
    if (debug && debug[0] && debug[0] != '0')
        (void)fprintf(stderr, "trace-jit: snapshot slot=%u kind=%u resume=%u locals=%u mapped=%u\n",
                      (unsigned)snapshot_slot, (unsigned)snapshot_kind,
                      (unsigned)(restored_pc - p->code), owner->snapshot_set.loop_map.local_count,
                      (unsigned)owner->snapshot_set.snapshots[snapshot_kind].map->entry_count);

    /* Publish the edge after the source trace has executed at least once.
     * Its Copy-and-Patch exit stencil reads this cell on subsequent runs. */
    if (first->link_gen != jp->trace_gen + 1U) {
    first->link_gen = jp->trace_gen + 1U;
    next = trace_find(jp, first->exit_pc);
    if (next == first || (next && (!next->entry || next->dead))) next = NULL;
    TraceEntry link_target = next && next->side_count == 0U && first->nmod == 0U && next->nmod == 0U &&
        next->snapshot_set.loop_map.stack_depth == first->snapshot_set.loop_map.stack_depth &&
        next->snapshot_set.loop_map.local_count == first->snapshot_set.loop_map.local_count ?
        next->entry : (TraceEntry)NULL;
    if (first->link != next ||
        __atomic_load_n(&first->runtime.link_entry, __ATOMIC_ACQUIRE) != link_target) {
        first->link = next;
        __atomic_store_n(&first->runtime.link_entry, link_target, __ATOMIC_RELEASE);
        debug = trace_debug_env();
        if (link_target != NULL && debug && debug[0] && debug[0] != '0')
            (void)fprintf(stderr, "trace-jit: native-link %s@%u -> @%u\n",
                          p->name ? p->name : "?", first->header, next->header);
    }
    }

    if ((owner == first || (owner->is_variant && trace_root_region(owner) == first)) && snapshot_kind == SP_JIT_SNAPSHOT_EXIT && !first->is_side) {
        owner->fast_tok = result;
        owner->fast_pc = (uint32_t)(restored_pc - p->code);
        owner->fast_sp = (uint32_t)(restored_sp - base);
    }
    fr->pc = restored_pc;
    vm->sp = restored_sp;
    if (vm->bytes >= vm->gc_next) vm_gc(vm);   /* a trace that allocates left at its back edge: the frame is consistent again */
    requested_signature = miss_parent != NULL && snapshot_kind == SP_JIT_SNAPSHOT_MISS ?
        trace_signature_hash(miss_parent, base, stack_depth) : 0U;
    if (snapshot_kind == SP_JIT_SNAPSHOT_DEOPT && owner != NULL && side_parent_slot_out != NULL) {
        TraceRegion *head = trace_variant_head(owner), *tail = trace_variant_tail(head), *vroot = trace_root_region(owner);
        /* low progress since entry: the chain went round without finding a path that fits (a long run of matching paths ends in hops==0 too) */
        if ((budget_before - vm->ileft < 32U || (TRACE_ROUND ? vm->trace_hops != 0U : vm->trace_hops < TRACE_HOPS_MAX && budget_before - vm->ileft < (vroot != NULL && vroot->rich ? (TRACE_HOPS_MAX - vm->trace_hops) / 2U : (TRACE_HOPS_MAX - vm->trace_hops) * 6U))) && !head->dead && vroot != NULL && !vroot->dead && tail->depth < TRACE_SIDE_DEPTH_MAX && head->vtries < 7U &&
            trace_side_total(vroot) < TRACE_SIDE_MAX && ++head->vdeopts >= (budget_before - vm->ileft < 32U || !TRACE_ROUND ? 2U : 8U)) {
            /* the turns of inner loops are part of these paths: when two of them did not take the loop through even one turn, there is a path for every number of turns */
            if (vroot->turns != 0U && tail->depth >= (vroot->turns > TRACE_FEW_TURNS ? 1U : 2U) && vroot->entry_iters < vroot->entries) {
                vroot->dead = 1; jp->trace_gen++;
                if (debug && debug[0] && debug[0] != '0') (void)fprintf(stderr, "trace-jit: demoted %s@%u to the region JIT (inner loops, %llu entries ran %llu iterations)\n", p->name ? p->name : "?", vroot->header, (unsigned long long)vroot->entries, (unsigned long long)vroot->entry_iters);
                return 1;
            }
            /* the loop keeps leaving the chain of its traces by a guard: record the path it takes now as one more variant */
            head->vdeopts = 0U; head->vtries++; tail->variant_pending = 1U;
            *side_parent_slot_out = tail->slot;
            if (debug && debug[0] && debug[0] != '0')
                (void)fprintf(stderr, "trace-jit: variant-record-request %s@%u parent-slot=%u depth=%u\n",
                              p->name ? p->name : "?", tail->header, (unsigned)tail->slot, (unsigned)tail->depth);
            return 2;
        }
    }
    if (snapshot_kind == SP_JIT_SNAPSHOT_MISS && miss_parent != NULL &&
        miss_parent->side_count < TRACE_SIDE_MAX && miss_parent->depth < TRACE_SIDE_DEPTH_MAX &&
        trace_side_total(trace_root_region(miss_parent)) < TRACE_SIDE_MAX &&
        side_parent_slot_out != NULL && requested_signature != 0U &&
        trace_side_attempt_add(miss_parent, requested_signature)) {
        *side_parent_slot_out = miss_parent->slot;
        if (debug && debug[0] && debug[0] != '0')
            (void)fprintf(stderr, "trace-jit: side-record-request %s@%u parent-slot=%u depth=%u sig=%016llx sides=%u\n",
                          p->name ? p->name : "?", miss_parent->header, (unsigned)miss_parent->slot,
                          (unsigned)miss_parent->depth, (unsigned long long)requested_signature,
                          (unsigned)miss_parent->side_count);
        return 2;
    }
    if (first->is_side && snapshot_kind == SP_JIT_SNAPSHOT_MISS) {
        return 1;
    }
    if (first->is_side && debug && debug[0] && debug[0] != '0')
        (void)fprintf(stderr, "trace-jit: side-hit %s@%u slot=%u\n",
                      p->name ? p->name : "?", first->header, (unsigned)first->slot);
    return 1;
}

/* Re-entry of a traced inner loop from region code (htrace). Returns -1 when the full path must run instead (nothing has been done),
 * 1 when the trace ran and left at the loop's own exit, or 0x10 | (the result jit_trace_after would give) otherwise. */
int jit_trace_bridge(VM *vm, SpValue *base, BridgeCell *c, uint8_t *side_parent_slot_out) {
    struct JitProto *jp = c->jp;
    if (c->gen != jp->trace_gen + 1U || vm->ileft == 0U) return -1;   /* a trace counts a turn, then looks at the budget: it must not start without any */
    TraceRegion *first = c->tr;
    if (first->entries >= 4090U || base + first->mod_slot0 + TRACE_SCRATCH > vm->stack_end) return -1;   /* near a demotion check: the full path does it */
    Frame *fr = &vm->frames[vm->nframes - 1];
    Proto *p = fr->fn->proto;
    SpValue *sp = base + p->nlocals + c->depth;
    vm->sp = sp;
    {   uint64_t used = __atomic_load_n(&jp->trace_clock, __ATOMIC_RELAXED) + UINT64_C(1);
        __atomic_store_n(&jp->trace_clock, used, __ATOMIC_RELAXED);
        __atomic_store_n(&first->runtime.last_used, used, __ATOMIC_RELAXED); }
    const uint64_t budget_before = vm->ileft;
    for (unsigned k = 0U; k < first->nmod; k++) base[first->mod_slot0 + k] = vm->slots[first->mod_idx[k]];
    vm->trace_hops = TRACE_HOPS_MAX;
    vm->trace_lleft = UINT64_MAX;
    const uint32_t result = first->entry(base, &vm->ileft);
    if (budget_before >= vm->ileft) { const uint64_t d = budget_before - vm->ileft; first->ticks += d; first->entry_iters += d; }
    if (budget_before != vm->ileft || (++first->idle & 3U) == 0U) first->entries++;
    if (first->nmod != 0U) {
        const uint16_t w = first->mod_w;   /* the root: the tree below it is folded in */
        for (unsigned k = 0U; k < first->nmod; k++) if (w & (1U << k)) vm->slots[first->mod_idx[k]] = base[first->mod_slot0 + k];
    }
    TraceRegion *const usual = trace_usual_exit(vm, jp, first, result, budget_before - vm->ileft);
    if (usual != NULL && usual->fast_pc == c->exit_pc) {
        fr->pc = p->code + usual->fast_pc;
        vm->sp = base + usual->fast_sp;
        if (vm->bytes >= vm->gc_next) vm_gc(vm);
        return 1;
    }
    return 0x10 | jit_trace_after(vm, p, p->code + c->hdr_pc, base, sp, side_parent_slot_out ? side_parent_slot_out : &vm->side_req_slot, jp, first, first, result, budget_before, fr, c->depth);
}

/* arm a bridge cell after the full path ran the root trace and it left at its own exit (the exit the bridge expects) */
void jit_trace_bridge_arm(VM *vm, Proto *p, uint32_t hdr_pc, uint32_t depth, uint32_t exit_pc, BridgeCell *c) {
    c->gen = 0U;
    const char *dbg = trace_debug_env();
    if (!p->jit || (dbg && dbg[0] && dbg[0] != '0') || vm->jit_dbg) return;
    struct JitProto *jp = p->jit;
    TraceRegion *root = trace_find(jp, hdr_pc);
    if (!root || !root->entry || root->dead || root->is_side || !trace_plain_chain(root) || root->snapshot_set.loop_map.stack_depth != depth ||
        root->link_gen != jp->trace_gen + 1U || root->entries >= 4000U) return;
    c->jp = jp; c->tr = root; c->hdr_pc = hdr_pc; c->depth = depth; c->exit_pc = exit_pc;
    c->gen = jp->trace_gen + 1U;
}

int jit_trace_site(VM *vm, Proto *p, const uint8_t *hdr, SpValue *base, SpValue *sp,
                   uint8_t *side_parent_slot_out) {
    struct JitProto *jp;
    TraceRegion *root, *first;
    uint32_t header, result;
    uint32_t stack_depth;
    const char *debug;
    Frame *fr;
    if (side_parent_slot_out != NULL) *side_parent_slot_out = 0U;
    if (!vm || !p || !vm->jit_on || !p->jit || !hdr || !base || !sp || vm->ileft == 0U ||
        vm->nframes <= 0 || sp < base + p->nlocals ||
        (size_t)(sp - (base + p->nlocals)) > UINT16_MAX) return 0;
    stack_depth = (uint32_t)(sp - (base + p->nlocals));
    fr = &vm->frames[vm->nframes - 1];
    if (!fr->fn || fr->fn->proto != p || fr->base != base) return 0;
    jp = p->jit;
    header = (uint32_t)(hdr - p->code);
    if (jp->tf_gen == jp->trace_gen + 1U && jp->tf_hdr == header) root = (TraceRegion *)jp->tf_root;
    else {
        root = trace_find(jp, header);
        jp->tf_hdr = header; jp->tf_root = root; jp->tf_gen = jp->trace_gen + 1U;
    }
    if (!root || !root->entry || root->dead) return 0;
    if (root->sbc.gen == jp->trace_gen + 1U && root->sbc.depth == stack_depth) {   /* re-entry of a trace that left at its own exit last time */
        const int br = jit_trace_bridge(vm, base, &root->sbc, side_parent_slot_out);
        if (br == 1) return 1;
        if (br >= 0) return br & 15;
    }
    debug = trace_debug_env();
    if (debug && debug[0] && debug[0] != '0') {
        (void)fprintf(stderr, "trace-jit: site %s@%u locals=", p->name ? p->name : "?", header);
        for (uint16_t i = 0U; i < root->snapshot_set.loop_map.entry_count; i++) {
            const SpJitSnapshotEntry *entry = &root->snapshot_set.loop_map.entries[i];
            (void)fprintf(stderr, "%s%u:%u/%u", i ? "," : "", (unsigned)entry->slot,
                          (unsigned)entry->type, (unsigned)base[entry->slot].type);
        }
        (void)fputc('\n', stderr);
    }

    /* Prefer an exact known signature. For a new signature, run the deepest
     * compatible trace's entry guards once; its MISS snapshot then becomes
     * the parent of a Side-of-Side. The total descendant budget remains four
     * per root, with a maximum nesting depth of three. */
    /* a root without side traces is simply entered: its own entry guards leave through MISS on a wrong shape */
    first = trace_plain_chain(root) && root->snapshot_set.loop_map.stack_depth == stack_depth ? root : trace_find_signature(root, base, stack_depth);
    if (first == NULL) {
        if (trace_side_total(root) >= TRACE_SIDE_MAX) return 0;
        first = trace_choose_miss_parent(root, stack_depth);
        if (first == NULL) return 0;
    }
    trace_mark_used(jp, first);

    /* A linked exit is a native tail jump.  The final side exit returns here
     * with the exact bytecode PC and the VM budget already materialized. */
    const uint64_t budget_before = vm->ileft;
    /* module variables travel through scratch slots above the operand stack: copied in here, written back right after the run */
    if (base + first->mod_slot0 + TRACE_SCRATCH > vm->stack_end) return 0;   /* the module variables, then the scratch slots of table writes */
    for (unsigned k = 0U; k < first->nmod; k++) base[first->mod_slot0 + k] = vm->slots[first->mod_idx[k]];
    vm->trace_hops = TRACE_HOPS_MAX;
    vm->trace_lleft = UINT64_MAX;
    result = first->entry(base, &vm->ileft);
    if (budget_before >= vm->ileft) first->ticks += budget_before - vm->ileft;
    if (!root->is_side) {   /* region-vs-trace policy: entering and leaving a trace costs a snapshot restore, which a loop that runs only a few iterations per entry does not earn back */
        static int min_iters = -1;
        if (min_iters < 0) { const char *e = getenv("SPRINT_TRACE_MIN_ITERS"); min_iters = e && e[0] ? atoi(e) : 7; }
        if (budget_before != vm->ileft || (++root->idle & 3U) == 0U) root->entries++;   /* (an entry that ran nothing costs little) */
        if (budget_before >= vm->ileft) root->entry_iters += budget_before - vm->ileft;
        if (root->entries >= 4096U) {
            /* the longer the iteration, the fewer of them pay for an entry */
            const uint64_t len = root->exit_pc > root->header ? root->exit_pc - root->header : 1U, body = len > 4U * (uint64_t)root->size ? len : 4U * (uint64_t)root->size,   /* (the functions it calls are in it, too) */
                           w = body > TRACE_LONG_BODY ? body : TRACE_LONG_BODY;
            const uint64_t few = min_iters > 0 ? (uint64_t)min_iters : 0U, need = root->sunk != 0U ? (few + 3U) / 4U : len > 2U * TRACE_LONG_BODY ? few * 3U / 4U : few;
            if (root->entry_iters * (1U + (uint64_t)root->turns) * w / TRACE_LONG_BODY < root->entries * need && !root->dead) {   /* (an iteration with unrolled inner loops counts for all their turns) */
                root->dead = 1; jp->trace_gen++;
                if (trace_debug_env())
                    (void)fprintf(stderr, "trace-jit: demoted %s@%u to the region JIT (%llu entries ran %llu iterations)\n",
                                  p->name ? p->name : "?", root->header, (unsigned long long)root->entries, (unsigned long long)root->entry_iters);
            }
            root->entries = 0U;
            root->entry_iters = 0U;
        }
    }
    if (first->nmod != 0U) {
        const uint16_t w = trace_root_region(first)->mod_w;
        for (unsigned k = 0U; k < first->nmod; k++) if (w & (1U << k)) vm->slots[first->mod_idx[k]] = base[first->mod_slot0 + k];
    }
    return jit_trace_after(vm, p, hdr, base, sp, side_parent_slot_out, jp, root, first, result, budget_before, fr, stack_depth);
}

void jit_trace_free_all(struct JitProto *jp) {
    TraceRegion *tr;
    if (!jp) return;
    tr = jp->traces;
    while (tr) {
        TraceRegion *next = tr->next;
        jit_code_unmap(tr->mem, tr->msize);
        sp_jit_snapshot_set_destroy(&tr->snapshot_set);
        TRACE_SIDE_FREE(tr);
        free(tr);
        tr = next;
    }
    jp->traces = NULL;
    memset(jp->trace_slots, 0, sizeof jp->trace_slots);
    jp->trace_count = 0U;
    jp->trace_bytes = 0U;
    free(jp->trace_index);
    jp->trace_index = NULL;
}
#elif SP_JIT
/* the region JIT without the TraceJIT (AArch64): the trace entry points do nothing */
#include "jit/internal.h"
int jit_trace_compile(VM *vm, Proto *p, uint32_t header, const TraceStep *steps, unsigned count,
                      uint32_t stack_depth, int is_side, uint8_t parent_slot, int tops) {
    (void)vm; (void)p; (void)header; (void)steps; (void)count; (void)stack_depth; (void)is_side; (void)parent_slot; (void)tops;
    return 0;
}
int jit_trace_site(VM *vm, Proto *p, const uint8_t *hdr, SpValue *base, SpValue *sp, uint8_t *side_parent_slot_out) {
    (void)vm; (void)p; (void)hdr; (void)base; (void)sp; (void)side_parent_slot_out;
    return 0;
}
int jit_trace_bridge(VM *vm, SpValue *base, BridgeCell *c, uint8_t *s) { (void)vm; (void)base; (void)c; (void)s; return -1; }
void jit_trace_bridge_arm(VM *vm, Proto *p, uint32_t h, uint32_t d, uint32_t e, BridgeCell *c) { (void)vm; (void)p; (void)h; (void)d; (void)e; c->gen = 0U; }
int jit_trace_has(const Proto *p, uint32_t header) { (void)p; (void)header; return 0; }
int jit_trace_runs_long(const Proto *p, uint32_t header) { (void)p; (void)header; return 0; }
int jit_trace_known(const Proto *p, uint32_t header) { (void)p; (void)header; return 1; }
int jit_trace_unrolled(const Proto *p, uint32_t header, uint32_t here) { (void)p; (void)header; (void)here; return 0; }
int jit_trace_revive(const Proto *p, uint32_t header) { (void)p; (void)header; return 0; }
uint64_t jit_trace_inner_ticks(const Proto *p, uint32_t header, uint32_t here) { (void)p; (void)header; (void)here; return 0; }
void jit_trace_free_all(struct JitProto *jp) { (void)jp; }
#else
typedef int sprint_jit_trace_disabled_translation_unit;
#endif
