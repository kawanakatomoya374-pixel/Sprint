/* Typed SSA trace IR used by the tracing JIT and its standalone verifier tests. */
#include "trace_ir.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

/* settings are read once: looking through the environment for every trace took longer than some of the passes */
const char *sp_tir_spill_debug(void) {
    static const char *e;
    static int read;
    if (!read) { e = getenv("SPRINT_TRACE_JIT_SPILLDBG"); read = 1; }
    return e;
}
static const char *fwd_env(void) {
    static const char *e;
    static int read;
    if (!read) { e = getenv("SPRINT_TRACE_FWD"); read = 1; }
    return e;
}

#define SP_TIR_MAX_INST UINT32_C(65536)
#define SP_TIR_NO_VALUE UINT32_C(0)
#define SP_TIR_NO_EXIT UINT32_MAX

static int tir_valid_type(SpTIRType type) {
    return type == SP_TIR_T_I64 || type == SP_TIR_T_F64 ||
           type == SP_TIR_T_BOOL || type == SP_TIR_T_REF;
}

static const char *tir_type_name(SpTIRType type) {
    switch (type) {
    case SP_TIR_T_I64: return "i64";
    case SP_TIR_T_F64: return "f64";
    case SP_TIR_T_BOOL: return "bool";
    case SP_TIR_T_REF: return "ref";
    default: break;
    }
    return "<invalid-type>";
}

static const char *tir_op_name(SpTIROp op) {
    switch (op) {
    case SP_TIR_PARAM: return "param";
    case SP_TIR_CONST_I64: return "const.i64";
    case SP_TIR_CONST_F64: return "const.f64";
    case SP_TIR_CONST_BOOL: return "const.bool";
    case SP_TIR_CONST_REF: return "const.ref";
    case SP_TIR_PHI: return "phi";
    case SP_TIR_IADD: return "iadd";
    case SP_TIR_ISUB: return "isub";
    case SP_TIR_IMUL: return "imul";
    case SP_TIR_IDIV: return "idiv";
    case SP_TIR_IMOD: return "imod";
    case SP_TIR_I2F: return "i2f";
    case SP_TIR_B2I: return "b2i";
    case SP_TIR_FCALL1: return "fcall1";
    case SP_TIR_FSQRT: return "fsqrt";
    case SP_TIR_FABS: return "fabs";
    case SP_TIR_ALEN: return "alen";
    case SP_TIR_FFLOOR: return "ffloor";
    case SP_TIR_IAND: return "iand";
    case SP_TIR_IOR: return "ior";
    case SP_TIR_IXOR: return "ixor";
    case SP_TIR_ISHL: return "ishl";
    case SP_TIR_ISHR: return "ishr";
    case SP_TIR_INEG: return "ineg";
    case SP_TIR_FADD: return "fadd";
    case SP_TIR_FSUB: return "fsub";
    case SP_TIR_FMUL: return "fmul";
    case SP_TIR_FDIV: return "fdiv";
    case SP_TIR_FNEG: return "fneg";
    case SP_TIR_ICMP_EQ: return "icmp.eq";
    case SP_TIR_ICMP_NE: return "icmp.ne";
    case SP_TIR_ICMP_LT: return "icmp.lt";
    case SP_TIR_ICMP_LE: return "icmp.le";
    case SP_TIR_ICMP_GT: return "icmp.gt";
    case SP_TIR_ICMP_GE: return "icmp.ge";
    case SP_TIR_FCMP_EQ: return "fcmp.eq";
    case SP_TIR_FCMP_NE: return "fcmp.ne";
    case SP_TIR_FCMP_LT: return "fcmp.lt";
    case SP_TIR_FCMP_LE: return "fcmp.le";
    case SP_TIR_FCMP_GT: return "fcmp.gt";
    case SP_TIR_FCMP_GE: return "fcmp.ge";
    case SP_TIR_GUARD_TRUE: return "guard.true";
    case SP_TIR_LDLOC: return "ldloc";
    case SP_TIR_STLOC: return "stloc";
    case SP_TIR_LOOP: return "loop";
    case SP_TIR_FLOAD: return "fload";
    case SP_TIR_FSTORE: return "fstore";
    case SP_TIR_CGUARD: return "cguard";
    case SP_TIR_UCELL: return "ucell";
    case SP_TIR_SLOAD: return "sload";
    case SP_TIR_LEAFCALL: return "leafcall";
    case SP_TIR_FFCALL: return "ffcall";
    case SP_TIR_VFIELD: return "vfield";
    case SP_TIR_NEWINST: return "newinst";
    case SP_TIR_ALOAD: return "aload";
    case SP_TIR_ASTORE: return "astore";
    case SP_TIR_RETURN: return "return";
    default: break;
    }
    return "<invalid-op>";
}

static void tir_error(char *message, size_t message_size, const char *text) {
    size_t i = 0U;
    if (message == NULL || message_size == 0U) return;
    while (i + 1U < message_size && text[i] != '\0') {
        message[i] = text[i];
        i++;
    }
    message[i] = '\0';
}

void sp_tir_init(SpTraceIR *ir) {
    if (ir != NULL) {
        memset(ir, 0, sizeof *ir);
    }
}

void sp_tir_destroy(SpTraceIR *ir) {
    if (ir != NULL) {
        free(ir->inst);
        free(ir->value_types);
        memset(ir, 0, sizeof *ir);
    }
}

static int tir_reserve(SpTraceIR *ir, size_t extra) {
    size_t need;
    size_t next;
    SpTIRInst *grown;

    if (ir == NULL || extra > (size_t)SP_TIR_MAX_INST ||
        ir->count > (size_t)SP_TIR_MAX_INST - extra) {
        return 0;
    }
    need = ir->count + extra;
    if (need <= ir->capacity) {
        return 1;
    }
    next = ir->capacity == 0U ? 16U : ir->capacity;
    while (next < need) {
        if (next > (size_t)SP_TIR_MAX_INST / 2U) {
            next = (size_t)SP_TIR_MAX_INST;
            break;
        }
        next *= 2U;
    }
    if (next < need || next > SIZE_MAX / sizeof *grown) {
        return 0;
    }
    grown = (SpTIRInst *)realloc(ir->inst, next * sizeof *grown);
    if (grown == NULL) {
        return 0;
    }
    ir->inst = grown;
    ir->capacity = next;
    return 1;
}

static int tir_append(SpTraceIR *ir, SpTIROp op, SpTIRType type,
                      SpTIRValue a, SpTIRValue b, uint32_t aux,
                      uint64_t imm, int has_result, SpTIRValue *out) {
    SpTIRInst inst;
    if (ir == NULL || ir->terminated || !tir_reserve(ir, 1U)) {
        return 0;
    }
    if (has_result) {
        size_t need;
        size_t next;
        SpTIRType *grown;
        if (ir->nvalues >= UINT32_MAX - 1U || out == NULL) return 0;
        need = (size_t)ir->nvalues + 2U;
        if (need > ir->type_capacity) {
            next = ir->type_capacity == 0U ? 16U : ir->type_capacity;
            while (next < need) {
                if (next > ((size_t)SP_TIR_MAX_INST + 1U) / 2U) {
                    next = (size_t)SP_TIR_MAX_INST + 1U;
                    break;
                }
                next *= 2U;
            }
            if (next < need || next > SIZE_MAX / sizeof *grown) return 0;
            grown = (SpTIRType *)realloc(ir->value_types, next * sizeof *grown);
            if (grown == NULL) return 0;
            ir->value_types = grown;
            ir->type_capacity = next;
        }
    }
    inst.op = op;
    inst.type = type;
    inst.dst = has_result ? ir->nvalues + 1U : SP_TIR_NO_VALUE;
    inst.a = a;
    inst.b = b;
    inst.aux = aux;
    inst.at = ir->at;
    inst.d = 0;
    inst.imm = imm;
    ir->inst[ir->count++] = inst;
    if (has_result) {
        ir->nvalues++;
        ir->value_types[inst.dst] = type;
    }
    if (op != SP_TIR_PARAM && op != SP_TIR_CONST_I64 &&
        op != SP_TIR_CONST_F64 && op != SP_TIR_CONST_BOOL && op != SP_TIR_CONST_REF &&
        op != SP_TIR_PHI) {
        ir->body_started = 1;
    }
    if (op == SP_TIR_LOOP || op == SP_TIR_RETURN) {
        ir->terminated = 1;
    }
    if (out != NULL) *out = inst.dst;
    return 1;
}

int sp_tir_emit_param(SpTraceIR *ir, SpTIRType type, uint32_t index, SpTIRValue *out) {
    return sp_tir_emit_param_ex(ir, type, index, 0U, out);
}

int sp_tir_emit_param_ex(SpTraceIR *ir, SpTIRType type, uint32_t index,
                         uint8_t runtime_type, SpTIRValue *out) {
    if (!tir_valid_type(type) ||
        (type == SP_TIR_T_REF && runtime_type > SP_TIR_RUNTIME_TYPE_MAX) ||
        (type != SP_TIR_T_REF && runtime_type != 0U)) return 0;
    return tir_append(ir, SP_TIR_PARAM, type, SP_TIR_NO_VALUE, SP_TIR_NO_VALUE,
                      runtime_type, (uint64_t)index, 1, out);
}

int sp_tir_emit_const_i64(SpTraceIR *ir, int64_t value, SpTIRValue *out) {
    return tir_append(ir, SP_TIR_CONST_I64, SP_TIR_T_I64,
                      SP_TIR_NO_VALUE, SP_TIR_NO_VALUE, 0U,
                      (uint64_t)value, 1, out);
}

int sp_tir_emit_const_f64(SpTraceIR *ir, double value, SpTIRValue *out) {
    uint64_t bits = 0U;
    _Static_assert(sizeof bits == sizeof value, "F64 payload width");
    memcpy(&bits, &value, sizeof bits);
    return tir_append(ir, SP_TIR_CONST_F64, SP_TIR_T_F64,
                      SP_TIR_NO_VALUE, SP_TIR_NO_VALUE, 0U,
                      bits, 1, out);
}

/* nil, or an object that outlives the trace: tag is its runtime type, payload its address */
int sp_tir_emit_const_ref(SpTraceIR *ir, uint8_t tag, uint64_t payload, SpTIRValue *out) {
    return tir_append(ir, SP_TIR_CONST_REF, SP_TIR_T_REF, SP_TIR_NO_VALUE, SP_TIR_NO_VALUE, tag, payload, 1, out);
}

int sp_tir_emit_const_bool(SpTraceIR *ir, int value, SpTIRValue *out) {
    if (value != 0 && value != 1) return 0;
    return tir_append(ir, SP_TIR_CONST_BOOL, SP_TIR_T_BOOL,
                      SP_TIR_NO_VALUE, SP_TIR_NO_VALUE, 0U,
                      (uint64_t)value, 1, out);
}

static int tir_value_type(const SpTraceIR *ir, SpTIRValue value, SpTIRType *type) {
    if (ir == NULL || value == SP_TIR_NO_VALUE || value > ir->nvalues ||
        (size_t)value >= ir->type_capacity || type == NULL || ir->value_types == NULL) {
        return 0;
    }
    *type = ir->value_types[value];
    return tir_valid_type(*type);
}

int sp_tir_emit_phi(SpTraceIR *ir, SpTIRType type, SpTIRValue entry, SpTIRValue *out) {
    SpTIRType entry_type;
    if (ir == NULL || ir->body_started || !tir_valid_type(type) ||
        !tir_value_type(ir, entry, &entry_type) || entry_type != type) {
        return 0;
    }
    return tir_append(ir, SP_TIR_PHI, type, entry, SP_TIR_NO_VALUE,
                      0U, 0U, 1, out);
}

int sp_tir_set_phi_backedge(SpTraceIR *ir, SpTIRValue phi, SpTIRValue backedge) {
    SpTIRInst *phi_inst = NULL;
    SpTIRType backedge_type;
    if (ir == NULL || phi == SP_TIR_NO_VALUE || backedge == SP_TIR_NO_VALUE ||
        !tir_value_type(ir, backedge, &backedge_type)) {
        return 0;
    }
    for (size_t i = 0U; i < ir->count; i++) {
        if (ir->inst[i].dst == phi && ir->inst[i].op == SP_TIR_PHI) {
            phi_inst = &ir->inst[i];
            break;
        }
    }
    if (phi_inst == NULL || phi_inst->b != SP_TIR_NO_VALUE ||
        phi_inst->type != backedge_type) {
        return 0;
    }
    phi_inst->b = backedge;
    return 1;
}

static int tir_is_integer_binary(SpTIROp op) {
    return op == SP_TIR_IADD || op == SP_TIR_ISUB || op == SP_TIR_IMUL ||
           op == SP_TIR_IDIV || op == SP_TIR_IMOD ||
           op == SP_TIR_IAND || op == SP_TIR_IOR || op == SP_TIR_IXOR || op == SP_TIR_ISHL || op == SP_TIR_ISHR;
}

static int tir_is_float_binary(SpTIROp op) {
    return op == SP_TIR_FADD || op == SP_TIR_FSUB ||
           op == SP_TIR_FMUL || op == SP_TIR_FDIV;
}

static int tir_is_integer_compare(SpTIROp op) {
    return op >= SP_TIR_ICMP_EQ && op <= SP_TIR_ICMP_GE;
}

static int tir_is_float_compare(SpTIROp op) {
    return op >= SP_TIR_FCMP_EQ && op <= SP_TIR_FCMP_GE;
}

/* the instruction that gives v (they are numbered in order) */
static const SpTIRInst *tir_def(const SpTraceIR *ir, SpTIRValue v) {
    for (size_t i = ir->count; i-- > 0U && ir->count - i <= 256U; ) if (ir->inst[i].dst == v) return &ir->inst[i];
    return NULL;
}
static int tir_f64_const(const SpTraceIR *ir, SpTIRValue v, double *x) {
    const SpTIRInst *const d = tir_def(ir, v);
    if (d == NULL || d->op != SP_TIR_CONST_F64) return 0;
    memcpy(x, &d->imm, sizeof *x);
    return 1;
}
int sp_tir_emit_binary(SpTraceIR *ir, SpTIROp op, SpTIRValue a,
                       SpTIRValue b, SpTIRValue *out) {
    SpTIRType at, bt, result_type;
    double k;
    if (op == SP_TIR_FDIV && tir_f64_const(ir, b, &k) && k > 0x1p-1000 && k < 0x1p1000) {   /* by a power of two: times its inverse, which is exact */
        uint64_t bits;
        memcpy(&bits, &k, sizeof bits);
        if ((bits & UINT64_C(0xFFFFFFFFFFFFF)) == 0U) return sp_tir_emit_const_f64(ir, 1.0 / k, &b) && sp_tir_emit_binary(ir, SP_TIR_FMUL, a, b, out);
    }
    if (op == SP_TIR_FADD && tir_f64_const(ir, b, &k) && k <= 0.0 && k >= 0.0) {   /* x + 0.0 makes 0.0 of -0.0; an integer has no -0.0 */
        const SpTIRInst *const d = tir_def(ir, a);
        if (d != NULL && d->op == SP_TIR_I2F) { *out = a; return 1; }
    }
    if (!tir_value_type(ir, a, &at) || !tir_value_type(ir, b, &bt) || at != bt) {
        return 0;
    }
    if (tir_is_integer_binary(op) && at == SP_TIR_T_I64) {
        result_type = SP_TIR_T_I64;
    } else if (tir_is_float_binary(op) && at == SP_TIR_T_F64) {
        result_type = SP_TIR_T_F64;
    } else if ((tir_is_integer_compare(op) && at == SP_TIR_T_I64) ||
               (tir_is_float_compare(op) && at == SP_TIR_T_F64)) {
        result_type = SP_TIR_T_BOOL;
    } else {
        return 0;
    }
    return tir_append(ir, op, result_type, a, b, 0U, 0U, 1, out);
}

int sp_tir_emit_unary(SpTraceIR *ir, SpTIROp op, SpTIRValue a, SpTIRValue *out) {
    SpTIRType at;
    if (!tir_value_type(ir, a, &at)) return 0;
    if (op == SP_TIR_B2I) {
        if (at != SP_TIR_T_BOOL) return 0;
        return tir_append(ir, op, SP_TIR_T_I64, a, SP_TIR_NO_VALUE, 0U, 0U, 1, out);
    }
    if (op == SP_TIR_I2F) {
        if (at != SP_TIR_T_I64) return 0;
        const SpTIRInst *const d = tir_def(ir, a);
        if (d != NULL && d->op == SP_TIR_CONST_I64) return sp_tir_emit_const_f64(ir, (double)(int64_t)d->imm, out);
        return tir_append(ir, op, SP_TIR_T_F64, a, SP_TIR_NO_VALUE, 0U, 0U, 1, out);
    }
    if (!((op == SP_TIR_INEG && at == SP_TIR_T_I64) ||
          (op == SP_TIR_FNEG && at == SP_TIR_T_F64))) {
        return 0;
    }
    return tir_append(ir, op, at, a, SP_TIR_NO_VALUE, 0U, 0U, 1, out);
}

int sp_tir_emit_fcall(SpTraceIR *ir, SpTIROp op, uint64_t fn, unsigned aux, SpTIRValue a, SpTIRValue *out) {
    SpTIRType at;
    if ((op != SP_TIR_FCALL1 && op != SP_TIR_FSQRT && op != SP_TIR_FABS && op != SP_TIR_FFLOOR) || (op == SP_TIR_FCALL1 && fn == 0U) ||
        aux > (op == SP_TIR_FFLOOR ? 3U : 1U) || !tir_value_type(ir, a, &at) || at != SP_TIR_T_F64) return 0;
    return tir_append(ir, op, op == SP_TIR_FFLOOR ? SP_TIR_T_I64 : SP_TIR_T_F64, a, SP_TIR_NO_VALUE, aux, op == SP_TIR_FCALL1 ? fn : 0U, 1, out);
}

int sp_tir_emit_guard(SpTraceIR *ir, SpTIRValue condition, uint32_t side_exit, unsigned flags) {
    SpTIRType type;
    if (side_exit == SP_TIR_NO_EXIT || flags > (SP_TIR_GUARD_DEOPT | SP_TIR_GUARD_INVERT | SP_TIR_GUARD_ENTRY | SP_TIR_GUARD_PRED | SP_TIR_GUARD_LEAVE) ||
        !tir_value_type(ir, condition, &type) || type != SP_TIR_T_BOOL) {
        return 0;
    }
    return tir_append(ir, SP_TIR_GUARD_TRUE, SP_TIR_T_BOOL, condition,
                      SP_TIR_NO_VALUE, side_exit, (uint64_t)flags, 0, NULL);
}
int sp_tir_emit_guard_true(SpTraceIR *ir, SpTIRValue condition, uint32_t side_exit) {
    return sp_tir_emit_guard(ir, condition, side_exit, 0U);
}

int sp_tir_emit_aload(SpTraceIR *ir, SpTIRType elem_type, uint8_t elem_tag, SpTIRValue array, SpTIRValue index, SpTIRValue *out) {
    SpTIRType ta, tb;
    if (!tir_value_type(ir, array, &ta) || ta != SP_TIR_T_REF || !tir_value_type(ir, index, &tb) || tb != SP_TIR_T_I64) return 0;
    return tir_append(ir, SP_TIR_ALOAD, elem_type, array, index, 0U, (uint64_t)elem_tag, 1, out);
}
/* table[key] with a string that is only known at run time (aux 8 | 64); absent: the key is expected not to be there (| 16) */
int sp_tir_emit_sget(SpTraceIR *ir, SpTIRType elem_type, uint8_t elem_tag, SpTIRValue table, SpTIRValue key, int absent, SpTIRValue *out) {
    SpTIRType ta, tb;
    if (!tir_value_type(ir, table, &ta) || ta != SP_TIR_T_REF || !tir_value_type(ir, key, &tb) || tb != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_ALOAD, elem_type, table, key, absent ? 8U | 64U | 16U : 8U | 64U, (uint64_t)elem_tag, 1, out);
}
int sp_tir_emit_alen(SpTraceIR *ir, SpTIRValue array, SpTIRValue *out) {
    SpTIRType ta;
    if (!tir_value_type(ir, array, &ta) || ta != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_ALEN, SP_TIR_T_I64, array, SP_TIR_NO_VALUE, 0U, 0U, 1, out);
}
int sp_tir_emit_aappend(SpTraceIR *ir, SpTIRValue array, SpTIRValue len, SpTIRValue value) {
    SpTIRType ta, tb, tv;
    if (!tir_value_type(ir, array, &ta) || ta != SP_TIR_T_REF || !tir_value_type(ir, len, &tb) || tb != SP_TIR_T_I64 ||
        !tir_value_type(ir, value, &tv) || value == SP_TIR_NO_VALUE) return 0;
    return tir_append(ir, SP_TIR_ASTORE, tv, array, len, value, 1U, 0, NULL);
}
int sp_tir_emit_astore(SpTraceIR *ir, SpTIRValue array, SpTIRValue index, SpTIRValue value) {
    SpTIRType ta, tb, tv;
    if (!tir_value_type(ir, array, &ta) || ta != SP_TIR_T_REF || !tir_value_type(ir, index, &tb) || tb != SP_TIR_T_I64 ||
        !tir_value_type(ir, value, &tv) || value == SP_TIR_NO_VALUE) return 0;
    return tir_append(ir, SP_TIR_ASTORE, tv, array, index, value, 0U, 0, NULL);
}

int sp_tir_emit_fload(SpTraceIR *ir, SpTIRType type, uint8_t tag, SpTIRValue object, uint32_t slot, SpTIRValue *out) {
    SpTIRType t;
    if (!tir_value_type(ir, object, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_FLOAD, type, object, SP_TIR_NO_VALUE, slot, (uint64_t)tag, 1, out);
}
int sp_tir_emit_fstore(SpTraceIR *ir, SpTIRValue object, uint32_t slot, SpTIRValue value) {
    SpTIRType t, tv;
    if (!tir_value_type(ir, object, &t) || t != SP_TIR_T_REF || !tir_value_type(ir, value, &tv) || value == SP_TIR_NO_VALUE) return 0;
    return tir_append(ir, SP_TIR_FSTORE, tv, object, SP_TIR_NO_VALUE, value, (uint64_t)slot, 0, NULL);
}
int sp_tir_emit_rload(SpTraceIR *ir, SpTIRType type, unsigned tc, SpTIRValue addr, SpTIRValue *out) {
    return tir_append(ir, SP_TIR_FLOAD, type, addr, SP_TIR_NO_VALUE, 0U, (uint64_t)(TIR_RAW | tc), 1, out);
}
int sp_tir_emit_rstore(SpTraceIR *ir, SpTIRValue addr, unsigned tc, SpTIRValue value) {
    const SpTIRType tv = ir->value_types[value];
    return tir_append(ir, SP_TIR_FSTORE, tv, addr, SP_TIR_NO_VALUE, value, (uint64_t)(TIR_RAW | tc), 0, NULL);
}
int sp_tir_emit_estore(SpTraceIR *ir, SpTIRValue addr, SpTIRValue value) {
    const SpTIRType tv = ir->value_types[value];
    if ((tv != SP_TIR_T_I64 && tv != SP_TIR_T_F64) || ir->value_types[addr] != SP_TIR_T_I64) return 0;
    return tir_append(ir, SP_TIR_FSTORE, tv, addr, SP_TIR_NO_VALUE, value, (uint64_t)(TIR_RAW | TIR_ENT | (tv == SP_TIR_T_F64 ? 10U : 8U)), 0, NULL);
}
int sp_tir_emit_newinst(SpTraceIR *ir, uint64_t cls, SpTIRValue *out) {
    return tir_append(ir, SP_TIR_NEWINST, SP_TIR_T_REF, SP_TIR_NO_VALUE, SP_TIR_NO_VALUE, 0U, cls, 1, out);
}
int sp_tir_emit_fparam(SpTraceIR *ir, SpTIRType type, SpTIRValue object, uint32_t offset, uint64_t cls, SpTIRValue *out) {
    SpTIRType t;
    if (type != SP_TIR_T_I64 && type != SP_TIR_T_F64 && type != SP_TIR_T_BOOL) return 0;
    if (!tir_value_type(ir, object, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_PARAM, type, object, SP_TIR_NO_VALUE, offset, cls, 1, out);
}
int sp_tir_emit_vfield(SpTraceIR *ir, SpTIRValue object_phi, SpTIRValue field_phi, uint32_t offset, uint8_t tag) {
    return tir_append(ir, SP_TIR_VFIELD, SP_TIR_T_REF, object_phi, field_phi, offset, (uint64_t)tag, 0, NULL);
}
int sp_tir_mark_virtual(SpTraceIR *ir, SpTIRValue value, uint64_t cls) {
    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst *in = &ir->inst[i];
        if (in->dst != value || (in->op != SP_TIR_PHI && in->op != SP_TIR_NEWINST)) continue;
        in->aux = 1U;
        if (in->op == SP_TIR_PHI) in->imm = cls;
        return 1;
    }
    return 0;
}
/* Loop-carried fields of an invariant instance. `c.n += 1` in a loop loads the field, adds, and stores it back every trip: the load waits
 * for the previous trip's store (store-to-load forwarding, ~5 cycles). When the loop's only stores go to that one object, the field
 * is carried in a PHI instead: it starts as an entry PARAM that reads the field once (like a sunk object's field), the loads read the
 * PHI, and the backedge value is the stored one. The stores stay, so memory is current on every exit. Returns the number of
 * fields carried, or -1 on error. */
int sp_tir_forward_fields(SpTraceIR *ir) {
    enum { MAXJ = 8 };
    struct Job { SpTIRValue obj, init, load_dst, stored; uint32_t slot, pflag; uint64_t cls; SpTIRType type; } jobs[MAXJ];
    size_t n = ir->count, nj = 0U, lastp = 0U, lastphi = 0U, out = 0U;
    SpTIRInst *copy = NULL;
    SpTIRValue *remap = NULL;
    int rc = -1;
    const char *e = fwd_env();
    if (e && e[0] == '0') return 0;
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_LEAFCALL || (in->op == SP_TIR_FFCALL && !SP_TIR_FF_INLINE(in))) return 0;
        if (in->op == SP_TIR_PARAM) lastp = i;
        if (in->op == SP_TIR_PHI) lastphi = i;
    }
    for (size_t pi = 0U; pi < n && nj < MAXJ; pi++) {
        const SpTIRInst *ph = &ir->inst[pi];
        uint64_t cls = 0U;
        uint32_t pflag = 0U;
        SpTIRValue init = SP_TIR_NO_VALUE;
        int have_cls = 0, stores_ok = 1;
        if (ph->op == SP_TIR_PHI && ph->type == SP_TIR_T_REF && ph->b == ph->dst && ph->aux == 0U) {
            for (size_t i = 0U; i < n; i++) {
                const SpTIRInst *in = &ir->inst[i];
                if (in->op == SP_TIR_CGUARD && in->a == ph->dst && in->aux == 0U) { cls = in->imm; have_cls = 1; }
            }
            init = ph->a;
        } else if (ph->op == SP_TIR_UCELL && ph->imm == 0U) {   /* an upvalue cell of a loop-invariant closure that the loop identity-guards */
            const SpTIRInst *cl = NULL;
            uint32_t by_proto = 0U;   /* the guard is on the closure's function */
            for (size_t i = 0U; i < n; i++) if (ir->inst[i].dst == ph->a && ir->inst[i].op == SP_TIR_PHI) cl = &ir->inst[i];
            if (!cl || cl->type != SP_TIR_T_REF || cl->b != cl->dst || cl->aux != 0U || ph->aux > 0xffffU) continue;
            for (size_t i = 0U; i < n; i++) {
                const SpTIRInst *in = &ir->inst[i];
                if (in->op == SP_TIR_CGUARD && in->a == cl->dst && in->aux == 1U) { cls = in->imm; have_cls = 1; by_proto = 0U; }
                if (in->op == SP_TIR_CGUARD && in->a == cl->dst && in->aux == 6U && !have_cls) { cls = in->imm; have_cls = 1; by_proto = 0x20000000U; }
            }
            init = cl->a;
            pflag = 0x80000000U | by_proto | ph->aux;
        } else continue;
        for (size_t i = 0U; i < n; i++) {
            const SpTIRInst *in = &ir->inst[i];
            if (in->op == SP_TIR_FSTORE && in->a != ph->dst) stores_ok = 0;
        }
        if (!stores_ok || !have_cls) continue;
        for (size_t li = 0U; li < n && nj < MAXJ; li++) {
            const SpTIRInst *l = &ir->inst[li];
            size_t si = SIZE_MAX;
            int nstores = 0, bad = 0, dup = 0;
            if (l->op != SP_TIR_FLOAD || l->a != ph->dst) continue;
            if (pflag && l->aux != 16U) continue;   /* a cell's value is at offsetof(SCell, v) */
            for (size_t k = 0U; k < nj; k++) if (jobs[k].obj == ph->dst && jobs[k].slot == l->aux) dup = 1;
            if (dup) continue;   /* another load of a field already carried */
            for (size_t i = 0U; i < n; i++) {
                const SpTIRInst *in = &ir->inst[i];
                if (in->op == SP_TIR_FSTORE && in->a == ph->dst && in->imm == l->aux) { nstores++; si = i; }
            }
            if (nstores != 1 || si == SIZE_MAX) continue;
            for (size_t i = 0U; i < n; i++) {
                const SpTIRInst *in = &ir->inst[i];
                if (in->op == SP_TIR_FLOAD && in->a == ph->dst && in->aux == l->aux && (i > si || in->type != l->type)) bad = 1;
            }
            if (bad || ir->value_types[ir->inst[si].aux] != l->type || (l->type != SP_TIR_T_I64 && l->type != SP_TIR_T_F64 && l->type != SP_TIR_T_BOOL)) continue;
            jobs[nj].obj = ph->dst; jobs[nj].init = init; jobs[nj].load_dst = l->dst; jobs[nj].stored = ir->inst[si].aux;
            jobs[nj].slot = l->aux; jobs[nj].pflag = pflag; jobs[nj].cls = cls; jobs[nj].type = l->type;
            nj++;
        }
    }
    if (nj == 0U) return 0;
    if (!tir_reserve(ir, nj * 2U)) return -1;
    {
        size_t need = (size_t)ir->nvalues + 2U + nj * 2U;
        if (need > ir->type_capacity) {
            SpTIRType *grown = (SpTIRType *)realloc(ir->value_types, need * sizeof *grown);
            if (!grown) return -1;
            ir->value_types = grown;
            ir->type_capacity = need;
        }
    }
    copy = (SpTIRInst *)malloc((n + nj * 2U) * sizeof *copy);
    remap = (SpTIRValue *)calloc((size_t)ir->nvalues + 2U + nj * 2U, sizeof *remap);
    if (!copy || !remap) goto done;
    {
        SpTIRValue pid[MAXJ], hid[MAXJ];
        for (size_t k = 0U; k < nj; k++) {
            pid[k] = ++ir->nvalues; ir->value_types[pid[k]] = jobs[k].type;
            hid[k] = ++ir->nvalues; ir->value_types[hid[k]] = jobs[k].type;
            remap[jobs[k].load_dst] = hid[k];
        }
        for (size_t i = 0U; i < n; i++) {
            SpTIRInst in = ir->inst[i];
            int dropped = 0;
            for (size_t k = 0U; k < nj; k++) if (in.op == SP_TIR_FLOAD && in.dst == jobs[k].load_dst) dropped = 1;
            if (!dropped) {
                if (in.a != SP_TIR_NO_VALUE && remap[in.a]) in.a = remap[in.a];
                if (in.b != SP_TIR_NO_VALUE && remap[in.b]) in.b = remap[in.b];
                if ((in.op == SP_TIR_FSTORE || in.op == SP_TIR_ASTORE) && in.aux > 0U && remap[in.aux]) in.aux = remap[in.aux];
                copy[out++] = in;
            }
            if (i == lastp)
                for (size_t k = 0U; k < nj; k++) {
                    SpTIRInst pi_ = {SP_TIR_PARAM, jobs[k].type, pid[k], jobs[k].init, SP_TIR_NO_VALUE, jobs[k].pflag ? jobs[k].pflag : jobs[k].slot, jobs[k].cls, 0U, 0};
                    copy[out++] = pi_;
                }
            if (i == lastphi)
                for (size_t k = 0U; k < nj; k++) {
                    SpTIRInst hi_ = {SP_TIR_PHI, jobs[k].type, hid[k], pid[k], remap[jobs[k].stored] ? remap[jobs[k].stored] : jobs[k].stored, 0U, 0U, 0U, 0};
                    copy[out++] = hi_;
                }
        }
    }
    {   /* definitions must be numbered in instruction order: renumber */
        SpTIRValue next = 0U;
        SpTIRValue *ren = (SpTIRValue *)calloc((size_t)ir->nvalues + 2U, sizeof *ren);
        SpTIRType *types = (SpTIRType *)calloc(ir->type_capacity, sizeof *types);
        if (!ren || !types) { free(ren); free(types); goto done; }
        for (size_t k = 0U; k < out; k++) if (copy[k].dst != SP_TIR_NO_VALUE) ren[copy[k].dst] = ++next;
        for (size_t k = 0U; k < out; k++) {
            SpTIRInst *in = &copy[k];
            if (in->dst != SP_TIR_NO_VALUE) { types[ren[in->dst]] = ir->value_types[in->dst]; in->dst = ren[in->dst]; }
            if (in->a != SP_TIR_NO_VALUE) in->a = ren[in->a];
            if (in->b != SP_TIR_NO_VALUE) in->b = ren[in->b];
            if ((in->op == SP_TIR_FSTORE || in->op == SP_TIR_ASTORE) && in->aux > 0U) in->aux = ren[in->aux];
        }
        memcpy(ir->value_types, types, ir->type_capacity * sizeof *types);
        ir->nvalues = next;
        free(ren); free(types);
    }
    memcpy(ir->inst, copy, out * sizeof *copy);
    ir->count = out;
    rc = (int)nj;
done:
    free(copy); free(remap);
    return rc;
}

/* A loop-carried array element: `a[i] = f(a[i - 1], ...)` in a range loop reads what the previous trip stored (the load waits for that
 * store, ~5 cycles). When the loop's only store goes to a[cur] of a loop-invariant array a, the loads of a[cur - 1] read a PHI instead:
 * it starts as an entry PARAM that reads a[start - 1] once (bounds and type checked there) and its back-edge value is the stored one. The
 * store stays, so memory is current on every exit. Returns the number of loads carried, or -1 on error. */
int sp_tir_forward_arrays(SpTraceIR *ir) {
    size_t n = ir->count, si = SIZE_MAX, lastp = 0U, lastphi = 0U, out = 0U;
    const SpTIRInst *st, *cur_phi = NULL, *arr_phi = NULL;
    SpTIRValue loads[8], pid[8], hid[8];
    unsigned nl = 0U, packed_flag = 0U;
    uint8_t tag = 0U;
    SpTIRInst *copy = NULL;
    SpTIRValue *remap = NULL;
    int rc = -1;
    const char *e = fwd_env();
    if (e && e[0] == '0') return 0;
    for (size_t i = 0U; i < n; i++)   /* a store that happens only under a condition cannot be forwarded to the next iteration */
        if (ir->inst[i].op == SP_TIR_GUARD_TRUE && (ir->inst[i].imm & SP_TIR_GUARD_PRED)) return 0;
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_ASTORE) { if (si != SIZE_MAX || (in->imm & 3U) == 1U || (in->imm & 0x1000U)) return 0; si = i; }
        if (in->op == SP_TIR_PARAM) lastp = i;
        if (in->op == SP_TIR_PHI) lastphi = i;
    }
    if (si == SIZE_MAX) return 0;
    st = &ir->inst[si];
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_PHI && in->dst == st->b) cur_phi = in;
        if (in->op == SP_TIR_PHI && in->dst == st->a && in->b == in->dst && in->aux == 0U) arr_phi = in;
    }
    if (!cur_phi || !arr_phi || cur_phi->type != SP_TIR_T_I64 || ir->value_types[st->aux] == SP_TIR_T_REF) return 0;
    {   /* the counter advances by one per trip */
        const SpTIRInst *add = NULL;
        for (size_t k = 0U; k < n; k++) if (ir->inst[k].dst == cur_phi->b) add = &ir->inst[k];
        if (add == NULL || add->op != SP_TIR_IADD || add->a != cur_phi->dst) return 0;
        for (size_t k = 0U; k < n; k++) if (ir->inst[k].dst == add->b && (ir->inst[k].op != SP_TIR_CONST_I64 || ir->inst[k].imm != 1U)) return 0;
    }
    for (size_t i = 0U; i < si && nl < 8U; i++) {
        const SpTIRInst *l = &ir->inst[i], *ix = NULL, *kc = NULL;
        if (l->op != SP_TIR_ALOAD || l->a != st->a || (l->aux & 8U) || l->type != ir->value_types[st->aux]) continue;
        for (size_t k = 0U; k < i; k++) if (ir->inst[k].dst == l->b) ix = &ir->inst[k];
        if (ix == NULL || ix->op != SP_TIR_ISUB || ix->a != cur_phi->dst) continue;
        for (size_t k = 0U; k < i; k++) if (ir->inst[k].dst == ix->b) kc = &ir->inst[k];
        if (kc == NULL || kc->op != SP_TIR_CONST_I64 || kc->imm != 1U) continue;
        if (nl == 0U) { tag = (uint8_t)l->imm; packed_flag = (l->aux & 4U) ? 0x100U : 0U; }
        else if ((uint8_t)l->imm != tag || ((l->aux & 4U) ? 0x100U : 0U) != packed_flag) continue;
        loads[nl++] = l->dst;
    }
    if (nl == 0U) return 0;
    if (nl > 1U) nl = 1U;   /* one carried element per array is all the pattern needs */
    if (!tir_reserve(ir, 2U)) return -1;
    {
        size_t need = (size_t)ir->nvalues + 4U;
        if (need > ir->type_capacity) {
            SpTIRType *grown = (SpTIRType *)realloc(ir->value_types, need * sizeof *grown);
            if (!grown) return -1;
            ir->value_types = grown;
            ir->type_capacity = need;
        }
    }
    copy = (SpTIRInst *)malloc((n + 2U) * sizeof *copy);
    remap = (SpTIRValue *)calloc((size_t)ir->nvalues + 4U, sizeof *remap);
    if (!copy || !remap) goto done;
    pid[0] = ++ir->nvalues; ir->value_types[pid[0]] = ir->value_types[st->aux];
    hid[0] = ++ir->nvalues; ir->value_types[hid[0]] = ir->value_types[st->aux];
    remap[loads[0]] = hid[0];
    for (size_t i = 0U; i < n; i++) {
        SpTIRInst in = ir->inst[i];
        if (!(in.op == SP_TIR_ALOAD && in.dst == loads[0])) {
            if (in.a != SP_TIR_NO_VALUE && remap[in.a]) in.a = remap[in.a];
            if (in.b != SP_TIR_NO_VALUE && remap[in.b]) in.b = remap[in.b];
            if (in.op == SP_TIR_ASTORE && in.aux > 0U && remap[in.aux]) in.aux = remap[in.aux];
            copy[out++] = in;
        }
        if (i == lastp) {
            SpTIRInst pi_ = {SP_TIR_PARAM, ir->value_types[pid[0]], pid[0], arr_phi->a, cur_phi->a, 0x40000000U | packed_flag | 1U, tag, 0U, 0};
            copy[out++] = pi_;
        }
        if (i == lastphi) {
            SpTIRInst hi_ = {SP_TIR_PHI, ir->value_types[hid[0]], hid[0], pid[0], st->aux, 0U, 0U, 0U, 0};
            copy[out++] = hi_;
        }
    }
    {   /* definitions must be numbered in instruction order: renumber */
        SpTIRValue next = 0U;
        SpTIRValue *ren = (SpTIRValue *)calloc((size_t)ir->nvalues + 2U, sizeof *ren);
        SpTIRType *types = (SpTIRType *)calloc(ir->type_capacity, sizeof *types);
        if (!ren || !types) { free(ren); free(types); goto done; }
        for (size_t k = 0U; k < out; k++) if (copy[k].dst != SP_TIR_NO_VALUE) ren[copy[k].dst] = ++next;
        for (size_t k = 0U; k < out; k++) {
            SpTIRInst *in = &copy[k];
            if (in->dst != SP_TIR_NO_VALUE) { types[ren[in->dst]] = ir->value_types[in->dst]; in->dst = ren[in->dst]; }
            if (in->a != SP_TIR_NO_VALUE) in->a = ren[in->a];
            if (in->b != SP_TIR_NO_VALUE) in->b = ren[in->b];
            if (in->op == SP_TIR_ASTORE && in->aux > 0U) in->aux = ren[in->aux];
        }
        memcpy(ir->value_types, types, ir->type_capacity * sizeof *types);
        ir->nvalues = next;
        free(ren); free(types);
    }
    memcpy(ir->inst, copy, out * sizeof *copy);
    ir->count = out;
    rc = 1;
done:
    free(copy); free(remap);
    return rc;
}

enum { TIR_BASE_CELL = 1, TIR_BASE_ENTS, TIR_BASE_ENTRY, TIR_BASE_OBJECT };
static int tir_base_kind(const SpTIRInst *d) {   /* what the address in a field access points to */
    if (d == NULL || d->op != SP_TIR_UCELL) return TIR_BASE_OBJECT;
    if (d->imm == 0U) return TIR_BASE_CELL;
    if (d->imm > 7U && ((d->imm & 7U) == 0U || (d->imm & 7U) == TIR_TAB_SHAPE)) return TIR_BASE_ENTS;   /* both give the first entry's address */
    return d->imm == TIR_TAB_META || d->imm == TIR_TAB_LIST || d->imm == TIR_TAB_VERSION ? TIR_BASE_OBJECT : TIR_BASE_ENTRY;
}
/* a write into an entry of a table: the types the value there may have had, a bit each (an entry the iteration has read as an integer is not one that
 * holds a table); 0 for any other write */
static uint32_t tir_entry_write(const SpTraceIR *ir, const SpTIRInst *st) {
    const SpTIRInst *d = NULL;
    const uint32_t numbers = 1U << TIR_TAG_INT | 1U << TIR_TAG_FLOAT;
    if (st->op != SP_TIR_FSTORE) return 0U;
    if (st->imm & TIR_RAW) return (st->imm & TIR_ENT) != 0U ? numbers : 0U;
    if (st->imm & TIR_VIA_ENTS) return UINT32_MAX;
    for (size_t i = 0U; i < ir->count && d == NULL; i++) if (ir->inst[i].dst == st->a) d = &ir->inst[i];
    const int k = tir_base_kind(d);
    if (k != TIR_BASE_ENTS && k != TIR_BASE_ENTRY) return 0U;
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op != SP_TIR_FLOAD || (in->imm & TIR_RAW) || in->a != st->a || in->aux != (uint32_t)st->imm) continue;
        const uint8_t t = (uint8_t)in->imm;
        return in->type == SP_TIR_T_I64 || in->type == SP_TIR_T_F64 ? numbers : t <= (uint8_t)TIR_TAG_LAST ? 1U << t : UINT32_MAX;
    }
    return UINT32_MAX;
}
/* Loop-invariant array reads (`a[i]` where neither the array nor the index changes in the loop, and nothing in the trace stores into
 * an array) are moved to the entry, after the PHIs: they run once instead of every trip. Their constants move with them. The
 * instruction list is rebuilt in the new order and the values are renumbered. Returns the number of loads moved, or -1 on error. */
int sp_tir_hoist_loads(SpTraceIR *ir) {
    size_t n = ir->count, last_phi = 0U, nh = 0U, out = 0U;
    uint8_t *inv = NULL, *move = NULL;
    size_t *order = NULL;
    SpTIRValue *remap = NULL;
    SpTIRInst *copy = NULL;
    SpTIRType *types = NULL;
    int rc = -1;
    uint32_t entries = 0U;
    for (size_t i = 0U; i < n; i++) {
        if (ir->inst[i].op == SP_TIR_ASTORE) return 0;
        entries |= tir_entry_write(ir, &ir->inst[i]);   /* t.name = v: t[key] of a text may be that very entry (writes under integers are ASTOREs) */
        if (ir->inst[i].op == SP_TIR_PHI) last_phi = i;
    }
    inv = (uint8_t *)calloc((size_t)ir->nvalues + 1U, 1U);
    move = (uint8_t *)calloc(n, 1U);
    order = (size_t *)malloc(n * sizeof *order);
    remap = (SpTIRValue *)calloc((size_t)ir->nvalues + 1U, sizeof *remap);
    copy = (SpTIRInst *)malloc(n * sizeof *copy);
    types = (SpTIRType *)calloc(ir->type_capacity, sizeof *types);
    if (!inv || !move || !order || !remap || !copy || !types) goto done;
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_PHI && in->b == in->dst && in->aux == 0U) inv[in->dst] = 1U;
        else if (in->op == SP_TIR_CONST_I64 && i > last_phi) inv[in->dst] = 1U;
        else if (in->op == SP_TIR_ALOAD && i > last_phi && inv[in->a] && inv[in->b] && !((in->aux & 8U) != 0U && ir->value_types[in->b] != SP_TIR_T_I64 && entries != 0U && ((in->type == SP_TIR_T_I64 || in->type == SP_TIR_T_F64) ? (entries & (1U << TIR_TAG_INT | 1U << TIR_TAG_FLOAT)) != 0U : (in->imm & 0xffU) > (uint64_t)TIR_TAG_LAST || (entries >> (in->imm & 31U) & 1U) != 0U))) { inv[in->dst] = 1U; move[i] = 2U; nh++; }
    }
    {   /* a moved load holds its register for the whole loop: a few of them at most, the rest stay where they are */
        unsigned held = 0U;
        for (size_t i = 0U; i < n; i++) if (move[i] == 2U && ir->inst[i].type != SP_TIR_T_F64 && ++held > 4U) move[i] = 0U;
    }
    for (int again = 1; again;) {   /* a constant that something in the loop needs as well cannot move, nor can the loads it is the index of; nor what depends on those */
        again = 0;
        for (size_t i = 0U; i < n; i++) {
            const SpTIRInst *in = &ir->inst[i];
            if (move[i] != 2U) continue;
            for (size_t k = last_phi + 1U; k < n && move[i] == 2U; k++) {
                const SpTIRInst *u = &ir->inst[k];
                if (k == i || move[k] == 2U) continue;
                if (u->dst == in->a && u->op == SP_TIR_ALOAD) move[i] = 0U;
                if (u->a == in->b || u->b == in->b || ((u->op == SP_TIR_ASTORE || u->op == SP_TIR_FSTORE) && u->aux == in->b))
                    for (size_t q = last_phi + 1U; q < i; q++) if (ir->inst[q].dst == in->b && ir->inst[q].op == SP_TIR_CONST_I64) move[i] = 0U;
            }
            if (move[i] == 0U) again = 1;
        }
    }
    nh = 0U;
    for (size_t i = 0U; i < n; i++) if (move[i] == 2U) nh++;
    if (nh == 0U) { rc = 0; goto done; }
    for (size_t i = last_phi + 1U; i < n; i++)   /* what a moved read of a table relies on goes with it */
        if (ir->inst[i].op == SP_TIR_CGUARD && ir->inst[i].aux == 7U && inv[ir->inst[i].a]) {
            move[i] = 1U;
            for (size_t k = last_phi + 1U; k < i; k++) if (ir->inst[k].dst == ir->inst[i].a && ir->inst[k].op == SP_TIR_ALOAD && move[k] != 2U) move[i] = 0U;
        }
    for (size_t i = last_phi + 1U; i < n; i++)
        if (move[i] == 2U && (ir->inst[i].aux & 128U) != 0U) {
            int there = 0;
            for (size_t k = last_phi + 1U; k < i; k++) if (move[k] == 1U && ir->inst[k].op == SP_TIR_CGUARD && ir->inst[k].aux == 7U && ir->inst[k].a == ir->inst[i].a) there = 1;
            if (!there) ir->inst[i].aux &= 127U;
        }
    /* the constants a moved load uses move too (they are pure) */
    for (size_t i = 0U; i < n; i++)
        if (move[i] == 2U)
            for (size_t k = last_phi + 1U; k < i; k++)
                if (ir->inst[k].op == SP_TIR_CONST_I64 && (ir->inst[k].dst == ir->inst[i].b || ir->inst[k].dst == ir->inst[i].a)) move[k] = 1U;
    for (size_t i = 0U; i <= last_phi; i++) order[out++] = i;
    for (size_t i = last_phi + 1U; i < n; i++) if (move[i]) order[out++] = i;
    for (size_t i = last_phi + 1U; i < n; i++) if (!move[i]) order[out++] = i;
    {
        SpTIRValue next = 0U;
        for (size_t k = 0U; k < n; k++) {
            const SpTIRInst *in = &ir->inst[order[k]];
            if (in->dst != SP_TIR_NO_VALUE) remap[in->dst] = ++next;
        }
        for (size_t k = 0U; k < n; k++) {
            SpTIRInst in = ir->inst[order[k]];
            if (in.dst != SP_TIR_NO_VALUE) { types[remap[in.dst]] = ir->value_types[in.dst]; in.dst = remap[in.dst]; }
            if (in.a != SP_TIR_NO_VALUE) in.a = remap[in.a];
            if (in.b != SP_TIR_NO_VALUE) in.b = remap[in.b];
            if (in.op == SP_TIR_ASTORE || in.op == SP_TIR_FSTORE) in.aux = remap[in.aux];
            if (move[order[k]] == 2U && !(in.aux & 8U)) in.aux &= ~1U;   /* whatever had settled its index stays in the loop: it is checked, once */
            copy[k] = in;
        }
    }
    memcpy(ir->inst, copy, n * sizeof *copy);
    memcpy(ir->value_types, types, ir->type_capacity * sizeof *types);
    rc = (int)nh;
done:
    free(inv); free(move); free(order); free(remap); free(copy); free(types);
    return rc;
}

/* ---- walks through tables that come out the same every trip ----------------------------------------------------------------------
 * A method call on a table goes from the object to its metatable, from there to __index, to the method, and checks a key at every step. Where
 * the object is the same for the whole loop, so is all of that: those reads and checks are moved to the entry. In the loop itself a
 * read or check that repeats an earlier one of the iteration is dropped (the iteration's writes happen at its end, and the builder hands
 * a value written before straight to a later read of it, so two equal reads give one value).
 * Returns how many instructions moved or went, -1 on error. */
/* may the write st touch what the read ld reads? (def: the instruction that made each value) */
static int tir_field_alias(const SpTraceIR *ir, const SpTIRInst *ld, const SpTIRInst *st, SpTIRInst *const *def) {
    const SpTIRInst *dl = def[ld->a], *ds = def[st->a];
    const int kl = tir_base_kind(dl), ks = tir_base_kind(ds);
    if (st->imm & TIR_RAW) return (st->imm & TIR_ENT) != 0U && (kl == TIR_BASE_ENTS || kl == TIR_BASE_ENTRY);   /* foreign memory, or an entry of some table */
    if ((kl == TIR_BASE_CELL) != (ks == TIR_BASE_CELL) || (kl == TIR_BASE_OBJECT) != (ks == TIR_BASE_OBJECT)) return 0;
    if (kl == TIR_BASE_CELL) return 1;
    if (kl == TIR_BASE_ENTS && ks == TIR_BASE_ENTS && dl->imm != ds->imm) {
        const int ll = (dl->imm & 7U) == TIR_TAB_SHAPE, ls = (ds->imm & 7U) == TIR_TAB_SHAPE;
        if (ll && ls) return 0;   /* two lists of keys (there is one record of each): two tables */
        if (ll != ls && ir->shape_has != NULL && !ir->shape_has((ll ? dl : ds)->imm & ~UINT64_C(7), (ll ? ds : dl)->imm)) return 0;   /* the one has a key the other lacks */
    }
    if (kl == TIR_BASE_ENTS && ks == TIR_BASE_ENTS) return ld->aux == (uint32_t)st->imm && (dl->imm == ds->imm || (dl->imm & 7U) != 0U || (ds->imm & 7U) != 0U);   /* the entry of a key is where that key is */
    if (kl == TIR_BASE_OBJECT) return ld->aux == (uint32_t)st->imm;
    return (ld->aux & 31U) == ((uint32_t)st->imm & 31U);
}
/* does the loop read an entry of table t under a name (the key is checked where it is)?  Such a table is no run of integer keys. */
static int tir_named(const SpTraceIR *ir, size_t from, SpTIRValue t) {
    for (size_t i = from + 1U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_UCELL && in->a == t && in->imm > 7U && ((in->imm & 7U) == 0U || (in->imm & 7U) == TIR_TAB_SHAPE)) return 1;
    }
    return 0;
}
/* is every table the loop writes to under an integer one with consecutive integer keys (checked)?  Then no table with names is touched. */
static int tir_stores_go_to_runs(const SpTraceIR *ir, size_t from) {
    for (size_t i = from + 1U; i < ir->count; i++) {
        const SpTIRInst *st = &ir->inst[i];
        int run = 0;
        if (st->op != SP_TIR_ASTORE || (st->imm & 3U) != 3U) continue;
        if (st->imm & TIR_ST_NAME) return 0;
        for (size_t k = 0U; k < ir->count && !run; k++) {
            const SpTIRInst *g = &ir->inst[k];
            run = (g->op == SP_TIR_CGUARD && (g->aux == 7U || g->aux == 12U) && g->a == st->a) || (g->op == SP_TIR_UCELL && g->imm == TIR_TAB_LIST && g->dst == st->a);
        }
        if (!run) return 0;
    }
    return 1;
}
int sp_tir_hoist_walks(SpTraceIR *ir, int hoist) {
    const size_t n = ir->count, nv = (size_t)ir->nvalues + 1U;
    size_t last_phi = 0U, out = 0U;
    uint8_t *inv = (uint8_t *)calloc(nv, 1U), *move = (uint8_t *)calloc(n, 1U);   /* move: 1 = to the entry, 2 = dropped */
    size_t *order = (size_t *)malloc(n * sizeof *order);
    SpTIRValue *rep = (SpTIRValue *)calloc(nv, sizeof *rep), *remap = (SpTIRValue *)calloc(nv, sizeof *remap);
    SpTIRInst **def = (SpTIRInst **)calloc(nv, sizeof *def);
    SpTIRInst *copy = (SpTIRInst *)malloc(n * sizeof *copy);
    SpTIRType *types = (SpTIRType *)calloc(ir->type_capacity, sizeof *types);
    int rc = -1, table_store = 0, name_store = 0, calls = 0, did = 0;
    if (!inv || !move || !order || !rep || !remap || !def || !copy || !types) goto done;
    for (size_t i = 0U; i < n; i++) {
        SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_PHI) last_phi = i;
        if (in->op == SP_TIR_ASTORE && (in->imm & 3U) == 3U) { table_store = 1; if (in->imm & TIR_ST_NAME) name_store = 1; }
        if (in->op == SP_TIR_LEAFCALL || in->op == SP_TIR_FFCALL) calls = 1;
        if (in->dst != SP_TIR_NO_VALUE && in->dst < nv) def[in->dst] = in;
        if (in->op == SP_TIR_PHI && in->b == in->dst && in->aux == 0U) inv[in->dst] = 1U;
        if (in->op == SP_TIR_CONST_REF) inv[in->dst] = 1U;
    }
    for (size_t i = last_phi + 1U; i < n; i++) {
        SpTIRInst *in = &ir->inst[i];
        int ok, stable = 1;
        if (in->a != SP_TIR_NO_VALUE && in->a < nv && rep[in->a]) in->a = rep[in->a];
        if (in->b != SP_TIR_NO_VALUE && in->b < nv && rep[in->b] && in->op != SP_TIR_PHI) in->b = rep[in->b];
        if (in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) { if (in->aux < nv && rep[in->aux]) in->aux = rep[in->aux]; continue; }
        ok = in->op == SP_TIR_UCELL || (in->op == SP_TIR_CGUARD && in->b == SP_TIR_NO_VALUE && (in->aux == 0U || in->aux == 1U || in->aux == 6U || in->aux == 7U || (in->aux == 8U && !calls))) ||
             (in->op == SP_TIR_FLOAD && !(in->imm & TIR_RAW));
        const int again = in->op == SP_TIR_CGUARD && (in->aux == 5U || in->aux == 12U);   /* two references that differ: looked at for repeats only */
        const int own = in->op == SP_TIR_UCELL && in->a == SP_TIR_NO_VALUE;   /* an upvalue cell of the loop's own function */
        if ((!ok && !again) || (in->a == SP_TIR_NO_VALUE && !own) || in->a >= nv) continue;
        for (size_t j = last_phi + 1U; j < i; j++) {   /* the same thing done before */
            const SpTIRInst *o = &ir->inst[j];
            if (move[j] == 2U || o->op != in->op || o->a != in->a || o->b != in->b || o->aux != in->aux || o->type != in->type || o->imm != in->imm) continue;
            if (in->dst != SP_TIR_NO_VALUE) rep[in->dst] = o->dst;
            move[i] = 2U;
            did++;
            break;
        }
        if (move[i] || !hoist || again || in->b != SP_TIR_NO_VALUE || (!inv[in->a] && !own)) continue;
        const int apart = table_store && in->op == SP_TIR_UCELL && in->imm != 0U && tir_named(ir, last_phi, in->a) && tir_stores_go_to_runs(ir, last_phi);
        if (in->op == SP_TIR_UCELL && in->imm != 0U && table_store && !apart && in->imm != TIR_TAB_META && in->imm != TIR_TAB_LIST && ((in->imm & 7U) != TIR_TAB_LACKS || name_store)) stable = 0;   /* a table that grows moves its entries */
        if (in->op == SP_TIR_CGUARD && in->aux == 7U && (table_store || calls)) stable = 0;
        if (in->op == SP_TIR_UCELL && (in->imm == 1U || in->imm == TIR_TAB_VERSION) && table_store) stable = 0;   /* (a table with names may keep the list apart that is written) */
        if (in->op == SP_TIR_FLOAD)
            for (size_t k = last_phi + 1U; k < n && stable; k++) if (ir->inst[k].op == SP_TIR_FSTORE && tir_field_alias(ir, in, &ir->inst[k], def)) stable = 0;
        if (!stable) continue;
        move[i] = 1U;
        did++;
        if (in->dst != SP_TIR_NO_VALUE) inv[in->dst] = 1U;
        if (def[in->a] != NULL && def[in->a]->op == SP_TIR_CONST_REF) move[def[in->a] - ir->inst] = 1U;
    }
    if (did == 0) { rc = 0; goto done; }
    for (size_t i = 0U; i <= last_phi; i++) { SpTIRInst *in = &ir->inst[i]; if (in->op == SP_TIR_PHI && in->b < nv && rep[in->b]) in->b = rep[in->b]; order[out++] = i; }
    for (size_t i = last_phi + 1U; i < n; i++) if (move[i] == 1U) order[out++] = i;
    for (size_t i = last_phi + 1U; i < n; i++) if (move[i] == 0U) order[out++] = i;
    {
        SpTIRValue next = 0U;
        for (size_t k = 0U; k < out; k++) if (ir->inst[order[k]].dst != SP_TIR_NO_VALUE) remap[ir->inst[order[k]].dst] = ++next;
        for (size_t k = 0U; k < out; k++) {
            SpTIRInst in = ir->inst[order[k]];
            if (in.dst != SP_TIR_NO_VALUE) { types[remap[in.dst]] = ir->value_types[in.dst]; in.dst = remap[in.dst]; }
            if (in.a != SP_TIR_NO_VALUE) in.a = remap[in.a];
            if (in.b != SP_TIR_NO_VALUE) in.b = remap[in.b];
            if (in.op == SP_TIR_ASTORE || in.op == SP_TIR_FSTORE) in.aux = remap[in.aux];
            copy[k] = in;
        }
        memcpy(ir->inst, copy, out * sizeof *copy);
        memcpy(ir->value_types, types, ir->type_capacity * sizeof *types);
        ir->count = out;
        ir->nvalues = next;
    }
    rc = did;
done:
    free(inv); free(move); free(order); free(rep); free(remap); free(def); free(copy); free(types);
    return rc;
}

/* The checks of several keys of one table each give the address of the same entries (no table grows within an iteration: the writes come at
 * its end). The first check's address serves for all of them, the later ones (b = that address) make no value of their own: one register
 * per table instead of one per field. The last pass before the registers are given out: the alias tests above tell entries apart by the
 * key their address came with. Returns how many checks share, -1 on error. */
int sp_tir_share_ents(SpTraceIR *ir) {
    const size_t nv = (size_t)ir->nvalues + 1U;
    SpTIRValue *rep = (SpTIRValue *)calloc(nv, sizeof *rep);
    size_t out = 0U, from = 0U;
    int did = 0;
    if (!rep) return -1;
    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst in = ir->inst[i];
        int drop = 0;
        if (in.op != SP_TIR_PHI) {
            if (in.a != SP_TIR_NO_VALUE && in.a < nv && rep[in.a]) in.a = rep[in.a];
            if (in.b != SP_TIR_NO_VALUE && in.b < nv && rep[in.b]) in.b = rep[in.b];
            if ((in.op == SP_TIR_ASTORE || in.op == SP_TIR_FSTORE) && in.aux < nv && rep[in.aux]) in.aux = rep[in.aux];
        }
        if (in.op == SP_TIR_LEAFCALL || (in.op == SP_TIR_FFCALL && !SP_TIR_FF_INLINE(&in))) from = out;
        if (in.op == SP_TIR_UCELL && in.imm > 7U && (in.imm & 7U) == 0U && in.b == SP_TIR_NO_VALUE) {
            for (size_t j = from; j < out; j++) {
                const SpTIRInst *o = &ir->inst[j];
                if (o->op != SP_TIR_UCELL || o->imm <= 7U || (o->imm & 7U) != 0U || o->a != in.a || o->b != SP_TIR_NO_VALUE) continue;
                rep[in.dst] = o->dst;
                in.b = o->dst;
                did++;
                break;
            }
        } else if (in.op == SP_TIR_CGUARD && in.aux == 5U) {
            for (size_t j = from; j < out && !drop; j++) {
                const SpTIRInst *o = &ir->inst[j];
                drop = o->op == SP_TIR_CGUARD && o->aux == 5U && o->a == in.a && o->b == in.b && o->imm == in.imm;
            }
        }
        if (!drop) ir->inst[out++] = in;
    }
    ir->count = out;
    for (size_t i = 0U; i < out; i++)
        if (ir->inst[i].op == SP_TIR_PHI && ir->inst[i].b < nv && rep[ir->inst[i].b]) ir->inst[i].b = rep[ir->inst[i].b];
    free(rep);
    return did;
}

/* A write to an entry of a table is made through the table instead of the address its check gave: the write barrier wants the table, and the address
 * need not be held until the iteration's end, where the writes are made. Without `all` only writes of references, which need the barrier.
 * Returns how many writes changed, -1 on error. */
int sp_tir_store_tables(SpTraceIR *ir, int all) {
    int did = 0;
    if (!ir) return -1;
    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst *in = &ir->inst[i];
        if (in->op != SP_TIR_FSTORE || (in->imm & (TIR_RAW | TIR_VIA_ENTS)) != 0U || (!all && in->type != SP_TIR_T_REF)) continue;
        for (size_t j = 0U; j < i; j++) {
            const SpTIRInst *d = &ir->inst[j];
            if (d->dst != in->a) continue;
            if (tir_base_kind(d) == TIR_BASE_ENTS) { in->a = d->a; in->imm |= TIR_VIA_ENTS; did++; }
            break;
        }
    }
    return did;
}

/* A guard that sends the iteration back to its start (a deopt, or the next trace of the chain) wastes what ran before it. The ones that hang on
 * loop-carried integers and constants alone -- how often an inner loop goes round, `i % 3 == 0` -- are made first, right behind the loop's
 * own test: the iteration's writes come at its end, so the order of such guards does not show. Returns how many moved, -1 on error. */
int sp_tir_early_guards(SpTraceIR *ir) {
    const size_t n = ir->count, nv = (size_t)ir->nvalues + 1U;
    uint8_t *easy = (uint8_t *)calloc(nv, 1U), *up = (uint8_t *)calloc(n + 1U, 1U);   /* easy: 1 = made before the point, 2 = can be made there */
    size_t *def = (size_t *)calloc(nv, sizeof *def);
    SpTIRInst *copy = (SpTIRInst *)malloc((n + 1U) * sizeof *copy);
    SpTIRValue *remap = (SpTIRValue *)calloc(nv, sizeof *remap);
    SpTIRType *types = (SpTIRType *)calloc(ir->type_capacity, sizeof *types);
    size_t at = 0U, out = 0U;
    int rc = -1, moved = 0;
    if (!easy || !up || !def || !copy || !remap || !types) goto done;
    for (size_t i = 0U; i + 1U < n && at == 0U; i++) {
        const SpTIROp o = ir->inst[i].op;
        if (o >= SP_TIR_ICMP_EQ && o <= SP_TIR_FCMP_GE && ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && (ir->inst[i + 1U].imm & (SP_TIR_GUARD_ENTRY | SP_TIR_GUARD_PRED | SP_TIR_GUARD_DEOPT)) == 0U) at = i + 2U;
    }
    if (at == 0U) { rc = 0; goto done; }
    for (size_t i = 0U; i < at; i++) if (ir->inst[i].dst != SP_TIR_NO_VALUE) easy[ir->inst[i].dst] = 1U;
    for (size_t i = at; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        const int cmp = in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_ICMP_GE;
        if (in->op == SP_TIR_CONST_I64) { easy[in->dst] = 2U; def[in->dst] = i; continue; }
        if (in->type != SP_TIR_T_I64 && !cmp) continue;
        if (!cmp && in->op != SP_TIR_IADD && in->op != SP_TIR_ISUB && in->op != SP_TIR_IMUL && in->op != SP_TIR_IMOD && in->op != SP_TIR_IAND && in->op != SP_TIR_INEG) continue;
        if (!easy[in->a] || (in->b != SP_TIR_NO_VALUE && !easy[in->b])) continue;
        easy[in->dst] = 2U; def[in->dst] = i;
        if (!cmp || i == at || i + 1U >= n || ir->inst[i + 1U].op != SP_TIR_GUARD_TRUE || ir->inst[i + 1U].a != in->dst ||
            (ir->inst[i + 1U].imm & (SP_TIR_GUARD_ENTRY | SP_TIR_GUARD_PRED)) != 0U || (ir->inst[i + 1U].imm & SP_TIR_GUARD_DEOPT) == 0U) continue;
        up[i] = up[i + 1U] = 1U;
        moved++;
    }
    if (moved == 0) { rc = 0; goto done; }
    for (size_t i = n; i-- > at;) {   /* what the moved ones need goes along */
        const SpTIRInst *in = &ir->inst[i];
        if (!up[i] || in->op == SP_TIR_CONST_I64) continue;
        if (in->a != SP_TIR_NO_VALUE && easy[in->a] == 2U) up[def[in->a]] = 1U;
        if (in->op != SP_TIR_GUARD_TRUE && in->b != SP_TIR_NO_VALUE && easy[in->b] == 2U) up[def[in->b]] = 1U;
    }
    for (int pass = 0; pass < 3; pass++)
        for (size_t i = pass == 0 ? 0U : at; i < (pass == 0 ? at : n); i++)
            if (pass == 0 || up[i] == (pass == 1)) copy[out++] = ir->inst[i];
    {
        SpTIRValue next = 0U;
        for (size_t k = 0U; k < n; k++) if (copy[k].dst != SP_TIR_NO_VALUE) remap[copy[k].dst] = ++next;
        for (size_t k = 0U; k < n; k++) {
            SpTIRInst *q = &copy[k];
            if (q->dst != SP_TIR_NO_VALUE) { types[remap[q->dst]] = ir->value_types[q->dst]; q->dst = remap[q->dst]; }
            if (q->a != SP_TIR_NO_VALUE) q->a = remap[q->a];
            if (q->b != SP_TIR_NO_VALUE) q->b = remap[q->b];
            if (q->op == SP_TIR_ASTORE || q->op == SP_TIR_FSTORE) q->aux = remap[q->aux];
        }
        memcpy(ir->inst, copy, n * sizeof *copy);
        memcpy(ir->value_types, types, ir->type_capacity * sizeof *types);
    }
    rc = moved;
done:
    free(easy); free(up); free(def); free(copy); free(remap); free(types);
    return rc;
}

/* Bounds checks that a range loop makes redundant: for `for i in range(start, stop)` (step 1) the test `i < stop` precedes every use of
 * i as an index in the body, so `a[i]` with a loop-invariant array a is in range for the whole loop when stop <= len(a) and
 * start >= 0 -- two checks made once at the entry instead of one per trip. The loads are marked (aux = 1) and the entry guards are
 * inserted before the loop test. Returns the number of loads relieved, or -1 on error. */
/* Register pressure: keep `want` loop-carried integers (PHIs) in their frame slots instead of registers. Each use of such a PHI reads the
 * slot into a fresh short-lived value (LDLOC); at the end of the iteration, after every read, the backedge values are written back
 * (STLOC) -- the slot is therefore the PHI's value at the start of an iteration, exactly what a deopt restores. Candidates are I64 PHIs
 * used only by arithmetic (not by a comparison, guard or index), and the ones with the fewest uses go first. Value ids already in use
 * keep their meaning (snapshots refer to them); the new values come after them. Returns the number spilled, 0 if none qualified, -1 on error. */
int sp_tir_spill_phis(SpTraceIR *ir, const int32_t *phi_local, unsigned want) {
    const size_t n = ir->count, nv = (size_t)ir->nvalues + 1U;
    unsigned *uses = (unsigned *)calloc(nv, sizeof *uses);
    uint8_t *bad = (uint8_t *)calloc(nv, 1U), *spill = (uint8_t *)calloc(nv, 1U);
    SpTIRValue *tmp = (SpTIRValue *)calloc(nv, sizeof *tmp);
    SpTIRInst *out = NULL;
    size_t no = 0U, extra = 0U;
    unsigned nsp = 0U;
    int rc = -1;
    size_t body = n;   /* the loop's own test: its operands stay in registers */
    if (!uses || !bad || !spill || !tmp) goto done;
    for (size_t i = 0U; i + 1U < n && body == n; i++) {
        const SpTIROp o = ir->inst[i].op;
        if (o >= SP_TIR_ICMP_EQ && o <= SP_TIR_FCMP_GE && !(ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && (ir->inst[i + 1U].imm & (SP_TIR_GUARD_ENTRY | SP_TIR_GUARD_PRED)) != 0U)) body = i;
    }
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        const int plain = (i > body && in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_FCMP_GE) || in->op == SP_TIR_IDIV || in->op == SP_TIR_IMOD || in->op == SP_TIR_UCELL || in->op == SP_TIR_CGUARD ||
                          (in->op == SP_TIR_ASTORE && (in->imm & 0x1003U) == 3U) ||
                          in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_IMUL || in->op == SP_TIR_IAND || in->op == SP_TIR_IOR ||
                          in->op == SP_TIR_IXOR || in->op == SP_TIR_ISHL || in->op == SP_TIR_ISHR || in->op == SP_TIR_INEG || in->op == SP_TIR_I2F ||
                          in->op == SP_TIR_FADD || in->op == SP_TIR_FSUB || in->op == SP_TIR_FMUL || in->op == SP_TIR_FDIV || in->op == SP_TIR_FNEG ||
                          in->op == SP_TIR_FABS || in->op == SP_TIR_FSQRT || in->op == SP_TIR_FFLOOR || in->op == SP_TIR_FCALL1;
        SpTIRValue ops[3] = {in->a, in->b, (in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) ? in->aux : 0U};
        if (in->op == SP_TIR_PHI) { if (in->b <= ir->nvalues) uses[in->b]++; continue; }   /* a backedge read */
        for (int k = 0; k < 3; k++) {
            SpTIRValue v = ops[k];
            if (v == 0U || v > ir->nvalues) continue;
            uses[v]++;
            if (!plain && !(k == 0 && ((in->op == SP_TIR_FLOAD && !(in->imm & TIR_RAW)) || in->op == SP_TIR_CGUARD || in->op == SP_TIR_ALOAD)) && !(in->op == SP_TIR_ALOAD && k == 1) && !(in->op == SP_TIR_ASTORE && k >= 1) && !(in->op == SP_TIR_STLOC && k == 1) && !(in->op == SP_TIR_FSTORE && k == 2)) bad[v] = 1U;
        }
    }
    for (unsigned round = 0U; round < want; round++) {
        size_t best = SIZE_MAX;
        for (size_t i = 0U; i < n; i++) {
            const SpTIRInst *in = &ir->inst[i];
            if (in->op != SP_TIR_PHI || (in->type != SP_TIR_T_I64 && in->type != SP_TIR_T_F64 && !(in->type == SP_TIR_T_REF && in->b == in->dst)) || in->aux != 0U || spill[in->dst] || bad[in->dst] ||
                in->dst > ir->nvalues || phi_local[in->dst] < 0 || in->a > ir->nvalues || uses[in->a] > 0U) continue;
            if (best == SIZE_MAX || uses[in->dst] <= uses[ir->inst[best].dst]) best = i;
        }
        if (best == SIZE_MAX) break;
        spill[ir->inst[best].dst] = 1U;
        nsp++;
    }
    if (sp_tir_spill_debug()) for (size_t i = 0U; i < n; i++) if (ir->inst[i].op == SP_TIR_PHI) fprintf(stderr, "  phi v%u type=%d bad=%d aux=%u pl=%d uses_a=%u\n", (unsigned)ir->inst[i].dst, (int)ir->inst[i].type, bad[ir->inst[i].dst], (unsigned)ir->inst[i].aux, (int)phi_local[ir->inst[i].dst], uses[ir->inst[i].a]);
    if (sp_tir_spill_debug()) fprintf(stderr, "spill_phis want=%u got=%u\n", want, nsp);
    if (nsp == 0U) { rc = 0; goto done; }
    for (size_t i = 0U; i < n; i++) {   /* the room the rewrite needs */
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_PHI) { extra += 2U; continue; }
        if (in->op == SP_TIR_LOOP) extra += nsp * 3U + 4U;
        extra += 3U;
    }
    out = (SpTIRInst *)malloc((n + extra) * sizeof *out);
    if (!out) goto done;
    {
        size_t need = (size_t)ir->nvalues + extra + 2U;
        if (need > ir->type_capacity) {
            SpTIRType *g = (SpTIRType *)realloc(ir->value_types, need * sizeof *g);
            if (!g) goto done;
            ir->value_types = g;
            ir->type_capacity = need;
        }
    }
#define NEWLD(src) do { SpTIRInst ld_ = {0}; ld_.op = SP_TIR_LDLOC; ld_.type = ir->value_types[(src)]; ld_.dst = ++ir->nvalues; ld_.a = (src); ld_.b = 0U; ld_.aux = 0U; ld_.imm = 0U; \
                        ir->value_types[ld_.dst] = ld_.type; out[no++] = ld_; tmp[(src)] = ld_.dst; } while (0)
    for (size_t i = 0U; i < n; i++) {
        SpTIRInst in = ir->inst[i];
        if (in.op == SP_TIR_PHI || in.op == SP_TIR_PARAM) {
            if (in.op == SP_TIR_PHI && spill[in.dst]) in.aux = 2U;
            out[no++] = in;
            continue;
        }
        if (in.op == SP_TIR_LOOP) {
            size_t pidx[64], np = 0U;
            uint8_t done_[64];
            memset(tmp, 0, nv * sizeof *tmp);
            for (size_t k = 0U; k < no; k++) {   /* a plain PHI whose backedge is a spilled PHI reads its slot before anything is written back */
                if (out[k].op != SP_TIR_PHI) continue;
                if (spill[out[k].dst] && out[k].b == out[k].dst) continue;   /* loop-invariant: its slot never changes */
                if (spill[out[k].dst]) { if (np >= 64U) goto done; pidx[np] = k; done_[np++] = 0U; continue; }
                if (out[k].b < nv && spill[out[k].b]) { if (!tmp[out[k].b]) NEWLD(out[k].b); out[k].b = tmp[out[k].b]; }
            }
            for (size_t left = np; left != 0U;) {   /* write the slots back in an order that reads each one before it is overwritten */
                size_t pick = SIZE_MAX;
                for (size_t p = 0U; p < np && pick == SIZE_MAX; p++) {
                    int read_later = 0;
                    if (done_[p]) continue;
                    for (size_t q = 0U; q < np; q++)
                        if (!done_[q] && q != p && out[pidx[q]].b == out[pidx[p]].dst) read_later = 1;
                    if (!read_later) pick = p;
                }
                if (pick == SIZE_MAX) {   /* a cycle: read every remaining source first */
                    for (size_t q = 0U; q < np; q++)
                        if (!done_[q] && out[pidx[q]].b < nv && spill[out[pidx[q]].b] && !tmp[out[pidx[q]].b]) NEWLD(out[pidx[q]].b);
                    for (size_t q = 0U; q < np; q++) {
                        SpTIRInst st = {0};
                        if (done_[q]) continue;
                        st.op = SP_TIR_STLOC; st.type = ir->value_types[out[pidx[q]].dst]; st.dst = SP_TIR_NO_VALUE; st.a = out[pidx[q]].dst;
                        st.b = (out[pidx[q]].b < nv && spill[out[pidx[q]].b]) ? tmp[out[pidx[q]].b] : out[pidx[q]].b; st.aux = 0U; st.imm = 0U;
                        out[no++] = st; done_[q] = 1U; left--;
                    }
                    break;
                }
                {
                    SpTIRInst st = {0};
                    SpTIRValue src = out[pidx[pick]].b;
                    if (src < nv && spill[src]) { SpTIRInst ld_ = {0}; ld_.op = SP_TIR_LDLOC; ld_.type = ir->value_types[src]; ld_.dst = ++ir->nvalues; ld_.a = src; ld_.b = 0U; ld_.aux = 0U; ld_.imm = 0U;
                                                  ir->value_types[ld_.dst] = ld_.type; out[no++] = ld_; src = ld_.dst; }
                    st.op = SP_TIR_STLOC; st.type = ir->value_types[out[pidx[pick]].dst]; st.dst = SP_TIR_NO_VALUE; st.a = out[pidx[pick]].dst; st.b = src; st.aux = 0U; st.imm = 0U;
                    out[no++] = st; done_[pick] = 1U; left--;
                }
            }
            out[no++] = in;
            continue;
        }
        memset(tmp, 0, nv * sizeof *tmp);
        if (in.a != 0U && in.a < nv && spill[in.a]) { NEWLD(in.a); in.a = tmp[in.a]; }
        if (in.b != 0U && in.b < nv && spill[in.b]) { if (!tmp[in.b]) NEWLD(in.b); in.b = tmp[in.b]; }
        if ((in.op == SP_TIR_ASTORE || in.op == SP_TIR_FSTORE) && in.aux != 0U && in.aux < nv && spill[in.aux]) { if (!tmp[in.aux]) NEWLD(in.aux); in.aux = tmp[in.aux]; }
        out[no++] = in;
    }
#undef NEWLD
    {   /* the verifier wants the value ids in order of definition: number them again */
        SpTIRValue *remap = (SpTIRValue *)calloc((size_t)ir->nvalues + 1U, sizeof *remap);
        SpTIRType *types = (SpTIRType *)calloc(ir->type_capacity, sizeof *types);
        SpTIRValue next = 0U;
        if (!remap || !types) { free(remap); free(types); goto done; }
        for (size_t k = 0U; k < no; k++) if (out[k].dst != SP_TIR_NO_VALUE) remap[out[k].dst] = ++next;
        for (size_t k = 0U; k < no; k++) {
            SpTIRInst *q = &out[k];
            if (q->dst != SP_TIR_NO_VALUE) { types[remap[q->dst]] = ir->value_types[q->dst]; q->dst = remap[q->dst]; }
            if (q->a != SP_TIR_NO_VALUE) q->a = remap[q->a];
            if (q->b != SP_TIR_NO_VALUE) q->b = remap[q->b];
            if (q->op == SP_TIR_ASTORE || q->op == SP_TIR_FSTORE) q->aux = remap[q->aux];
        }
        memcpy(ir->value_types, types, ir->type_capacity * sizeof *types);
        ir->nvalues = next;
        free(remap); free(types);
    }
    free(ir->inst);
    ir->inst = out; out = NULL;
    ir->count = no;
    ir->capacity = n + extra;
    rc = (int)nsp;
done:
    free(uses); free(bad); free(spill); free(tmp); free(out);
    return rc;
}


/* Register pressure, general case: keep `want` long-lived integer values (arithmetic results, ffi field / element reads) in scratch frame
 * slots. After the definition the value is written to its slot (STLOC a = b = the value: the slot of a non-PHI is assigned by the caller,
 * see trace_assign_spill_slots); before each use it is read back into a fresh short-lived value (LDLOC). The iteration's raw (ffi) stores
 * are deferred to its end anyway, so they are moved to just before the loop jump, where their spilled operands are read back: a value
 * that only feeds a store no longer holds a register for the whole iteration. Only done when every store is a raw one (the order of
 * ffi stores among themselves is kept) and nothing allocates. Candidates are the longest-lived values after the loop test, the
 * back-edge values (read by the PHI moves) are never spilled. Returns the number spilled, 0 if none qualified, -1 on error. */
int sp_tir_store_plain(const SpTraceIR *ir, const SpTIRInst *in) {
    if (in->op == SP_TIR_ASTORE) return (in->imm & 0x1003U) == 2U && (in->imm & (TIR_ST_RANGE | TIR_ST_TAG)) == (TIR_ST_RANGE | TIR_ST_TAG);
    if (in->op != SP_TIR_FSTORE) return 0;
    if (in->imm & TIR_RAW) return 1;
    if (in->type != SP_TIR_T_I64 && in->type != SP_TIR_T_F64 && in->type != SP_TIR_T_BOOL && in->type != SP_TIR_T_REF) return 0;
    for (size_t i = 0U; i < ir->count; i++) if (ir->inst[i].dst == in->a) return ir->inst[i].op != SP_TIR_NEWINST;
    return 0;
}

/* a write into an object this trace makes: performed where it stands (ta_store_to_fresh) */
int sp_tir_store_fresh(const SpTraceIR *ir, const SpTIRInst *in) {
    if (in->op != SP_TIR_FSTORE) return 0;
    for (size_t i = 0U; i < ir->count; i++) if (ir->inst[i].dst == in->a) return ir->inst[i].op == SP_TIR_NEWINST;
    return 0;
}
/* a write that is performed at the loop jump and cannot leave the trace there: an append, a table's helper, a field */
int sp_tir_store_late(const SpTraceIR *ir, const SpTIRInst *in) {
    if (in->op == SP_TIR_ASTORE) return (in->imm & 0x1000U) == 0U && (in->imm & 1U) != 0U;
    return in->op == SP_TIR_FSTORE && !sp_tir_store_fresh(ir, in);
}
int sp_tir_spill_values(SpTraceIR *ir, unsigned want, int refs) {
    const size_t n = ir->count, nv = (size_t)ir->nvalues + 1U;
    uint8_t *bad = (uint8_t *)calloc(nv, 1U), *spill = (uint8_t *)calloc(nv, 1U), *stuse = (uint8_t *)calloc(nv, 1U), *sink = (uint8_t *)calloc(nv, 1U);
    unsigned *nuse = (unsigned *)calloc(nv, sizeof *nuse);
    uint8_t *phib = (uint8_t *)calloc(nv, 1U);
    size_t *lastuse = (size_t *)calloc(nv, sizeof *lastuse);
    SpTIRValue *tmp = (SpTIRValue *)calloc(nv, sizeof *tmp);
    SpTIRInst *out = NULL;
    SpTIRInst held[64], cond[64], sunk[16];   /* cond: the condition in front of a write, if it has one */
    int cnd = 0;
    size_t nsunk = 0U;
    size_t no = 0U, nheld = 0U, body = n, loop_idx = n, extra;
    unsigned nsp = 0U, nsink = 0U;
    int allow_move = 1, rc = -1;
    uint8_t *konst = (uint8_t *)calloc(nv, 1U);
    size_t *def = (size_t *)calloc(nv, sizeof *def);
    uint8_t *wb = (uint8_t *)calloc(nv, 1U);
    if (!wb || !bad || !spill || !stuse || !lastuse || !tmp || !sink || !nuse || !phib || !konst || !def) goto done;
    if (n == 0U || ir->inst[n - 1U].op != SP_TIR_LOOP) { rc = 0; goto done; }
    loop_idx = n - 1U;
    for (size_t i = 0U; i + 1U < n && body == n; i++) {
        const SpTIROp o = ir->inst[i].op;
        if (o >= SP_TIR_ICMP_EQ && o <= SP_TIR_FCMP_GE && !(ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && (ir->inst[i + 1U].imm & (SP_TIR_GUARD_ENTRY | SP_TIR_GUARD_PRED)) != 0U)) body = i;
    }
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (refs && (in->op == SP_TIR_NEWINST || in->op == SP_TIR_FFCALL || sp_tir_store_fresh(ir, in) || sp_tir_store_late(ir, in))) continue;   /* (nothing is freed while the trace runs an iteration) */
        if (((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && !sp_tir_store_plain(ir, in)) || in->op == SP_TIR_NEWINST ||
            in->op == SP_TIR_LEAFCALL || (in->op == SP_TIR_FFCALL && !SP_TIR_FF_INLINE(in)) || in->op == SP_TIR_RETURN || (in->op == SP_TIR_GUARD_TRUE && (in->imm & SP_TIR_GUARD_PRED) && !(refs && i + 1U < n && (sp_tir_store_plain(ir, in + 1) || sp_tir_store_late(ir, in + 1))))) allow_move = 0;
    }
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        const int isst = in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE;
        SpTIRValue ops[3] = {in->a, in->b, isst ? in->aux : 0U};
        if (in->op == SP_TIR_PHI) { if (in->b <= ir->nvalues) { if (in->aux != 2U) bad[in->b] = 1U; if (phib[in->b] != 1U) phib[in->b] = (uint8_t)(in->aux == 2U ? 2U : 1U); } if (in->a <= ir->nvalues) bad[in->a] = 1U; continue; }
        if (in->op == SP_TIR_LDLOC) { if (in->a <= ir->nvalues) bad[in->a] = 1U; continue; }
        if (in->op == SP_TIR_STLOC && in->b > 0U && in->b <= ir->nvalues) wb[in->b] = 1U;
        if (in->op == SP_TIR_STLOC) {   /* the write-back of a spilled loop-carried value: its source may itself live in a scratch slot */
            if (in->a <= ir->nvalues) bad[in->a] = 1U;
            if (in->b > 0U && in->b <= ir->nvalues) { nuse[in->b]++; lastuse[in->b] = i; }
            continue;
        }
        for (int k = 0; k < 3; k++) {
            SpTIRValue v = ops[k];
            if (v == 0U || v > ir->nvalues) continue;
            nuse[v]++;
            if (isst && !sp_tir_store_fresh(ir, in)) { if (allow_move) stuse[v] = 1U; else bad[v] = 1U; }
            else if (isst && !(refs && allow_move)) bad[v] = 1U;
            else lastuse[v] = i;
        }
    }
    for (size_t i = body; i < n; i++) {   /* `i + 1` read only by the PHI moves: computed at the end of the iteration, not held in a register throughout */
        const SpTIRInst *in = &ir->inst[i];
        if ((in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB) && in->type == SP_TIR_T_I64 && in->dst != 0U && in->dst <= ir->nvalues && nuse[in->dst] == 0U && phib[in->dst] == 1U &&
            i + 2U < n) { sink[in->dst] = 1U; nsink++; }
    }
    {   /* the longest-lived first */
        size_t (*cand)[2] = (size_t (*)[2])malloc((n + 1U) * sizeof *cand), nc = 0U;
        if (!cand) goto done;
        for (size_t i = body; i < n; i++) {
            const SpTIRInst *in = &ir->inst[i];
            const int ok_op = in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_IMUL || in->op == SP_TIR_IAND || in->op == SP_TIR_IOR ||
                              in->op == SP_TIR_IXOR || in->op == SP_TIR_ISHL || in->op == SP_TIR_ISHR || in->op == SP_TIR_INEG || in->op == SP_TIR_IDIV || in->op == SP_TIR_IMOD ||
                              ((in->op == SP_TIR_FLOAD || in->op == SP_TIR_ALOAD || in->op == SP_TIR_FFLOOR || in->op == SP_TIR_ALEN || in->op == SP_TIR_SLOAD || in->op == SP_TIR_FFCALL) && in->type == SP_TIR_T_I64) ||
                              (in->type == SP_TIR_T_F64 && (in->op == SP_TIR_FADD || in->op == SP_TIR_FSUB || in->op == SP_TIR_FMUL || in->op == SP_TIR_FDIV || in->op == SP_TIR_FNEG || in->op == SP_TIR_FLOAD || in->op == SP_TIR_ALOAD ||
                               in->op == SP_TIR_I2F || in->op == SP_TIR_FFLOOR || in->op == SP_TIR_FSQRT || in->op == SP_TIR_FABS || in->op == SP_TIR_FCALL1 || in->op == SP_TIR_FFCALL));
            size_t end, span;
            const int ref_ok = refs && allow_move && in->type == SP_TIR_T_REF && (in->op == SP_TIR_FLOAD || in->op == SP_TIR_ALOAD || (in->op == SP_TIR_UCELL && in->b == 0U));
            if ((!ok_op || (in->type != SP_TIR_T_I64 && in->type != SP_TIR_T_F64)) && !ref_ok) continue;
            if (in->dst == 0U || in->dst > ir->nvalues || bad[in->dst] || spill[in->dst]) continue;
            end = stuse[in->dst] ? loop_idx : lastuse[in->dst];
            if (end <= i + 2U) continue;
            span = end - i;
            if (span < 6U) continue;
            size_t k = nc++;
            for (; k > 0U && cand[k - 1U][0] < span; k--) { cand[k][0] = cand[k - 1U][0]; cand[k][1] = cand[k - 1U][1]; }
            cand[k][0] = span; cand[k][1] = in->dst;
        }
        for (size_t k = 0U; k < nc && nsp < want; k++) { spill[cand[k][1]] = 1U; nsp++; }
        free(cand);
    }
    /* refs 2: what was read once in front of the loop goes to a slot, too */
    if (refs >= 2 && allow_move) {
        size_t first = 0U;
        for (size_t i = 0U; i < body; i++) if (ir->inst[i].op == SP_TIR_PHI) first = i + 1U;
        for (size_t i = first; i < body && nsp < want; i++) {
            const SpTIRInst *in = &ir->inst[i];
            const int load = in->op == SP_TIR_FLOAD || in->op == SP_TIR_ALOAD || (in->op == SP_TIR_UCELL && in->b == 0U);
            if (!load || (in->type != SP_TIR_T_I64 && in->type != SP_TIR_T_F64 && in->type != SP_TIR_T_REF) || in->dst == 0U || in->dst > ir->nvalues || bad[in->dst] || spill[in->dst]) continue;
            if ((stuse[in->dst] ? loop_idx : lastuse[in->dst]) < body) continue;   /* only the checks in front of the loop look at it */
            spill[in->dst] = 1U;
            nsp++;
        }
    }
    /* a constant is made again where it is needed instead of being held until then */
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (((in->op < SP_TIR_CONST_I64 || in->op > SP_TIR_CONST_REF) && !(in->op == SP_TIR_LDLOC && wb[in->dst] == 0U)) || in->dst == 0U || in->dst > ir->nvalues || phib[in->dst] != 0U || nuse[in->dst] == 0U) continue;
        if ((stuse[in->dst] ? loop_idx : lastuse[in->dst]) > i + 6U) { konst[in->dst] = 1U; def[in->dst] = i; if (stuse[in->dst] || refs >= 2) nsink++; }
    }
    if (nsp == 0U && nsink == 0U) { rc = 0; goto done; }
    for (size_t i = 0U; i < n; i++) {   /* the checks behind an address of table entries rely on the longest place any of them looks at: it stays known when they get it from a slot */
        SpTIRInst *const in = &ir->inst[i];
        if (in->op != SP_TIR_UCELL || in->b != 0U || in->dst == 0U || in->dst > ir->nvalues || !spill[in->dst] || in->imm <= 7U || (in->imm & 7U) != 0U) continue;
        for (size_t k = i + 1U; k < n; k++) if (ir->inst[k].op == SP_TIR_UCELL && ir->inst[k].b == in->dst && ir->inst[k].imm > 7U && (int64_t)ir->inst[k].aux > (int64_t)in->d) in->d = (int32_t)ir->inst[k].aux;
    }
    extra = n * 4U + 16U;
    out = (SpTIRInst *)malloc((n + extra) * sizeof *out);
    if (!out) goto done;
    {
        size_t need = (size_t)ir->nvalues + extra + 2U;
        if (need > ir->type_capacity) {
            SpTIRType *g = (SpTIRType *)realloc(ir->value_types, need * sizeof *g);
            if (!g) goto done;
            ir->value_types = g;
            ir->type_capacity = need;
        }
    }
#define SLOTTED(v) ((v) != 0U && (v) < nv && (spill[(v)] || konst[(v)]))
#define NEWLD2(src) do { SpTIRInst ld_ = {0}; ld_.op = SP_TIR_LDLOC; ld_.type = ir->value_types[(src)]; ld_.a = (src); \
                         if (konst[(src)]) ld_ = ir->inst[def[(src)]]; \
                         ld_.dst = ++ir->nvalues; \
                         ir->value_types[ld_.dst] = ld_.type; out[no++] = ld_; tmp[(src)] = ld_.dst; } while (0)
    for (size_t i = 0U; i < n; i++) {
        SpTIRInst in = ir->inst[i];
        if (in.op == SP_TIR_PHI || in.op == SP_TIR_PARAM) { out[no++] = in; continue; }
        if (in.dst != 0U && in.dst < nv && sink[in.dst]) {
            if (nsunk >= 16U) goto done;
            sunk[nsunk++] = in;
            continue;
        }
        if ((in.op == SP_TIR_FSTORE || in.op == SP_TIR_ASTORE) && allow_move && !sp_tir_store_fresh(ir, &in)) {
            if (nheld >= 64U) goto done;
            if (!cnd) cond[nheld].op = SP_TIR_LOOP;
            cnd = 0;
            held[nheld++] = in;
            continue;
        }
        if (in.op == SP_TIR_GUARD_TRUE && (in.imm & SP_TIR_GUARD_PRED) && allow_move) {
            if (nheld >= 64U) goto done;
            cond[nheld] = in;
            cnd = 1;
            continue;
        }
        if (in.op == SP_TIR_LOOP || (in.op == SP_TIR_STLOC && in.a != in.b)) {   /* an addition can overflow and leave the trace: before the slots of the loop-carried values change */
            for (size_t k = 0U; k < nsunk; k++) {
                SpTIRInst sk = sunk[k];
                memset(tmp, 0, nv * sizeof *tmp);
                if (SLOTTED(sk.a)) { NEWLD2(sk.a); sk.a = tmp[sk.a]; }
                if (SLOTTED(sk.b)) { if (!tmp[sk.b]) NEWLD2(sk.b); sk.b = tmp[sk.b]; }
                out[no++] = sk;
            }
            nsunk = 0U;
            for (size_t k2 = 0U; k2 < nheld * 2U; k2++) {   /* writes under integer keys of tables last: they may move the entries whose address another write holds */
                SpTIRInst st = held[k2 % nheld];
                if ((st.op == SP_TIR_ASTORE && (st.imm & 0x1003U) == 3U) != (k2 >= nheld)) continue;
                memset(tmp, 0, nv * sizeof *tmp);
                if (SLOTTED(st.a)) { NEWLD2(st.a); st.a = tmp[st.a]; }
                if (SLOTTED(st.b)) { if (!tmp[st.b]) NEWLD2(st.b); st.b = tmp[st.b]; }
                if (SLOTTED(st.aux)) { if (!tmp[st.aux]) NEWLD2(st.aux); st.aux = tmp[st.aux]; }
                if (cond[k2 % nheld].op != SP_TIR_LOOP) {
                    SpTIRInst g = cond[k2 % nheld];
                    if (SLOTTED(g.a)) { NEWLD2(g.a); g.a = tmp[g.a]; }
                    out[no++] = g;
                }
                out[no++] = st;
            }
            nheld = 0U;
            if (in.op == SP_TIR_LOOP) { out[no++] = in; continue; }
        }
        memset(tmp, 0, nv * sizeof *tmp);
        if (in.dst != 0U && in.dst < nv && konst[in.dst]) continue;
        if (SLOTTED(in.a)) { NEWLD2(in.a); in.a = tmp[in.a]; }
        if (SLOTTED(in.b)) { if (!tmp[in.b]) NEWLD2(in.b); in.b = tmp[in.b]; }
        if ((in.op == SP_TIR_FSTORE || in.op == SP_TIR_ASTORE) && SLOTTED(in.aux)) { if (!tmp[in.aux]) NEWLD2(in.aux); in.aux = tmp[in.aux]; }
        out[no++] = in;
        if (in.dst != 0U && in.dst < nv && spill[in.dst]) {
            SpTIRInst st = {0};
            st.op = SP_TIR_STLOC; st.type = ir->value_types[in.dst]; st.dst = SP_TIR_NO_VALUE; st.a = in.dst; st.b = in.dst; st.aux = 0U; st.imm = 0U;
            out[no++] = st;
        }
    }
#undef NEWLD2
#undef SLOTTED
    {
        SpTIRValue *remap = (SpTIRValue *)calloc((size_t)ir->nvalues + 1U, sizeof *remap);
        SpTIRType *types = (SpTIRType *)calloc(ir->type_capacity, sizeof *types);
        SpTIRValue next = 0U;
        if (!remap || !types) { free(remap); free(types); goto done; }
        for (size_t k = 0U; k < no; k++) if (out[k].dst != SP_TIR_NO_VALUE) remap[out[k].dst] = ++next;
        for (size_t k = 0U; k < no; k++) {
            SpTIRInst *q = &out[k];
            if (q->dst != SP_TIR_NO_VALUE) { types[remap[q->dst]] = ir->value_types[q->dst]; q->dst = remap[q->dst]; }
            if (q->a != SP_TIR_NO_VALUE) q->a = remap[q->a];
            if (q->b != SP_TIR_NO_VALUE) q->b = remap[q->b];
            if (q->op == SP_TIR_ASTORE || q->op == SP_TIR_FSTORE) q->aux = remap[q->aux];
        }
        memcpy(ir->value_types, types, ir->type_capacity * sizeof *types);
        ir->nvalues = next;
        free(remap); free(types);
    }
    free(ir->inst);
    ir->inst = out; out = NULL;
    ir->count = no;
    ir->capacity = n + extra;
    rc = (int)(nsp + nsink);
done:
    free(sink); free(nuse); free(phib); free(konst); free(def); free(wb);
    free(bad); free(spill); free(stuse); free(lastuse); free(tmp); free(out);
    return rc;
}


/* ---- bit-width narrowing: 32-bit rotates and redundant masks ---------------------------------------------------------------------
 * Hash and checksum loops keep 32-bit words in 64-bit integers: `((x >> n) | (x << (32 - n))) & 0xFFFFFFFF`, `(a + b) & M`. A value known to
 * fit in k bits (an upper bound on its bit length, 64 = unknown) makes `x & (2^k - 1)` redundant and turns the rotate idiom into one
 * ror. Loop-carried values are assumed to stay below 2^32 when every back-edge value does (an optimistic fixpoint); the assumption is
 * checked once on entry (`0 <= phi <= 0xFFFFFFFF`, entry guards) for the phis a rewrite relied on. ISHR with aux == 2 is the low 32 bits with their sign, with aux == 1 it is the rotate:
 * dst = ror32(low 32 bits of a, count b), b a constant. Returns the number of rewrites, or -1. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wswitch-enum"
static unsigned tir_bitlen(uint64_t v) { return v == 0U ? 0U : 64U - (unsigned)__builtin_clzll(v); }
int sp_tir_narrow(SpTraceIR *ir) {
    const size_t n = ir->count, nv = (size_t)ir->nvalues + 1U;
    uint8_t *w = (uint8_t *)calloc(nv, 1U), *cand = (uint8_t *)calloc(nv, 1U), *drop = (uint8_t *)calloc(n, 1U);
    uint64_t *dep = (uint64_t *)calloc(nv, sizeof *dep), *phibit = (uint64_t *)calloc(nv, sizeof *phibit);
    int64_t *cv = (int64_t *)calloc(nv, sizeof *cv);
    uint8_t *isk = (uint8_t *)calloc(nv, 1U);
    SpTIRValue *rep = (SpTIRValue *)calloc(nv, sizeof *rep), *remap = (SpTIRValue *)calloc(nv + 8U, sizeof *remap);
    size_t *defi = (size_t *)calloc(nv, sizeof *defi);
    SpTIRInst *out = NULL;
    SpTIRType *types = NULL;
    int rc = -1, rewrites = 0;
    unsigned nph = 0U;
    uint64_t needg = 0U;
    size_t first_cmp = n;
    SpTIRValue phi_of[64];
    if (!w || !cand || !drop || !dep || !phibit || !cv || !isk || !rep || !remap || !defi) goto done;
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->dst != SP_TIR_NO_VALUE && in->dst <= ir->nvalues) defi[in->dst] = i;
        if (in->op == SP_TIR_CONST_I64 && in->dst <= ir->nvalues) { isk[in->dst] = 1U; cv[in->dst] = (int64_t)in->imm; }
        else if ((in->op == SP_TIR_ISUB || in->op == SP_TIR_IADD) && in->dst <= ir->nvalues && in->a <= ir->nvalues && in->b <= ir->nvalues &&
                 isk[in->a] && isk[in->b] && cv[in->a] > -(1LL << 40) && cv[in->a] < (1LL << 40) && cv[in->b] > -(1LL << 40) && cv[in->b] < (1LL << 40)) {
            isk[in->dst] = 1U;   /* `32 - n` with a constant n: a constant count (the folder rewrites it later) */
            cv[in->dst] = in->op == SP_TIR_ISUB ? cv[in->a] - cv[in->b] : cv[in->a] + cv[in->b];
        }
        if (in->op == SP_TIR_PHI && in->type == SP_TIR_T_I64 && in->aux == 0U && nph < 64U && in->dst <= ir->nvalues) {
            phibit[in->dst] = (uint64_t)1U << nph;
            phi_of[nph++] = in->dst;
            cand[in->dst] = 1U;
        }
        if (first_cmp == n && in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_FCMP_GE &&
            !(i + 1U < n && ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && (ir->inst[i + 1U].imm & SP_TIR_GUARD_ENTRY) != 0U)) first_cmp = i;
    }
    if (nph == 0U || first_cmp == n) { rc = 0; goto done; }
    /* optimistic fixpoint over the loop-carried values */
    for (int round = 0; round < 70; round++) {
        int changed = 0;
        for (size_t i = 0U; i < n; i++) {
            const SpTIRInst *in = &ir->inst[i];
            unsigned wa, wb;
            uint64_t da, db;
            if (in->dst == SP_TIR_NO_VALUE || in->dst > ir->nvalues) continue;
            w[in->dst] = 64U; dep[in->dst] = 0U;
            if (in->type != SP_TIR_T_I64) continue;
            wa = in->a != 0U && in->a <= ir->nvalues ? w[in->a] : 64U; da = in->a != 0U && in->a <= ir->nvalues ? dep[in->a] : 0U;
            wb = in->b != 0U && in->b <= ir->nvalues ? w[in->b] : 64U; db = in->b != 0U && in->b <= ir->nvalues ? dep[in->b] : 0U;
            switch (in->op) {
            case SP_TIR_CONST_I64: if ((int64_t)in->imm >= 0) w[in->dst] = (uint8_t)tir_bitlen(in->imm); break;
            case SP_TIR_PHI:
                if (cand[in->dst]) { w[in->dst] = 32U; dep[in->dst] = phibit[in->dst]; }
                break;
            case SP_TIR_IAND:
                if (wa < 64U && (wb >= 64U || wa <= wb)) { w[in->dst] = (uint8_t)wa; dep[in->dst] = da; }
                else if (wb < 64U) { w[in->dst] = (uint8_t)wb; dep[in->dst] = db; }
                break;
            case SP_TIR_IOR: case SP_TIR_IXOR:
                if (wa < 64U && wb < 64U) { w[in->dst] = (uint8_t)(wa > wb ? wa : wb); dep[in->dst] = da | db; }
                break;
            case SP_TIR_ISHR:
                if (in->aux == 1U) { w[in->dst] = 32U; break; }
                if (in->aux == 2U) { if (wa <= 31U) { w[in->dst] = (uint8_t)wa; dep[in->dst] = da; } break; }
                if (wa < 64U && isk[in->b] && cv[in->b] >= 0 && cv[in->b] < 64) { w[in->dst] = (uint8_t)(wa > (unsigned)cv[in->b] ? wa - (unsigned)cv[in->b] : 0U); dep[in->dst] = da; }
                break;
            case SP_TIR_ISHL:
                if (wa < 64U && isk[in->b] && cv[in->b] >= 0 && cv[in->b] < 64 && wa + (unsigned)cv[in->b] <= 62U) { w[in->dst] = (uint8_t)(wa + (unsigned)cv[in->b]); dep[in->dst] = da; }
                break;
            case SP_TIR_IADD:
                if (wa < 63U && wb < 63U) { w[in->dst] = (uint8_t)((wa > wb ? wa : wb) + 1U); dep[in->dst] = da | db; }
                break;
            default: break;
            }
        }
        for (unsigned k = 0U; k < nph; k++) {
            const SpTIRValue pv = phi_of[k];
            const SpTIRInst *pi = &ir->inst[defi[pv]];
            if (cand[pv] && (pi->b == 0U || pi->b > ir->nvalues || w[pi->b] > 32U)) { cand[pv] = 0U; changed = 1; }
        }
        if (!changed) break;
        if (round == 69) { rc = 0; goto done; }
    }
    /* rewrites */
    for (size_t i = 0U; i < n; i++) {
        SpTIRInst *in = &ir->inst[i];
        SpTIRValue x = 0U, c = 0U;
        if (in->op != SP_TIR_IAND || in->type != SP_TIR_T_I64) continue;
        if (isk[in->b] && !isk[in->a]) { x = in->a; c = in->b; } else if (isk[in->a] && !isk[in->b]) { x = in->b; c = in->a; } else continue;
        if (cv[c] <= 0 || (cv[c] & (cv[c] + 1)) != 0) continue;   /* a mask 2^k - 1 */
        {
            const unsigned k = tir_bitlen((uint64_t)cv[c]);
            if (w[x] <= k) { drop[i] = 1U; rep[in->dst] = x; needg |= dep[x]; rewrites++; continue; }
            if (k == 32U) {   /* ((x >> n) | (x << (32 - n))) & 0xFFFFFFFF with x < 2^32 */
                const SpTIRInst *o = &ir->inst[defi[x]];
                if (o->op == SP_TIR_IOR && o->type == SP_TIR_T_I64) {
                    const SpTIRInst *s1 = &ir->inst[defi[o->a]], *s2 = &ir->inst[defi[o->b]];
                    const SpTIRInst *r = NULL, *l = NULL;
                    if (s1->op == SP_TIR_ISHR && s1->aux == 0U && s2->op == SP_TIR_ISHL) { r = s1; l = s2; }
                    else if (s1->op == SP_TIR_ISHL && s2->op == SP_TIR_ISHR && s2->aux == 0U) { r = s2; l = s1; }
                    if (r && r->aux == 0U && l->aux == 0U && r->a == l->a && isk[r->b] && isk[l->b] && cv[r->b] >= 1 && cv[r->b] <= 31 &&
                        cv[l->b] == 32 - cv[r->b] && w[r->a] <= 32U) {
                        in->op = SP_TIR_ISHR; in->aux = 1U; in->a = r->a; in->b = r->b; in->imm = 0U;
                        needg |= dep[r->a];
                        rewrites++;
                    }
                }
            }
        }
    }
    if (rewrites == 0) { rc = 0; goto done; }
    /* build the new stream: entry guards for the phis the rewrites relied on go in front of the loop's first comparison */
    {
        unsigned nguard = 0U;
        size_t extra, no = 0U;
        SpTIRValue next;
        for (unsigned k = 0U; k < nph; k++) if (needg & ((uint64_t)1U << k)) nguard++;
        extra = 2U + (size_t)nguard * 4U;
        out = (SpTIRInst *)malloc((n + extra) * sizeof *out);
        types = (SpTIRType *)calloc(ir->type_capacity + extra + 2U, sizeof *types);
        if (!out || !types) goto done;
        {
            SpTIRValue tmp = ir->nvalues, k0 = 0U, kf = 0U;
            SpTIRType *vt = ir->value_types;
            for (size_t i = 0U; i < n; i++) {
                if (i == first_cmp && nguard) {
                    SpTIRInst k;
                    memset(&k, 0, sizeof k);
                    k.op = SP_TIR_CONST_I64; k.type = SP_TIR_T_I64; k.dst = ++tmp; k.imm = 0U; k0 = k.dst; out[no++] = k;
                    k.dst = ++tmp; k.imm = 0xFFFFFFFFULL; kf = k.dst; out[no++] = k;
                    for (unsigned q = 0U; q < nph; q++) {
                        SpTIRInst c1, g1;
                        if (!(needg & ((uint64_t)1U << q))) continue;
                        for (int side = 0; side < 2; side++) {
                            memset(&c1, 0, sizeof c1); memset(&g1, 0, sizeof g1);
                            c1.op = side ? SP_TIR_ICMP_LE : SP_TIR_ICMP_GE; c1.type = SP_TIR_T_BOOL; c1.dst = ++tmp; c1.a = phi_of[q]; c1.b = side ? kf : k0;
                            out[no++] = c1;
                            g1.op = SP_TIR_GUARD_TRUE; g1.type = SP_TIR_T_BOOL; g1.a = c1.dst; g1.aux = 1U; g1.imm = SP_TIR_GUARD_DEOPT | SP_TIR_GUARD_ENTRY;
                            out[no++] = g1;
                        }
                    }
                }
                if (drop[i]) continue;
                out[no++] = ir->inst[i];
            }
            if (vt == NULL) goto done;
            for (SpTIRValue v = 1U; v <= ir->nvalues; v++) types[v] = vt[v];
            for (size_t i = 0U; i < no; i++) {
                const SpTIRInst *q = &out[i];
                if (q->dst > ir->nvalues && q->dst != SP_TIR_NO_VALUE) types[q->dst] = q->type;
            }
            (void)k0; (void)kf;
        }
        for (SpTIRValue v = 1U; v <= ir->nvalues; v++) { SpTIRValue r = v; int guard = 0; while (rep[r] != 0U && guard++ < 64) r = rep[r]; rep[v] = r == v ? 0U : r; }
        {
            SpTIRValue *rm = (SpTIRValue *)calloc((size_t)(ir->nvalues + extra + 8U), sizeof *rm);
            if (!rm) goto done;
            next = 0U;
            for (size_t i = 0U; i < no; i++) if (out[i].dst != SP_TIR_NO_VALUE) rm[out[i].dst] = ++next;
            for (SpTIRValue v = 1U; v <= ir->nvalues; v++) if (rep[v] != 0U) rm[v] = rm[rep[v]];
            for (size_t i = 0U; i < no; i++) {
                SpTIRInst *q = &out[i];
                if (q->dst != SP_TIR_NO_VALUE) q->dst = rm[q->dst];
                if (q->a != SP_TIR_NO_VALUE) q->a = rm[q->a];
                if (q->b != SP_TIR_NO_VALUE) q->b = rm[q->b];
                if (q->op == SP_TIR_ASTORE || q->op == SP_TIR_FSTORE) q->aux = rm[q->aux];
                if (q->op == SP_TIR_PHI && q->a == 0U) { free(rm); goto done; }
            }
            {
                SpTIRType *nt = (SpTIRType *)calloc(ir->type_capacity + extra + 2U, sizeof *nt);
                if (!nt) { free(rm); goto done; }
                for (SpTIRValue v = 1U; v < ir->nvalues + 1U + (SpTIRValue)extra; v++) if (rm[v] != 0U && v <= ir->nvalues) nt[rm[v]] = types[v];
                for (size_t i = 0U; i < no; i++) (void)i;
                /* types of the new values come from the instructions themselves */
                for (size_t i = 0U; i < no; i++) if (out[i].dst != SP_TIR_NO_VALUE) nt[out[i].dst] = out[i].type;
                free(ir->value_types);
                ir->value_types = nt;
                ir->type_capacity += extra + 2U;
            }
            free(rm);
        }
        if (no > (size_t)SP_TIR_MAX_INST) goto done;
        free(ir->inst);
        ir->inst = out; out = NULL;
        ir->count = no;
        ir->capacity = n + extra;
        ir->nvalues = next;
        rc = rewrites;
    }
done:
    free(w); free(cand); free(drop); free(dep); free(phibit); free(cv); free(isk); free(rep); free(remap); free(defi); free(out); free(types);
    return rc;
}
static int tir_const_in_range(const SpTraceIR *ir, SpTIRValue v);
/* 32-bit words again, from the other end: where only the low 32 bits of a value count (a shift, xor, and, or that is cut to 32 bits later),
 * cutting its operand to 32 bits first is left out; and of `cut(x) ^ cut(y)` one cut remains: `cut(x ^ y)`. */
void sp_tir_low32(SpTraceIR *ir) {
    const size_t n = ir->count, nv = (size_t)ir->nvalues + 1U;
    uint8_t *const full = (uint8_t *)calloc(nv, 1U), *const uses = (uint8_t *)calloc(nv, 1U);
    size_t *const def = (size_t *)calloc(nv, sizeof *def);
    size_t cuts = 0U;
    if (full == NULL || uses == NULL || def == NULL) goto done;
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->dst != SP_TIR_NO_VALUE && in->dst < nv) def[in->dst] = i;
        if (in->op == SP_TIR_ISHR && in->aux == 2U) cuts++;
        if (in->op == SP_TIR_PHI && in->a < nv && in->b < nv) full[in->a] = full[in->b] = 1U;   /* the next turn looks at all of it, and so does whoever goes on after the loop */
    }
    if (cuts < 2U) goto done;
#define TIR_LOW_MASK(v) ((v) < nv && ir->inst[def[v]].op == SP_TIR_CONST_I64 && ir->inst[def[v]].dst == (v) && ir->inst[def[v]].imm <= UINT64_C(0xFFFFFFFF))
    for (size_t i = n; i-- > 0U; ) {
        SpTIRInst *const in = &ir->inst[i];
        int fa = 1, fb = 1;   /* is more than the low half of each operand looked at? */
        switch (in->op) {
        case SP_TIR_ISHR: if (in->aux != 0U) fa = 0; break;
        case SP_TIR_ISHL: if (in->aux == 0U && tir_const_in_range(ir, in->b)) fa = full[in->dst]; break;
        case SP_TIR_IAND: fa = full[in->dst] && !TIR_LOW_MASK(in->b); fb = full[in->dst] && !TIR_LOW_MASK(in->a); break;
        case SP_TIR_IOR: case SP_TIR_IXOR: fa = fb = full[in->dst]; break;
        default: break;
        }
        for (unsigned side = 0U; side < 2U; side++) {
            SpTIRValue *const v = side ? &in->b : &in->a;
            if (*v == SP_TIR_NO_VALUE || *v >= nv) continue;
            if (side ? fb : fa) { full[*v] = 1U; continue; }
            for (;;) {
                const SpTIRInst *const d = &ir->inst[def[*v]];
                if (d->dst != *v || in->op == SP_TIR_PHI) break;
                if (d->op == SP_TIR_ISHR && d->aux == 2U) *v = d->a;
                else if (d->op == SP_TIR_IAND && ir->inst[def[d->b]].op == SP_TIR_CONST_I64 && ir->inst[def[d->b]].imm == UINT64_C(0xFFFFFFFF)) *v = d->a;
                else break;
            }
        }
        if ((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && in->aux < nv) full[in->aux] = 1U;
    }
#undef TIR_LOW_MASK
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->a != SP_TIR_NO_VALUE && in->a < nv && uses[in->a] < 255U) uses[in->a]++;
        if (in->b != SP_TIR_NO_VALUE && in->b < nv && uses[in->b] < 255U) uses[in->b]++;
        if ((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && in->aux < nv) uses[in->aux] = 255U;
    }
    for (size_t i = 0U; i < n; i++) {
        SpTIRInst *const in = &ir->inst[i];
        if ((in->op != SP_TIR_IXOR && in->op != SP_TIR_IOR && in->op != SP_TIR_IAND) || in->a >= nv || in->b >= nv || in->a == in->b) continue;
        SpTIRInst *x = &ir->inst[def[in->a]], *y = &ir->inst[def[in->b]];
        if (x->op != SP_TIR_ISHR || x->aux != 2U || y->op != SP_TIR_ISHR || y->aux != 2U || x->dst != in->a || y->dst != in->b) continue;
        if (def[in->a] > def[in->b]) { SpTIRInst *const t = x; x = y; y = t; }
        if (uses[y->dst] != 1U) continue;
        const SpTIRInst cut = *y;
        y->op = in->op; y->aux = in->aux; y->imm = in->imm; y->b = x->a;   /* the later cut's place gets the operation, the operation's the cut */
        in->op = cut.op; in->aux = cut.aux; in->imm = cut.imm; in->a = y->dst; in->b = cut.b;
    }
done:
    free(full); free(uses); free(def);
}
#pragma GCC diagnostic pop

/* `a[i] += x`: the read has already checked the index and the kind of the array, and nothing in the iteration changes either (every store
 * into an array keeps its type and length, or this does nothing). Returns the number of stores relieved of a check. */
int sp_tir_elide_store_checks(SpTraceIR *ir) {
    int found = 0;
    for (size_t i = 0U; i < ir->count; i++) if (ir->inst[i].op == SP_TIR_ASTORE && (ir->inst[i].imm & 0x1003U) != 2U) return 0;
    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst *st = &ir->inst[i];
        uint64_t tag;
        if (st->op != SP_TIR_ASTORE || (st->imm & (TIR_ST_RANGE | TIR_ST_TAG)) == (TIR_ST_RANGE | TIR_ST_TAG)) continue;
        tag = st->type == SP_TIR_T_F64 ? 3U : st->type == SP_TIR_T_I64 ? 2U : st->type == SP_TIR_T_BOOL ? 1U : 0U;
        for (size_t k = 0U; k < i; k++) {
            const SpTIRInst *ld = &ir->inst[k];
            if (ld->op != SP_TIR_ALOAD || (ld->aux & 8U) || ld->a != st->a) continue;
            if (ld->b == st->b) { if (!(st->imm & TIR_ST_RANGE)) found++; st->imm |= TIR_ST_RANGE; }
            if ((ld->aux & 4U) && ld->imm == tag) { if (!(st->imm & TIR_ST_TAG)) found++; st->imm |= TIR_ST_TAG; }
        }
    }
    return found;
}

int sp_tir_elide_bounds(SpTraceIR *ir) {
    size_t fc = ir->count, n = ir->count, found = 0U;
    SpTIRValue arrays[8], cur, stop;
    unsigned narr = 0U;
    const SpTIRInst *test, *add = NULL;
    for (size_t i = 0U; i + 1U < n; i++) {
        const SpTIROp o = ir->inst[i].op;
        if (o >= SP_TIR_ICMP_EQ && o <= SP_TIR_ICMP_GE && !(ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && (ir->inst[i + 1U].imm & SP_TIR_GUARD_ENTRY))) { fc = i; break; }
    }
    if (fc >= n - 1U) return 0;
    test = &ir->inst[fc];
    if (test->op != SP_TIR_ICMP_LT || ir->inst[fc + 1U].op != SP_TIR_GUARD_TRUE || (ir->inst[fc + 1U].imm & SP_TIR_GUARD_INVERT)) return 0;
    cur = test->a; stop = test->b;
    for (size_t i = 0U; i < n; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->op == SP_TIR_PHI && in->dst == cur) {
            for (size_t k = 0U; k < n; k++) if (ir->inst[k].dst == in->b) add = &ir->inst[k];
            if (in->type != SP_TIR_T_I64 || add == NULL || add->op != SP_TIR_IADD || add->aux != 1U || add->a != cur) return 0;
            for (size_t k = 0U; k < n; k++) if (ir->inst[k].dst == add->b && (ir->inst[k].op != SP_TIR_CONST_I64 || ir->inst[k].imm != 1U)) return 0;
        }
    }
    if (add == NULL) return 0;
    for (size_t i = fc + 2U; i < n; i++) {
        SpTIRInst *in = &ir->inst[i];
        int invariant = 0;
        const int is_st = in->op == SP_TIR_ASTORE && (in->imm & 3U) == 2U && !(in->imm & TIR_ST_RANGE);   /* a store into a packed array (same proof) */
        if (!((in->op == SP_TIR_ALOAD && !(in->aux & 9U)) || is_st) || in->b != cur) continue;
        for (size_t k = 0U; k < fc && !invariant; k++) {
            const SpTIRInst *d = &ir->inst[k];
            if (d->dst != in->a) continue;
            invariant = (d->op == SP_TIR_PHI && d->b == d->dst) || d->op == SP_TIR_ALOAD;
        }
        if (!invariant) continue;
        if (is_st) in->imm |= TIR_ST_RANGE; else in->aux |= 1U;
        found++;
        {
            unsigned u;
            for (u = 0U; u < narr && arrays[u] != in->a; u++) {}
            if (u == narr) { if (narr == 8U) return -1; arrays[narr++] = in->a; }
        }
    }
    if (found == 0U) return 0;
    if (!tir_reserve(ir, (size_t)narr + 1U)) return -1;
    memmove(&ir->inst[fc + narr + 1U], &ir->inst[fc], (n - fc) * sizeof ir->inst[0]);
    for (unsigned u = 0U; u < narr; u++) {
        SpTIRInst g;
        memset(&g, 0, sizeof g);
        g.op = SP_TIR_CGUARD; g.type = SP_TIR_T_REF; g.a = arrays[u]; g.b = stop; g.aux = 2U;
        ir->inst[fc + u] = g;
    }
    {
        SpTIRInst g;
        memset(&g, 0, sizeof g);
        g.op = SP_TIR_CGUARD; g.type = SP_TIR_T_I64; g.a = cur; g.b = SP_TIR_NO_VALUE; g.aux = 3U;
        ir->inst[fc + narr] = g;
    }
    ir->count = n + (size_t)narr + 1U;
    return (int)found;
}

/* Element tags that the array's own note settles: in a trace that stores into no array at all, a read from a loop-invariant array
 * needs no per-element type check once the array's note (Obj.xt) has been checked on entry. Marks such loads (aux bit 1) and
 * inserts the entry guards (CGUARD aux 4, imm = tag) before the first loop test. Returns the number of loads relieved. */
int sp_tir_elide_tags(SpTraceIR *ir) {
    size_t fc = ir->count, n = ir->count, found = 0U;
    SpTIRValue arrays[8];
    uint8_t tags[8];
    unsigned narr = 0U;
    /* a trace whose only array writes are stores into packed arrays (each keeps its array's note) leaves every note as it was */
    for (size_t i = 0U; i < n; i++) if (ir->inst[i].op == SP_TIR_ASTORE && (ir->inst[i].imm & 3U) != 2U) return 0;
    for (size_t i = 0U; i + 1U < n; i++) {
        const SpTIROp o = ir->inst[i].op;
        if (o >= SP_TIR_ICMP_EQ && o <= SP_TIR_ICMP_GE && !(ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && (ir->inst[i + 1U].imm & SP_TIR_GUARD_ENTRY))) { fc = i; break; }
    }
    if (fc >= n - 1U) return 0;
    for (size_t i = fc + 2U; i < n; i++) {
        SpTIRInst *in = &ir->inst[i];
        int invariant = 0;
        if (in->op == SP_TIR_ASTORE) {
            uint8_t stag;
            if (in->imm & TIR_ST_TAG) continue;
            if (in->type == SP_TIR_T_F64) stag = 3U; else if (in->type == SP_TIR_T_I64) stag = 2U; else if (in->type == SP_TIR_T_BOOL) stag = 1U; else continue;
            for (size_t k = 0U; k < fc && !invariant; k++) {
                const SpTIRInst *d = &ir->inst[k];
                if (d->dst != in->a) continue;
                invariant = (d->op == SP_TIR_PHI && d->b == d->dst && d->aux == 0U) || d->op == SP_TIR_ALOAD;
            }
            if (!invariant) continue;
            {
                unsigned u;
                for (u = 0U; u < narr && !(arrays[u] == in->a && tags[u] == stag); u++) {}
                if (u == narr) { if (narr == 8U) continue; arrays[narr] = in->a; tags[narr] = stag; narr++; }
            }
            in->imm |= TIR_ST_TAG;
            found++;
            continue;
        }
        if (in->op != SP_TIR_ALOAD || (in->aux & 10U)) continue;
        /* a numeric note means a packed array: it cannot vouch for a load that reads boxed elements (numbers in an array that also held something else) */
        if (!(in->aux & 4U) && in->imm <= 3U) continue;
        for (size_t k = 0U; k < fc && !invariant; k++) {
            const SpTIRInst *d = &ir->inst[k];
            if (d->dst != in->a) continue;
            invariant = (d->op == SP_TIR_PHI && d->b == d->dst && d->aux == 0U) || d->op == SP_TIR_ALOAD;
        }
        if (!invariant) continue;
        {
            unsigned u;
            for (u = 0U; u < narr && !(arrays[u] == in->a && tags[u] == (uint8_t)in->imm); u++) {}
            if (u == narr) { if (narr == 8U) continue; arrays[narr] = in->a; tags[narr] = (uint8_t)in->imm; narr++; }
        }
        in->aux |= 2U;
        found++;
    }
    if (found == 0U) return 0;
    if (!tir_reserve(ir, (size_t)narr)) return -1;
    memmove(&ir->inst[fc + narr], &ir->inst[fc], (n - fc) * sizeof ir->inst[0]);
    for (unsigned u = 0U; u < narr; u++) {
        SpTIRInst g;
        memset(&g, 0, sizeof g);
        g.op = SP_TIR_CGUARD; g.type = SP_TIR_T_REF; g.a = arrays[u]; g.aux = 4U; g.imm = tags[u];
        ir->inst[fc + u] = g;
    }
    ir->count = n + narr;
    return (int)found;
}

int sp_tir_emit_sload(SpTraceIR *ir, SpTIRValue string, SpTIRValue index, SpTIRValue *out) {
    SpTIRType ts, ti;
    if (!tir_value_type(ir, string, &ts) || ts != SP_TIR_T_REF || !tir_value_type(ir, index, &ti) || ti != SP_TIR_T_I64) return 0;
    return tir_append(ir, SP_TIR_SLOAD, SP_TIR_T_I64, string, index, 0U, 0U, 1, out);
}
int sp_tir_emit_ffcall(SpTraceIR *ir, SpTIRType type, uint64_t fn, unsigned aux, SpTIRValue a, SpTIRValue b, SpTIRValue *out) {
    SpTIRType t;
    const unsigned argc = aux & 3U;
    if (aux & SP_TIR_FF_CALL) {
        if ((type != SP_TIR_T_I64 && type != SP_TIR_T_REF && !(type == SP_TIR_T_F64 && (aux & SP_TIR_FF_RES) != 0U)) || argc < 1U || argc > 2U || fn == 0U || !tir_value_type(ir, a, &t) || (t == SP_TIR_T_F64) != ((aux & 4U) != 0U) || t == SP_TIR_T_BOOL ||
            (argc == 2U && (!tir_value_type(ir, b, &t) || (t == SP_TIR_T_F64) != ((aux & 8U) != 0U) || t == SP_TIR_T_BOOL))) return 0;
        return tir_append(ir, SP_TIR_FFCALL, type, a, argc == 2U ? b : SP_TIR_NO_VALUE, aux, fn, 1, out);
    }
    if ((type != SP_TIR_T_I64 && type != SP_TIR_T_F64) || (argc != 1U && argc != 2U) || (fn == 0U && (aux & SP_TIR_FF_RANGE) == 0U) ||
        !tir_value_type(ir, a, &t) || t != ((aux & SP_TIR_FF_REF) ? SP_TIR_T_REF : (aux & 4U) ? SP_TIR_T_F64 : SP_TIR_T_I64)) return 0;
    if (argc == 2U && (!tir_value_type(ir, b, &t) || t != ((aux & SP_TIR_FF_REF) ? SP_TIR_T_REF : (aux & 8U) ? SP_TIR_T_F64 : SP_TIR_T_I64))) return 0;
    return tir_append(ir, SP_TIR_FFCALL, type, a, argc == 2U ? b : SP_TIR_NO_VALUE, aux, fn, 1, out);
}
int sp_tir_emit_leafcall(SpTraceIR *ir, SpTIRType type, uint64_t fn, SpTIRValue a, SpTIRValue b, unsigned argc, SpTIRValue *out) {
    SpTIRType t;
    if ((type != SP_TIR_T_I64 && type != SP_TIR_T_BOOL) || (argc != 1U && argc != 2U) || fn == 0U ||
        !tir_value_type(ir, a, &t) || t != SP_TIR_T_I64) return 0;
    if (argc == 2U && (!tir_value_type(ir, b, &t) || t != SP_TIR_T_I64)) return 0;
    return tir_append(ir, SP_TIR_LEAFCALL, type, a, argc == 2U ? b : SP_TIR_NO_VALUE, argc, fn, 1, out);
}
int sp_tir_emit_ucell(SpTraceIR *ir, SpTIRValue fn, uint32_t idx, SpTIRValue *out) {
    SpTIRType t;
    if (fn != SP_TIR_NO_VALUE && (!tir_value_type(ir, fn, &t) || t != SP_TIR_T_REF)) return 0;   /* no fn: the loop's own function */
    return tir_append(ir, SP_TIR_UCELL, SP_TIR_T_REF, fn, SP_TIR_NO_VALUE, idx, 0U, 1, out);
}
int sp_tir_emit_tlen(SpTraceIR *ir, SpTIRValue table, SpTIRValue *out) {
    SpTIRType t;
    if (!tir_value_type(ir, table, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_UCELL, SP_TIR_T_I64, table, SP_TIR_NO_VALUE, 0U, 1U, 1, out);
}
int sp_tir_emit_tentry(SpTraceIR *ir, SpTIRValue table, SpTIRValue at, SpTIRValue *out) {
    SpTIRType t, k;
    if (!tir_value_type(ir, table, &t) || t != SP_TIR_T_REF || !tir_value_type(ir, at, &k) || k != SP_TIR_T_I64) return 0;
    return tir_append(ir, SP_TIR_UCELL, SP_TIR_T_REF, table, at, 0U, TIR_TAB_ENTRY, 1, out);
}
int sp_tir_emit_tcount(SpTraceIR *ir, SpTIRValue table, SpTIRValue *out) {
    SpTIRType t;
    if (!tir_value_type(ir, table, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_ALEN, SP_TIR_T_I64, table, SP_TIR_NO_VALUE, 1U, 0U, 1, out);
}
int sp_tir_emit_tcheck(SpTraceIR *ir, SpTIRValue table, uint64_t imm, SpTIRValue *out) {
    SpTIRType t;
    if (!tir_value_type(ir, table, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_UCELL, (imm & 7U) == TIR_TAB_LACKS || imm == TIR_TAB_VERSION ? SP_TIR_T_I64 : SP_TIR_T_REF, table, SP_TIR_NO_VALUE, 0U, imm, 1, out);
}
int sp_tir_emit_tents(SpTraceIR *ir, SpTIRValue table, uint32_t entry, uint64_t key, SpTIRValue *out) {
    SpTIRType t;
    if (key == 0U || !tir_value_type(ir, table, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_UCELL, SP_TIR_T_REF, table, SP_TIR_NO_VALUE, entry, key, 1, out);
}
int sp_tir_emit_rguard(SpTraceIR *ir, SpTIRValue ref, uint64_t ptr) {
    SpTIRType t;
    if (!tir_value_type(ir, ref, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_CGUARD, SP_TIR_T_REF, ref, SP_TIR_NO_VALUE, 1U, ptr, 0, NULL);
}
int sp_tir_emit_pguard(SpTraceIR *ir, SpTIRValue fn, uint64_t proto) {
    SpTIRType t;
    if (!tir_value_type(ir, fn, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_CGUARD, SP_TIR_T_REF, fn, SP_TIR_NO_VALUE, 6U, proto, 0, NULL);
}
/* deoptimise unless the table holds consecutive integer keys from `first` on and has no index (table_run): reads under integer keys (ALOAD, aux bit 7) then need
 * the bounds and the type of the value */
int sp_tir_emit_runguard(SpTraceIR *ir, SpTIRValue table, int64_t first) {
    SpTIRType t;
    if (!tir_value_type(ir, table, &t) || t != SP_TIR_T_REF || first < 0 || first > 127) return 0;
    return tir_append(ir, SP_TIR_CGUARD, SP_TIR_T_REF, table, SP_TIR_NO_VALUE, 7U, (uint64_t)first, 0, NULL);
}
/* deoptimise unless the table holds consecutive integer keys or nothing: it has no names, so it is none of the tables read under a name (x86) */
int sp_tir_emit_listguard(SpTraceIR *ir, SpTIRValue table) {
    SpTIRType t;
    if (!tir_value_type(ir, table, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_CGUARD, SP_TIR_T_REF, table, SP_TIR_NO_VALUE, 12U, 0U, 0, NULL);
}
/* deoptimise when the table has a metatable */
int sp_tir_emit_nometa(SpTraceIR *ir, SpTIRValue table) {
    SpTIRType t;
    if (!tir_value_type(ir, table, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_CGUARD, SP_TIR_T_REF, table, SP_TIR_NO_VALUE, 8U, 0U, 0, NULL);
}
/* deoptimise unless references a and b differ (two objects the trace treats as distinct: their fields cannot alias) */
int sp_tir_emit_neguard(SpTraceIR *ir, SpTIRValue a, SpTIRValue b) {
    SpTIRType ta, tb;
    if (!tir_value_type(ir, a, &ta) || ta != SP_TIR_T_REF || !tir_value_type(ir, b, &tb) || tb != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_CGUARD, SP_TIR_T_REF, a, b, 5U, 0U, 0, NULL);
}
/* the other way round: deoptimise unless a and b are one object */
int sp_tir_emit_eqguard(SpTraceIR *ir, SpTIRValue a, SpTIRValue b) {
    if (!sp_tir_emit_neguard(ir, a, b)) return 0;
    ir->inst[ir->count - 1U].imm = 1U;
    return 1;
}
int sp_tir_emit_cguard(SpTraceIR *ir, SpTIRValue object, uint64_t cls) {
    SpTIRType t;
    if (!tir_value_type(ir, object, &t) || t != SP_TIR_T_REF) return 0;
    return tir_append(ir, SP_TIR_CGUARD, SP_TIR_T_REF, object, SP_TIR_NO_VALUE, 0U, cls, 0, NULL);
}

int sp_tir_emit_loop(SpTraceIR *ir) {
    return tir_append(ir, SP_TIR_LOOP, SP_TIR_T_REF, SP_TIR_NO_VALUE,
                      SP_TIR_NO_VALUE, 0U, 0U, 0, NULL);
}

int sp_tir_emit_return(SpTraceIR *ir, SpTIRValue value) {
    SpTIRType type;
    if (!tir_value_type(ir, value, &type)) return 0;
    return tir_append(ir, SP_TIR_RETURN, type, value, SP_TIR_NO_VALUE,
                      0U, 0U, 0, NULL);
}

static int tir_value_defined_before(const size_t *defs, uint32_t value,
                                    size_t pc, size_t nvalues) {
    return value != SP_TIR_NO_VALUE && (size_t)value <= nvalues &&
           defs[value] != SIZE_MAX && defs[value] < pc;
}

static int tir_fail(char *message, size_t message_size, const char *text) {
    tir_error(message, message_size, text);
    return 0;
}

int sp_tir_verify(const SpTraceIR *ir, char *message, size_t message_size) {
    size_t *defs = NULL;
    SpTIRType *types = NULL;
    size_t ndefs = 0U;
    int body_started = 0;
    int terminated = 0;
    int ok = 0;

    if (message != NULL && message_size != 0U) message[0] = '\0';
    if (ir == NULL || ir->inst == NULL || ir->count == 0U ||
        ir->count > (size_t)SP_TIR_MAX_INST || ir->count > ir->capacity ||
        (ir->nvalues != 0U && (ir->value_types == NULL ||
         (size_t)ir->nvalues >= ir->type_capacity))) {
        return tir_fail(message, message_size, "empty, malformed, or oversized IR storage");
    }
    if ((size_t)ir->nvalues > ir->count) {
        return tir_fail(message, message_size, "SSA value count exceeds instruction count");
    }
    defs = (size_t *)malloc(((size_t)ir->nvalues + 1U) * sizeof *defs);
    types = (SpTIRType *)malloc(((size_t)ir->nvalues + 1U) * sizeof *types);
    if (defs == NULL || types == NULL) {
        tir_error(message, message_size, "out of memory while verifying IR");
        goto done;
    }
    for (size_t i = 0U; i <= (size_t)ir->nvalues; i++) defs[i] = SIZE_MAX;

    /* First pass: unique SSA definitions, valid opcodes/types, PHI prefix, terminator. */
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        int has_result = in->op != SP_TIR_GUARD_TRUE && in->op != SP_TIR_ASTORE && in->op != SP_TIR_FSTORE &&
                         in->op != SP_TIR_CGUARD && in->op != SP_TIR_VFIELD && in->op != SP_TIR_STLOC && in->op != SP_TIR_LOOP && in->op != SP_TIR_RETURN;
        if (terminated) {
            tir_error(message, message_size, "instruction appears after terminator");
            goto done;
        }
        if (in->op < SP_TIR_PARAM || in->op > SP_TIR_RETURN || !tir_valid_type(in->type)) {
            tir_error(message, message_size, "invalid opcode or result type");
            goto done;
        }
        if (in->op == SP_TIR_PHI) {
            if (body_started) {
                tir_error(message, message_size, "PHI appears after trace body begins");
                goto done;
            }
        } else if (in->op != SP_TIR_PARAM && in->op != SP_TIR_CONST_I64 &&
                   in->op != SP_TIR_CONST_F64 && in->op != SP_TIR_CONST_BOOL && in->op != SP_TIR_CONST_REF) {
            body_started = 1;
        }
        if (has_result) {
            if (in->dst == SP_TIR_NO_VALUE || (size_t)in->dst > (size_t)ir->nvalues ||
                (size_t)in->dst != ndefs + 1U || defs[in->dst] != SIZE_MAX) {
                tir_error(message, message_size, "missing, duplicate, or non-sequential SSA definition");
                goto done;
            }
            defs[in->dst] = i;
            types[in->dst] = in->type;
            ndefs++;
        } else if (in->dst != SP_TIR_NO_VALUE) {
            tir_error(message, message_size, "non-value instruction has an SSA destination");
            goto done;
        }
        if (in->op == SP_TIR_LOOP || in->op == SP_TIR_RETURN) terminated = 1;
    }
    if (!terminated) {
        tir_error(message, message_size, "trace has no loop or return terminator");
        goto done;
    }
    if (ndefs != (size_t)ir->nvalues) {
        tir_error(message, message_size, "SSA value count does not match definitions");
        goto done;
    }
    for (uint32_t value = 1U; value <= ir->nvalues; value++) {
        if (ir->value_types[value] != types[value]) {
            tir_error(message, message_size, "SSA type table disagrees with definitions");
            goto done;
        }
    }

    /* Second pass: validate operands and ensure non-PHI uses are dominated in trace order. */
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        SpTIRType expected = in->type;
        switch (in->op) {
        case SP_TIR_PARAM:
            if ((in->aux & 0x40000000U) != 0U && in->type != SP_TIR_T_REF && tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) &&
                types[in->a] == SP_TIR_T_REF && tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) && types[in->b] == SP_TIR_T_I64) break;   /* a[b - 1] at entry */
            if (in->a != SP_TIR_NO_VALUE && in->type != SP_TIR_T_REF && in->b == SP_TIR_NO_VALUE &&
                tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) && types[in->a] == SP_TIR_T_REF) break;   /* a field of a sunk object */
            if (in->a != SP_TIR_NO_VALUE || in->b != SP_TIR_NO_VALUE ||
                (in->type == SP_TIR_T_REF ? in->aux > SP_TIR_RUNTIME_TYPE_MAX : in->aux != 0U)) {
                tir_error(message, message_size, "malformed parameter instruction");
                goto done;
            }
            break;
        case SP_TIR_CONST_I64:
            if (expected != SP_TIR_T_I64 || in->a != SP_TIR_NO_VALUE ||
                in->b != SP_TIR_NO_VALUE || in->aux != 0U) {
                tir_error(message, message_size, "malformed i64 constant");
                goto done;
            }
            break;
        case SP_TIR_CONST_F64:
            if (expected != SP_TIR_T_F64 || in->a != SP_TIR_NO_VALUE ||
                in->b != SP_TIR_NO_VALUE || in->aux != 0U) {
                tir_error(message, message_size, "malformed f64 constant");
                goto done;
            }
            break;
        case SP_TIR_CONST_REF:
            if (expected != SP_TIR_T_REF || in->a != SP_TIR_NO_VALUE || in->b != SP_TIR_NO_VALUE || in->aux > SP_TIR_RUNTIME_TYPE_MAX) {
                tir_error(message, message_size, "malformed object constant");
                goto done;
            }
            break;
        case SP_TIR_CONST_BOOL:
            if (expected != SP_TIR_T_BOOL || in->a != SP_TIR_NO_VALUE ||
                in->b != SP_TIR_NO_VALUE || in->aux != 0U || in->imm > 1U) {
                tir_error(message, message_size, "malformed boolean constant");
                goto done;
            }
            break;
        case SP_TIR_PHI:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                in->b == SP_TIR_NO_VALUE || (size_t)in->b > (size_t)ir->nvalues ||
                defs[in->b] == SIZE_MAX ||
                (defs[in->b] < i && ir->inst[defs[in->b]].op != SP_TIR_PHI) ||
                types[in->a] != expected || types[in->b] != expected) {
                tir_error(message, message_size, "invalid PHI entry/back-edge inputs");
                goto done;
            }
            break;
        case SP_TIR_IADD:
        case SP_TIR_ISUB:
        case SP_TIR_IMUL:
        case SP_TIR_IDIV:
        case SP_TIR_IMOD:
        case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: case SP_TIR_ISHL: case SP_TIR_ISHR:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                !tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_I64 || types[in->b] != SP_TIR_T_I64 ||
                expected != SP_TIR_T_I64) {
                tir_error(message, message_size, "invalid integer binary operands");
                goto done;
            }
            break;
        case SP_TIR_FADD:
        case SP_TIR_FSUB:
        case SP_TIR_FMUL:
        case SP_TIR_FDIV:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                !tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_F64 || types[in->b] != SP_TIR_T_F64 ||
                expected != SP_TIR_T_F64) {
                tir_error(message, message_size, "invalid floating-point binary operands");
                goto done;
            }
            break;
        case SP_TIR_INEG:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_I64 || expected != SP_TIR_T_I64) {
                tir_error(message, message_size, "invalid integer unary operand");
                goto done;
            }
            break;
        case SP_TIR_FNEG:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_F64 || expected != SP_TIR_T_F64) {
                tir_error(message, message_size, "invalid floating-point unary operand");
                goto done;
            }
            break;
        case SP_TIR_ALEN:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_REF || expected != SP_TIR_T_I64) {
                tir_error(message, message_size, "invalid array length operand");
                goto done;
            }
            break;
        case SP_TIR_FCALL1:
        case SP_TIR_FSQRT:
        case SP_TIR_FABS:
        case SP_TIR_FFLOOR:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_F64 || expected != (in->op == SP_TIR_FFLOOR ? SP_TIR_T_I64 : SP_TIR_T_F64)) {
                tir_error(message, message_size, "invalid float function operand");
                goto done;
            }
            break;
        case SP_TIR_B2I:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_BOOL || expected != SP_TIR_T_I64) {
                tir_error(message, message_size, "invalid bool-to-int operand");
                goto done;
            }
            break;
        case SP_TIR_I2F:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_I64 || expected != SP_TIR_T_F64) {
                tir_error(message, message_size, "invalid int-to-float operand");
                goto done;
            }
            break;
        case SP_TIR_ICMP_EQ:
        case SP_TIR_ICMP_NE:
        case SP_TIR_ICMP_LT:
        case SP_TIR_ICMP_LE:
        case SP_TIR_ICMP_GT:
        case SP_TIR_ICMP_GE:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                !tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_I64 || types[in->b] != SP_TIR_T_I64 ||
                expected != SP_TIR_T_BOOL) {
                tir_error(message, message_size, "invalid integer comparison operands");
                goto done;
            }
            break;
        case SP_TIR_FCMP_EQ:
        case SP_TIR_FCMP_NE:
        case SP_TIR_FCMP_LT:
        case SP_TIR_FCMP_LE:
        case SP_TIR_FCMP_GT:
        case SP_TIR_FCMP_GE:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                !tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_F64 || types[in->b] != SP_TIR_T_F64 ||
                expected != SP_TIR_T_BOOL) {
                tir_error(message, message_size, "invalid floating-point comparison operands");
                goto done;
            }
            break;
        case SP_TIR_GUARD_TRUE:
            if (expected != SP_TIR_T_BOOL ||
                !tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                types[in->a] != SP_TIR_T_BOOL || in->aux == SP_TIR_NO_EXIT ||
                in->imm > (uint64_t)(SP_TIR_GUARD_DEOPT | SP_TIR_GUARD_INVERT | SP_TIR_GUARD_ENTRY | SP_TIR_GUARD_PRED | SP_TIR_GUARD_LEAVE)) {
                tir_error(message, message_size, "invalid guard condition or side-exit id");
                goto done;
            }
            break;
        case SP_TIR_ALOAD:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != SP_TIR_T_REF ||
                (!(in->b == SP_TIR_NO_VALUE && (in->aux & TIR_AL_BASE)) &&
                 (!tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || types[in->b] != ((in->aux & 64U) ? SP_TIR_T_REF : SP_TIR_T_I64))) ||
                in->imm > 255U) {
                tir_error(message, message_size, "invalid array load operands");
                goto done;
            }
            break;
        case SP_TIR_NEWINST:
            break;
        case SP_TIR_VFIELD:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != SP_TIR_T_REF ||
                in->b == SP_TIR_NO_VALUE || (size_t)in->b > (size_t)ir->nvalues || defs[in->b] == SIZE_MAX) {
                tir_error(message, message_size, "invalid sunk-object field");
                goto done;
            }
            break;
        case SP_TIR_SLOAD:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != SP_TIR_T_REF ||
                !tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || types[in->b] != SP_TIR_T_I64 || expected != SP_TIR_T_I64) {
                tir_error(message, message_size, "invalid string load operands");
                goto done;
            }
            break;
        case SP_TIR_LEAFCALL:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != SP_TIR_T_I64 ||
                (in->aux == 2U && (!tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || types[in->b] != SP_TIR_T_I64)) ||
                (in->aux != 1U && in->aux != 2U) || (expected != SP_TIR_T_I64 && expected != SP_TIR_T_BOOL)) {
                tir_error(message, message_size, "invalid leaf call operands");
                goto done;
            }
            break;
        case SP_TIR_FFCALL:
            if (in->aux & SP_TIR_FF_CALL) {
                if ((in->aux & 3U) < 1U || (in->aux & 3U) > 2U || in->imm == 0U || (expected != SP_TIR_T_I64 && expected != SP_TIR_T_REF && !(expected == SP_TIR_T_F64 && (in->aux & SP_TIR_FF_RES) != 0U)) ||
                    !tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || (types[in->a] == SP_TIR_T_F64) != ((in->aux & 4U) != 0U) || types[in->a] == SP_TIR_T_BOOL ||
                    ((in->aux & 3U) == 2U && (!tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || (types[in->b] == SP_TIR_T_F64) != ((in->aux & 8U) != 0U) || types[in->b] == SP_TIR_T_BOOL))) {
                    tir_error(message, message_size, "invalid library call operands");
                    goto done;
                }
                break;
            }
            if ((in->aux & 3U) < 1U || (in->aux & 3U) > 2U ||
                !tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != ((in->aux & SP_TIR_FF_REF) ? SP_TIR_T_REF : (in->aux & 4U) ? SP_TIR_T_F64 : SP_TIR_T_I64) ||
                ((in->aux & 3U) == 2U && (!tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || types[in->b] != ((in->aux & SP_TIR_FF_REF) ? SP_TIR_T_REF : (in->aux & 8U) ? SP_TIR_T_F64 : SP_TIR_T_I64))) ||
                (expected != SP_TIR_T_I64 && expected != SP_TIR_T_F64) || (in->imm == 0U && !SP_TIR_FF_INLINE(in))) {
                tir_error(message, message_size, "invalid ffi call operands");
                goto done;
            }
            break;
        case SP_TIR_UCELL:
            if (in->a == SP_TIR_NO_VALUE && in->b == SP_TIR_NO_VALUE && in->imm == 0U) break;   /* of the loop's own function */
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != SP_TIR_T_REF ||
                (in->b != SP_TIR_NO_VALUE && (!tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || types[in->b] != (in->imm > 7U && (in->imm & 7U) == 0U ? SP_TIR_T_REF : SP_TIR_T_I64)))) {
                tir_error(message, message_size, "invalid upvalue operand");
                goto done;
            }
            break;
        case SP_TIR_FLOAD:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || (in->imm & TIR_RAW ? types[in->a] != SP_TIR_T_I64 : (types[in->a] != SP_TIR_T_REF || in->imm > 255U))) {
                tir_error(message, message_size, "invalid field load operands");
                goto done;
            }
            break;
        case SP_TIR_FSTORE:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != (in->imm & TIR_RAW ? SP_TIR_T_I64 : SP_TIR_T_REF) ||
                !tir_value_defined_before(defs, in->aux, i, (size_t)ir->nvalues) || types[in->aux] != in->type) {
                tir_error(message, message_size, "invalid field store operands");
                goto done;
            }
            break;
        case SP_TIR_CGUARD:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != (in->aux == 3U || in->aux == 11U ? SP_TIR_T_I64 : SP_TIR_T_REF) ||
                ((in->aux == 2U || in->aux == 9U || (in->aux == 10U && in->b != SP_TIR_NO_VALUE)) && (!tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || types[in->b] != SP_TIR_T_I64)) ||
                (in->aux == 5U && (!tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || types[in->b] != SP_TIR_T_REF))) {
                tir_error(message, message_size, "invalid class guard operand");
                goto done;
            }
            break;
        case SP_TIR_ASTORE:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) || types[in->a] != SP_TIR_T_REF ||
                (!(in->b == SP_TIR_NO_VALUE && (in->imm & 3U) == 3U && (in->imm & (TIR_ST_BASE | TIR_ST_NAME))) && (!tir_value_defined_before(defs, in->b, i, (size_t)ir->nvalues) || types[in->b] != SP_TIR_T_I64)) ||
                !tir_value_defined_before(defs, in->aux, i, (size_t)ir->nvalues) || types[in->aux] != in->type) {
                tir_error(message, message_size, "invalid array store operands");
                goto done;
            }
            break;
        case SP_TIR_LDLOC:
            if ((in->type != SP_TIR_T_I64 && in->type != SP_TIR_T_REF && in->type != SP_TIR_T_F64) || in->a == SP_TIR_NO_VALUE || in->a > ir->nvalues || types[in->a] != in->type) {
                tir_error(message, message_size, "malformed ldloc");
                goto done;
            }
            break;
        case SP_TIR_STLOC:
            if (in->a == SP_TIR_NO_VALUE || in->a > ir->nvalues || in->b == SP_TIR_NO_VALUE || in->b > ir->nvalues) {
                tir_error(message, message_size, "malformed stloc");
                goto done;
            }
            break;
        case SP_TIR_LOOP:
            if (in->type != SP_TIR_T_REF || in->a != SP_TIR_NO_VALUE ||
                in->b != SP_TIR_NO_VALUE || in->aux != 0U) {
                tir_error(message, message_size, "malformed loop terminator");
                goto done;
            }
            break;
        case SP_TIR_RETURN:
            if (!tir_value_defined_before(defs, in->a, i, (size_t)ir->nvalues) ||
                types[in->a] != expected) {
                tir_error(message, message_size, "invalid return value");
                goto done;
            }
            break;
        default:
            tir_error(message, message_size, "unknown opcode during operand validation");
            goto done;
        }
    }
    ok = 1;
    tir_error(message, message_size, "ok");

done:
    free(types);
    free(defs);
    return ok;
}

/* Checked integer helpers: folding must preserve runtime overflow/error behavior. */
static int tir_i64_add_checked(int64_t a, int64_t b, int64_t *out) {
    if ((b > 0 && a > INT64_MAX - b) ||
        (b < 0 && a < INT64_MIN - b)) return 0;
    *out = a + b;
    return 1;
}

static int tir_i64_sub_checked(int64_t a, int64_t b, int64_t *out) {
    if ((b < 0 && a > INT64_MAX + b) ||
        (b > 0 && a < INT64_MIN + b)) return 0;
    *out = a - b;
    return 1;
}

static int tir_i64_mul_checked(int64_t a, int64_t b, int64_t *out) {
    if (a == 0 || b == 0) {
        *out = 0;
        return 1;
    }
    if ((a == -1 && b == INT64_MIN) || (b == -1 && a == INT64_MIN)) return 0;
    if (a > 0) {
        if ((b > 0 && a > INT64_MAX / b) ||
            (b < 0 && b < INT64_MIN / a)) return 0;
    } else {
        if ((b > 0 && a < INT64_MIN / b) ||
            (b < 0 && a < INT64_MAX / b)) return 0;
    }
    *out = a * b;
    return 1;
}

static int tir_i64_eval_binary(SpTIROp op, int64_t a, int64_t b, int64_t *out) {
    int64_t remainder;
    switch (op) {
    case SP_TIR_IADD:
        return tir_i64_add_checked(a, b, out);
    case SP_TIR_ISUB:
        return tir_i64_sub_checked(a, b, out);
    case SP_TIR_IMUL:
        return tir_i64_mul_checked(a, b, out);
    case SP_TIR_IDIV:
        if (b == 0 || (a == INT64_MIN && b == -1)) return 0;
        *out = a / b;
        remainder = a % b;
        if (remainder != 0 && ((a < 0) != (b < 0))) (*out)--;
        return 1;
    case SP_TIR_IMOD:
        if (b == 0) return 0;
        if (b == -1) {
            *out = 0;
            return 1;
        }
        *out = a % b;
        if (*out != 0 && ((*out < 0) != (b < 0))) *out += b;
        return 1;
    case SP_TIR_IAND: *out = a & b; return 1;
    case SP_TIR_IOR: *out = a | b; return 1;
    case SP_TIR_IXOR: *out = a ^ b; return 1;
    case SP_TIR_ISHL:
        if (b < 0 || b > 63) return 0;
        *out = (int64_t)((uint64_t)a << b);
        return 1;
    case SP_TIR_ISHR:
        if (b < 0 || b > 63) return 0;
        *out = a >> b;
        return 1;
    case SP_TIR_PARAM: case SP_TIR_CONST_I64: case SP_TIR_CONST_F64:
    case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF: case SP_TIR_PHI: case SP_TIR_INEG: case SP_TIR_I2F: case SP_TIR_B2I: case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: case SP_TIR_FFLOOR: case SP_TIR_ALEN:
    case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL: case SP_TIR_FDIV:
    case SP_TIR_FNEG: case SP_TIR_ICMP_EQ: case SP_TIR_ICMP_NE:
    case SP_TIR_ICMP_LT: case SP_TIR_ICMP_LE: case SP_TIR_ICMP_GT:
    case SP_TIR_ICMP_GE: case SP_TIR_FCMP_EQ: case SP_TIR_FCMP_NE:
    case SP_TIR_FCMP_LT: case SP_TIR_FCMP_LE: case SP_TIR_FCMP_GT:
    case SP_TIR_FCMP_GE: case SP_TIR_GUARD_TRUE: case SP_TIR_ALOAD: case SP_TIR_ASTORE: case SP_TIR_FLOAD: case SP_TIR_VFIELD: case SP_TIR_SLOAD: case SP_TIR_LEAFCALL: case SP_TIR_FFCALL: case SP_TIR_UCELL: case SP_TIR_NEWINST: case SP_TIR_FSTORE: case SP_TIR_CGUARD: case SP_TIR_LDLOC: case SP_TIR_STLOC: case SP_TIR_LOOP:
    case SP_TIR_RETURN:
        return 0;
    default:
        return 0;
    }
}

static int tir_i64_eval_compare(SpTIROp op, int64_t a, int64_t b, int *out) {
    switch (op) {
    case SP_TIR_ICMP_EQ: *out = (a == b); return 1;
    case SP_TIR_ICMP_NE: *out = (a != b); return 1;
    case SP_TIR_ICMP_LT: *out = (a < b); return 1;
    case SP_TIR_ICMP_LE: *out = (a <= b); return 1;
    case SP_TIR_ICMP_GT: *out = (a > b); return 1;
    case SP_TIR_ICMP_GE: *out = (a >= b); return 1;
    case SP_TIR_PARAM: case SP_TIR_CONST_I64: case SP_TIR_CONST_F64:
    case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF: case SP_TIR_PHI: case SP_TIR_IADD:
    case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_IDIV: case SP_TIR_IMOD:
    case SP_TIR_INEG: case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL:
    case SP_TIR_FDIV: case SP_TIR_FNEG: case SP_TIR_FCMP_EQ:
    case SP_TIR_FCMP_NE: case SP_TIR_FCMP_LT: case SP_TIR_FCMP_LE:
    case SP_TIR_FCMP_GT: case SP_TIR_FCMP_GE: case SP_TIR_GUARD_TRUE:
    case SP_TIR_ALOAD: case SP_TIR_ASTORE: case SP_TIR_FLOAD: case SP_TIR_VFIELD: case SP_TIR_SLOAD: case SP_TIR_LEAFCALL: case SP_TIR_FFCALL: case SP_TIR_UCELL: case SP_TIR_NEWINST: case SP_TIR_FSTORE: case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: case SP_TIR_ISHL: case SP_TIR_ISHR: case SP_TIR_I2F: case SP_TIR_B2I: case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: case SP_TIR_FFLOOR: case SP_TIR_ALEN: case SP_TIR_CGUARD: case SP_TIR_LDLOC: case SP_TIR_STLOC: case SP_TIR_LOOP: case SP_TIR_RETURN:
        return 0;
    default: return 0;
    }
}

static int tir_i64_from_bits(uint64_t bits, int64_t *out) {
    if (out == NULL) return 0;
    memcpy(out, &bits, sizeof *out);
    return 1;
}

static void tir_rewrite_constant(SpTIRInst *in, SpTIROp op,
                                 SpTIRType type, int64_t value) {
    in->op = op;
    in->type = type;
    in->a = SP_TIR_NO_VALUE;
    in->b = SP_TIR_NO_VALUE;
    in->aux = 0U;
    in->imm = (uint64_t)value;
}

/*
 * Fold integer-only constant expressions in SSA order.  Floating-point
 * operations deliberately remain untouched to preserve NaN, signed-zero and
 * floating-environment behavior.  Operations that would raise a runtime
 * arithmetic error (division by zero or signed overflow) are not folded.
 * The pass is transactional: malformed IR or allocation/verification failure
 * leaves the caller's instruction stream unchanged.
 */
int sp_tir_constant_fold(SpTraceIR *ir, size_t *folded_count) {
    uint8_t *known = NULL;
    int64_t *constants = NULL;
    SpTIRInst *backup = NULL;
    size_t folded = 0U;
    size_t value_slots;
    char verify_message[128];
    int result = 0;

    if (folded_count != NULL) *folded_count = 0U;
    if (ir == NULL || !sp_tir_verify(ir, verify_message, sizeof verify_message)) return 0;
    value_slots = (size_t)ir->nvalues + 1U;
    if (value_slots > SIZE_MAX / sizeof *constants ||
        ir->count > SIZE_MAX / sizeof *backup) return 0;

    known = (uint8_t *)calloc(value_slots, sizeof *known);
    constants = (int64_t *)calloc(value_slots, sizeof *constants);
    backup = (SpTIRInst *)malloc(ir->count * sizeof *backup);
    if (known == NULL || constants == NULL || backup == NULL) goto done;
    memcpy(backup, ir->inst, ir->count * sizeof *backup);

    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst *in = &ir->inst[i];
        int64_t value = 0;
        int can_fold = 0;

        if (in->op == SP_TIR_CONST_I64 || in->op == SP_TIR_CONST_BOOL) {
            (void)tir_i64_from_bits(in->imm, &constants[in->dst]);
            known[in->dst] = 1U;
            continue;
        }

        if (in->op == SP_TIR_INEG && known[in->a] != 0U) {
            int64_t operand = constants[in->a];
            if (operand != INT64_MIN) {
                value = -operand;
                can_fold = 1;
            }
        } else if (tir_is_integer_binary(in->op) && !(in->op == SP_TIR_ISHR && in->aux != 0U) &&
                   known[in->a] != 0U && known[in->b] != 0U) {
            can_fold = tir_i64_eval_binary(in->op, constants[in->a],
                                           constants[in->b], &value);
        } else if (tir_is_integer_compare(in->op) &&
                   known[in->a] != 0U && known[in->b] != 0U) {
            int boolean_value = 0;
            if (tir_i64_eval_compare(in->op, constants[in->a],
                                     constants[in->b], &boolean_value)) {
                value = (int64_t)boolean_value;
                in->op = SP_TIR_CONST_BOOL;
                can_fold = 1;
            }
        }

        if (can_fold) {
            SpTIROp replacement = in->type == SP_TIR_T_BOOL ?
                                  SP_TIR_CONST_BOOL : SP_TIR_CONST_I64;
            tir_rewrite_constant(in, replacement, in->type, value);
            constants[in->dst] = value;
            known[in->dst] = 1U;
            folded++;
        }
    }

    if (!sp_tir_verify(ir, verify_message, sizeof verify_message)) {
        memcpy(ir->inst, backup, ir->count * sizeof *backup);
        goto done;
    }
    result = 1;
    if (folded_count != NULL) *folded_count = folded;

done:
    free(backup);
    free(constants);
    free(known);
    return result;
}

/*
 * Run the trace-IR scalar passes as one transaction. Constant folding is
 * followed by SSA dead-code elimination; PHI nodes (loop state that must be
 * materialized on side exit), guards, loops and returns are observable and are
 * always retained. PHI entry and back-edge operands are both marked live, then
 * all surviving SSA values are densely renumbered.
 */
/* Common subexpressions: an instruction that repeats an earlier pure one (same operation, operands, type and immediates) is dropped and its
 * result replaced by the earlier value. A failure the duplicate could have raised (overflow, a zero divisor) was already raised by the first
 * one; comparisons are left alone (the backend wants each fused with its own guard), as are loads. `dup[i]` marks dropped instructions. */
static int tir_cse_op(SpTIROp op) {
    switch (op) {
    case SP_TIR_CONST_I64: case SP_TIR_CONST_F64: case SP_TIR_IADD: case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_IDIV: case SP_TIR_IMOD:
    case SP_TIR_INEG: case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL: case SP_TIR_FDIV: case SP_TIR_FNEG: case SP_TIR_I2F: case SP_TIR_B2I:
    case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: case SP_TIR_FFLOOR: case SP_TIR_ALEN: case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: case SP_TIR_ISHL: case SP_TIR_ISHR:
        return 1;
    case SP_TIR_PARAM: case SP_TIR_CONST_BOOL: case SP_TIR_CONST_REF: case SP_TIR_PHI: case SP_TIR_ICMP_EQ: case SP_TIR_ICMP_NE: case SP_TIR_ICMP_LT:
    case SP_TIR_ICMP_LE: case SP_TIR_ICMP_GT: case SP_TIR_ICMP_GE: case SP_TIR_FCMP_EQ: case SP_TIR_FCMP_NE: case SP_TIR_FCMP_LT:
    case SP_TIR_FCMP_LE: case SP_TIR_FCMP_GT: case SP_TIR_FCMP_GE: case SP_TIR_GUARD_TRUE: case SP_TIR_ALOAD: case SP_TIR_ASTORE:
    case SP_TIR_FLOAD: case SP_TIR_FSTORE: case SP_TIR_NEWINST: case SP_TIR_SLOAD: case SP_TIR_LEAFCALL: case SP_TIR_FFCALL: case SP_TIR_UCELL:
    case SP_TIR_VFIELD: case SP_TIR_CGUARD: case SP_TIR_LDLOC: case SP_TIR_STLOC: case SP_TIR_LOOP: case SP_TIR_RETURN:
    default:
        return 0;
    }
}
static int tir_cse_commutes(SpTIROp op) {
    return op == SP_TIR_IADD || op == SP_TIR_IMUL || op == SP_TIR_FADD || op == SP_TIR_FMUL ||
           op == SP_TIR_IAND || op == SP_TIR_IOR || op == SP_TIR_IXOR;
}
#define TIR_FLD_WINDOW 10U
static void tir_cse(SpTraceIR *ir, uint8_t *dup, SpTIRValue *rep) {
    /* Code before the loop label (the entry guards and what they read) runs once, and its registers are not kept across iterations: only
     * the loop body, from the first comparison that is not an entry guard, takes part. */
    size_t body = ir->count;
    for (size_t i = 0U; i + 1U < ir->count && body == ir->count; i++) {
        const SpTIROp o = ir->inst[i].op;
        if (o >= SP_TIR_ICMP_EQ && o <= SP_TIR_FCMP_GE && !(ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE && (ir->inst[i + 1U].imm & (SP_TIR_GUARD_ENTRY | SP_TIR_GUARD_PRED)) != 0U)) body = i;
    }
    /* equal integer constants count as the same operand (each use of `15` has its own constant instruction, so `i - 15` repeated would
     * otherwise never match); the constants themselves stay where they are */
    int64_t *cvv = (int64_t *)calloc((size_t)ir->nvalues + 1U, sizeof *cvv);
    uint8_t *isc = (uint8_t *)calloc((size_t)ir->nvalues + 1U, 1U);
    if (cvv != NULL && isc != NULL)
        for (size_t i = 0U; i < ir->count; i++)
            if (ir->inst[i].op == SP_TIR_CONST_I64 && ir->inst[i].dst <= ir->nvalues) { isc[ir->inst[i].dst] = 1U; cvv[ir->inst[i].dst] = (int64_t)ir->inst[i].imm; }
#define TIR_SAME(x, y) ((x) == (y) || (isc != NULL && (x) <= ir->nvalues && (y) <= ir->nvalues && isc[(x)] && isc[(y)] && cvv[(x)] == cvv[(y)]))
    for (size_t i = body + 2U; i < ir->count; i++) {   /* a guard on a constant that holds */
        const SpTIRInst *in = &ir->inst[i], *const d = &ir->inst[i - 1U];
        if (in->op == SP_TIR_GUARD_TRUE && (in->imm & (SP_TIR_GUARD_PRED | SP_TIR_GUARD_ENTRY)) == 0U && d->op == SP_TIR_CONST_BOOL && d->dst == in->a && (d->imm != 0U) != ((in->imm & SP_TIR_GUARD_INVERT) != 0U)) dup[i] = 1U;
    }
    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst *in = &ir->inst[i];
        if (in->a != SP_TIR_NO_VALUE && rep[in->a] != SP_TIR_NO_VALUE) in->a = rep[in->a];
        if (in->b != SP_TIR_NO_VALUE && rep[in->b] != SP_TIR_NO_VALUE && in->op != SP_TIR_PHI) in->b = rep[in->b];
        if (i < body || in->op == SP_TIR_CONST_I64 || in->op == SP_TIR_CONST_F64 || in->dst == SP_TIR_NO_VALUE) continue;
        if (in->op >= SP_TIR_ICMP_EQ && in->op <= SP_TIR_FCMP_GE && i + 1U < ir->count && ir->inst[i + 1U].op == SP_TIR_GUARD_TRUE &&
            ir->inst[i + 1U].a == in->dst && (ir->inst[i + 1U].imm & (SP_TIR_GUARD_PRED | SP_TIR_GUARD_ENTRY)) == 0U) {
            const uint64_t inv = ir->inst[i + 1U].imm & SP_TIR_GUARD_INVERT;
            /* a check that repeats an earlier one over the same values (the tag / bounds test of a second access to the same view): the
             * earlier guard already left the trace if it failed, so the pair is dropped (the straight-line trace runs the first one first) */
            for (size_t j = body; j + 1U < i; j++) {
                const SpTIRInst *o = &ir->inst[j];
                if (dup[j] != 0U || o->op != in->op || o->dst == SP_TIR_NO_VALUE) continue;
                const SpTIRInst *g = &ir->inst[j + 1U];
                if (g->op != SP_TIR_GUARD_TRUE || g->a != o->dst || (g->imm & (SP_TIR_GUARD_PRED | SP_TIR_GUARD_INVERT | SP_TIR_GUARD_ENTRY)) != inv || dup[j + 1U] != 0U) continue;
                if (TIR_SAME(o->a, in->a) && TIR_SAME(o->b, in->b)) {
                    dup[i] = 1U;
                    dup[i + 1U] = 1U;
                    rep[in->dst] = o->dst;
                    break;
                }
            }
            continue;
        }
        const int fld = in->op == SP_TIR_FLOAD && !(in->imm & TIR_RAW);   /* an object field read (e.g. an ffi view's base / stride / length) */
        const int tab = in->op == SP_TIR_ALOAD && (in->aux & 8U) != 0U;   /* a table's element: the iteration's writes come after all reads, or the builder has handed the value on */
        if (!tir_cse_op(in->op) && !(in->op == SP_TIR_ALOAD && in->aux == 0U) && !tab && !fld) continue;
        for (size_t j = fld && i > body + TIR_FLD_WINDOW ? i - TIR_FLD_WINDOW : body; j < i; j++) {   /* a reload is cheaper than a register held across other work */
            const SpTIRInst *o = &ir->inst[j];
            if (fld && ((o->op == SP_TIR_FSTORE && !(o->imm & TIR_RAW)) || o->op == SP_TIR_LEAFCALL || o->op == SP_TIR_FFCALL)) break;   /* raw (ffi) stores write foreign memory, not object fields */
            if (in->op == SP_TIR_ALOAD && (((o->op == SP_TIR_ASTORE || o->op == SP_TIR_FSTORE) && !tab) || o->op == SP_TIR_LEAFCALL || o->op == SP_TIR_FFCALL)) break;   /* a store may change what a later load sees */
            if (dup[j] != 0U || o->op != in->op || o->type != in->type || o->imm != in->imm || o->aux != in->aux || o->dst == SP_TIR_NO_VALUE || (tab && (in->aux & TIR_AL_BASE) != 0U && o->d != in->d)) continue;
            if ((TIR_SAME(o->a, in->a) && TIR_SAME(o->b, in->b)) || (tir_cse_commutes(in->op) && TIR_SAME(o->a, in->b) && TIR_SAME(o->b, in->a))) {
                dup[i] = 1U;
                rep[in->dst] = o->dst;
                break;
            }
        }
    }
#undef TIR_SAME
    free(cvv);
    free(isc);
    for (size_t i = 0U; i < ir->count; i++) {   /* uses that precede the rewriting (PHI back-edges refer forward) */
        SpTIRInst *in = &ir->inst[i];
        if (in->a != SP_TIR_NO_VALUE && rep[in->a] != SP_TIR_NO_VALUE) in->a = rep[in->a];
        if (in->b != SP_TIR_NO_VALUE && rep[in->b] != SP_TIR_NO_VALUE) in->b = rep[in->b];
        if ((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && in->aux != SP_TIR_NO_VALUE && rep[in->aux] != SP_TIR_NO_VALUE) in->aux = rep[in->aux];
    }
}

/* Dead allocations: an object that is only written (FSTORE into it) and class-checked (CGUARD on it) is never read, stored anywhere, passed on
 * or carried round the loop, so the allocation, its stores and its checks can go. Exits restore state from PHIs and parameters only (never from
 * a plain instruction result), so no exit needs the object either. `dup` marks what is dropped. */
static void tir_dead_alloc(SpTraceIR *ir, uint8_t *dup) {
    uint32_t *other = (uint32_t *)calloc((size_t)ir->nvalues + 1U, sizeof *other);
    uint64_t *fresh = (uint64_t *)calloc((size_t)ir->nvalues + 1U, sizeof *fresh);   /* the class of a value made by NEWINST */
    if (other == NULL || fresh == NULL) { free(other); free(fresh); return; }
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].op == SP_TIR_NEWINST && ir->inst[i].dst != SP_TIR_NO_VALUE && ir->inst[i].dst <= ir->nvalues) fresh[ir->inst[i].dst] = ir->inst[i].imm;
    /* "a and b have the same class" where b is a fresh instance: a check against that class (both fresh: always true) */
    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst *in = &ir->inst[i];
        if (in->op != SP_TIR_CGUARD || dup[i] != 0U || in->b == SP_TIR_NO_VALUE || in->aux != 5U || in->imm != 0U || in->b > ir->nvalues || fresh[in->b] == 0U) continue;
        if (in->a <= ir->nvalues && fresh[in->a] != 0U) {
            if (fresh[in->a] == fresh[in->b]) dup[i] = 1U;
            continue;
        }
        in->imm = fresh[in->b];
        in->b = SP_TIR_NO_VALUE;
        in->aux = 0U;
    }
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (dup[i] != 0U) continue;
        if (in->a != SP_TIR_NO_VALUE && in->a <= ir->nvalues && !((in->op == SP_TIR_FSTORE || in->op == SP_TIR_CGUARD))) other[in->a]++;
        if (in->b != SP_TIR_NO_VALUE && in->b <= ir->nvalues) other[in->b]++;
        if ((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && in->aux != SP_TIR_NO_VALUE && in->aux <= ir->nvalues) other[in->aux]++;
    }
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (dup[i] != 0U || in->op != SP_TIR_NEWINST || in->dst == SP_TIR_NO_VALUE || other[in->dst] != 0U) continue;
        dup[i] = 1U;
        for (size_t j = 0U; j < ir->count; j++) {
            const SpTIRInst *u = &ir->inst[j];
            if ((u->op == SP_TIR_FSTORE || u->op == SP_TIR_CGUARD) && u->a == in->dst) dup[j] = 1U;
        }
    }
    free(other);
    free(fresh);
}

/* is v an integer constant in 0 .. 63 (a shift by it cannot fail)? */
static int tir_const_in_range(const SpTraceIR *ir, SpTIRValue v) {
    for (size_t i = 0U; i < ir->count; i++)
        if (ir->inst[i].dst == v && ir->inst[i].op == SP_TIR_CONST_I64) return (int64_t)ir->inst[i].imm >= 0 && (int64_t)ir->inst[i].imm <= 63;
    return 0;
}
int sp_tir_optimize(SpTraceIR *ir, size_t *folded_count, size_t *removed_count) {
    SpTIRInst *backup = NULL;
    SpTIRInst *compact = NULL;
    SpTIRType *types_backup = NULL;
    uint8_t *live = NULL;
    uint8_t *keep = NULL;
    uint8_t *dup = NULL;
    SpTIRValue *remap = NULL, *rep = NULL;
    size_t old_count;
    uint32_t old_nvalues;
    size_t folded = 0U;
    size_t out_count = 0U;
    uint32_t new_nvalues = 0U;
    size_t value_slots;
    size_t type_slots;
    char verify_message[128];
    int ok = 0;

    if (folded_count != NULL) *folded_count = 0U;
    if (removed_count != NULL) *removed_count = 0U;
    if (ir == NULL || !sp_tir_verify(ir, verify_message, sizeof verify_message)) return 0;
    old_count = ir->count;
    old_nvalues = ir->nvalues;
    value_slots = (size_t)old_nvalues + 1U;
    type_slots = ir->type_capacity;
    if (type_slots < value_slots || old_count > SIZE_MAX / sizeof *backup ||
        type_slots > SIZE_MAX / sizeof *types_backup ||
        value_slots > SIZE_MAX / sizeof *remap) return 0;

    backup = (SpTIRInst *)malloc(old_count * sizeof *backup);
    compact = (SpTIRInst *)malloc(old_count * sizeof *compact);
    types_backup = (SpTIRType *)malloc(type_slots * sizeof *types_backup);
    live = (uint8_t *)calloc(value_slots, sizeof *live);
    keep = (uint8_t *)calloc(old_count, sizeof *keep);
    remap = (SpTIRValue *)calloc(value_slots, sizeof *remap);
    rep = (SpTIRValue *)calloc(value_slots, sizeof *rep);
    dup = (uint8_t *)calloc(old_count, sizeof *dup);
    if (backup == NULL || compact == NULL || types_backup == NULL ||
        live == NULL || keep == NULL || remap == NULL || rep == NULL || dup == NULL) goto done;

    memcpy(backup, ir->inst, old_count * sizeof *backup);
    memcpy(types_backup, ir->value_types, type_slots * sizeof *types_backup);
    if (!sp_tir_constant_fold(ir, &folded)) goto rollback;
    tir_cse(ir, dup, rep);
    tir_dead_alloc(ir, dup);

    /* PHI back-edges can refer to definitions later in the instruction
     * stream. A single reverse walk can therefore miss transitive uses that
     * are reachable only through a loop-carried value. Iterate to a fixed
     * point so every definition reachable from an observable root is kept. */
    {
        int changed;
        do {
            changed = 0;
            for (size_t i = 0U; i < ir->count; i++) {
                const SpTIRInst *in = &ir->inst[i];
                if (dup[i] != 0U) continue;   /* a repeated computation (tir_cse): nothing uses its result any more */
                /* Instructions that can fail (an overflow, a zero divisor, an index outside the array) stay even when their result is
                 * unused: the failure deoptimises, and the interpreter then raises the error the program must see. */
                int observable = in->op == SP_TIR_PHI ||
                                in->op == SP_TIR_GUARD_TRUE || in->op == SP_TIR_ASTORE || in->op == SP_TIR_ALOAD ||
                                in->op == SP_TIR_FLOAD || in->op == SP_TIR_FSTORE || in->op == SP_TIR_CGUARD || in->op == SP_TIR_VFIELD ||
                                in->op == SP_TIR_SLOAD || in->op == SP_TIR_LEAFCALL || in->op == SP_TIR_FFCALL || (in->op == SP_TIR_UCELL && in->imm > 1U) ||
                                in->op == SP_TIR_IADD || in->op == SP_TIR_ISUB || in->op == SP_TIR_IMUL || in->op == SP_TIR_INEG ||
                                in->op == SP_TIR_IDIV || in->op == SP_TIR_IMOD || in->op == SP_TIR_FDIV ||
                                ((in->op == SP_TIR_ISHL || in->op == SP_TIR_ISHR) && !tir_const_in_range(ir, in->b)) || in->op == SP_TIR_FSQRT || in->op == SP_TIR_FFLOOR || (in->op == SP_TIR_FCALL1 && in->aux == 1U) ||
                                in->op == SP_TIR_LOOP || in->op == SP_TIR_RETURN;
                int value_needed = in->dst != SP_TIR_NO_VALUE && live[in->dst] != 0U;
                if (observable || value_needed) {
                    if (keep[i] == 0U) {
                        keep[i] = 1U;
                        changed = 1;
                    }
                    if (in->a != SP_TIR_NO_VALUE && live[in->a] == 0U) {
                        live[in->a] = 1U;
                        changed = 1;
                    }
                    if (in->b != SP_TIR_NO_VALUE && live[in->b] == 0U) {
                        live[in->b] = 1U;
                        changed = 1;
                    }
                    if ((in->op == SP_TIR_ASTORE || in->op == SP_TIR_FSTORE) && in->aux != SP_TIR_NO_VALUE && live[in->aux] == 0U) {
                        live[in->aux] = 1U;
                        changed = 1;
                    }
                }
            }
        } while (changed);
    }

    /* Assign every surviving definition first so forward PHI back-edges can
     * be remapped even though their defining instruction appears later. */
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (keep[i] != 0U && in->dst != SP_TIR_NO_VALUE) {
            if (in->dst > old_nvalues || new_nvalues == UINT32_MAX) goto rollback;
            new_nvalues++;
            remap[in->dst] = new_nvalues;
        }
    }

    for (size_t i = 0U; i < ir->count; i++) {
        SpTIRInst in;
        if (keep[i] == 0U) continue;
        in = ir->inst[i];
        if (in.dst != SP_TIR_NO_VALUE) {
            if (remap[in.dst] == SP_TIR_NO_VALUE) goto rollback;
            in.dst = remap[in.dst];
        }
        if (in.a != SP_TIR_NO_VALUE) {
            if (in.a > old_nvalues || remap[in.a] == SP_TIR_NO_VALUE) goto rollback;
            in.a = remap[in.a];
        }
        if (in.b != SP_TIR_NO_VALUE) {
            if (in.b > old_nvalues || remap[in.b] == SP_TIR_NO_VALUE) goto rollback;
            in.b = remap[in.b];
        }
        if (in.op == SP_TIR_ASTORE || in.op == SP_TIR_FSTORE) {   /* the stored value travels in aux */
            if (in.aux == SP_TIR_NO_VALUE || in.aux > old_nvalues || remap[in.aux] == SP_TIR_NO_VALUE) goto rollback;
            in.aux = remap[in.aux];
        }
        compact[out_count++] = in;
    }

    memset(ir->value_types, 0, ir->type_capacity * sizeof *ir->value_types);
    for (uint32_t old_value = 1U; old_value <= old_nvalues; old_value++) {
        if (remap[old_value] != SP_TIR_NO_VALUE) {
            ir->value_types[remap[old_value]] = types_backup[old_value];
        }
    }
    memcpy(ir->inst, compact, out_count * sizeof *compact);
    ir->count = out_count;
    ir->nvalues = new_nvalues;
    if (!sp_tir_verify(ir, verify_message, sizeof verify_message)) goto rollback;

    if (folded_count != NULL) *folded_count = folded;
    if (removed_count != NULL) *removed_count = old_count - out_count;
    ok = 1;
    goto done;

rollback:
    if (backup != NULL && types_backup != NULL) {
        memcpy(ir->inst, backup, old_count * sizeof *backup);
        memcpy(ir->value_types, types_backup, type_slots * sizeof *types_backup);
        ir->count = old_count;
        ir->nvalues = old_nvalues;
    }
done:
    free(rep);
    free(dup);
    free(remap);
    free(keep);
    free(live);
    free(types_backup);
    free(compact);
    free(backup);
    return ok;
}

int sp_tir_dump(const SpTraceIR *ir, FILE *out) {
    if (ir == NULL || out == NULL) return 0;
    for (size_t i = 0U; i < ir->count; i++) {
        const SpTIRInst *in = &ir->inst[i];
        if (in->dst != SP_TIR_NO_VALUE) {
            if (fprintf(out, "  v%" PRIu32 " = ", in->dst) < 0) return 0;
        } else if (fputs("  ", out) == EOF) {
            return 0;
        }
        if (fprintf(out, "%s", tir_op_name(in->op)) < 0) return 0;
        switch (in->op) {
        case SP_TIR_PARAM:
            if (fprintf(out, " %s[%" PRIu64 "]", tir_type_name(in->type), in->imm) < 0) return 0;
            break;
        case SP_TIR_CONST_I64:
            if (fprintf(out, " %" PRId64, (int64_t)in->imm) < 0) return 0;
            break;
        case SP_TIR_CONST_F64: {
            double value;
            memcpy(&value, &in->imm, sizeof value);
            if (fprintf(out, " %.17g", value) < 0) return 0;
            break;
        }
        case SP_TIR_CONST_REF:
            if (fprintf(out, " %u:%" PRIx64, (unsigned)in->aux, in->imm) < 0) return 0;
            break;
        case SP_TIR_CONST_BOOL:
            if (fputs(in->imm != 0U ? " true" : " false", out) == EOF) return 0;
            break;
        case SP_TIR_PHI:
            if (fprintf(out, " %s [v%" PRIu32 ", v%" PRIu32 "]",
                        tir_type_name(in->type), in->a, in->b) < 0) return 0;
            break;
        case SP_TIR_IADD: case SP_TIR_ISUB: case SP_TIR_IMUL: case SP_TIR_IDIV: case SP_TIR_IMOD:
        case SP_TIR_IAND: case SP_TIR_IOR: case SP_TIR_IXOR: case SP_TIR_ISHL: case SP_TIR_ISHR:
        case SP_TIR_FADD: case SP_TIR_FSUB: case SP_TIR_FMUL: case SP_TIR_FDIV:
        case SP_TIR_ICMP_EQ: case SP_TIR_ICMP_NE: case SP_TIR_ICMP_LT: case SP_TIR_ICMP_LE:
        case SP_TIR_ICMP_GT: case SP_TIR_ICMP_GE:
        case SP_TIR_FCMP_EQ: case SP_TIR_FCMP_NE: case SP_TIR_FCMP_LT: case SP_TIR_FCMP_LE:
        case SP_TIR_FCMP_GT: case SP_TIR_FCMP_GE:
            if (fprintf(out, " v%" PRIu32 ", v%" PRIu32, in->a, in->b) < 0) return 0;
            break;
        case SP_TIR_INEG: case SP_TIR_FNEG: case SP_TIR_I2F: case SP_TIR_B2I: case SP_TIR_FCALL1: case SP_TIR_FSQRT: case SP_TIR_FABS: case SP_TIR_FFLOOR: case SP_TIR_ALEN: case SP_TIR_RETURN:
            if (fprintf(out, " v%" PRIu32, in->a) < 0) return 0;
            break;
        case SP_TIR_ALOAD:
            if (fprintf(out, " v%" PRIu32 "[v%" PRIu32 "] tag=%" PRIu64, in->a, in->b, in->imm) < 0) return 0;
            break;
        case SP_TIR_VFIELD:
            if (fprintf(out, " v%" PRIu32 ".%" PRIu32 " = phi v%" PRIu32, in->a, in->aux, in->b) < 0) return 0;
            break;
        case SP_TIR_LDLOC:
            if (fprintf(out, " v%" PRIu32, in->a) < 0) return 0;
            break;
        case SP_TIR_STLOC:
            if (fprintf(out, " v%" PRIu32 " = v%" PRIu32, in->a, in->b) < 0) return 0;
            break;
        case SP_TIR_NEWINST:
            if (fprintf(out, " class=%#" PRIx64, in->imm) < 0) return 0;
            break;
        case SP_TIR_SLOAD:
            if (fprintf(out, " v%" PRIu32 "[v%" PRIu32 "]", in->a, in->b) < 0) return 0;
            break;
        case SP_TIR_FFCALL:
            if (fprintf(out, " %#" PRIx64 "(v%" PRIu32 ", v%" PRIu32 ") aux=%" PRIu32, in->imm, in->a, in->b, in->aux) < 0) return 0;
            break;
        case SP_TIR_LEAFCALL:
            if (fprintf(out, " %#" PRIx64 "(v%" PRIu32 ", v%" PRIu32 ")", in->imm, in->a, in->b) < 0) return 0;
            break;
        case SP_TIR_UCELL:
            if (fprintf(out, " v%" PRIu32 ".up[%" PRIu32 "]", in->a, in->aux) < 0) return 0;
            break;
        case SP_TIR_FLOAD:
            if (in->imm & TIR_RAW) { if (fprintf(out, " raw[v%" PRIu32 "] type=%" PRIu64, in->a, in->imm & 0xffU) < 0) return 0; break; }
            if (fprintf(out, " v%" PRIu32 ".%" PRIu32 " tag=%" PRIu64, in->a, in->aux, in->imm) < 0) return 0;
            break;
        case SP_TIR_FSTORE:
            if (in->imm & TIR_RAW) { if (fprintf(out, " raw[v%" PRIu32 "] type=%" PRIu64 " = v%" PRIu32, in->a, in->imm & 0xffU, in->aux) < 0) return 0; break; }
            if (fprintf(out, " v%" PRIu32 ".%s%" PRIu64 " = v%" PRIu32, in->a, in->imm & TIR_VIA_ENTS ? "ents." : "", in->imm & ~TIR_VIA_ENTS, in->aux) < 0) return 0;
            break;
        case SP_TIR_CGUARD:
            if (fprintf(out, " v%" PRIu32 " class=%#" PRIx64 " kind=%" PRIu32, in->a, in->imm, in->aux) < 0 || (in->b != SP_TIR_NO_VALUE && fprintf(out, " v%" PRIu32, in->b) < 0)) return 0;
            break;
        case SP_TIR_ASTORE:
            if (fprintf(out, " v%" PRIu32 "[v%" PRIu32 "] = v%" PRIu32, in->a, in->b, in->aux) < 0) return 0;
            break;
        case SP_TIR_GUARD_TRUE:
            if (fprintf(out, " v%" PRIu32 " exit=%" PRIu32 "%s%s", in->a, in->aux,
                        (in->imm & SP_TIR_GUARD_LEAVE) ? " leave" : (in->imm & SP_TIR_GUARD_DEOPT) ? " deopt" : "", (in->imm & SP_TIR_GUARD_INVERT) ? " invert" : (in->imm & SP_TIR_GUARD_ENTRY) ? " entry" : (in->imm & SP_TIR_GUARD_PRED) ? " pred" : "") < 0) return 0;
            break;
        case SP_TIR_LOOP:
            break;
        default:
            return 0;
        }
        if (fputc('\n', out) == EOF) return 0;
    }
    return !ferror(out);
}

#ifdef SPRINT_TRACE_IR_TEST
static int test_fail(const char *name) {
    (void)fprintf(stderr, "FAIL: %s\n", name);
    return 1;
}

int main(void) {
    SpTraceIR ir;
    SpTIRValue limit, zero, one, phi_i, phi_sum, next_i, next_sum, cond;
    char message[128];
    int failures = 0;

    sp_tir_init(&ir);
    if (!sp_tir_emit_param(&ir, SP_TIR_T_I64, 0U, &limit) ||
        !sp_tir_emit_const_i64(&ir, 0, &zero) ||
        !sp_tir_emit_const_i64(&ir, 1, &one) ||
        !sp_tir_emit_phi(&ir, SP_TIR_T_I64, zero, &phi_i) ||
        !sp_tir_emit_phi(&ir, SP_TIR_T_I64, zero, &phi_sum) ||
        !sp_tir_emit_binary(&ir, SP_TIR_IADD, phi_i, one, &next_i) ||
        !sp_tir_emit_binary(&ir, SP_TIR_IADD, phi_sum, phi_i, &next_sum) ||
        !sp_tir_set_phi_backedge(&ir, phi_i, next_i) ||
        !sp_tir_set_phi_backedge(&ir, phi_sum, next_sum) ||
        !sp_tir_emit_binary(&ir, SP_TIR_ICMP_LT, next_i, limit, &cond) ||
        !sp_tir_emit_guard_true(&ir, cond, 7U) ||
        !sp_tir_emit_loop(&ir)) {
        failures += test_fail("build valid loop-carried SSA trace");
        sp_tir_destroy(&ir);
        return failures;
    }
    if (!sp_tir_verify(&ir, message, sizeof message)) {
        (void)fprintf(stderr, "verify message: %s\n", message);
        failures += test_fail("verify valid SSA trace");
    }
    if (!sp_tir_dump(&ir, stdout)) failures += test_fail("dump SSA trace");
    if (sp_tir_set_phi_backedge(&ir, phi_i, next_i)) {
        failures += test_fail("reject duplicate PHI back-edge");
    }
    {
        SpTIRValue saved = ir.inst[5].a;
        ir.inst[5].a = next_sum;
        if (sp_tir_verify(&ir, message, sizeof message)) {
            failures += test_fail("reject non-dominating forward use");
        }
        ir.inst[5].a = saved;
    }
    {
        SpTIRType saved = ir.value_types[phi_i];
        ir.value_types[phi_i] = SP_TIR_T_F64;
        if (sp_tir_verify(&ir, message, sizeof message)) {
            failures += test_fail("reject inconsistent SSA type table");
        }
        ir.value_types[phi_i] = saved;
    }
    sp_tir_destroy(&ir);

    sp_tir_init(&ir);
    if (!sp_tir_emit_const_i64(&ir, 1, &zero) ||
        !sp_tir_emit_const_i64(&ir, 2, &one) ||
        !sp_tir_emit_binary(&ir, SP_TIR_IADD, zero, one, &next_i) ||
        sp_tir_emit_phi(&ir, SP_TIR_T_I64, zero, &phi_i)) {
        failures += test_fail("reject PHI after ordinary trace instruction");
    }
    sp_tir_destroy(&ir);

    sp_tir_init(&ir);
    if (!sp_tir_emit_const_i64(&ir, 3, &zero)) {
        failures += test_fail("emit integer constant");
    } else if (sp_tir_emit_binary(&ir, SP_TIR_FADD, zero, zero, &one)) {
        failures += test_fail("reject mixed integer/float operation");
    }
    sp_tir_destroy(&ir);

    sp_tir_init(&ir);
    if (!sp_tir_emit_const_i64(&ir, 9, &zero) || !sp_tir_emit_loop(&ir)) {
        failures += test_fail("build terminator test trace");
    } else if (sp_tir_emit_const_i64(&ir, 10, &one)) {
        failures += test_fail("reject instruction after terminator");
    }
    sp_tir_destroy(&ir);

    sp_tir_init(&ir);
    if (!sp_tir_emit_const_i64(&ir, 1, &zero)) {
        failures += test_fail("emit incomplete-PHI test constant");
    } else if (!sp_tir_emit_phi(&ir, SP_TIR_T_I64, zero, &phi_i) ||
               !sp_tir_emit_const_i64(&ir, 2, &one) || !sp_tir_emit_loop(&ir)) {
        failures += test_fail("build incomplete-PHI trace");
    } else if (sp_tir_verify(&ir, message, sizeof message)) {
        failures += test_fail("reject PHI without back-edge");
    }
    sp_tir_destroy(&ir);

    sp_tir_init(&ir);
    if (!sp_tir_emit_loop(&ir) || !sp_tir_verify(&ir, message, sizeof message)) {
        failures += test_fail("verify value-free trace terminator");
    }
    sp_tir_destroy(&ir);

    sp_tir_init(&ir);
    {
        SpTIRValue value, next;
        int built = sp_tir_emit_const_i64(&ir, 0, &value);
        for (unsigned i = 0U; built && i < 4096U; i++) {
            SpTIRValue increment;
            built = sp_tir_emit_const_i64(&ir, 1, &increment) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IADD, value, increment, &next);
            if (built) value = next;
        }
        if (!built || !sp_tir_emit_return(&ir, value) ||
            !sp_tir_verify(&ir, message, sizeof message)) {
            failures += test_fail("grow SSA instruction and type tables");
        }
    }
    sp_tir_destroy(&ir);

    sp_tir_init(&ir);
    {
        SpTIRValue fa, fb, fc, fcmp;
        size_t folded = 0U;
        if (!sp_tir_emit_param(&ir, SP_TIR_T_F64, 0U, &fa) ||
            !sp_tir_emit_const_f64(&ir, 0.5, &fb) ||
            !sp_tir_emit_binary(&ir, SP_TIR_FADD, fa, fb, &fc) ||
            !sp_tir_emit_binary(&ir, SP_TIR_FCMP_GT, fc, fb, &fcmp) ||
            !sp_tir_emit_guard_true(&ir, fcmp, 3U) ||
            !sp_tir_emit_return(&ir, fc) ||
            !sp_tir_verify(&ir, message, sizeof message) ||
            !sp_tir_constant_fold(&ir, &folded) || folded != 0U ||
            ir.inst[2].op != SP_TIR_FADD || ir.inst[3].op != SP_TIR_FCMP_GT) {
            failures += test_fail("build and preserve typed floating-point trace");
        }
    }
    sp_tir_destroy(&ir);

    /* Constant folding: transitive integer expressions and boolean guards. */
    sp_tir_init(&ir);
    {
        SpTIRValue c20, c22, sum, c3, product, c100, difference, comparison, negated;
        size_t folded = 0U;
        int built = sp_tir_emit_const_i64(&ir, 20, &c20) &&
                    sp_tir_emit_const_i64(&ir, 22, &c22) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IADD, c20, c22, &sum) &&
                    sp_tir_emit_const_i64(&ir, 3, &c3) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IMUL, sum, c3, &product) &&
                    sp_tir_emit_const_i64(&ir, 100, &c100) &&
                    sp_tir_emit_binary(&ir, SP_TIR_ISUB, product, c100, &difference) &&
                    sp_tir_emit_binary(&ir, SP_TIR_ICMP_GT, difference, c3, &comparison) &&
                    sp_tir_emit_unary(&ir, SP_TIR_INEG, c3, &negated) &&
                    sp_tir_emit_guard_true(&ir, comparison, 9U) &&
                    sp_tir_emit_return(&ir, difference);
        if (!built || !sp_tir_verify(&ir, message, sizeof message) ||
            !sp_tir_constant_fold(&ir, &folded) || folded != 5U ||
            !sp_tir_verify(&ir, message, sizeof message) ||
            ir.inst[2].op != SP_TIR_CONST_I64 || ir.inst[2].imm != 42U ||
            ir.inst[4].op != SP_TIR_CONST_I64 || ir.inst[4].imm != 126U ||
            ir.inst[6].op != SP_TIR_CONST_I64 || ir.inst[6].imm != 26U ||
            ir.inst[7].op != SP_TIR_CONST_BOOL || ir.inst[7].imm != 1U ||
            ir.inst[8].op != SP_TIR_CONST_I64 || ir.inst[8].imm != (uint64_t)(int64_t)-3) {
            (void)fprintf(stderr, "constant-fold message: %s\n", message);
            failures += test_fail("fold chained integer expressions and boolean guard");
        } else if (!sp_tir_constant_fold(&ir, &folded) || folded != 0U) {
            failures += test_fail("constant folding is idempotent");
        }
    }
    sp_tir_destroy(&ir);

    /* Floor division/modulo semantics and exceptional arithmetic stay intact. */
    sp_tir_init(&ir);
    {
        SpTIRValue neg7, pos3, floor_a, mod_a, pos7, neg3, floor_b, mod_b;
        SpTIRValue min_value, neg_one, overflow_div, overflow_neg, zero_value, div_zero;
        SpTIRValue mod_min, max_value, one_value, overflow_add, overflow_mul;
        size_t folded = 0U;
        int built = sp_tir_emit_const_i64(&ir, -7, &neg7) &&
                    sp_tir_emit_const_i64(&ir, 3, &pos3) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IDIV, neg7, pos3, &floor_a) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IMOD, neg7, pos3, &mod_a) &&
                    sp_tir_emit_const_i64(&ir, 7, &pos7) &&
                    sp_tir_emit_const_i64(&ir, -3, &neg3) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IDIV, pos7, neg3, &floor_b) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IMOD, pos7, neg3, &mod_b) &&
                    sp_tir_emit_const_i64(&ir, INT64_MIN, &min_value) &&
                    sp_tir_emit_const_i64(&ir, -1, &neg_one) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IDIV, min_value, neg_one, &overflow_div) &&
                    sp_tir_emit_unary(&ir, SP_TIR_INEG, min_value, &overflow_neg) &&
                    sp_tir_emit_const_i64(&ir, 0, &zero_value) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IDIV, pos7, zero_value, &div_zero) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IMOD, min_value, neg_one, &mod_min) &&
                    sp_tir_emit_const_i64(&ir, INT64_MAX, &max_value) &&
                    sp_tir_emit_const_i64(&ir, 1, &one_value) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IADD, max_value, one_value, &overflow_add) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IMUL, min_value, neg_one, &overflow_mul) &&
                    sp_tir_emit_return(&ir, mod_b);
        if (!built || !sp_tir_constant_fold(&ir, &folded) || folded != 5U ||
            !sp_tir_verify(&ir, message, sizeof message) ||
            ir.inst[2].op != SP_TIR_CONST_I64 || ir.inst[2].imm != (uint64_t)(int64_t)-3 ||
            ir.inst[3].op != SP_TIR_CONST_I64 || ir.inst[3].imm != 2U ||
            ir.inst[6].op != SP_TIR_CONST_I64 || ir.inst[6].imm != (uint64_t)(int64_t)-3 ||
            ir.inst[7].op != SP_TIR_CONST_I64 || ir.inst[7].imm != (uint64_t)(int64_t)-2 ||
            ir.inst[10].op != SP_TIR_IDIV || ir.inst[11].op != SP_TIR_INEG ||
            ir.inst[13].op != SP_TIR_IDIV ||
            ir.inst[14].op != SP_TIR_CONST_I64 || ir.inst[14].imm != 0U ||
            ir.inst[17].op != SP_TIR_IADD || ir.inst[18].op != SP_TIR_IMUL) {
            (void)fprintf(stderr, "constant-fold edge message: %s\n", message);
            failures += test_fail("preserve floor arithmetic and exceptional cases");
        }
        (void)overflow_div;
        (void)overflow_neg;
        (void)div_zero;
        (void)mod_min;
        (void)overflow_add;
        (void)overflow_mul;
    }
    sp_tir_destroy(&ir);

    sp_tir_destroy(&ir);

    /* Boolean constant builder validates and stores canonical 0/1 values. */
    sp_tir_init(&ir);
    {
        SpTIRValue truth, bool_value;
        if (!sp_tir_emit_const_bool(&ir, 1, &truth) ||
            sp_tir_emit_const_bool(&ir, 2, &bool_value) ||
            !sp_tir_emit_guard_true(&ir, truth, 2U) ||
            !sp_tir_emit_const_i64(&ir, 0, &bool_value) ||
            !sp_tir_emit_return(&ir, bool_value) ||
            !sp_tir_verify(&ir, message, sizeof message) ||
            ir.inst[0].op != SP_TIR_CONST_BOOL || ir.inst[0].imm != 1U) {
            failures += test_fail("build and verify canonical boolean constant");
        }
    }
    sp_tir_destroy(&ir);

    /* Malformed input is rejected transactionally without changing its bytes. */
    sp_tir_init(&ir);
    {
        SpTIRValue a, b, sum;
        SpTIRInst damaged;
        size_t folded = 99U;
        int built = sp_tir_emit_const_i64(&ir, 4, &a) &&
                    sp_tir_emit_const_i64(&ir, 5, &b) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IADD, a, b, &sum) &&
                    sp_tir_emit_return(&ir, sum);
        if (!built) {
            failures += test_fail("build transactional optimizer input");
        } else {
            ir.inst[2].a = SP_TIR_NO_VALUE;
            damaged = ir.inst[2];
            if (sp_tir_constant_fold(&ir, &folded) || folded != 0U ||
                memcmp(&ir.inst[2], &damaged, sizeof damaged) != 0) {
                failures += test_fail("reject malformed IR before mutation");
            }
        }
    }
    sp_tir_destroy(&ir);

    /* DCE removes unused definitions while preserving PHI back-edges and guards. */
    sp_tir_init(&ir);
    {
        SpTIRValue limit_value, unused_param, zero_value, one_value, dead_value;
        SpTIRValue phi_value, next_value, condition;
        size_t folded = 0U;
        size_t removed = 0U;
        int built = sp_tir_emit_param(&ir, SP_TIR_T_I64, 0U, &limit_value) &&
                    sp_tir_emit_param(&ir, SP_TIR_T_I64, 9U, &unused_param) &&
                    sp_tir_emit_const_i64(&ir, 0, &zero_value) &&
                    sp_tir_emit_const_i64(&ir, 1, &one_value) &&
                    sp_tir_emit_const_i64(&ir, 777, &dead_value) &&
                    sp_tir_emit_phi(&ir, SP_TIR_T_I64, zero_value, &phi_value) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IADD, phi_value, one_value, &next_value) &&
                    sp_tir_set_phi_backedge(&ir, phi_value, next_value) &&
                    sp_tir_emit_binary(&ir, SP_TIR_ICMP_LT, next_value, limit_value, &condition) &&
                    sp_tir_emit_guard_true(&ir, condition, 11U) &&
                    sp_tir_emit_loop(&ir);
        (void)unused_param;
        (void)dead_value;
        if (!built || !sp_tir_verify(&ir, message, sizeof message) ||
            !sp_tir_optimize(&ir, &folded, &removed) || removed != 2U ||
            !sp_tir_verify(&ir, message, sizeof message) ||
            ir.count != 8U || ir.nvalues != 6U ||
            ir.inst[3].op != SP_TIR_PHI || ir.inst[3].a != 2U ||
            ir.inst[3].b != 5U || ir.inst[4].op != SP_TIR_IADD ||
            ir.inst[6].op != SP_TIR_GUARD_TRUE || ir.inst[7].op != SP_TIR_LOOP) {
            (void)fprintf(stderr, "DCE optimize message: %s\n", message);
            failures += test_fail("DCE keeps PHI back-edge and guard while compacting SSA values");
        }
    }
    sp_tir_destroy(&ir);

    /* A loop-carried back-edge can be the sole user of a transitive value
     * chain whose definitions appear after the PHI. Fixed-point DCE must keep
     * the entire chain even though a single reverse scan would miss it. */
    sp_tir_init(&ir);
    {
        SpTIRValue limit_value, initial_value, scale_value, step_value;
        SpTIRValue phi_value, scaled_value, next_value, condition;
        int built = sp_tir_emit_param(&ir, SP_TIR_T_I64, 0U, &limit_value) &&
                    sp_tir_emit_const_i64(&ir, 0, &initial_value) &&
                    sp_tir_emit_const_i64(&ir, 2, &scale_value) &&
                    sp_tir_emit_const_i64(&ir, 1, &step_value) &&
                    sp_tir_emit_phi(&ir, SP_TIR_T_I64, initial_value, &phi_value) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IMUL, phi_value, scale_value, &scaled_value) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IADD, scaled_value, step_value, &next_value) &&
                    sp_tir_set_phi_backedge(&ir, phi_value, next_value) &&
                    sp_tir_emit_binary(&ir, SP_TIR_ICMP_LT, phi_value, limit_value, &condition) &&
                    sp_tir_emit_guard_true(&ir, condition, 19U) &&
                    sp_tir_emit_loop(&ir);
        if (!built || !sp_tir_optimize(&ir, NULL, NULL) ||
            !sp_tir_verify(&ir, message, sizeof message) ||
            ir.count != 10U || ir.nvalues != 8U ||
            ir.inst[4].op != SP_TIR_PHI || ir.inst[4].b != 7U ||
            ir.inst[5].op != SP_TIR_IMUL || ir.inst[6].op != SP_TIR_IADD ||
            ir.inst[8].op != SP_TIR_GUARD_TRUE || ir.inst[9].op != SP_TIR_LOOP) {
            (void)fprintf(stderr, "PHI back-edge liveness message: %s\n", message);
            failures += test_fail("DCE fixed point preserves transitive PHI back-edge dependencies");
        }
    }
    sp_tir_destroy(&ir);

    /* PHIs are observable to the VM side-exit state map even when their values
     * are not used by the loop condition. The accumulator and its back-edge
     * must therefore survive DCE. */
    sp_tir_init(&ir);
    {
        SpTIRValue guard_value, initial_value, step_value;
        SpTIRValue accumulator_phi, accumulator_next;
        int built = sp_tir_emit_param(&ir, SP_TIR_T_BOOL, 0U, &guard_value) &&
                    sp_tir_emit_const_i64(&ir, 0, &initial_value) &&
                    sp_tir_emit_const_i64(&ir, 1, &step_value) &&
                    sp_tir_emit_phi(&ir, SP_TIR_T_I64, initial_value, &accumulator_phi) &&
                    sp_tir_emit_binary(&ir, SP_TIR_IADD, accumulator_phi, step_value, &accumulator_next) &&
                    sp_tir_set_phi_backedge(&ir, accumulator_phi, accumulator_next) &&
                    sp_tir_emit_guard_true(&ir, guard_value, 23U) &&
                    sp_tir_emit_loop(&ir);
        if (!built || !sp_tir_optimize(&ir, NULL, NULL) ||
            !sp_tir_verify(&ir, message, sizeof message) ||
            ir.count != 7U || ir.nvalues != 5U ||
            ir.inst[3].op != SP_TIR_PHI || ir.inst[3].b != 5U ||
            ir.inst[4].op != SP_TIR_IADD ||
            ir.inst[5].op != SP_TIR_GUARD_TRUE || ir.inst[6].op != SP_TIR_LOOP) {
            (void)fprintf(stderr, "observable PHI message: %s count=%zu values=%u\n", message, ir.count, ir.nvalues);
            (void)sp_tir_dump(&ir, stderr);
            failures += test_fail("DCE retains loop-state PHIs that are not guard operands");
        }
    }
    sp_tir_destroy(&ir);

    if (failures == 0) {
        (void)puts("trace-ir: 15 invariant groups passed");
    }
    return failures == 0 ? 0 : 1;
}
#endif
