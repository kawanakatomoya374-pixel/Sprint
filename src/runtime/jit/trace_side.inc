/* Side entries (x86-64): when a branch or a keyed check of trace X goes the other way and the variant V of its chain follows that way, V need not start
 * its iteration over: what both do up to that place is the same, X has done it already, and the stores of an iteration are held back to its end. A small
 * piece of code (one block per trace, trace_sides_build) moves the values X holds in registers to where V wants them and goes on inside V, right behind the
 * branch, or as far before it as the values that are left allow.
 *
 * Values are matched by what they are: an instruction with the same operation on the same operands (a hash over the whole expression, down to the slots of
 * the loop-carried values) computes the same value in both, because nothing is written between the start of the iteration and the branch. V may be entered
 * at an instruction q only if X has done, before it left, everything V does before q (its checks included: whatever V found out there holds then too).
 * And X must have made every branch and keyed check of V up to that place, even if V is entered before some of them and makes them again: they hold, so
 * the next place an iteration parts at lies further on, and side entries never go round in circles. */
struct TraceSide {
    uint32_t count, nvalues, body;                       /* instructions, values, the first instruction inside the loop */
    uint32_t from[TRACE_LINKS + TRACE_KEYED];            /* the instruction of link k / keyed check k, 0: none */
    uint32_t cont[TRACE_LINKS + TRACE_KEYED];            /* its stub's code (offset) for when there is no side entry */
    SpTIRInst *inst;
    uint64_t *hash;                                      /* per instruction */
    uint32_t *off, *last, *def;                          /* code offset per instruction; per value: its last use, its instruction */
    int32_t *slot;                                       /* per value: the slot of a loop-carried one, the scratch slot of a spilled one, -1 */
    uint16_t *tab;                                       /* hash table over the instructions (index + 1) */
    uint8_t *regs, *pinned;
    uint32_t ent[24];                                    /* the instructions other traces enter this one at ... */
    unsigned nent;                                       /* ... UINT_MAX: any */
    void *mem;
    size_t msize;
};
enum { TRACE_SIDE_TAB = 1024 };
static void trace_side_free(struct TraceSide *s) {
    if (s == NULL) return;
    if (s->mem != NULL) jit_code_unmap(s->mem, s->msize);
    free(s);
}
static uint64_t trace_side_mix(uint64_t h, uint64_t v) { h = (h ^ v) * UINT64_C(0x9E3779B97F4A7C15); return h ^ h >> 29; }
/* is the value of v (an instruction with a result) the same wherever it is computed again in the iteration? */
static int trace_side_pure(const SpTIRInst *in) { return in->op != SP_TIR_NEWINST; }
static struct TraceSide *trace_side_new(const SpTraceIR *ir, const int32_t *phi_local, const uint8_t *regs, const uint8_t *pinned, const uint32_t *last, const uint32_t *off, uint32_t body, uint32_t nslots) {
    const size_t n = ir->count, m = (size_t)ir->nvalues + 1U;
    struct TraceSide *s;
    uint8_t *p;
    uint64_t *vh;
    if (n >= UINT16_MAX || body == 0U) return NULL;
    for (size_t i = 0U; i < n; i++) {   /* objects a trace keeps in registers, fields as loop-carried values: not handled */
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_PHI && (in->aux == 1U || phi_local[in->dst] < 0 || (uint32_t)phi_local[in->dst] >= nslots)) return NULL;
        if (in->op == SP_TIR_VFIELD || (in->op == SP_TIR_NEWINST && in->aux == 1U)) return NULL;
    }
    s = (struct TraceSide *)calloc(1U, sizeof *s + n * (sizeof *s->inst + sizeof *s->hash + sizeof *s->off) + m * (sizeof *s->last + sizeof *s->def + sizeof *s->slot + 2U) + TRACE_SIDE_TAB * sizeof *s->tab);
    vh = (uint64_t *)calloc(m, sizeof *vh);
    if (s == NULL || vh == NULL) { free(s); free(vh); return NULL; }
    p = (uint8_t *)(s + 1);
    s->hash = (uint64_t *)(void *)p; p += n * sizeof *s->hash;
    s->inst = (SpTIRInst *)(void *)p; p += n * sizeof *s->inst;
    s->off = (uint32_t *)(void *)p; p += n * sizeof *s->off;
    s->last = (uint32_t *)(void *)p; p += m * sizeof *s->last;
    s->def = (uint32_t *)(void *)p; p += m * sizeof *s->def;
    s->slot = (int32_t *)(void *)p; p += m * sizeof *s->slot;
    s->tab = (uint16_t *)(void *)p; p += TRACE_SIDE_TAB * sizeof *s->tab;
    s->regs = p; p += m;
    s->pinned = p;
    s->count = (uint32_t)n; s->nvalues = ir->nvalues; s->body = body;
    memcpy(s->inst, ir->inst, n * sizeof *s->inst);
    memcpy(s->off, off, n * sizeof *s->off);
    memcpy(s->last, last, m * sizeof *s->last);
    memcpy(s->slot, phi_local, m * sizeof *s->slot);
    memcpy(s->regs, regs, m);
    memcpy(s->pinned, pinned, m);
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        uint64_t h = trace_side_mix(UINT64_C(0x51ED27), (uint64_t)in->op << 8 | (uint64_t)in->type);
        if (in->op == SP_TIR_PARAM) {
            for (size_t k = i; k < n; k++) if (ir->inst[k].op == SP_TIR_PHI && ir->inst[k].a == in->dst) h = trace_side_mix(h, (uint64_t)(uint32_t)phi_local[ir->inst[k].dst]);
        } else if (in->op == SP_TIR_PHI) h = trace_side_mix(h, (uint64_t)(uint32_t)phi_local[in->dst]);
        else if (in->op == SP_TIR_ICMP_EQ && in->a == in->b && ir->value_types[in->a] == SP_TIR_T_I64) h = trace_side_mix(h, 1U);   /* the `true` of a loop without a condition: the same whatever it is made of */
        else if (in->op == SP_TIR_LDLOC) h = in->a <= ir->nvalues ? vh[in->a] : 0U;
        else if (!trace_side_pure(in) || in->op == SP_TIR_STLOC) h = 0U;
        else {
            uint64_t aux = in->aux, imm = in->imm;
            SpTIRValue b = in->b;
            if (in->op == SP_TIR_GUARD_TRUE) { aux = 0U; imm &= (uint64_t)(SP_TIR_GUARD_INVERT | SP_TIR_GUARD_PRED); }
            else if (in->op == SP_TIR_ALOAD && !(aux & 8U)) aux &= ~3U;
            else if (in->op == SP_TIR_UCELL && (imm & 7U) == 0U) b = 0U;
            else if (in->op == SP_TIR_FFCALL && (in->aux & (SP_TIR_FF_CALL | SP_TIR_FF_RES)) == SP_TIR_FF_CALL) imm = trace_call_hash(imm);
            h = trace_side_mix(trace_side_mix(h, aux), imm);
            if (in->op == SP_TIR_ALOAD && (in->aux & TIR_AL_BASE)) h = trace_side_mix(h, (uint64_t)(uint32_t)in->d);
            h = trace_side_mix(h, in->a <= ir->nvalues ? vh[in->a] : in->a);
            h = trace_side_mix(h, b <= ir->nvalues ? vh[b] : b);
            if ((in->a != 0U && in->a <= ir->nvalues && vh[in->a] == 0U) || (b != 0U && b <= ir->nvalues && vh[b] == 0U)) h = 0U;
        }
        s->hash[i] = h;
        if (in->dst != 0U && in->dst <= ir->nvalues) { vh[in->dst] = h; s->def[in->dst] = (uint32_t)i; }
        if (h != 0U) {
            uint32_t at = (uint32_t)(h >> 40) % TRACE_SIDE_TAB, seen = 0U;
            for (unsigned k = 0U; s->tab[at] != 0U && k < TRACE_SIDE_TAB; k++, at = (at + 1U) % TRACE_SIDE_TAB) if (s->hash[s->tab[at] - 1U] == h) { seen = 1U; break; }
            if (!seen && s->tab[at] == 0U) s->tab[at] = (uint16_t)(i + 1U);
        }
    }
    free(vh);
    return s;
}
/* the first instruction with this hash, or UINT32_MAX */
static uint32_t trace_side_find(const struct TraceSide *s, uint64_t h) {
    uint32_t at = (uint32_t)(h >> 40) % TRACE_SIDE_TAB;
    for (unsigned k = 0U; h != 0U && s->tab[at] != 0U && k < TRACE_SIDE_TAB; k++, at = (at + 1U) % TRACE_SIDE_TAB) if (s->hash[s->tab[at] - 1U] == h) return s->tab[at] - 1U;
    return UINT32_MAX;
}
/* the highest entry the address a table read (UCELL) gives is used for: its check of the table's length covers those */
static uint32_t trace_side_most(const struct TraceSide *s, uint32_t i) {
    uint32_t most = s->inst[i].d > (int32_t)s->inst[i].aux ? (uint32_t)s->inst[i].d : s->inst[i].aux;
    for (uint32_t k = i + 1U; k < s->count; k++) if (s->inst[k].op == SP_TIR_UCELL && s->inst[k].b == s->inst[i].dst && s->inst[k].imm > 7U && s->inst[k].aux > most) most = s->inst[k].aux;
    return most;
}
/* may an instruction overwrite registers that hold no live value? */
static int trace_side_clobbers(const SpTIRInst *in) {
    switch ((int)in->op) {
    case SP_TIR_PARAM: case SP_TIR_PHI: case SP_TIR_CONST_I64: case SP_TIR_CONST_F64: case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF:
    case SP_TIR_IADD: case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_INEG: case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL: case SP_TIR_FDIV: case SP_TIR_FNEG:
    case SP_TIR_ICMP_EQ: case SP_TIR_ICMP_NE: case SP_TIR_ICMP_LT: case SP_TIR_ICMP_LE: case SP_TIR_ICMP_GT: case SP_TIR_ICMP_GE:
    case SP_TIR_FCMP_EQ: case SP_TIR_FCMP_NE: case SP_TIR_FCMP_LT: case SP_TIR_FCMP_LE: case SP_TIR_FCMP_GT: case SP_TIR_FCMP_GE:
    case SP_TIR_GUARD_TRUE: case SP_TIR_FLOAD: case SP_TIR_FSTORE: case SP_TIR_ASTORE: case SP_TIR_UCELL: case SP_TIR_CGUARD: case SP_TIR_I2F: case SP_TIR_LDLOC: return 0;
    default: return 1;
    }
}
typedef struct { uint64_t h; uint8_t reg; int32_t slot; uint32_t inst; } SideLoc;   /* a value X still has: in a register (slot -1), or in a slot */
/* Does X still have, at its instruction g, what it made at instruction d for the last time needed at `last`? Not when other traces enter it in between:
 * they bring only what is needed from there on. */
static int trace_side_kept(const struct TraceSide *x, uint32_t d, uint32_t last, uint32_t g) {
    if (d < x->body) return 0;   /* made once, before the loop: its register has been used for other things since */
    if (x->nent == UINT_MAX) return last >= g;
    for (unsigned k = 0U; k < x->nent; k++) if (x->ent[k] <= g && d < x->ent[k] && last < x->ent[k]) return 0;
    return 1;
}
/* what X has when it leaves at instruction g */
static unsigned trace_side_have(const struct TraceSide *x, uint32_t g, SideLoc *out, unsigned cap) {
    SpTIRValue owner[32] = {0};
    unsigned n = 0U;
    for (uint32_t i = 0U; i < g; i++) {
        const SpTIRInst *in = &x->inst[i];
        if (i >= x->body && trace_side_clobbers(in)) for (unsigned r = 0U; r < 32U; r++) if (owner[r] != 0U && !x->pinned[owner[r]] && x->last[owner[r]] <= i) owner[r] = 0U;
        if (in->dst != 0U && in->dst <= x->nvalues && x->regs[in->dst] < 32U)   /* (a comparison may be nothing but the flags its guard looks at) */
            owner[x->regs[in->dst]] = in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_FCMP_GE ? 0U : in->dst;
        if (in->op == SP_TIR_STLOC && in->a == in->b && in->a <= x->nvalues && x->slot[in->a] >= 0 && n < cap && (i < x->body || trace_side_kept(x, i, i, g)))   /* (what is put there in front of the loop stays) */
            out[n++] = (SideLoc){x->hash[x->def[in->a]], UINT8_MAX, x->slot[in->a], x->def[in->a]};
        if (in->op == SP_TIR_PHI && x->regs[in->dst] >= 32U && x->slot[in->dst] >= 0 && n < cap) out[n++] = (SideLoc){x->hash[i], UINT8_MAX, x->slot[in->dst], i};
    }
    for (unsigned r = 0U; r < 32U && n < cap; r++) if (owner[r] != 0U && (x->pinned[owner[r]] || trace_side_kept(x, x->def[owner[r]], x->last[owner[r]], g))) out[n++] = (SideLoc){x->hash[x->def[owner[r]]], (uint8_t)r, -1, x->def[owner[r]]};
    for (unsigned k = 0U; k < n; k++) for (unsigned q = k; q > 0U && out[q].slot < 0 && out[q - 1U].slot >= 0; q--) { const SideLoc t = out[q]; out[q] = out[q - 1U]; out[q - 1U] = t; }   /* registers first */
    return n;
}
static const SideLoc *trace_side_loc(const SideLoc *l, unsigned n, uint64_t h) {
    for (unsigned k = 0U; h != 0U && k < n; k++) if (l[k].h == h) return &l[k];
    return NULL;
}
static int trace_side_far(TraceAsm *a, uint64_t to) {   /* mov r10, to ; jmp r10 */
    static const uint8_t j[3] = {0x41U, 0xffU, 0xe2U};
    return ta_reg_imm(a, 10U, to) && ta_raw(a, j, sizeof j);
}
/* From X, leaving at its instruction g, into V behind its instruction vg (the same place, the other way). The code goes to `fail` (with nothing changed) when a
 * slot only V keeps is not of the type it expects. 0: V cannot be entered there. */
static int trace_side_enter(TraceAsm *a, const TraceRegion *xr, uint32_t g, const TraceRegion *vr, uint32_t vg, const SideLoc *have, unsigned nhave, uint64_t fail, int say, int *news) {
    const struct TraceSide *const x = xr->side;
    struct TraceSide *const v = vr->side;
    uint32_t q = vg + 1U;
    uint8_t src[32], dst_of[32];
    unsigned nmem = 0U, nk = 0U, left = 0U;
    struct { uint8_t dst; int32_t slot; } mem[32];
    SpTIRValue konst[32];
    size_t bad[16];
    unsigned nbad = 0U, ncopy = 0U;
    struct { const SideLoc *from; int32_t to; } copy[32];
    const size_t start = a->len;
    /* everything V does before q has been done by X */
    for (uint32_t i = 0U; i <= vg; i++) {
        const SpTIRInst *in = &v->inst[i];
        uint32_t k;
        if (i == vg || in->op == SP_TIR_PARAM || in->op == SP_TIR_PHI || (in->op >= SP_TIR_CONST_I64 && in->op <= SP_TIR_CONST_REF) || in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE ||
            in->op == SP_TIR_STLOC) continue;
        k = trace_side_find(x, v->hash[i]);
        if (k < g && (in->op != SP_TIR_UCELL || (in->imm & 7U) != 0U || in->imm == 0U || in->b != 0U || (x->inst[k].b == 0U && trace_side_most(x, k) >= trace_side_most(v, i)))) continue;
        if (i < vg && (in->op == SP_TIR_GUARD_TRUE || in->op == SP_TIR_CGUARD)) return 0;
        if (i < q) q = i;
    }
again:
    while (q > v->body && (v->inst[q].op == SP_TIR_GUARD_TRUE || v->off[q] == UINT32_MAX)) q--;
    if (q <= v->body + 1U || q >= v->count) return 0;
    memset(src, UINT8_MAX, sizeof src);
    nmem = nk = ncopy = 0U;
    for (SpTIRValue w = 1U; w <= v->nvalues; w++) {   /* the values V needs from q on */
        const uint32_t d = v->def[w];
        const SpTIRInst *in = &v->inst[d];
        const SideLoc *l;
        if (in->dst != w || d >= q || in->op == SP_TIR_PARAM) continue;
        if (!v->pinned[w] && v->last[w] < q) continue;
        if (in->op == SP_TIR_NEWINST || (in->op == SP_TIR_FFCALL && (in->aux & (SP_TIR_FF_CALL | SP_TIR_FF_RES)) == SP_TIR_FF_CALL && trace_call_part(in->imm))) { q = d; goto again; }   /* (arguments and several results are handed over in memory that belongs to the trace) */
        if (in->op >= SP_TIR_CONST_I64 && in->op <= SP_TIR_CONST_REF) {
            if (v->regs[w] >= 32U) continue;   /* folded into its uses */
            if (nk >= 32U) return 0;
            konst[nk++] = w;
            continue;
        }
        if (v->regs[w] >= 32U) {
            if (in->op == SP_TIR_PHI) continue;   /* in its slot (below) */
            if (d <= v->body) return 0;
            q = d;   /* part of the code of the instruction that uses it */
            goto again;
        }
        l = trace_side_loc(have, nhave, v->hash[d]);
        if (l == NULL && in->op == SP_TIR_PHI) {   /* X does not know the slot: what is there is right, if it has the type V expects (checked) */
            if (nmem >= 32U) return 0;
            mem[nmem].dst = v->regs[w]; mem[nmem++].slot = v->slot[w];
            continue;
        }
        if (l == NULL) {
            if (d <= v->body) return 0;
            q = d;
            goto again;
        }
        if (l->slot < 0) src[v->regs[w]] = l->reg;
        else { if (nmem >= 32U) return 0; mem[nmem].dst = v->regs[w]; mem[nmem++].slot = l->slot; }
    }
    /* values V has put in scratch slots before q and reads back later */
    for (uint32_t i = 0U; i < q; i++) {
        const SpTIRInst *in = &v->inst[i];
        if (in->op != SP_TIR_STLOC) continue;
        if (i < v->body) {   /* put there once, for every turn: X must have it, too */
            const SideLoc *l;
            uint32_t k = v->body;
            while (k < v->count && !(v->inst[k].op == SP_TIR_LDLOC && v->inst[k].a == in->a)) k++;
            if (k == v->count) continue;
            l = trace_side_loc(have, nhave, v->hash[v->def[in->a]]);
            if (l == NULL || ncopy >= 32U || v->slot[in->a] < 0) return 0;
            if (l->slot != v->slot[in->a]) { copy[ncopy].from = l; copy[ncopy++].to = v->slot[in->a]; }
            continue;
        }
        for (uint32_t k = q; k < v->count; k++) if (v->inst[k].op == SP_TIR_LDLOC && v->inst[k].a == in->a) { q = i; goto again; }
    }
    for (unsigned c = 0U; c < ncopy; c++) {   /* no slot may be written that is still to be read */
        for (unsigned k = 0U; k < nmem; k++) if (mem[k].slot == copy[c].to) return 0;
        for (unsigned k = 0U; k < ncopy; k++) if (copy[k].from->slot == copy[c].to) return 0;
    }
    /* checks first: nothing has been changed yet */
    for (uint32_t i = 0U; i < v->body; i++) {
        const SpTIRInst *in = &v->inst[i];
        const SpJitSnapshotMap *const m = &vr->snapshot_set.loop_map, *const xm = &xr->snapshot_set.loop_map;
        uint8_t t = 0U, xt = 0U;
        if (in->op != SP_TIR_PHI) continue;
        for (uint16_t k = 0U; k < m->entry_count; k++) if ((int32_t)m->entries[k].slot == v->slot[in->dst]) t = m->entries[k].runtime_type;
        for (uint16_t k = 0U; k < xm->entry_count; k++) if ((int32_t)xm->entries[k].slot == v->slot[in->dst]) xt = xm->entries[k].runtime_type;
        if (trace_side_find(x, v->hash[i]) != UINT32_MAX) { if (t != xt) return 0; continue; }
        /* (X leaves the slot alone, or it would be one of its values; the slot of a module variable is in no map) */
        if (t == 0U && in->type == SP_TIR_T_I64) t = (uint8_t)T_INT;
        if (t == 0U && in->type == SP_TIR_T_F64) t = (uint8_t)T_FLOAT;
        if (t == 0U || (xt != 0U && xt != t) || nbad >= 16U || v->slot[in->dst] < 0) return 0;
        if (!ta_op_mem32(a, 0x81U, 7U, 12U, (uint32_t)v->slot[in->dst] * 16U) || a->len + 4U > sizeof a->bytes) return 0;   /* cmp qword [r12 + slot], type */
        { const uint32_t ty = t; memcpy(&a->bytes[a->len], &ty, 4U); a->len += 4U; }
        if (!ta_jcc_open(a, 0x85U, &bad[nbad++])) return 0;
    }
    /* what X has changed and V does not keep in a register goes to its slot */
    for (uint32_t i = 0U; i < x->body; i++) {
        const SpTIRInst *in = &x->inst[i];
        uint32_t k;
        if (in->op != SP_TIR_PHI || x->regs[in->dst] >= 32U) continue;
        k = trace_side_find(v, x->hash[i]);
        if (k != UINT32_MAX && v->regs[v->inst[k].dst] < 32U) continue;
        if (!ta_local_store_reg(a, (uint32_t)x->slot[in->dst], x->regs[in->dst])) return 0;
    }
    for (unsigned c = 0U; c < ncopy; c++) {
        const SideLoc *const l = copy[c].from;
        if (l->slot >= 0 && !ta_local_load_reg(a, (uint32_t)l->slot, 10U)) return 0;
        if (!ta_local_store_reg(a, (uint32_t)copy[c].to, l->slot >= 0 ? 10U : l->reg)) return 0;
    }
    /* the registers all at once */
    memset(dst_of, 0, sizeof dst_of);
    for (unsigned r = 0U; r < 32U; r++) if (src[r] == r) src[r] = UINT8_MAX; else if (src[r] != UINT8_MAX) { dst_of[src[r]]++; left++; }
    while (left != 0U) {
        unsigned moved = 0U;
        for (unsigned r = 0U; r < 32U; r++) {
            if (src[r] == UINT8_MAX || dst_of[r] != 0U) continue;
            if (!ta_reg_mov(a, (uint8_t)r, src[r])) return 0;
            if (src[r] < 32U && src[r] != 10U && src[r] != TA_XBASE) dst_of[src[r]]--;
            src[r] = UINT8_MAX;
            left--; moved = 1U;
        }
        if (moved) continue;
        for (unsigned r = 0U; r < 32U; r++) {   /* only cycles are left: one register steps aside */
            if (src[r] == UINT8_MAX) continue;
            const uint8_t tmp = ta_isx((uint8_t)r) ? TA_XBASE : 10U;
            if (!ta_reg_mov(a, tmp, (uint8_t)r)) return 0;
            for (unsigned k = 0U; k < 32U; k++) if (src[k] == r) { src[k] = tmp; dst_of[r]--; }
            for (;;) {   /* until this cycle is done: the temporary is used by it alone */
                unsigned any = 0U;
                for (unsigned k = 0U; k < 32U; k++) {
                    if (src[k] == UINT8_MAX || dst_of[k] != 0U) continue;
                    if (!ta_reg_mov(a, (uint8_t)k, src[k])) return 0;
                    if (src[k] != 10U && src[k] != TA_XBASE) dst_of[src[k]]--;
                    src[k] = UINT8_MAX;
                    left--; any = 1U;
                }
                if (!any) break;
            }
            break;
        }
    }
    for (unsigned k = 0U; k < nmem; k++) if (mem[k].slot < 0 || !ta_local_load_reg(a, (uint32_t)mem[k].slot, mem[k].dst)) return 0;
    for (unsigned k = 0U; k < nk; k++) {
        const uint8_t r = v->regs[konst[k]];
        const uint64_t c = v->inst[v->def[konst[k]]].imm;
        if (!ta_isx(r) ? !ta_reg_imm(a, r, c) : !ta_reg_imm(a, 10U, c) || !ta_movq_xg(a, (uint8_t)(r - TA_XBASE), 10U)) return 0;
    }
    if (!trace_side_far(a, (uint64_t)(uintptr_t)vr->mem + v->off[q])) return 0;
    if (nbad != 0U) {
        for (unsigned k = 0U; k < nbad; k++) ta_jcc_close(a, bad[k]);
        if (!trace_side_far(a, fail)) return 0;
    }
    if (v->nent != UINT_MAX) {
        unsigned k = 0U;
        while (k < v->nent && v->ent[k] != q) k++;
        if (k == v->nent) {
            *news = 1;
            if (k < sizeof v->ent / sizeof v->ent[0]) v->ent[v->nent++] = q; else v->nent = UINT_MAX;
        }
    }
    if (say && trace_debug_env()) (void)fprintf(stderr, "trace-jit: side entry %u@%u -> %u@%u of %u (branch %u), %zu bytes\n", xr->slot, g, vr->slot, q, v->count, vg, a->len - start);
    return 1;
}
/* the side entries of a chain's traces (all of them again whenever the chain changes) */
static void trace_sides_build(TraceRegion **t, unsigned n) {
    TraceAsm *a;
    for (unsigned i = 0U; i < n; i++) {   /* nothing goes into code that may be gone */
        struct TraceSide *const s = t[i]->side;
        if (s == NULL) continue;
        for (unsigned k = 0U; k < TRACE_LINKS + TRACE_KEYED; k++) if (s->cont[k] != 0U) __atomic_store_n(&t[i]->runtime.side[k], (uint64_t)(uintptr_t)t[i]->mem + s->cont[k], __ATOMIC_RELEASE);
        if (s->mem != NULL) jit_code_unmap(s->mem, s->msize);
        s->mem = NULL;
    }
    if (n < 2U || (a = (TraceAsm *)calloc(1U, sizeof *a)) == NULL) return;
    /* What a trace has when it leaves depends on where it can have been entered: until no new places come up nothing is published. */
    for (unsigned i = 0U; i < n; i++) if (t[i]->side != NULL) t[i]->side->nent = 0U;
    int last = 0, news = 0;
    for (unsigned round = 0U; round < 8U; round++, news = 0) {
    for (unsigned i = 0U; i < n; i++) {
        struct TraceSide *const s = t[i]->side;
        size_t at[TRACE_LINKS + TRACE_KEYED];
        SideLoc have[80];
        if (s == NULL) continue;
        a->len = 0U; a->failed = 0;
        for (unsigned k = 0U; k < TRACE_LINKS + TRACE_KEYED; k++) {
            const uint64_t fail = (uint64_t)(uintptr_t)t[i]->mem + s->cont[k];
            const size_t start = a->len;
            unsigned nh, some = 0U;
            at[k] = SIZE_MAX;
            if (s->cont[k] == 0U) continue;
            {   /* nothing the other way yet */
                int to = k < TRACE_LINKS && t[i]->runtime.links[k] != NULL;
                for (unsigned d = 0U; k >= TRACE_LINKS && d < TRACE_KEYS; d++) to |= t[i]->runtime.keyed[k - TRACE_LINKS].to[d].key != 0U;
                if (!to) continue;
            }
            nh = trace_side_have(s, s->from[k], have, 80U);
            for (unsigned x = 0U; x < n; x++) {
                const TraceRegion *const v = t[x];
                if (x == i || v->side == NULL || v->obsolete) continue;
                if (k < TRACE_LINKS) {
                    if (t[i]->runtime.links[k] != v->entry) continue;
                    for (unsigned c = 0U; c < v->nbr; c++) {
                        if (v->br[c].at != t[i]->br[k].at || v->br[c].before != t[i]->br[k].before || v->side->from[c] <= v->side->body) continue;
                        const size_t was = a->len;
                        if (trace_side_enter(a, t[i], s->from[k], v, v->side->from[c], have, nh, fail, last, &news)) some = 1U; else a->len = was;
                        break;
                    }
                    break;
                }
                for (unsigned d = 0U; d < TRACE_KEYS; d++) {   /* mov r10, key ; cmp [r13 + trace_key], r10 ; jne */
                    const TraceGuard *const g = &t[i]->kg[k - TRACE_LINKS];
                    const uint64_t key = t[i]->runtime.keyed[k - TRACE_LINKS].to[d].key;
                    if (t[i]->runtime.keyed[k - TRACE_LINKS].to[d].entry != v->entry || key == 0U) continue;
                    for (unsigned c = 0U; c < v->nkg; c++) {
                        const TraceGuard *const h = &v->kg[c];
                        const size_t was = a->len;
                        size_t next = 0U;
                        if (h->at != g->at || h->before != g->before || h->nth != g->nth || h->aux != g->aux || h->key != key || v->side->from[TRACE_LINKS + c] <= v->side->body) continue;
                        if (ta_reg_imm(a, 10U, key) && ta_op_mem32(a, 0x39U, 10U, 13U, (uint32_t)((ptrdiff_t)offsetof(VM, trace_key) - (ptrdiff_t)offsetof(VM, ileft))) && ta_jcc_open(a, 0x85U, &next) &&
                            trace_side_enter(a, t[i], s->from[k], v, v->side->from[TRACE_LINKS + c], have, nh, fail, last, &news)) { ta_jcc_close(a, next); some = 1U; }
                        else a->len = was;
                        break;
                    }
                }
            }
            if (some && trace_side_far(a, fail)) at[k] = start; else a->len = start;
        }
        if (!last || a->len == 0U || a->failed || (s->mem = jit_code_publish(a->bytes, a->len, &s->msize)) == NULL) continue;
        for (unsigned k = 0U; k < TRACE_LINKS + TRACE_KEYED; k++) if (at[k] != SIZE_MAX) __atomic_store_n(&t[i]->runtime.side[k], (uint64_t)(uintptr_t)s->mem + at[k], __ATOMIC_RELEASE);
    }
    if (last) break;
    if (!news || round == 6U) last = 1;
    if (news && round >= 5U) for (unsigned i = 0U; i < n; i++) if (t[i]->side != NULL) t[i]->side->nent = UINT_MAX;   /* (it does not settle: only what is needed anyway) */
    }
    free(a);
}
