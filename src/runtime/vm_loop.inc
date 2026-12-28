/* The interpreter loop. Included twice by vm.c: RUN_LOOP_RECORDING 0 is the plain interpreter (no instruction-path
 * recording code at all), 1 records the executed path for the TraceJIT. run_loop() in vm.c switches between them. */
/* The dispatch loop holds no arrays or buffers (only scalars and one small struct), so the stack canary buys
 * nothing here and costs ~15% of interpreter speed; every other function keeps -fstack-protector-strong. */
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 11
__attribute__((no_stack_protector))
#endif
static RunStatus RUN_LOOP_NAME(VM *vm, VMTraceCapture **capp, RunCold *ccold, int trace_jit_enabled, int trace_record_enabled) {
    VMTraceCapture *trace_cap = *capp; /* created at the first loop back edge, see JIT_HOOK */
    Frame *fr = &vm->frames[vm->nframes - 1];
    const uint8_t *pc = fr->pc;
    const uint8_t *ipc = pc;
    SpValue *sp = vm->sp;
    SpValue *base = fr->base;
    Proto *proto = fr->fn->proto;
    uint64_t left = vm->ileft; /* remaining step budget (UINT64_MAX = unlimited) */
    const int jit_enabled = vm->jit_on;
    /* Rarely used state lives in memory so the hot interpreter state (pc, sp,
     * base, left) can stay in registers. */
    RunCold cold = *ccold; /* continues the state of the other variant when run_loop() switched here */
    __asm__ volatile("" : : "r"(&cold) : "memory");
#define nargs cold.nargs
#define call_kind cold.call_kind
#define defer_mode cold.defer_mode
#define call_uev cold.call_uev
#define ev cold.ev
#define defer_ev cold.defer_ev

#define LOAD_FRAME() do { fr = &vm->frames[vm->nframes - 1]; pc = fr->pc; base = fr->base; proto = fr->fn->proto; } while (0)
#define U8() (*pc++)
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define U16() (pc += 2, __extension__({ uint16_t u16_; __builtin_memcpy(&u16_, pc - 2, 2); (unsigned)u16_; }))
#else
#define U16() (pc += 2, rd16(pc - 2))
#endif
#define I32() (pc += 4, (int32_t)rd32(pc - 4))
#define PUSH(v) (*sp++ = (v))
#define SYNC() do { fr->pc = pc; vm->sp = sp; vm->ileft = left; } while (0)
#define RET(x) do { vm->ileft = left; return (x); } while (0)
#define GCP() do { if (vm->bytes >= vm->gc_next) { SYNC(); vm_gc(vm); } } while (0)
#define RAISE() goto raise
/* Step budget (SPEC 17.x): one tick per backward jump, call and defer run. */
#define TICK() do { if (left-- == 0) { SYNC(); left = tick_refill(vm); } } while (0)
/* `a op b` with an instance a whose class defines the operator: a method call like any other (a frame of this loop), so that traces see it */
#define OP_HOOK(OP) do { \
        if (a.type == T_INSTANCE) { \
            SFunc *hf_ = class_op_hook(AS_INSTANCE(a)->cls, (OP)); \
            if (hf_) { \
                if (sp + 8 > vm->stack_end) { SYNC(); vm_fatal(vm, RS_MEMORY, "operand stack overflow"); } \
                sp[0] = b; sp[-1] = a; sp[-2] = v_obj(T_FUNCTION, hf_); sp++; \
                nargs = 2; \
                goto do_call; \
            } \
        } else if (vm->lua && (a.type == T_TABLE || b.type == T_TABLE)) { \
            SFunc *hf_ = lua_op_hook(vm, (OP), a, b); \
            if (hf_) { \
                if (sp + 8 > vm->stack_end) { SYNC(); vm_fatal(vm, RS_MEMORY, "operand stack overflow"); } \
                sp[0] = b; sp[-1] = a; sp[-2] = v_obj(T_FUNCTION, hf_); sp++; \
                nargs = 2; \
                goto do_call; \
            } \
        } \
    } while (0)
/* compiled code came back because a trace inside it wants another path recorded (jh_trace): this very turn of the loop takes that path */
#define SIDE_REQ() do { \
        if (__builtin_expect(vm->side_req_p != NULL, 0)) { \
            const Proto *const rp_ = vm->side_req_p; \
            vm->side_req_p = NULL; \
            if (rp_ == proto && pc == proto->code + vm->side_req_hdr && trace_jit_enabled) { \
                if (trace_cap == NULL) trace_cap = *capp = vm_trace_capture_begin(trace_record_enabled); \
                if (trace_cap && !trace_cap->active) \
                    vm_trace_capture_start_side(trace_cap, proto, proto->code, pc, base, sp, vm->side_req_slot); \
            } \
        } \
    } while (0)
/* ... and between two instructions, where the recording variant of the loop can take over at once */
#define SIDE_REQ_SWITCH() do { \
        SIDE_REQ(); \
        if (trace_cap && trace_cap->active) { \
            vm->sp = sp; vm->ileft = left; fr->pc = pc; \
            *ccold = cold; \
            return RS_SW_RECORD; \
        } \
    } while (0)
/* Hot-loop JIT (src/runtime/jit.c): consulted at backward jumps once the proto is warm; HDR is the loop header. When
 * the loop runs compiled, control comes back here at the instruction where it left the region. */
#define JIT_HOOK(HDR, JR, RESUME) do { \
        /* The interpreter-only configuration should pay one strongly predicted \
         * not-taken branch at a backedge, not the recorder/cache bookkeeping. */ \
        if (__builtin_expect(jit_enabled, 0) && !proto_jit_off(proto, (uint32_t)((HDR) - proto->code))) { \
            if (__builtin_expect(trace_cap == NULL, 0) && (trace_jit_enabled || trace_record_enabled)) { \
                trace_cap = *capp = vm_trace_capture_begin(trace_record_enabled); \
                if (!trace_cap && trace_record_enabled) \
                    (void)fprintf(stderr, "trace-record: nesting limit reached; recorder disabled\n"); \
            } \
            int trace_done_ = (trace_cap && (trace_cap->active || ((!proto->own || proto->jhot == 1) && !proto_trace_blocked(proto, (uint32_t)((HDR) - proto->code))))) ? \
                vm_trace_capture_edge(trace_cap, proto, proto->code, (HDR), base, sp) : 0; \
            int trace_ran_ = 0; \
            if (trace_done_ && trace_jit_enabled && trace_cap && !trace_cap->overflow) { \
                const int trace_made_ = jit_trace_compile(vm, proto, (uint32_t)((HDR) - proto->code), trace_cap->steps, \
                                        trace_cap->count, trace_cap->stack_depth, \
                                        trace_cap->is_side != 0U, trace_cap->parent_slot, trace_cap->gc_runs == vm->gc_runs); \
                /* compiled or rejected, the root recording of this loop is over: never record it again */ \
                /* (2: it was filling a table under new names; it is looked at again) */ \
                if (trace_made_ == 2) proto->trace_again = (uint32_t)((HDR) - proto->code) + 1U; \
                else if (!trace_cap->is_side) proto_trace_reject(proto, (uint32_t)((HDR) - proto->code)); \
                vm_trace_capture_clear_side(trace_cap); \
            } \
            if (trace_jit_enabled && proto->trace_any && !((trace_cap) && (trace_cap)->active)) { \
                vm->ileft = left; \
                uint8_t trace_parent_slot_ = 0U; \
                int trace_result_ = jit_trace_site(vm, proto, (HDR), base, sp, \
                                                   trace_cap ? &trace_parent_slot_ : NULL); \
                if (trace_result_ != 0) { \
                    left = vm->ileft; sp = vm->sp; LOAD_FRAME(); \
                    if (trace_result_ == 2 && trace_cap) \
                        vm_trace_capture_start_side(trace_cap, proto, proto->code, pc, base, sp, trace_parent_slot_); \
                    JR = pc; trace_ran_ = 1; \
                } \
            } \
            /* Record one full iteration before falling back to the region JIT. */ \
            if (!trace_ran_ && (!trace_cap || !trace_cap->active)) { \
                if (proto->jhot > 1) proto->jhot--; \
                else { \
                    vm->ileft = left; \
                    const int js_ = jit_site(vm, proto, (HDR), base, sp); \
                    if (__builtin_expect(js_ == JIT_YIELDED, 0)) goto co_yielded; \
                    if (js_) { left = vm->ileft; sp = vm->sp; LOAD_FRAME(); JR = pc; SIDE_REQ(); } \
                } \
            } \
            /* A loop recording just started (or ended): continue in the other interpreter variant. The cold state \
             * (in-flight deferred-call errors) travels with the frame, so the switch is possible between any two instructions. */ \
            if (RUN_LOOP_RECORDING ? (trace_cap && !trace_cap->active) : (trace_cap && trace_cap->active)) { \
                vm->sp = sp; vm->ileft = left; fr->pc = (JR) ? (JR) : (RESUME); \
                *ccold = cold; \
                return RUN_LOOP_RECORDING ? RS_SW_NORMAL : RS_SW_RECORD; \
            } \
        } \
    } while (0)

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Woverride-init"
    static const void *const dtab[256] = {
        [0 ... 255] = &&L_slow,
        [OP_NOP] = &&L_OP_NOP,
        [OP_MAKE_CELL] = &&L_OP_MAKE_CELL,
        [OP_LOAD_CELL] = &&L_OP_LOAD_CELL,
        [OP_STORE_CELL] = &&L_OP_STORE_CELL,
        [OP_NEG] = &&L_OP_NEG,
        [OP_BNOT] = &&L_OP_BNOT,
        [OP_CONCAT] = &&L_OP_CONCAT,
        [OP_JUMP_IF_FALSE_OR_POP] = &&L_OP_JUMP_IF_FALSE_OR_POP,
        [OP_JUMP_IF_TRUE_OR_POP] = &&L_OP_JUMP_IF_TRUE_OR_POP,
        [OP_NEW_ARRAY] = &&L_OP_NEW_ARRAY,
        [OP_NEW_TABLE] = &&L_OP_NEW_TABLE,
        [OP_CLOSURE] = &&L_OP_CLOSURE,
        [OP_TEST_ARRAY] = &&L_OP_TEST_ARRAY,
        [OP_TEST_HAS] = &&L_OP_TEST_HAS,
        [OP_NEW_INSTANCE] = &&L_OP_NEW_INSTANCE,
        [OP_CLASS] = &&L_OP_CLASS,
        [OP_SET_SLOT] = &&L_OP_SET_SLOT,
        [OP_CTOR_CHECK] = &&L_OP_CTOR_CHECK,
        [OP_CALL] = &&L_OP_CALL,
        [OP_CALL_SPREAD] = &&L_OP_CALL_SPREAD,
        [OP_INVOKE] = &&L_OP_INVOKE,
        [OP_INVOKE_SPREAD] = &&L_OP_INVOKE_SPREAD,
        [OP_INVOKE_NAMED] = &&L_OP_INVOKE_NAMED,
        [OP_RETURN] = &&L_OP_RETURN,
        [OP_RETURN_NIL] = &&L_OP_RETURN_NIL,
        [OP_FOR_PREP] = &&L_OP_FOR_PREP,
        [OP_FOR_NEXT] = &&L_OP_FOR_NEXT,
        [OP_RANGE_PREP] = &&L_OP_RANGE_PREP,
        [OP_RANGE_NEXT] = &&L_OP_RANGE_NEXT,
        [OP_THROW] = &&L_OP_THROW,
        [OP_TRY_BEGIN] = &&L_OP_TRY_BEGIN,
        [OP_TRY_END] = &&L_OP_TRY_END,
        [OP_FINALLY_BEGIN] = &&L_OP_FINALLY_BEGIN,
        [OP_RETHROW_WITH] = &&L_OP_RETHROW_WITH,
        [OP_PANIC] = &&L_OP_PANIC,
        [OP_ASSERT_FAIL] = &&L_OP_ASSERT_FAIL,
        [OP_MATCH_FAIL] = &&L_OP_MATCH_FAIL,
        [OP_DEFER_SCOPE] = &&L_OP_DEFER_SCOPE,
        [OP_RUN_DEFERS] = &&L_OP_RUN_DEFERS,
        [OP_DEFER] = &&L_OP_DEFER,
        [OP_DEFER_INVOKE] = &&L_OP_DEFER_INVOKE,
        [OP_RAISE_ERR] = &&L_OP_RAISE_ERR,
        [OP_YIELD] = &&L_OP_YIELD,
        [OP_DEFER_CHECK] = &&L_OP_DEFER_CHECK,
        [OP_DEFER_MEMBER] = &&L_OP_DEFER_MEMBER,
        [OP_CONST] = &&L_OP_CONST,
        [OP_NIL] = &&L_OP_NIL,
        [OP_TRUE] = &&L_OP_TRUE,
        [OP_FALSE] = &&L_OP_FALSE,
        [OP_SMALLINT] = &&L_OP_SMALLINT,
        [OP_POP] = &&L_OP_POP,
        [OP_DUP] = &&L_OP_DUP,
        [OP_DUP2] = &&L_OP_DUP2,
        [OP_LOAD_LOCAL] = &&L_OP_LOAD_LOCAL,
        [OP_STORE_LOCAL] = &&L_OP_STORE_LOCAL,
        [OP_LOAD_UPVAL] = &&L_OP_LOAD_UPVAL,
        [OP_STORE_UPVAL] = &&L_OP_STORE_UPVAL,
        [OP_LOAD_MODULE] = &&L_OP_LOAD_MODULE,
        [OP_STORE_MODULE] = &&L_OP_STORE_MODULE,
        [OP_LOAD_LINK] = &&L_OP_LOAD_LINK,
        [OP_ADD] = &&L_OP_ADD,
        [OP_BAND] = &&L_OP_BIT, [OP_BOR] = &&L_OP_BIT, [OP_BXOR] = &&L_OP_BIT, [OP_SHL] = &&L_OP_BIT, [OP_SHR] = &&L_OP_BIT,
        [OP_SUB] = &&L_OP_SUB,
        [OP_MUL] = &&L_OP_MUL,
        [OP_DIV] = &&L_OP_DIV,
        [OP_FLOOR_DIV] = &&L_OP_DIV,
        [OP_MOD] = &&L_OP_DIV,
        [OP_POW] = &&L_OP_DIV,
        [OP_NOT] = &&L_OP_NOT,
        [OP_EQ] = &&L_OP_EQ,
        [OP_NE] = &&L_OP_NE,
        [OP_LT] = &&L_OP_LT,
        [OP_LE] = &&L_OP_LT,
        [OP_GT] = &&L_OP_LT,
        [OP_GE] = &&L_OP_LT,
        [OP_JUMP] = &&L_OP_JUMP,
        [OP_JUMP_IF_FALSE] = &&L_OP_JUMP_IF_FALSE,
        [OP_JUMP_IF_TRUE] = &&L_OP_JUMP_IF_TRUE,
        [OP_GET_INDEX] = &&L_OP_GET_INDEX,
        [OP_SET_INDEX] = &&L_OP_SET_INDEX,
        [OP_GET_MEMBER] = &&L_OP_GET_MEMBER,
        [OP_SET_MEMBER] = &&L_OP_SET_MEMBER,
        [OP_Q_LLI_ADD] = &&L_OP_Q_LLI_ADD,
        [OP_Q_LLI_SUB] = &&L_OP_Q_LLI_SUB,
        [OP_Q_LLI_MOD] = &&L_OP_Q_LLI_MOD,
        [OP_Q_LLI_LT] = &&L_OP_Q_LLI_LT,
        [OP_Q_LLI_LE] = &&L_OP_Q_LLI_LE,
        [OP_Q_LLI_GT] = &&L_OP_Q_LLI_GT,
        [OP_Q_LLI_GE] = &&L_OP_Q_LLI_GE,
        [OP_Q_LLI_EQ] = &&L_OP_Q_LLI_EQ,
        [OP_Q_LLI_NE] = &&L_OP_Q_LLI_NE,
        [OP_Q_ADD_L] = &&L_OP_Q_ADD_L,
        [OP_Q_SUB_L] = &&L_OP_Q_SUB_L,
        [OP_Q_MUL_L] = &&L_OP_Q_MUL_L,
        [OP_Q_DIV_L] = &&L_OP_Q_DIV_L,
        [OP_Q_MODEQ_JF] = &&L_OP_Q_MODEQ_JF,
        [OP_Q_MODNE_JF] = &&L_OP_Q_MODEQ_JF,
        [OP_Q_LLI_LT_JF] = &&L_OP_Q_LLI_LT_JF,
        [OP_Q_LLI_LE_JF] = &&L_OP_Q_LLI_LE_JF,
        [OP_Q_LLI_GT_JF] = &&L_OP_Q_LLI_GT_JF,
        [OP_Q_LLI_GE_JF] = &&L_OP_Q_LLI_GE_JF,
        [OP_Q_LLI_EQ_JF] = &&L_OP_Q_LLI_EQ_JF,
        [OP_Q_LLI_NE_JF] = &&L_OP_Q_LLI_NE_JF,
        [OP_Q_LLL_ADD] = &&L_OP_Q_LLL_ADD,
        [OP_Q_LLL_SUB] = &&L_OP_Q_LLL_SUB,
        [OP_Q_LLL_MUL] = &&L_OP_Q_LLL_MUL,
        [OP_Q_SI_LT_JF] = &&L_OP_Q_SI_LT_JF,
        [OP_Q_SI_LE_JF] = &&L_OP_Q_SI_LT_JF,
        [OP_Q_SI_GT_JF] = &&L_OP_Q_SI_LT_JF,
        [OP_Q_SI_GE_JF] = &&L_OP_Q_SI_LT_JF,
        [OP_Q_SI_EQ_JF] = &&L_OP_Q_SI_LT_JF,
        [OP_Q_SI_NE_JF] = &&L_OP_Q_SI_LT_JF,
        [OP_Q_LLI_FDIV] = &&L_OP_Q_LLI_FDIV,
        [OP_Q_IL_ADD] = &&L_OP_Q_IL_ADD,
        [OP_Q_IL_MUL] = &&L_OP_Q_IL_ADD,
        [OP_Q_LLL_DIV] = &&L_OP_Q_LLL_DIV,
        [OP_Q_LLL_LT] = &&L_OP_Q_LLL_LT,
        [OP_Q_LLL_LE] = &&L_OP_Q_LLL_LE,
        [OP_Q_LLL_GT] = &&L_OP_Q_LLL_GT,
        [OP_Q_LLL_GE] = &&L_OP_Q_LLL_GE,
        [OP_Q_LLL_EQ] = &&L_OP_Q_LLL_EQ,
        [OP_Q_LLL_NE] = &&L_OP_Q_LLL_NE,
        [OP_Q_LLL_LT_JF] = &&L_OP_Q_LLL_LT_JF,
        [OP_Q_LLL_LE_JF] = &&L_OP_Q_LLL_LE_JF,
        [OP_Q_LLL_GT_JF] = &&L_OP_Q_LLL_GT_JF,
        [OP_Q_LLL_GE_JF] = &&L_OP_Q_LLL_GE_JF,
        [OP_Q_LLL_EQ_JF] = &&L_OP_Q_LLL_EQ_JF,
        [OP_Q_LLL_NE_JF] = &&L_OP_Q_LLL_NE_JF,
        [OP_Q_RANGE_NEXT_ST] = &&L_OP_Q_RANGE_NEXT_ST,
        [OP_Q_ACC_I] = &&L_OP_Q_ACC_I_ADD,
        [OP_Q_ACC_IM] = &&L_OP_Q_ACC_IM_ADD,
        [OP_Q_ACC_I_MOD] = &&L_OP_Q_ACC_I_MOD,
        [OP_Q_ACC_I_MUL] = &&L_OP_Q_ACC_I_MUL,
        [OP_Q_ACC_I_SUB] = &&L_OP_Q_ACC_I_SUB,
        [OP_Q_ACC_IM_MOD] = &&L_OP_Q_ACC_IM_MOD,
        [OP_Q_ACC_IM_MUL] = &&L_OP_Q_ACC_IM_MUL,
        [OP_Q_ACC_IM_SUB] = &&L_OP_Q_ACC_IM_SUB,
        [OP_Q_ACC_L] = &&L_OP_Q_ACC_L,
        [OP_Q_ACC_LM] = &&L_OP_Q_ACC_L,
        [OP_Q_LLI_MUL] = &&L_OP_Q_LLI_MUL,
        [OP_Q_SI_ADD] = &&L_OP_Q_SI_ADD,
        [OP_Q_SI_SUB] = &&L_OP_Q_SI_ADD,
        [OP_Q_SI_MUL] = &&L_OP_Q_SI_ADD,
        [OP_Q_LLI_ADD_ST] = &&L_OP_Q_LLI_ADD_ST,
        [OP_Q_LLI_SUB_ST] = &&L_OP_Q_LLI_SUB_ST,
        [OP_Q_ADD_ST] = &&L_OP_Q_ADD_ST,
        [OP_Q_SUB_ST] = &&L_OP_Q_ADD_ST,
        [OP_Q_MUL_ST] = &&L_OP_Q_MUL_ST,
        [OP_Q_ADD_STM] = &&L_OP_Q_ADD_STM,
        [OP_Q_SUB_STM] = &&L_OP_Q_ADD_STM,
        [OP_Q_JUMP_RN] = &&L_OP_Q_JUMP_RN,
        [OP_Q_JUMP_LLL_LT] = &&L_OP_Q_JUMP_RN,
        [OP_Q_JUMP_LLI_LT] = &&L_OP_Q_JUMP_RN,
        [OP_Q_JUMP_JF] = &&L_OP_Q_JUMP_JF,
        [OP_Q_RET_LOCAL] = &&L_OP_Q_RET_LOCAL,
        [OP_Q_LOCAL_GETM] = &&L_OP_Q_LOCAL_GETM,
        [OP_Q_UP_INC] = &&L_OP_Q_UP_INC,
        [OP_Q_RET_UP] = &&L_OP_Q_RET_UP,
        [OP_Q_IDX_L] = &&L_OP_Q_IDX_L,
        [OP_Q_SETIDX_LLL] = &&L_OP_Q_SETIDX_LLL,
        [OP_Q_SETIDX_LLB] = &&L_OP_Q_SETIDX_LLL,
        [OP_Q_LL_IDX] = &&L_OP_Q_LL_IDX,
        [OP_Q_LOAD2] = &&L_OP_Q_LOAD2,
        [OP_Q_RET_MV] = &&L_OP_Q_RET_MV,
        [OP_Q_ONE] = &&L_OP_Q_ONE,
        [OP_Q_MV1] = &&L_OP_Q_MV, [OP_Q_MV2] = &&L_OP_Q_MV, [OP_Q_MV3] = &&L_OP_Q_MV, [OP_Q_MV4] = &&L_OP_Q_MV,
        [OP_Q_INVOKE_STR_FIRST ... OP_Q_INVOKE_STR_LAST] = &&call_general,
        [OP_Q_INVOKE_CO_RESUME] = &&L_OP_Q_INVOKE_CO_RESUME,
        [OP_Q_INVOKE_CO_STATUS] = &&L_OP_Q_INVOKE_CO_STATUS
    };
#pragma GCC diagnostic pop
#if RUN_LOOP_RECORDING
#define TRACE_STEP(IP) do { \
        if (__builtin_expect(trace_cap->active, 0)) { \
            if (trace_cap->count < VM_TRACE_RECORD_MAX) { \
                TraceStep *ts = &trace_cap->steps[trace_cap->count++]; \
                if (trace_cap->count == 1U) trace_cap->gc_runs = vm->gc_runs; \
                ts->top = sp[-1]; \
                ts->proto = proto; \
                ts->pc = (uint32_t)((IP) - proto->code); \
                ts->op = *(IP); \
                ts->fresh = ts->op == OP_SET_INDEX && sp[-3].type == T_TABLE && sp[-2].type == T_STRING && table_find_sstr(AS_TABLE(sp[-3]), AS_STR(sp[-2])) < 0; \
            } else { \
                /* the loop did not come round again within the step limit (it exited early, or its body is too long): \
                 * give the recording up, remember the loop as rejected and go back to the plain interpreter */ \
                trace_cap->active = 0; \
                trace_cap->overflow = 1; \
                if (!trace_cap->is_side) proto_trace_reject((Proto *)(uintptr_t)trace_cap->root, trace_cap->header); \
                fr->pc = (IP); vm->sp = sp; vm->ileft = left; \
                *ccold = cold; \
                return RS_SW_NORMAL; \
            } \
        } \
    } while (0)
#else
#define TRACE_STEP(IP) ((void)0)  /* the plain interpreter never records: see run_loop() */
#endif
#ifdef SP_COVSTEP
/* coverage-guided fuzzing of Sprint code (tools/covfuzz): every executed instruction is an edge (previous location -> this one) in an 8-bit counter map
 * that libFuzzer reads; locations are (function size, module, offset), stable from run to run, so a corpus stays valid */
extern uint8_t sp_cov_map[65536];
extern uint32_t sp_cov_prev;
#define COVSTEP(IP) do { \
        uint32_t cur_ = (uint32_t)((IP) - proto->code) * 2654435761u ^ proto->code_len * 40503u ^ (uint32_t)proto->mod * 2246822519u; \
        cur_ ^= cur_ >> 15; cur_ &= 0xFFFFu; \
        uint8_t *c_ = &sp_cov_map[(cur_ ^ sp_cov_prev) & 0xFFFFu]; \
        if (*c_ != 255) ++*c_; \
        sp_cov_prev = cur_ >> 1; \
    } while (0)
#else
#define COVSTEP(IP) ((void)0)
#endif
#ifdef SP_OPSTAT
extern void opstat_note(unsigned op);
#define OPSTAT(IP) opstat_note(*(IP))
#else
#define OPSTAT(IP) ((void)0)
#endif
#define NEXT() do { ipc = pc; TRACE_STEP(ipc); OPSTAT(ipc); COVSTEP(ipc); pc++; _Pragma("GCC diagnostic push") _Pragma("GCC diagnostic ignored \"-Wpedantic\"") goto *dtab[*ipc]; _Pragma("GCC diagnostic pop") } while (0)
    if (__builtin_expect(vm->sw_kind == SW_RESUME, 0)) goto do_resume;   /* vm_co_run */
    for (;;) {
        /* every opcode has its own entry in dtab: a handler that ends with `break` / `continue` comes here and jumps straight to the next one.  The switch below is for what
         * dtab does not know (L_slow) */
        NEXT();
    L_slow:
        pc = ipc + 1;
        switch (*ipc) {
        case OP_NOP: L_OP_NOP: NEXT();
        case OP_CONST: L_OP_CONST: PUSH(proto->consts[U16()]); NEXT();
        case OP_NIL: L_OP_NIL: PUSH(v_nil()); NEXT();
        case OP_TRUE: L_OP_TRUE: PUSH(v_bool(1)); NEXT();
        case OP_FALSE: L_OP_FALSE: PUSH(v_bool(0)); NEXT();
        case OP_SMALLINT: L_OP_SMALLINT: q_smallint: { unsigned u = U16(); PUSH(v_int((int16_t)(uint16_t)u)); NEXT(); }
        case OP_POP: L_OP_POP: sp--; NEXT();
        case OP_DUP: L_OP_DUP: sp[0] = sp[-1]; sp++; NEXT();
        case OP_DUP2: L_OP_DUP2: sp[0] = sp[-2]; sp[1] = sp[-1]; sp += 2; NEXT();

        case OP_LOAD_LOCAL: L_OP_LOAD_LOCAL: q_load_local: PUSH(base[U16()]); NEXT();
        case OP_STORE_LOCAL: L_OP_STORE_LOCAL: base[U16()] = *--sp; NEXT();
        case OP_MAKE_CELL: L_OP_MAKE_CELL: {
            unsigned i = U16();
            GCP();
            SCell *cell = vm_new_cell(vm, base[i]);
            base[i] = v_obj(T_CELL, cell);
            break;
        }
        case OP_LOAD_CELL: L_OP_LOAD_CELL: {
            SpValue cv = base[U16()];
            if (cv.type != T_CELL) { (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: local is not a cell"); RAISE(); }
            PUSH(AS_CELL(cv)->v);
            break;
        }
        case OP_STORE_CELL: L_OP_STORE_CELL: {
            SpValue cv = base[U16()];
            if (cv.type != T_CELL) { (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: local is not a cell"); RAISE(); }
            gc_wb(vm, &AS_CELL(cv)->h, sp[-1]);
            AS_CELL(cv)->v = *--sp;
            break;
        }
        case OP_LOAD_UPVAL: L_OP_LOAD_UPVAL: q_load_upval: PUSH(fr->fn->up[U16()]->v); NEXT();
        case OP_STORE_UPVAL: L_OP_STORE_UPVAL: { SCell *uc = fr->fn->up[U16()]; gc_wb(vm, &uc->h, sp[-1]); uc->v = *--sp; NEXT(); }
        case OP_LOAD_MODULE: L_OP_LOAD_MODULE: q_load_module: {
            unsigned i = U16();
            if (vm->slots[i].type == T_UNINIT) {
                (void)vm_set_error(vm, E_NAME, "variable '%s' is used before its initialisation", vm->prog->slot_names[i]);
                RAISE();
            }
            PUSH(vm->slots[i]);
            NEXT();
        }
        case OP_STORE_MODULE: L_OP_STORE_MODULE: vm->slots[U16()] = *--sp; NEXT();
        case OP_LOAD_LINK: L_OP_LOAD_LINK: PUSH(vm->links[U16()]); NEXT();

        case OP_ADD: L_OP_ADD: q_add: {
            SpValue a = sp[-2], b = sp[-1];
            if (a.type == T_INT && b.type == T_INT) {
                int64_t r;
                if (!add_ovf(a.as.i, b.as.i, &r)) { sp--; sp[-1] = v_int(r); NEXT(); }
            } else if (a.type == T_FLOAT && b.type == T_FLOAT) {
                sp--; sp[-1] = v_float(a.as.f + b.as.f); NEXT();
            }
            if ((a.type == T_FLOAT && b.type == T_INT) || (a.type == T_INT && b.type == T_FLOAT)) {
                sp--; sp[-1] = v_float((a.type == T_FLOAT ? a.as.f : (double)a.as.i) + (b.type == T_FLOAT ? b.as.f : (double)b.as.i)); NEXT();
            }
            OP_HOOK(OP_ADD);
            SpValue r;
            SYNC();
            if (arith(vm, OP_ADD, a, b, &r)) RAISE();
            sp--;
            sp[-1] = r;
            NEXT();
        }
        case OP_SUB: L_OP_SUB: q_sub: {
            SpValue a = sp[-2], b = sp[-1];
            if (a.type == T_INT && b.type == T_INT) {
                int64_t r;
                if (!sub_ovf(a.as.i, b.as.i, &r)) { sp--; sp[-1] = v_int(r); NEXT(); }
            } else if (a.type == T_FLOAT && b.type == T_FLOAT) {
                sp--; sp[-1] = v_float(a.as.f - b.as.f); NEXT();
            }
            if ((a.type == T_FLOAT && b.type == T_INT) || (a.type == T_INT && b.type == T_FLOAT)) {
                sp--; sp[-1] = v_float((a.type == T_FLOAT ? a.as.f : (double)a.as.i) - (b.type == T_FLOAT ? b.as.f : (double)b.as.i)); NEXT();
            }
            OP_HOOK(OP_SUB);
            SpValue r;
            SYNC();
            if (arith(vm, OP_SUB, a, b, &r)) RAISE();
            sp--;
            sp[-1] = r;
            NEXT();
        }
        case OP_MUL: L_OP_MUL: q_mul: {
            SpValue a = sp[-2], b = sp[-1];
            if (a.type == T_INT && b.type == T_INT) {
                int64_t r;
                if (!mul_ovf(a.as.i, b.as.i, &r)) { sp--; sp[-1] = v_int(r); NEXT(); }
            } else if (a.type == T_FLOAT && b.type == T_FLOAT) {
                sp--; sp[-1] = v_float(a.as.f * b.as.f); NEXT();
            }
            if ((a.type == T_FLOAT && b.type == T_INT) || (a.type == T_INT && b.type == T_FLOAT)) {
                sp--; sp[-1] = v_float((a.type == T_FLOAT ? a.as.f : (double)a.as.i) * (b.type == T_FLOAT ? b.as.f : (double)b.as.i)); NEXT();
            }
            OP_HOOK(OP_MUL);
            SpValue r;
            SYNC();
            if (arith(vm, OP_MUL, a, b, &r)) RAISE();
            sp--;
            sp[-1] = r;
            NEXT();
        }
        case OP_DIV: case OP_FLOOR_DIV: case OP_MOD: case OP_POW: L_OP_DIV: {
            int op = pc[-1];
            SpValue a = sp[-2], b = sp[-1];
            SpValue r;
            if (op == OP_DIV && a.type == T_FLOAT && b.type == T_FLOAT && !sp_feq(b.as.f, 0.0)) {
                sp--; sp[-1] = v_float(a.as.f / b.as.f); NEXT();
            }
            if (op == OP_DIV && ((a.type == T_FLOAT && b.type == T_INT) || (a.type == T_INT && b.type == T_FLOAT))) {
                double fx = a.type == T_FLOAT ? a.as.f : (double)a.as.i, fy = b.type == T_FLOAT ? b.as.f : (double)b.as.i;
                if (!sp_feq(fy, 0.0)) { sp--; sp[-1] = v_float(fx / fy); NEXT(); }
            }
            if (a.type == T_INT && b.type == T_INT && a.as.i >= 0 && b.as.i > 0 && op != OP_POW) {
                /* common non-negative case inline: floor division and modulo agree with C here */
                uint64_t ux = (uint64_t)a.as.i, uy = (uint64_t)b.as.i;
                if (op == OP_MOD) r = v_int((int64_t)(((ux | uy) >> 32) == 0 ? (uint64_t)((uint32_t)ux % (uint32_t)uy) : ux % uy));
                else if (op == OP_FLOOR_DIV) r = v_int((int64_t)(((ux | uy) >> 32) == 0 ? (uint64_t)((uint32_t)ux / (uint32_t)uy) : ux / uy));
                else r = v_float((double)a.as.i / (double)b.as.i);
                sp--;
                sp[-1] = r;
                NEXT();
            }
            OP_HOOK(op);
            SYNC();
            if (arith(vm, op, a, b, &r)) RAISE();
            sp--;
            sp[-1] = r;
            NEXT();
        }
        /* integer bit operations inline (no call into bitop): the shift counts 0 .. 63 stay on the fast path */
        case OP_BAND: case OP_BOR: case OP_BXOR: case OP_SHL: case OP_SHR: L_OP_BIT:
            if (sp[-2].type == T_INT && sp[-1].type == T_INT) {
                const int64_t x = sp[-2].as.i, y = sp[-1].as.i;
                int64_t r;
                switch (pc[-1]) {
                case OP_BAND: r = x & y; break;
                case OP_BOR: r = x | y; break;
                case OP_BXOR: r = x ^ y; break;
                case OP_SHL: if ((uint64_t)y >= 64U) goto bitop_slow; r = (int64_t)((uint64_t)x << y); break;
                default: if ((uint64_t)y >= 64U) goto bitop_slow; r = x >> y; break;
                }
                sp--; sp[-1] = v_int(r); NEXT();
            }
            goto bitop_slow;
        bitop_slow: {
            SpValue r;
            if (bitop(vm, pc[-1], sp[-2], sp[-1], &r)) RAISE();
            sp--;
            sp[-1] = r;
            break;
        }
        case OP_NEG: L_OP_NEG: {
            SpValue a = sp[-1];
            if (a.type == T_INT) {
                if (a.as.i == INT64_MIN) { (void)vm_set_error(vm, E_ARITH, "integer overflow in unary -"); RAISE(); }
                sp[-1] = v_int(-a.as.i);
            } else if (a.type == T_FLOAT) sp[-1] = v_float(-a.as.f);
            else if (vm->lua) {
                SpValue nr = v_nil();
                SFunc *const uf = a.type == T_TABLE ? lua_op_hook(vm, OP_NEG, a, a) : NULL;
                if (uf) {   /* a frame of this loop, so that traces see it */
                    if (sp + 8 > vm->stack_end) { SYNC(); vm_fatal(vm, RS_MEMORY, "operand stack overflow"); }
                    sp[0] = a; sp[1] = a; sp[-1] = v_obj(T_FUNCTION, uf); sp += 2;
                    nargs = 2;
                    goto do_call;
                }
                SYNC();
                if (lua_neg(vm, a, &nr)) RAISE();
                sp[-1] = nr;
            }
            else { (void)vm_set_error(vm, E_TYPE, "bad operand type for unary -: %s", type_name(a)); RAISE(); }
            break;
        }
        case OP_BNOT: L_OP_BNOT: {
            SpValue a = sp[-1];
            if (a.type != T_INT) { (void)vm_set_error(vm, E_TYPE, "bad operand type for unary ~: %s", type_name(a)); RAISE(); }
            sp[-1] = v_int(~a.as.i);
            break;
        }
        case OP_NOT: L_OP_NOT: sp[-1] = v_bool(!TRUTHY(sp[-1])); NEXT();

        case OP_CONCAT: L_OP_CONCAT: {
            unsigned n = U8();
            GCP();
            {
                SString *fs = concat_fast(vm, sp - n, n);
                if (fs) { sp -= n; PUSH(v_obj(T_STRING, fs)); break; }
            }
            size_t total = 0;
            for (unsigned i = 0; i < n; i++) {
                Out m = {0};
                fmt_value(vm, sp[-(int)n + (int)i], 0, 0, &m);
                total += m.len;
            }
            if (total > vm->lim.max_string_bytes) vm_fatal(vm, RS_MEMORY, "string length limit exceeded");
            SString *s = vm_alloc_string(vm, total);
            Out w = {0};
            w.dst = s->dp;
            w.cap = total;
            for (unsigned i = 0; i < n; i++) fmt_value(vm, sp[-(int)n + (int)i], 0, 0, &w);
            string_finish(s);
            sp -= n;
            PUSH(v_obj(T_STRING, s));
            break;
        }

        case OP_EQ: L_OP_EQ: {
            SpValue a = sp[-2], b = sp[-1];
            sp--;
            sp[-1] = v_bool(a.type == T_INT && b.type == T_INT ? a.as.i == b.as.i : EQ_SLOW(a, b));
            NEXT();
        }
        case OP_NE: L_OP_NE: {
            SpValue a = sp[-2], b = sp[-1];
            sp--;
            sp[-1] = v_bool(a.type == T_INT && b.type == T_INT ? a.as.i != b.as.i : !EQ_SLOW(a, b));
            NEXT();
        }
        case OP_LT: case OP_LE: case OP_GT: case OP_GE: L_OP_LT: {
            int op = pc[-1];
            int un;
            SpValue a = sp[-2], b = sp[-1];
            int c;
            if (a.type == T_INT && b.type == T_INT) { c = a.as.i < b.as.i ? -1 : a.as.i > b.as.i; un = 0; }
            else if (a.type == T_FLOAT && b.type == T_FLOAT) {
                /* IEEE comparison: a NaN makes every one of < <= > >= false, the same as the unordered result of compare() */
                int fr_ = op == OP_LT ? a.as.f < b.as.f : op == OP_LE ? a.as.f <= b.as.f : op == OP_GT ? a.as.f > b.as.f : a.as.f >= b.as.f;
                sp--; sp[-1] = v_bool(fr_); NEXT();
            } else if (vm->lua && !(IS_NUM(a) && IS_NUM(b)) && !(a.type == T_STRING && b.type == T_STRING)) {
                SYNC();   /* a metamethod runs above the operand stack */
                c = lua_order(vm, op, a, b);
                if (c == 2) RAISE();
                sp--; sp[-1] = v_bool(c); NEXT();
            } else {
                c = compare(vm, a, b, &un);
                if (c == 2) RAISE();
            }
            int r = 0;
            if (!un) r = op == OP_LT ? c < 0 : op == OP_LE ? c <= 0 : op == OP_GT ? c > 0 : c >= 0;
            sp--;
            sp[-1] = v_bool(r);
            NEXT();
        }

        case OP_JUMP: L_OP_JUMP: { int32_t off = I32(); pc += off; if (off < 0) { const uint8_t *jr_ = NULL; TICK(); JIT_HOOK(pc, jr_, pc); (void)jr_; } NEXT(); }
        case OP_JUMP_IF_FALSE: L_OP_JUMP_IF_FALSE: { int32_t off = I32(); SpValue cv = *--sp; if (!TRUTHY(cv)) { pc += off; if (off < 0) TICK(); } NEXT(); }
        case OP_JUMP_IF_TRUE: L_OP_JUMP_IF_TRUE: { int32_t off = I32(); SpValue cv = *--sp; if (TRUTHY(cv)) { pc += off; if (off < 0) TICK(); } NEXT(); }
        case OP_JUMP_IF_FALSE_OR_POP: L_OP_JUMP_IF_FALSE_OR_POP: { int32_t off = I32(); if (!TRUTHY(sp[-1])) { pc += off; if (off < 0) TICK(); } else sp--; NEXT(); }
        case OP_JUMP_IF_TRUE_OR_POP: L_OP_JUMP_IF_TRUE_OR_POP: { int32_t off = I32(); if (TRUTHY(sp[-1])) { pc += off; if (off < 0) TICK(); } else sp--; NEXT(); }

        case OP_GET_INDEX: L_OP_GET_INDEX: {
            SpValue r;
            if (sp[-2].type == T_ARRAY && sp[-1].type == T_INT) {
                const SArray *ga = AS_ARRAY(sp[-2]);
                int64_t gi = sp[-1].as.i;
                if (gi >= 0 && gi < ga->len) { sp--; sp[-1] = array_get(ga, gi); NEXT(); }
            } else if (sp[-2].type == T_TABLE && sp[-1].type == T_STRING) {
                /* string key: the site remembers the entry position the key was last found at; it is valid when that entry still holds this very string */
                const STable *gt = AS_TABLE(sp[-2]);
                const SString *gk = AS_STR(sp[-1]);
                SICEnt *se = &vm->sic[((uintptr_t)ipc >> 1) & (SIC_SIZE - 1)];
                if (se->site == ipc && se->kind == 4 && (uint64_t)se->slot < (uint64_t)gt->nent) {
                    const TEntry *ge = &gt->ents[se->slot];
                    if (ge->key.type == T_STRING && AS_STR(ge->key) == gk) { sp--; sp[-1] = ge->val; NEXT(); }
                }
                int64_t fe = table_find_sstr(gt, gk);
                if (fe >= 0) { se->site = ipc; se->cls = NULL; se->kind = 4; se->slot = fe; sp--; sp[-1] = gt->ents[fe].val; NEXT(); }
                sp--; sp[-1] = v_nil();   /* absent key: nil */
                NEXT();
            } else if (sp[-2].type == T_TABLE && sp[-1].type == T_INT) {
                /* integer key: straight into the probe, a missing key reads as nil */
                const STable *gt = SP_INTS(AS_TABLE(sp[-2]));
                int64_t fe = table_find_int(gt, sp[-1].as.i);
                vm->ihint = fe;
                sp--; sp[-1] = fe >= 0 ? gt->ents[fe].val : v_nil();
                NEXT();
            } else if (sp[-2].type == T_NATIVE && typed_peek(sp[-2], sp[-1], &r)) {
                sp--;
                sp[-1] = r;
                NEXT();
            }
            vm->sp = sp;
            if (sp[-2].type == T_INSTANCE) {   /* o[k] of a class with __index: a method call like any other */
                if (ffi_view_index(vm, AS_INSTANCE(sp[-2]), sp[-1], &r)) { sp--; sp[-1] = r; NEXT(); }
                SFunc *hf = class_op_hook(AS_INSTANCE(sp[-2])->cls, OP_GET_INDEX);
                if (hf) {
                    if (sp + 8 > vm->stack_end) { SYNC(); vm_fatal(vm, RS_MEMORY, "operand stack overflow"); }
                    sp[0] = sp[-1]; sp[-1] = sp[-2]; sp[-2] = v_obj(T_FUNCTION, hf); sp++;
                    nargs = 2;
                    goto do_call;
                }
            }
            if (get_index(vm, sp[-2], sp[-1], &r)) RAISE();
            sp--;
            sp[-1] = r;
            NEXT();
        }
        case OP_SET_INDEX: L_OP_SET_INDEX: {
            if (sp[-3].type == T_ARRAY && sp[-2].type == T_INT) {
                SArray *sa = AS_ARRAY(sp[-3]);
                int64_t si = sp[-2].as.i;
                if (si >= 0 && si < sa->len) { array_set(vm, sa, si, sp[-1]); sp -= 3; NEXT(); }
            } else if (sp[-3].type == T_TABLE && sp[-2].type == T_STRING && sp[-1].type != T_NIL) {
                /* overwrite of an existing string key (same per-site entry hint as GET_INDEX); a new key, or nil (delete), takes the general path */
                STable *st = AS_TABLE(sp[-3]);
                const SString *sk = AS_STR(sp[-2]);
                SICEnt *se = &vm->sic[((uintptr_t)ipc >> 1) & (SIC_SIZE - 1)];
                int64_t fe = -1;
                if (se->site == ipc && se->kind == 4 && (uint64_t)se->slot < (uint64_t)st->nent &&
                    st->ents[se->slot].key.type == T_STRING && AS_STR(st->ents[se->slot].key) == sk) fe = se->slot;
                else {
                    fe = table_find_sstr(st, sk);
                    if (fe >= 0) { se->site = ipc; se->cls = NULL; se->kind = 4; se->slot = fe; }
                }
                if (fe >= 0) { gc_wb(vm, &st->h, sp[-1]); st->ents[fe].val = sp[-1]; sp -= 3; NEXT(); }
            } else if (sp[-3].type == T_TABLE && sp[-2].type == T_INT && sp[-1].type != T_NIL) {
                /* overwrite of an existing integer key; a new key takes the general path */
                STable *st = SP_INTS(AS_TABLE(sp[-3]));
                int64_t fe = vm->ihint;
                if (!((uint64_t)fe < (uint64_t)st->nent && st->ents[fe].key.type == T_INT && st->ents[fe].key.as.i == sp[-2].as.i))
                    fe = table_find_int(st, sp[-2].as.i);
                if (fe >= 0) { gc_wb(vm, &st->h, sp[-1]); st->ents[fe].val = sp[-1]; sp -= 3; NEXT(); }
            } else if (sp[-3].type == T_NATIVE && typed_poke(sp[-3], sp[-2], sp[-1])) {
                sp -= 3;
                NEXT();
            }
            GCP();
            vm->sp = sp;
            if (sp[-3].type == T_INSTANCE) {
                if (ffi_view_setindex(vm, AS_INSTANCE(sp[-3]), sp[-2], sp[-1])) { sp -= 3; NEXT(); }
                SFunc *hf = class_op_hook(AS_INSTANCE(sp[-3])->cls, OP_SET_INDEX);
                if (hf) {
                    if (sp + 8 > vm->stack_end) { SYNC(); vm_fatal(vm, RS_MEMORY, "operand stack overflow"); }
                    sp[0] = sp[-1]; sp[-1] = sp[-2]; sp[-2] = sp[-3]; sp[-3] = v_obj(T_FUNCTION, hf); sp++;
                    nargs = 3;
                    call_kind = FK_DROP;
                    goto do_call;
                }
            }
            if (vm->lua && sp[-3].type == T_TABLE && AS_TABLE(sp[-3])->meta != NULL && sp + 8 <= vm->stack_end) {   /* a function in __newindex: called like any other */
                const SFunc *const nf = lua_newindex_fn(vm, &sp[-3], sp[-2]);
                if (nf != NULL) {
                    sp[0] = sp[-1]; sp[-1] = sp[-2]; sp[-2] = sp[-3]; sp[-3] = v_obj(T_FUNCTION, (void *)(uintptr_t)nf); sp++;
                    nargs = 3;
                    call_kind = FK_DROP;
                    goto do_call;
                }
            }
            if (set_index(vm, sp[-3], sp[-2], sp[-1])) RAISE();
            sp -= 3;
            NEXT();
        }
        case OP_GET_MEMBER: L_OP_GET_MEMBER: {
            SString *name = AS_STR(proto->consts[U16()]);
            SpValue r;
            if (sp[-1].type == T_INSTANCE) {
                const SInstance *gi = AS_INSTANCE(sp[-1]);
                SICEnt *se = &vm->sic[((uintptr_t)ipc >> 1) & (SIC_SIZE - 1)];
                if (se->site == ipc && se->cls == gi->cls) { sp[-1] = se->kind == 1 ? gi->slots[se->slot] : se->fn; NEXT(); }
                const ICEnt *ce = ic_find(vm, gi->cls, name);
                if (ce) { se->site = ipc; se->cls = gi->cls; se->kind = ce->kind; se->slot = ce->slot; se->fn = ce->fn; sp[-1] = ce->kind == 1 ? gi->slots[ce->slot] : ce->fn; NEXT(); }
            }
            SYNC();   /* a __get hook runs Sprint code above the operand stack */
            vm->sp = sp;
            if (get_member(vm, sp[-1], name, &r)) RAISE();
            sp[-1] = r;
            NEXT();
        }
        case OP_SET_MEMBER: L_OP_SET_MEMBER: {
            SString *name = AS_STR(proto->consts[U16()]);
            if (sp[-2].type == T_INSTANCE) {
                SInstance *si = AS_INSTANCE(sp[-2]);
                SICEnt *se = &vm->sic[((uintptr_t)ipc >> 1) & (SIC_SIZE - 1)];
                if (se->site == ipc && se->cls == si->cls && se->kind == 1) { gc_wb(vm, &si->h, sp[-1]); si->slots[se->slot] = sp[-1]; sp -= 2; NEXT(); }
                const ICEnt *ce = ic_find(vm, si->cls, name);
                if (ce && ce->kind == 1) { se->site = ipc; se->cls = si->cls; se->kind = 1; se->slot = ce->slot; gc_wb(vm, &si->h, sp[-1]); si->slots[ce->slot] = sp[-1]; sp -= 2; NEXT(); }
            }
            GCP();
            SYNC();   /* a __set hook runs Sprint code above the operand stack */
            vm->sp = sp;
            if (set_member(vm, sp[-2], name, sp[-1])) RAISE();
            sp -= 2;
            NEXT();
        }
        case OP_NEW_ARRAY: L_OP_NEW_ARRAY: {
            unsigned n = U16();
            GCP();
            SArray *a = array_from(vm, sp - (int)n, (int64_t)n);
            sp -= n;
            PUSH(v_obj(T_ARRAY, a));
            break;
        }
        case OP_NEW_TABLE: L_OP_NEW_TABLE: {
            unsigned n = U16();
            GCP();
            STable *t = vm_new_table(vm, (int64_t)n);
            if (table_init_small(t, sp - 2 * (int)n, n)) {   /* nil / float keys, big literals: the general path */
                t->nent = 0; t->count = 0;
                for (unsigned i = 0; i < n; i++) {
                    SpValue *kv = sp - 2 * (int)n + 2 * (int)i;
                    if (table_set(vm, t, kv[0], kv[1])) RAISE();
                }
            }
            sp -= 2 * n;
            PUSH(v_obj(T_TABLE, t));
            break;
        }
        case OP_CLOSURE: L_OP_CLOSURE: {
            uint32_t idx = (uint32_t)I32();
            GCP();
            Proto *p = vm->prog->protos[idx];
            SFunc *f = vm_new_closure_obj(vm, p, p->nupvals);
            for (int i = 0; i < p->nupvals; i++) {
                if (p->upvals[i].from_local) {
                    if (base[p->upvals[i].index].type != T_CELL) {
                        (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: captured local is not a cell");
                        RAISE();
                    }
                    f->up[i] = AS_CELL(base[p->upvals[i].index]);
                } else {
                    if (p->upvals[i].index >= fr->fn->nup) {
                        (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: bad upvalue reference");
                        RAISE();
                    }
                    f->up[i] = fr->fn->up[p->upvals[i].index];
                }
            }
            PUSH(v_obj(T_FUNCTION, f));
            break;
        }

        case OP_CALL: L_OP_CALL: {
            /* fast path: Sprint function, exact arity, no defaults/rest */
            SpValue *cfv = sp - (int)pc[0] - 1;
            if (cfv->type == T_FUNCTION) {
                SFunc *cf = AS_FUNC(*cfv);
                Proto *cp = cf->proto;
                int cn = (int)pc[0];
                if (cp && (cp->cfast == cn + 2 || (cp->cfast == 0 && proto_cfast_init(cp) == cn + 2)) && vm->nframes < vm->max_frames &&
                    cfv + 1 + cp->cneed <= vm->stack_end) {
                    TICK();
                    pc++;
#if (SP_JIT || SP_JIT_A64) && !RUN_LOOP_RECORDING   /* while a loop is being recorded the callee must run in the interpreter, or its steps are missing from the trace */
                    if (__builtin_expect(cp->pure != NULL, 0)) {   /* a pure recursive integer function: native, no frames */
                        int64_t pure_r;
                        uint64_t pure_left = left;
                        if (jit_pure_enter(vm, cp, cfv + 1, &pure_left, &pure_r)) {
                            left = pure_left;
                            sp = cfv;
                            PUSH(jit_pure_is_bool(cp) ? v_bool(pure_r != 0) : v_int(pure_r));
                            break;
                        }
                    }
#endif
                    SpValue *nb = cfv + 1;
                    for (int i = cn; i < cp->nlocals; i++) nb[i] = v_nil();
                    fr->pc = pc;
                    Frame *nf = fr + 1;
                    vm->nframes++;
                    nf->fn = cf;
                    nf->base = nb;
                    nf->kind = FK_NORMAL;   /* uev is not written: it is only read (and marked by the GC) for FK_DEFER_UNWIND and FK_CTOR frames */
                    nf->dbase = vm->ndr;
                    nf->pc = cp->code;
#if (SP_JIT || SP_JIT_A64) && !RUN_LOOP_RECORDING
                    {   /* a hot function runs as compiled code, which comes back here when it returns or leaves */
                        JitUnit *ju = cp->junit;
                        if (!ju) {
                            if (cp->jcall > 1) cp->jcall--;
                            else ju = jit_call_hot(vm, cf, nb);
                        }
                        if (ju) {
                            vm->ileft = left;
                            if (__builtin_expect(jit_run(vm, ju, nb) == JIT_YIELDED, 0)) goto co_yielded;
                            left = vm->ileft;
                            sp = vm->sp;
                            LOAD_FRAME();
                            SIDE_REQ_SWITCH();
                            break;
                        }
                    }
#endif
                    fr = nf;
                    pc = cp->code;
                    base = nb;
                    proto = cp;
                    sp = nb + cp->nlocals;
                    break;
                }
            }
            goto call_general;
        }
        case OP_Q_INVOKE_CO_RESUME: L_OP_Q_INVOKE_CO_RESUME: {
            /* coroutine.resume(co): the site cache says this site's receiver is the coroutine module, so skip the member lookup and
             * the native-call path and switch contexts directly (what do_call does after co_resume returns "switch") */
            SpValue *ov = sp - 2;
            if (pc[2] == 1 && ov[0].type == T_MODULE && ov[1].type == T_COROUTINE) {
                const SICEnt *se = &vm->sic[((uintptr_t)ipc >> 1) & (SIC_SIZE - 1)];
                SCoroutine *co = AS_CO(ov[1]);
                if (se->site == ipc && se->kind == 3 && (const void *)se->cls == (const void *)AS_MODULE(ov[0]) && co->status == CO_SUSPENDED) {
                    pc += 3;
                    TICK();
                    co->resume_for = 0;
                    co->lua_mode = 0;
                    vm->sw_co = co;
                    vm->sw_kind = SW_RESUME;
                    sp = ov;
                    goto do_resume;
                }
            }
            goto call_general;
        }
        case OP_Q_INVOKE_CO_STATUS: L_OP_Q_INVOKE_CO_STATUS: {
            SpValue *ov = sp - 2;
            if (pc[2] == 1 && ov[0].type == T_MODULE && ov[1].type == T_COROUTINE) {
                const SICEnt *se = &vm->sic[((uintptr_t)ipc >> 1) & (SIC_SIZE - 1)];
                if (se->site == ipc && se->kind == 3 && (const void *)se->cls == (const void *)AS_MODULE(ov[0])) {
                    int cst = AS_CO(ov[1])->status;
                    pc += 3;
                    TICK();
                    sp = ov;
                    PUSH(v_obj(T_STRING, vm->co_status_names[cst >= CO_SUSPENDED && cst <= CO_DEAD ? cst : CO_DEAD]));
                    NEXT();
                }
            }
            goto call_general;
        }
        case OP_INVOKE_NAMED: L_OP_INVOKE_NAMED: {
            SString *mn = AS_STR(proto->consts[U16()]);
            const int na = (int)U8();
            const SString *spec = AS_STR(proto->consts[U16()]);
            SpValue *ov = sp - na - 1;
            if (sp + 8 > vm->stack_end) { SYNC(); vm_fatal(vm, RS_MEMORY, "operand stack overflow"); }
            if (ov->type == T_INSTANCE) {
                const ICEnt *ce = ic_find(vm, AS_INSTANCE(*ov)->cls, mn);
                if (ce && ce->kind == 2 && ce->fn.type == T_FUNCTION && AS_FUNC(ce->fn)->proto && named_match(AS_FUNC(ce->fn)->proto, spec, na)) {
                    for (int mi = na; mi >= 0; mi--) ov[mi + 1] = ov[mi];
                    ov[0] = ce->fn;
                    sp++;
                    nargs = na + 1;
                    goto do_call;
                }
            }
            SpValue ret = v_nil();
            for (int i = 0; i < 4; i++) PUSH(v_nil());
            GCP();
            SYNC();
            const int nr = lib_named_slow(vm, mn, spec, na, ov, &ret);
            left = vm->ileft;
            if (nr) RAISE();
            sp = ov;
            PUSH(ret);
            break;
        }
        case OP_Q_INVOKE_STR_SLICE: case OP_Q_INVOKE_STR_FIND: case OP_Q_INVOKE_STR_CONTAINS:
        case OP_Q_INVOKE_STR_STARTS_WITH: case OP_Q_INVOKE_STR_ENDS_WITH: case OP_Q_INVOKE_STR_COUNT:
        case OP_Q_INVOKE_STR_SPLIT: case OP_Q_INVOKE_STR_SPLIT_LINES: case OP_Q_INVOKE_STR_TRIM:
        case OP_Q_INVOKE_STR_TRIM_START: case OP_Q_INVOKE_STR_TRIM_END: case OP_Q_INVOKE_STR_UPPER:
        case OP_Q_INVOKE_STR_LOWER: case OP_Q_INVOKE_STR_REPLACE: case OP_Q_INVOKE_STR_REPEAT:
        case OP_Q_INVOKE_STR_CHAR_COUNT: case OP_Q_INVOKE_STR_CHAR_AT: case OP_Q_INVOKE_STR_IS_BOUNDARY:
        case OP_Q_INVOKE_STR_CODEPOINTS:
        case OP_CALL_SPREAD: L_OP_CALL_SPREAD: case OP_INVOKE_SPREAD: L_OP_INVOKE_SPREAD:
        case OP_INVOKE: L_OP_INVOKE: call_general: {
            int op = pc[-1];
            SString *mname = NULL;
            int qstr_id = op >= OP_Q_INVOKE_STR_FIRST && op <= OP_Q_INVOKE_STR_LAST ? op - OP_Q_INVOKE_STR_FIRST : -1;
            if (op == OP_INVOKE || op == OP_INVOKE_SPREAD || qstr_id >= 0 || op == OP_Q_INVOKE_CO_RESUME || op == OP_Q_INVOKE_CO_STATUS || op == OP_Q_ONE) mname = AS_STR(proto->consts[U16()]);
            nargs = (int)U8();
            if (op == OP_CALL_SPREAD || op == OP_INVOKE_SPREAD) {
                SpValue arr = sp[-1];
                if (arr.type != T_ARRAY && vm->lua && proto->lua) {   /* Lua: a call that gave one value (L.mv) */
                    nargs++;
                    goto spread_done;
                }
                if (arr.type != T_ARRAY) {
                    (void)vm_set_error(vm, E_TYPE, "spread argument must be an array, not %s", type_name(arr));
                    RAISE();
                }
                SArray *a = AS_ARRAY(arr);
                sp--;
                if (nargs + a->len > 255) { (void)vm_set_error(vm, E_TYPE, "too many arguments (limit 255)"); RAISE(); }
                if (vm->lua && sp + a->len + 8 > vm->stack_end) { (void)vm_set_error(vm, E_RUNTIME, "stack overflow"); RAISE(); }
                if (sp + a->len + 8 > vm->stack_end) vm_fatal(vm, RS_MEMORY, "operand stack overflow");
                for (int64_t i = 0; i < a->len; i++) PUSH(array_get(a, i));
                nargs += (int)a->len;
            }
            spread_done:
            if (mname) {
                SpValue *ov = sp - nargs - 1;
                SpValue recv = *ov;
                if (qstr_id >= 0 && recv.type == T_STRING) {
                    SpValue ret = v_nil();
                    GCP();
                    SYNC();
                    int nerr = lib_invoke_string_method_id(vm, recv, (unsigned)qstr_id, nargs + 1, ov, &ret);
                    left = vm->ileft;
                    if (nerr) RAISE();
                    sp = ov;
                    PUSH(ret);
                    break;
                }
                if (recv.type == T_ARRAY && nargs == 1 && str_hash(mname) == vm->h_append && mname->len == 6 &&
                    (mname->dp[0] == 'a' && mname->dp[1] == 'p' && mname->dp[2] == 'p' && mname->dp[3] == 'e' && mname->dp[4] == 'n' && mname->dp[5] == 'd') && AS_ARRAY(recv)->len < AS_ARRAY(recv)->cap) {
                    /* array.append without growth: no allocation, no GC point */
                    SArray *aa = AS_ARRAY(recv);
                    (void)array_push(vm, aa, ov[1]);
                    sp = ov;
                    PUSH(v_nil());
                    break;
                }
                if (recv.type == T_ARRAY && nargs == 0 && mname->len == 3 && str_hash(mname) == vm->h_pop && AS_ARRAY(recv)->len > 0 &&
                    (mname->dp[0] == 'p' && mname->dp[1] == 'o' && mname->dp[2] == 'p')) {
                    /* array.pop on a non-empty array: no allocation, no GC point */
                    SArray *pa = AS_ARRAY(recv);
                    SpValue pv = array_get(pa, pa->len - 1);
                    pa->len--;
                    sp = ov;
                    PUSH(pv);
                    break;
                }
                if (recv.type == T_ARRAY && ((vm->hof_bloom >> (str_hash(mname) & 31U)) & 1U) != 0U) {
                    /* array.map(f) and friends run as Sprint code (_hof): [fn, array, f] is called like a method */
                    int hi = hof_find(mname, nargs);
                    if (hi >= 0 && (ov[1].type == T_FUNCTION || ov[1].type == T_CLASS) && vm->slots[vm->hof_slot[hi]].type == T_FUNCTION) {
                        if (sp + 8 > vm->stack_end) { SYNC(); vm_fatal(vm, RS_MEMORY, "operand stack overflow"); }
                        for (int mi = nargs; mi >= 0; mi--) ov[mi + 1] = ov[mi];
                        ov[0] = vm->slots[vm->hof_slot[hi]];
                        sp++;
                        nargs++;
                        goto do_call;
                    }
                }
                if (recv.type == T_ARRAY || recv.type == T_STRING || recv.type == T_NATIVE) {
                    SpValue ret = v_nil();
                    int found = 0;
                    GCP();
                    SYNC();
                    int nerr = lib_invoke_builtin_method_s(vm, recv, mname, nargs + 1, ov, &ret, &found);
                    left = vm->ileft;
                    if (nerr) RAISE();
                    if (!found) {
                        (void)vm_set_error(vm, E_NAME, "'%s' has no method '%s'", type_name(recv), mname->dp);
                        RAISE();
                    }
                    sp = ov;
                    PUSH(ret);
                    break;
                }
                SpValue fv;
                if (recv.type == T_TABLE || recv.type == T_MODULE) {
                    vm->sp = sp;
                    if (recv.type == T_MODULE ? !mc_get(vm, AS_MODULE(recv)->exports, mname, &fv) && get_member(vm, recv, mname, &fv) : get_member(vm, recv, mname, &fv)) RAISE();
                    *ov = fv;
                    if (recv.type == T_MODULE && (op == OP_Q_INVOKE_CO_RESUME || op == OP_Q_INVOKE_CO_STATUS) && fv.type == T_FUNCTION &&
                        AS_FUNC(fv)->nat == &co_fns[op == OP_Q_INVOKE_CO_RESUME ? 1 : 2]) {   /* remember this site: its receiver is the coroutine module */
                        SICEnt *se = &vm->sic[((uintptr_t)ipc >> 1) & (SIC_SIZE - 1)];
                        se->site = ipc; se->cls = (const SClass *)(const void *)AS_MODULE(recv); se->kind = 3; se->slot = 0; se->fn = fv;
                    }
                } else if (recv.type == T_INSTANCE) {
                    SInstance *in = AS_INSTANCE(recv);
                    const ICEnt *ce = ic_find(vm, in->cls, mname);
                    if (ce && ce->kind == 1) {
                        *ov = in->slots[ce->slot];
                    } else if (ce) {
                        fv = ce->fn;
                        if (sp + 8 > vm->stack_end) { SYNC(); vm_fatal(vm, RS_MEMORY, "operand stack overflow"); }
                        for (int mi = nargs; mi >= 0; mi--) ov[mi + 1] = ov[mi];
                        ov[0] = fv;
                        sp++;
                        nargs++;
                    } else {
                        /* no field or method: the class's __get hook (or its error) decides; a function it returns is called without self */
                        vm->sp = sp;
                        if (get_member(vm, recv, mname, &fv)) RAISE();
                        *ov = fv;
                    }
                } else if (recv.type == T_CLASS) {
                    vm->sp = sp;
                    if (get_member(vm, recv, mname, &fv)) RAISE();
                    *ov = fv;
                } else {
                    (void)vm_set_error(vm, E_TYPE, "'%s' object has no method '%s'", type_name(recv), mname->dp);
                    RAISE();
                }
            }
            goto do_call;
        }

        case OP_RETURN: L_OP_RETURN:
        case OP_RETURN_NIL: L_OP_RETURN_NIL: {
            SpValue r = pc[-1] == OP_RETURN ? sp[-1] : v_nil();
            int idx = vm->nframes - 1;
            if (fr->kind == FK_NORMAL && idx > 0 && (vm->nh == 0 || vm->handlers[vm->nh - 1].frame < idx)) {
                /* fast path: plain return into the calling frame */
                sp = fr->base - 1;
                *sp++ = r;
                vm->nframes = idx;
                fr--;
                pc = fr->pc;
                base = fr->base;
                proto = fr->fn->proto;
                break;
            }
            int fkind = fr->kind;
            SpValue fuev = fr->uev;
            while (vm->nh > 0 && vm->handlers[vm->nh - 1].frame >= idx) vm->nh--;
            sp = fr->base - 1;
            vm->nframes--;
            if (fkind == FK_BOUNDARY) { /* sp_call / vm_call frame (also the only frame for a host call) */
                vm->bret = r;
                vm->sp = sp;
                RET(RS_OK);
            }
            if (vm->nframes == 0) {
                if (vm->cur_co) {
                    SCoroutine *co = vm->cur_co;
                    co->status = CO_DEAD;
                    const uint8_t *fexit = co->for_exit;
                    int wasfor = co->resume_for;
                    co->resume_for = 0;
                    if (co->lua_mode == 1U) r = lua_resumed(vm, r);
                    exec_load(vm, &co->caller);
                    vm->cur_co = co->resumer;
                    if (vm->cur_co) vm->cur_co->status = CO_RUNNING;
                    vm_co_release(vm, co);
                    sp = vm->sp;
                    LOAD_FRAME();
                    if (co->nested) { co->nested = 0; vm->bret = r; RET(RS_OK); }
                    if (wasfor) pc = fexit;
                    else PUSH(r);
                    continue;
                }
                vm->sp = sp;
                RET(RS_OK);
            }
            if (fkind == FK_NORMAL) PUSH(r);
            else if (fkind == FK_CTOR) PUSH(fuev);
            LOAD_FRAME();
            if (fkind == FK_DEFER_UNWIND) {
                ev = fuev;
                goto unwind;
            }
            break;
        }

        case OP_FOR_PREP: L_OP_FOR_PREP: {
            unsigned s = U16();
            SpValue it = *--sp;
            if (it.type != T_ARRAY && it.type != T_STRING && !typed_is(it) && it.type != T_TABLE && it.type != T_COROUTINE && it.type != T_ITERATOR) {
                (void)vm_set_error(vm, E_TYPE, "'%s' object is not iterable", type_name(it));
                RAISE();
            }
            if (vm->lua && it.type == T_ITERATOR) {
                const int64_t lf = lua_for_state(AS_ITER(it));
                if (lf != 0) { base[s] = lua_for_table(AS_ITER(it), lf); base[s + 1] = v_int(0); base[s + 2] = v_int(lf); break; }
            }
            base[s] = it;
            base[s + 1] = v_int(0);
            base[s + 2] = v_int(it.type == T_TABLE ? (int64_t)AS_TABLE(it)->version : 0);
            break;
        }
        case OP_FOR_NEXT: L_OP_FOR_NEXT: {
            unsigned s = U16();
            unsigned n = U8();
            int32_t off = I32();
            SpValue it = base[s];
            if (it.type == T_ARRAY) {
                SArray *a = AS_ARRAY(it);
                int64_t cur = base[s + 1].as.i;
                if (base[s + 1].type != T_INT || cur < 0) { (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: bad loop state"); RAISE(); }
                if (cur >= a->len) { pc += off; break; }
                base[s + 1] = v_int(cur + 1);
                if (n == 2) PUSH(v_int(cur));
                PUSH(array_get(a, cur));
            } else if (it.type == T_NATIVE) {   /* a typed array (OP_FOR_PREP admits no other native) */
                int64_t cur = base[s + 1].as.i;
                if (base[s + 1].type != T_INT || cur < 0) { (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: bad loop state"); RAISE(); }
                if (cur >= typed_len(it)) { pc += off; break; }
                SpValue tv;
                (void)typed_peek(it, v_int(cur), &tv);
                base[s + 1] = v_int(cur + 1);
                if (n == 2) PUSH(v_int(cur));
                PUSH(tv);
            } else if (it.type == T_STRING) {   /* for c in "text": the code points, as codepoints() */
                int64_t cur = base[s + 1].as.i;
                if (base[s + 1].type != T_INT || cur < 0) { (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: bad loop state"); RAISE(); }
                if (n != 1) {
                    SYNC();
                    (void)vm_set_error(vm, E_TYPE, "iterator 'codepoints' yields 1 value(s) per step, but the loop has %u variable(s)", n);
                    RAISE();
                }
                if (cur >= (int64_t)AS_STR(it)->len) { pc += off; break; }
                const int64_t cp = sp_cp_next(AS_STR(it), &cur);
                base[s + 1] = v_int(cur);
                PUSH(v_int(cp));
            } else if (it.type == T_ITERATOR) {
                SIterator *iter = AS_ITER(it);
                if ((int)n != iter->cls->arity) {
                    SYNC();
                    (void)vm_set_error(vm, E_TYPE, "iterator '%s' yields %d value(s) per step, but the loop has %u variable(s)",
                                       iter->cls->kind, iter->cls->arity, n);
                    RAISE();
                }
                if (iter->done) { pc += off; break; }
                SpValue out[2] = {v_nil(), v_nil()};
                SYNC();
                int r = iter->cls->next(vm, iter, out);
                if (r == 1) { iter->done = 1; pc += off; break; }
                if (r == 2) { iter->done = 1; RAISE(); }
                PUSH(out[0]);
                if (n == 2) PUSH(out[1]);
            } else if (it.type == T_COROUTINE) {
                SCoroutine *co = AS_CO(it);
                if (n == 2) {
                    SYNC();
                    (void)vm_set_error(vm, E_TYPE, "a coroutine yields one value; use a single loop variable");
                    RAISE();
                }
                if (co->status == CO_DEAD) { pc += off; break; }
                if (co->status != CO_SUSPENDED) {
                    SYNC();
                    (void)vm_set_error(vm, E_RUNTIME, "cannot resume a coroutine that is not suspended");
                    RAISE();
                }
                co->resume_for = 1;
                co->lua_mode = 0;
                co->for_exit = pc + off;
                vm->sw_co = co;
                vm->sw_kind = SW_RESUME;
                goto do_resume;
            } else {
                if (it.type != T_TABLE || base[s + 1].type != T_INT || base[s + 1].as.i < 0) {
                    (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: bad loop state");
                    RAISE();
                }
                STable *t = AS_TABLE(it);
                if (base[s + 2].as.i == LUA_FOR_IPAIRS) {
                    SpValue ik, iv;
                    if (!lua_ipairs_at(t, base[s + 1].as.i, &ik, &iv)) { pc += off; break; }
                    base[s + 1] = v_int(base[s + 1].as.i + 1);
                    PUSH(ik);
                    if (n == 2) PUSH(iv);
                    break;
                }
                if ((int64_t)t->version != base[s + 2].as.i && base[s + 2].as.i != LUA_FOR_PAIRS && base[s + 2].as.i != LUA_FOR_PAIRS_LIST) {
                    (void)vm_set_error(vm, E_RUNTIME, "table was modified during iteration");
                    RAISE();
                }
                SpValue k, v;
                int64_t nx = table_next(t, base[s + 1].as.i, &k, &v);
                if (nx < 0) { pc += off; break; }
                base[s + 1] = v_int(nx);
                PUSH(k);
                if (n == 2) PUSH(v);
            }
            break;
        }
        case OP_RANGE_PREP: L_OP_RANGE_PREP: {
            unsigned s = U16();
            SpValue a = sp[-3], b = sp[-2], c = sp[-1];
            if (a.type != T_INT || b.type != T_INT || c.type != T_INT) {
                (void)vm_set_error(vm, E_TYPE, "range() arguments must be int");
                RAISE();
            }
            if (c.as.i == 0) { (void)vm_set_error(vm, E_VALUE, "range() step must not be zero"); RAISE(); }
            base[s] = a;
            base[s + 1] = b;
            base[s + 2] = c;
            sp -= 3;
            break;
        }
        case OP_RANGE_NEXT: L_OP_RANGE_NEXT: q_range_next: {
            unsigned s = U16();
            int32_t off = I32();
            if (base[s].type != T_INT || base[s + 1].type != T_INT || base[s + 2].type != T_INT || base[s + 2].as.i == 0) {
                (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: bad range state");
                RAISE();
            }
            int64_t cur = base[s].as.i, stop = base[s + 1].as.i, step = base[s + 2].as.i;
            if (step > 0 ? cur >= stop : cur <= stop) { pc += off; break; }
            PUSH(v_int(cur));
            int64_t nx;
            if (add_ovf(cur, step, &nx)) nx = stop; /* past the end of the int range: terminate */
            base[s] = v_int(nx);
            break;
        }

        case OP_THROW: L_OP_THROW: {
            SpValue v = sp[-1];
            if (v.type != T_ERROR) {
                (void)vm_set_error(vm, E_TYPE, "only error values can be thrown, not %s", type_name(v));
                RAISE();
            }
            sp--;
            vm->pend_obj = v;
            RAISE();
        }
        case OP_RETHROW_WITH: L_OP_RETHROW_WITH: {
            unsigned s = U16();
            SpValue e2 = sp[-1];
            if (base[s].type != T_ERROR || e2.type != T_ERROR) { (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: RETHROW_WITH"); RAISE(); }
            sp--;
            vm->pend_obj = combine_errors(vm, base[s], e2);
            RAISE();
        }
        case OP_FINALLY_BEGIN: L_OP_FINALLY_BEGIN:
        case OP_TRY_BEGIN: L_OP_TRY_BEGIN: {
            int32_t off = I32();
            if (vm->nh >= vm->hcap && vm->lua) {
                SYNC();
                if (!co_grow(vm)) { (void)vm_set_error(vm, E_RUNTIME, "stack overflow"); RAISE(); }
                sp = vm->sp;
                LOAD_FRAME();
            }
            if (vm->nh >= vm->hcap) { SYNC(); vm_fatal(vm, RS_MEMORY, "try nesting limit exceeded"); }
            Handler *h = &vm->handlers[vm->nh++];
            h->frame = vm->nframes - 1;
            h->pc = pc + off;
            h->sp = sp;
            h->ddepth = vm->ndr;
            h->fin = pc[-5] == OP_FINALLY_BEGIN;
            break;
        }
        case OP_TRY_END: L_OP_TRY_END: vm->nh--; break;

        case OP_PANIC: L_OP_PANIC: {
            SpValue pv = sp[-1];
            GCP();
            SString *msg = vm_to_string(vm, pv);
            sp--;
            SYNC();
            vm->pend_obj = v_obj(T_ERROR, vm_make_error(vm, E_PANIC, vm_new_string(vm, "Panic", 5), msg));
            RAISE();
        }
        case OP_DEFER_SCOPE: L_OP_DEFER_SCOPE: { unsigned s = U16(); base[s] = v_int(vm->ndr); break; }
        case OP_RUN_DEFERS: L_OP_RUN_DEFERS: {
            unsigned s = U16();
            if (vm->ndr > base[s].as.i) {
                fr->pc = ipc;
                pc = ipc;
                defer_mode = FK_DEFER_RUN;
                goto start_defer;
            }
            break;
        }
        case OP_DEFER: L_OP_DEFER: {
            int n = (int)U8();
            SpValue *fv = sp - n - 1;
            SYNC();
            if (fv->type == T_CLASS) *fv = v_obj(T_FUNCTION, AS_CLASS(*fv)->ctor);
            if (check_callable(vm, fv, n)) RAISE();
            defer_register(vm, fv, n + 1, NULL);
            sp = fv;
            break;
        }
        case OP_DEFER_INVOKE: L_OP_DEFER_INVOKE: {
            SString *mname = AS_STR(proto->consts[U16()]);
            int n = (int)U8();
            SpValue *ov = sp - n - 1;
            SYNC();
            if (ov->type == T_ARRAY || ov->type == T_STRING) {
                if (!sp_invoke_method_exists(ov->type, mname->dp, mname->len)) {
                    (void)vm_set_error(vm, E_NAME, "'%s' has no method '%s'", type_name(*ov), mname->dp);
                    RAISE();
                }
                defer_register(vm, ov, n + 1, mname);
            } else {
                SpValue fv;
                int nv = n + 1;
                if (ov->type != T_TABLE && ov->type != T_MODULE && ov->type != T_INSTANCE && ov->type != T_CLASS) {
                    (void)vm_set_error(vm, E_TYPE, "'%s' object has no method '%s'", type_name(*ov), mname->dp);
                    RAISE();
                }
                vm->sp = sp;
                if (get_member(vm, *ov, mname, &fv)) RAISE();
                if (ov->type == T_INSTANCE && fv.type == T_FUNCTION &&
                    table_get_sstr(AS_INSTANCE(*ov)->cls->methods, mname, &(SpValue){0})) {
                    if (sp + 8 > vm->stack_end) vm_fatal(vm, RS_MEMORY, "operand stack overflow");
                    memmove(ov + 1, ov, (size_t)(n + 1) * sizeof *ov);
                    ov[0] = fv;
                    sp++;
                    nv++;
                } else {
                    *ov = fv;
                }
                if (ov->type == T_CLASS) *ov = v_obj(T_FUNCTION, AS_CLASS(*ov)->ctor);
                if (check_callable(vm, ov, nv - 1)) RAISE();
                defer_register(vm, ov, nv, NULL);
            }
            sp = ov;
            break;
        }

        case OP_DEFER_CHECK: L_OP_DEFER_CHECK: {
            const int n = (int)U8();
            SpValue *fv = sp - n - 1;
            SYNC();
            if (fv->type == T_CLASS) *fv = v_obj(T_FUNCTION, AS_CLASS(*fv)->ctor);
            if (check_callable(vm, fv, n)) RAISE();
            break;
        }
        case OP_DEFER_MEMBER: L_OP_DEFER_MEMBER: {
            SString *mname = AS_STR(proto->consts[U16()]);
            const int n = (int)U8();
            const SpValue o = sp[-n - 1];
            SpValue fv = v_nil();
            SYNC();
            if (o.type == T_ARRAY || o.type == T_STRING) {
                if (!sp_invoke_method_exists(o.type, mname->dp, mname->len)) {
                    (void)vm_set_error(vm, E_NAME, "'%s' has no method '%s'", type_name(o), mname->dp);
                    RAISE();
                }
            } else {
                int same;   /* the call on the way out finds the same function: methods and the exports of a module do not change */
                if (o.type != T_TABLE && o.type != T_MODULE && o.type != T_INSTANCE && o.type != T_CLASS) {
                    (void)vm_set_error(vm, E_TYPE, "'%s' object has no method '%s'", type_name(o), mname->dp);
                    RAISE();
                }
                if (get_member(vm, o, mname, &fv)) RAISE();
                same = o.type == T_INSTANCE && fv.type == T_FUNCTION && table_get_sstr(AS_INSTANCE(o)->cls->methods, mname, &(SpValue){0});
                if (fv.type == T_CLASS) fv = v_obj(T_FUNCTION, AS_CLASS(fv)->ctor);
                if (check_callable(vm, &fv, same ? n + 1 : n)) RAISE();
                if (same || o.type == T_MODULE) fv = v_nil();
            }
            PUSH(fv);
            break;
        }

        case OP_NEW_INSTANCE: L_OP_NEW_INSTANCE: {
            if (sp[-1].type != T_CLASS) { (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: NEW_INSTANCE needs a class"); RAISE(); }
            GCP();
            sp[-1] = v_obj(T_INSTANCE, vm_new_instance(vm, AS_CLASS(sp[-1])));
            break;
        }
        case OP_SET_SLOT: L_OP_SET_SLOT: {
            unsigned i = U16();
            if (sp[-2].type != T_INSTANCE || (int)i >= AS_INSTANCE(sp[-2])->nslots) {
                (void)vm_set_error(vm, E_RUNTIME, "corrupt bytecode: bad instance slot");
                RAISE();
            }
            gc_wb(vm, &AS_INSTANCE(sp[-2])->h, sp[-1]);
            AS_INSTANCE(sp[-2])->slots[i] = sp[-1];
            sp -= 2;
            break;
        }
        case OP_CTOR_CHECK: L_OP_CTOR_CHECK: {
            unsigned s = U16();
            SpValue a = base[s];
            if (a.type == T_ARRAY && AS_ARRAY(a)->len > 0) {
                SYNC();
                (void)vm_set_error(vm, E_TYPE, "%s() takes no arguments but %lld were given", proto->name ? proto->name : "class",
                                   (long long)AS_ARRAY(a)->len);
                RAISE();
            }
            break;
        }
        case OP_RAISE_ERR: L_OP_RAISE_ERR: {
            int code = (int)U8();
            SString *m = AS_STR(proto->consts[U16()]);
            SYNC();
            (void)vm_set_error(vm, code, "%s", m->dp);
            RAISE();
        }
        case OP_CLASS: L_OP_CLASS: {
            const ClassInfo *ci = &vm->prog->classes[U16()];
            GCP();
            SYNC();
            int nm = ci->nmethods;
            SpValue *ms = sp - nm;
            SpValue pv = ms[-1];
            SClass *parent = pv.type == T_CLASS ? AS_CLASS(pv) : NULL;
            SClass *cls = vm_new_class(vm, vm_new_string(vm, ci->name, strlen(ci->name)), parent);
            int nf = 0;
            if (parent) {
                SpValue k, val;
                int64_t cur = 0;
                while ((cur = table_next(parent->fields, cur, &k, &val)) >= 0) (void)table_set(vm, cls->fields, k, val);
                cur = 0;
                while ((cur = table_next(parent->methods, cur, &k, &val)) >= 0) (void)table_set(vm, cls->methods, k, val);
                nf = parent->nfields;
            }
            for (int i = 0; i < ci->nfields; i++)
                table_set_str(vm, cls->fields, ci->field_names[i], strlen(ci->field_names[i]), v_int(nf++));
            cls->nfields = nf;
            for (int i = 0; i < nm; i++)
                table_set_str(vm, cls->methods, ci->method_names[i], strlen(ci->method_names[i]), ms[i]);
            cls->ctor = vm_new_closure_obj(vm, vm->prog->protos[ci->ctor_proto], 0);
            sp = ms;
            sp[-1] = v_obj(T_CLASS, cls);
            break;
        }
        case OP_YIELD: L_OP_YIELD: {
            if (!vm->cur_co) {
                SYNC();
                (void)vm_set_error(vm, E_RUNTIME, "yield outside of a coroutine");
                RAISE();
            }
            for (int i = 0; i < vm->nframes; i++)
                if ((vm->frames[i].kind != FK_NORMAL && vm->frames[i].kind != FK_CTOR && vm->frames[i].kind != FK_DROP) ||
                    (i + 1 < vm->nframes && *vm->frames[i].pc == OP_NOP)) {   /* it returns to a NOP: the call of a defer compiled in place */
                    SYNC();
                    (void)vm_set_error(vm, E_RUNTIME, "cannot yield from a deferred call or a native callback");
                    RAISE();
                }
            const SpValue yv = sp[-1];
            sp--;
            SYNC();
            const SpValue yr = co_suspend(vm, yv);
            sp = vm->sp;
            LOAD_FRAME();
            PUSH(yr);
            break;
        }
        case OP_TEST_ARRAY: L_OP_TEST_ARRAY: {
            unsigned n = U16();
            SpValue v = sp[-1];
            sp[-1] = v_bool(v.type == T_ARRAY && (uint64_t)AS_ARRAY(v)->len == n);
            break;
        }
        case OP_TEST_HAS: L_OP_TEST_HAS: {
            SString *k = AS_STR(proto->consts[U16()]);
            SpValue v = sp[-1];
            int has = 0;
            SpValue tmp;
            if (v.type == T_TABLE) has = table_get_str(AS_TABLE(v), k->dp, k->len, &tmp);
            else if (v.type == T_INSTANCE) has = table_get_str(AS_INSTANCE(v)->cls->fields, k->dp, k->len, &tmp);
            sp[-1] = v_bool(has);
            break;
        }
        case OP_MATCH_FAIL: L_OP_MATCH_FAIL: {
            char buf[120];
            Out w = {0};
            w.dst = buf;
            w.cap = sizeof buf - 1;
            fmt_value(vm, sp[-1], 0, 1, &w);
            buf[w.len < w.cap ? w.len : w.cap] = 0;
            sp--;
            SYNC();
            (void)vm_set_error(vm, E_MATCH, "no case matched %s", buf);
            RAISE();
        }

        case OP_ASSERT_FAIL: L_OP_ASSERT_FAIL: {
            SpValue m = sp[-1];
            SString *msg;
            GCP();
            msg = m.type == T_NIL ? vm_new_string(vm, "assertion failed", 16) : vm_to_string(vm, m);
            sp--;
            SYNC();
            fr->pc = ipc;
            vm->pend_obj = v_obj(T_ERROR, vm_make_error(vm, E_ASSERT, vm->type_names[0] ? vm_new_string(vm, "AssertionError", 14) : NULL, msg));
            RAISE();
        }

        case OP_Q_LLI_ADD: L_OP_Q_LLI_ADD: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4), qr;
            if (qx.type != T_INT || add_ovf(qx.as.i, qk, &qr)) goto q_deopt;
            
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLI_SUB: L_OP_Q_LLI_SUB: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4), qr;
            if (qx.type != T_INT || sub_ovf(qx.as.i, qk, &qr)) goto q_deopt;
            
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLI_MOD: L_OP_Q_LLI_MOD: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4), qr;
            if (qx.type != T_INT || qk <= 0) goto q_deopt;
            if ((qk & (qk - 1)) == 0) qr = qx.as.i & (qk - 1);
            else if ((((uint64_t)qx.as.i | (uint64_t)qk) >> 32) == 0) qr = (int64_t)((uint32_t)qx.as.i % (uint32_t)qk); /* 32-bit div is much cheaper */
            else { qr = qx.as.i % qk; if (qr < 0) qr += qk; }
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLI_LT: L_OP_Q_LLI_LT: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
            PUSH(v_bool(qx.as.i < qk)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLI_LE: L_OP_Q_LLI_LE: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
            PUSH(v_bool(qx.as.i <= qk)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLI_GT: L_OP_Q_LLI_GT: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
            PUSH(v_bool(qx.as.i > qk)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLI_GE: L_OP_Q_LLI_GE: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
            PUSH(v_bool(qx.as.i >= qk)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLI_EQ: L_OP_Q_LLI_EQ: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
            PUSH(v_bool(qx.as.i == qk)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLI_NE: L_OP_Q_LLI_NE: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
            PUSH(v_bool(qx.as.i != qk)); pc = ipc + 7; NEXT();
        }
        case OP_Q_ADD_L: L_OP_Q_ADD_L: {
            SpValue qa = sp[-1], qb = base[rd16(ipc + 1)];
            int64_t qr;
            if (qa.type == T_INT && qb.type == T_INT) { if (add_ovf(qa.as.i, qb.as.i, &qr)) goto q_deopt; sp[-1] = v_int(qr); }
            else if (qa.type == T_FLOAT && qb.type == T_FLOAT) sp[-1] = v_float(qa.as.f + qb.as.f);
            else goto q_deopt;
            pc = ipc + 4; NEXT();
        }
        case OP_Q_SUB_L: L_OP_Q_SUB_L: {
            SpValue qa = sp[-1], qb = base[rd16(ipc + 1)];
            int64_t qr;
            if (qa.type == T_INT && qb.type == T_INT) { if (sub_ovf(qa.as.i, qb.as.i, &qr)) goto q_deopt; sp[-1] = v_int(qr); }
            else if (qa.type == T_FLOAT && qb.type == T_FLOAT) sp[-1] = v_float(qa.as.f - qb.as.f);
            else goto q_deopt;
            pc = ipc + 4; NEXT();
        }
        case OP_Q_MUL_L: L_OP_Q_MUL_L: {
            SpValue qa = sp[-1], qb = base[rd16(ipc + 1)];
            int64_t qr;
            if (qa.type == T_INT && qb.type == T_INT) { if (mul_ovf(qa.as.i, qb.as.i, &qr)) goto q_deopt; sp[-1] = v_int(qr); }
            else if (qa.type == T_FLOAT && qb.type == T_FLOAT) sp[-1] = v_float(qa.as.f * qb.as.f);
            else goto q_deopt;
            pc = ipc + 4; NEXT();
        }
        case OP_Q_DIV_L: L_OP_Q_DIV_L: {
            SpValue qa = sp[-1], qb = base[rd16(ipc + 1)];
            if (qa.type != T_FLOAT || qb.type != T_FLOAT || sp_feq(qb.as.f, 0.0)) goto q_deopt;
            sp[-1] = v_float(qa.as.f / qb.as.f);
            pc = ipc + 4; NEXT();
        }
        case OP_Q_MODEQ_JF: case OP_Q_MODNE_JF: L_OP_Q_MODEQ_JF: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qm = (int16_t)(uint16_t)rd16(ipc + 4), qk = (int16_t)(uint16_t)rd16(ipc + 8), qr;
            if (qx.type != T_INT || qm <= 0) goto q_deopt;
            if ((qm & (qm - 1)) == 0) qr = qx.as.i & (qm - 1);
            else if ((((uint64_t)qx.as.i | (uint64_t)qm) >> 32) == 0) qr = (int64_t)((uint32_t)qx.as.i % (uint32_t)qm);
            else { qr = qx.as.i % qm; if (qr < 0) qr += qm; }
            pc = ipc + 16;
            if ((qr == qk) != (ipc[0] == OP_Q_MODEQ_JF)) { int32_t qo = (int32_t)rd32(ipc + 12); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLI_LT_JF: L_OP_Q_LLI_LT_JF: q_lli_lt_jf: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!(qx.as.i < qk)) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLI_LE_JF: L_OP_Q_LLI_LE_JF: q_lli_le_jf: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!(qx.as.i <= qk)) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLI_GT_JF: L_OP_Q_LLI_GT_JF: q_lli_gt_jf: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!(qx.as.i > qk)) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLI_GE_JF: L_OP_Q_LLI_GE_JF: q_lli_ge_jf: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!(qx.as.i >= qk)) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLI_EQ_JF: L_OP_Q_LLI_EQ_JF: q_lli_eq_jf: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!(qx.as.i == qk)) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLI_NE_JF: L_OP_Q_LLI_NE_JF: q_lli_ne_jf: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4);
            if (qx.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!(qx.as.i != qk)) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLL_ADD: L_OP_Q_LLL_ADD: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int64_t qr;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) { PUSH(v_float(qx.as.f + qy.as.f)); pc = ipc + 7; NEXT(); }
            if (qx.type != T_INT || qy.type != T_INT || add_ovf(qx.as.i, qy.as.i, &qr)) goto q_deopt;
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_SUB: L_OP_Q_LLL_SUB: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int64_t qr;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) { PUSH(v_float(qx.as.f - qy.as.f)); pc = ipc + 7; NEXT(); }
            if (qx.type != T_INT || qy.type != T_INT || sub_ovf(qx.as.i, qy.as.i, &qr)) goto q_deopt;
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_MUL: L_OP_Q_LLL_MUL: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int64_t qr;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) { PUSH(v_float(qx.as.f * qy.as.f)); pc = ipc + 7; NEXT(); }
            if (qx.type != T_INT || qy.type != T_INT || mul_ovf(qx.as.i, qy.as.i, &qr)) goto q_deopt;
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_SI_LT_JF: case OP_Q_SI_LE_JF: case OP_Q_SI_GT_JF: case OP_Q_SI_GE_JF: case OP_Q_SI_EQ_JF: case OP_Q_SI_NE_JF: L_OP_Q_SI_LT_JF: {
            SpValue qx = sp[-1];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 1);
            if (qx.type != T_INT) goto q_deopt;
            int qc;
            switch (ipc[0]) {
            case OP_Q_SI_LT_JF: qc = qx.as.i < qk; break;
            case OP_Q_SI_LE_JF: qc = qx.as.i <= qk; break;
            case OP_Q_SI_GT_JF: qc = qx.as.i > qk; break;
            case OP_Q_SI_GE_JF: qc = qx.as.i >= qk; break;
            case OP_Q_SI_EQ_JF: qc = qx.as.i == qk; break;
            default: qc = qx.as.i != qk; break;
            }
            sp--;
            pc = ipc + 9;
            if (!qc) { int32_t qo = (int32_t)rd32(ipc + 5); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLI_FDIV: L_OP_Q_LLI_FDIV: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4), qr;
            if (qx.type != T_INT || qk <= 0) goto q_deopt;
            if ((qk & (qk - 1)) == 0) qr = qx.as.i >> __builtin_ctzll((unsigned long long)qk);   /* 2^n: an arithmetic shift is the floor division */
            else if (qx.as.i >= 0) qr = (((uint64_t)qx.as.i | (uint64_t)qk) >> 32) == 0 ? (int64_t)((uint32_t)qx.as.i / (uint32_t)qk) : qx.as.i / qk;
            else { qr = qx.as.i / qk; if (qx.as.i % qk != 0) qr--; }
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_IL_ADD: case OP_Q_IL_MUL: L_OP_Q_IL_ADD: {
            SpValue qx = base[rd16(ipc + 4)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 1), qr;
            if (qx.type != T_INT || (ipc[0] == OP_Q_IL_ADD ? add_ovf(qx.as.i, qk, &qr) : mul_ovf(qx.as.i, qk, &qr))) goto q_deopt;
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_DIV: L_OP_Q_LLL_DIV: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            if (qx.type != T_FLOAT || qy.type != T_FLOAT || sp_feq(qy.as.f, 0.0)) goto q_deopt;
            PUSH(v_float(qx.as.f / qy.as.f)); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_LT: L_OP_Q_LLL_LT: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
            PUSH(v_bool((qf ? qx.as.f < qy.as.f : qx.as.i < qy.as.i))); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_LE: L_OP_Q_LLL_LE: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
            PUSH(v_bool((qf ? qx.as.f <= qy.as.f : qx.as.i <= qy.as.i))); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_GT: L_OP_Q_LLL_GT: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
            PUSH(v_bool((qf ? qx.as.f > qy.as.f : qx.as.i > qy.as.i))); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_GE: L_OP_Q_LLL_GE: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
            PUSH(v_bool((qf ? qx.as.f >= qy.as.f : qx.as.i >= qy.as.i))); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_EQ: L_OP_Q_LLL_EQ: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
            PUSH(v_bool((qf ? sp_feq(qx.as.f, qy.as.f) : qx.as.i == qy.as.i))); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_NE: L_OP_Q_LLL_NE: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
            PUSH(v_bool((qf ? !sp_feq(qx.as.f, qy.as.f) : qx.as.i != qy.as.i))); pc = ipc + 7; NEXT();
        }
        case OP_Q_LLL_LT_JF: L_OP_Q_LLL_LT_JF: q_lll_lt_jf: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!((qf ? qx.as.f < qy.as.f : qx.as.i < qy.as.i))) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLL_LE_JF: L_OP_Q_LLL_LE_JF: q_lll_le_jf: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!((qf ? qx.as.f <= qy.as.f : qx.as.i <= qy.as.i))) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLL_GT_JF: L_OP_Q_LLL_GT_JF: q_lll_gt_jf: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!((qf ? qx.as.f > qy.as.f : qx.as.i > qy.as.i))) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLL_GE_JF: L_OP_Q_LLL_GE_JF: q_lll_ge_jf: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!((qf ? qx.as.f >= qy.as.f : qx.as.i >= qy.as.i))) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLL_EQ_JF: L_OP_Q_LLL_EQ_JF: q_lll_eq_jf: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!((qf ? sp_feq(qx.as.f, qy.as.f) : qx.as.i == qy.as.i))) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_LLL_NE_JF: L_OP_Q_LLL_NE_JF: q_lll_ne_jf: {
            SpValue qx = base[rd16(ipc + 1)], qy = base[rd16(ipc + 4)];
            int qf = 0;
            if (qx.type == T_FLOAT && qy.type == T_FLOAT) qf = 1;
            else if (qx.type != T_INT || qy.type != T_INT) goto q_deopt;
           
            pc = ipc + 12;
            if (!((qf ? !sp_feq(qx.as.f, qy.as.f) : qx.as.i != qy.as.i))) { int32_t qo = (int32_t)rd32(ipc + 8); pc += qo; if (qo < 0) TICK(); }
            NEXT();
        }
        case OP_Q_RANGE_NEXT_ST: L_OP_Q_RANGE_NEXT_ST: q_rn: {
            unsigned qs = rd16(ipc + 1);
            if (base[qs].type != T_INT || base[qs + 1].type != T_INT || base[qs + 2].type != T_INT || base[qs + 2].as.i == 0)
                goto q_deopt;
            int64_t cur = base[qs].as.i, stop = base[qs + 1].as.i, step = base[qs + 2].as.i;
            if (step > 0 ? cur >= stop : cur <= stop) { pc = ipc + 7 + (int32_t)rd32(ipc + 3); break; }
            int64_t nx;
            if (add_ovf(cur, step, &nx)) nx = stop;
            base[qs] = v_int(nx);
            base[rd16(ipc + 8)] = v_int(cur);
           
            pc = ipc + 10;
            NEXT();
        }
#define Q_ACCUMULATE(DEST, ARITH) do { \
            SpValue *qd_ = (DEST); \
            SpValue qs_ = *qd_, qx_ = base[rd16(ipc + 4)]; \
            int64_t qk_ = (int16_t)(uint16_t)rd16(ipc + 7), qr_, qt_; \
            if (qs_.type != T_INT || qx_.type != T_INT) goto q_deopt; \
            if ((ARITH) == OP_MOD) { \
                if (qk_ <= 0) goto q_deopt; \
                if ((qk_ & (qk_ - 1)) == 0) qr_ = qx_.as.i & (qk_ - 1); \
                else if ((((uint64_t)qx_.as.i | (uint64_t)qk_) >> 32) == 0) qr_ = (int64_t)((uint32_t)qx_.as.i % (uint32_t)qk_); \
                else { qr_ = qx_.as.i % qk_; if (qr_ < 0) qr_ += qk_; } \
            } else if ((ARITH) == OP_MUL) { if (mul_ovf(qx_.as.i, qk_, &qr_)) goto q_deopt; } \
            else if ((ARITH) == OP_ADD) { if (add_ovf(qx_.as.i, qk_, &qr_)) goto q_deopt; } \
            else { if (sub_ovf(qx_.as.i, qk_, &qr_)) goto q_deopt; } \
            if (add_ovf(qs_.as.i, qr_, &qt_)) goto q_deopt; \
            *qd_ = v_int(qt_); pc = ipc + 14; NEXT(); \
        } while (0)
        case OP_Q_ACC_I: L_OP_Q_ACC_I_ADD:
            Q_ACCUMULATE(&base[rd16(ipc + 12)], OP_ADD);
        case OP_Q_ACC_IM: L_OP_Q_ACC_IM_ADD:
            Q_ACCUMULATE(&vm->slots[rd16(ipc + 12)], OP_ADD);
        case OP_Q_ACC_I_MOD: L_OP_Q_ACC_I_MOD:
            Q_ACCUMULATE(&base[rd16(ipc + 12)], OP_MOD);
        case OP_Q_ACC_I_MUL: L_OP_Q_ACC_I_MUL:
            Q_ACCUMULATE(&base[rd16(ipc + 12)], OP_MUL);
        case OP_Q_ACC_I_SUB: L_OP_Q_ACC_I_SUB:
            Q_ACCUMULATE(&base[rd16(ipc + 12)], OP_SUB);
        case OP_Q_ACC_IM_MOD: L_OP_Q_ACC_IM_MOD:
            Q_ACCUMULATE(&vm->slots[rd16(ipc + 12)], OP_MOD);
        case OP_Q_ACC_IM_MUL: L_OP_Q_ACC_IM_MUL:
            Q_ACCUMULATE(&vm->slots[rd16(ipc + 12)], OP_MUL);
        case OP_Q_ACC_IM_SUB: L_OP_Q_ACC_IM_SUB:
            Q_ACCUMULATE(&vm->slots[rd16(ipc + 12)], OP_SUB);
#undef Q_ACCUMULATE
        case OP_Q_ACC_L: case OP_Q_ACC_LM: L_OP_Q_ACC_L: {
            SpValue *qd = ipc[0] == OP_Q_ACC_L ? &base[rd16(ipc + 8)] : &vm->slots[rd16(ipc + 8)];
            SpValue qs = *qd, qx = base[rd16(ipc + 4)];
            int64_t qr;
            if (qs.type == T_INT && qx.type == T_INT && !add_ovf(qs.as.i, qx.as.i, &qr)) *qd = v_int(qr);
            else if (qs.type == T_FLOAT && qx.type == T_FLOAT) *qd = v_float(qs.as.f + qx.as.f);
            else goto q_deopt;
            pc = ipc + 10; NEXT();
        }
        case OP_Q_LLI_MUL: L_OP_Q_LLI_MUL: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4), qr;
            if (qx.type != T_INT || mul_ovf(qx.as.i, qk, &qr)) goto q_deopt;
            PUSH(v_int(qr)); pc = ipc + 7; NEXT();
        }
        case OP_Q_SI_ADD: case OP_Q_SI_SUB: case OP_Q_SI_MUL: L_OP_Q_SI_ADD: {
            SpValue qx = sp[-1];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 1), qr;
            int ovf;
            if (qx.type != T_INT) goto q_deopt;
            if (ipc[0] == OP_Q_SI_ADD) ovf = add_ovf(qx.as.i, qk, &qr);
            else if (ipc[0] == OP_Q_SI_SUB) ovf = sub_ovf(qx.as.i, qk, &qr);
            else ovf = mul_ovf(qx.as.i, qk, &qr);
            if (ovf) goto q_deopt;
            sp[-1] = v_int(qr); pc = ipc + 4; NEXT();
        }
        case OP_Q_LLI_ADD_ST: L_OP_Q_LLI_ADD_ST: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4), qr;
            if (qx.type != T_INT || add_ovf(qx.as.i, qk, &qr)) goto q_deopt;
            base[rd16(ipc + 8)] = v_int(qr); pc = ipc + 10; NEXT();
        }
        case OP_Q_LLI_SUB_ST: L_OP_Q_LLI_SUB_ST: {
            SpValue qx = base[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4), qr;
            if (qx.type != T_INT || sub_ovf(qx.as.i, qk, &qr)) goto q_deopt;
            base[rd16(ipc + 8)] = v_int(qr); pc = ipc + 10; NEXT();
        }
        case OP_Q_ADD_ST: case OP_Q_SUB_ST: L_OP_Q_ADD_ST: {
            SpValue qa = sp[-2], qb = sp[-1];
            int64_t qr;
            if (qa.type == T_INT && qb.type == T_INT &&
                !(ipc[0] == OP_Q_ADD_ST ? add_ovf(qa.as.i, qb.as.i, &qr) : sub_ovf(qa.as.i, qb.as.i, &qr)))
                base[rd16(ipc + 2)] = v_int(qr);
            else if (qa.type == T_FLOAT && qb.type == T_FLOAT)
                base[rd16(ipc + 2)] = v_float(ipc[0] == OP_Q_ADD_ST ? qa.as.f + qb.as.f : qa.as.f - qb.as.f);
            else goto q_deopt;
            sp -= 2; pc = ipc + 4; NEXT();
        }
        case OP_Q_MUL_ST: L_OP_Q_MUL_ST: {
            SpValue qa = sp[-2], qb = sp[-1];
            int64_t qr;
            if (qa.type == T_FLOAT && qb.type == T_FLOAT) base[rd16(ipc + 2)] = v_float(qa.as.f * qb.as.f);
            else if (qa.type == T_INT && qb.type == T_INT && !mul_ovf(qa.as.i, qb.as.i, &qr)) base[rd16(ipc + 2)] = v_int(qr);
            else goto q_deopt;
            sp -= 2; pc = ipc + 4; NEXT();
        }
        case OP_Q_ADD_STM: case OP_Q_SUB_STM: L_OP_Q_ADD_STM: {
            SpValue qa = sp[-2], qb = sp[-1];
            int64_t qr;
            if (qa.type == T_INT && qb.type == T_INT &&
                !(ipc[0] == OP_Q_ADD_STM ? add_ovf(qa.as.i, qb.as.i, &qr) : sub_ovf(qa.as.i, qb.as.i, &qr)))
                vm->slots[rd16(ipc + 2)] = v_int(qr);
            else if (qa.type == T_FLOAT && qb.type == T_FLOAT)
                vm->slots[rd16(ipc + 2)] = v_float(ipc[0] == OP_Q_ADD_STM ? qa.as.f + qb.as.f : qa.as.f - qb.as.f);
            else goto q_deopt;
            sp -= 2; pc = ipc + 4; NEXT();
        }
        case OP_Q_JUMP_RN: case OP_Q_JUMP_LLL_LT: case OP_Q_JUMP_LLI_LT: L_OP_Q_JUMP_RN: {
            int qj = ipc[0];
            int32_t qo = (int32_t)rd32(ipc + 1);
            ipc = ipc + 5 + qo;
            pc = ipc + 1;
            if (qo < 0) { const uint8_t *jr_ = NULL; TICK(); JIT_HOOK(ipc, jr_, ipc); if (jr_) break; }
            if (qj == OP_Q_JUMP_RN) goto q_rn;
            if (qj == OP_Q_JUMP_LLL_LT) goto q_lll_lt_jf;
            goto q_lli_lt_jf;
        }
        case OP_Q_JUMP_JF: L_OP_Q_JUMP_JF: {
            int32_t qo = (int32_t)rd32(ipc + 1);
            ipc = ipc + 5 + qo;
            pc = ipc + 1;
            if (qo < 0) { const uint8_t *jr_ = NULL; TICK(); JIT_HOOK(ipc, jr_, ipc); if (jr_) break; }
            switch (ipc[0]) {
            case OP_Q_LLI_LE_JF: goto q_lli_le_jf;
            case OP_Q_LLI_GT_JF: goto q_lli_gt_jf;
            case OP_Q_LLI_GE_JF: goto q_lli_ge_jf;
            case OP_Q_LLI_EQ_JF: goto q_lli_eq_jf;
            case OP_Q_LLI_NE_JF: goto q_lli_ne_jf;
            case OP_Q_LLL_LE_JF: goto q_lll_le_jf;
            case OP_Q_LLL_GT_JF: goto q_lll_gt_jf;
            case OP_Q_LLL_GE_JF: goto q_lll_ge_jf;
            case OP_Q_LLL_EQ_JF: goto q_lll_eq_jf;
            default: goto q_lll_ne_jf;
            }
        }
        case OP_Q_RET_LOCAL: L_OP_Q_RET_LOCAL: {
            int qi = vm->nframes - 1;
            if (fr->kind == FK_NORMAL && qi > 0 && (vm->nh == 0 || vm->handlers[vm->nh - 1].frame < qi)) {
                SpValue qr = base[rd16(ipc + 1)];
                sp = fr->base - 1;
                *sp++ = qr;
                vm->nframes = qi;
                fr--;
                pc = fr->pc;
                base = fr->base;
                proto = fr->fn->proto;
                break;
            }
            goto q_deopt;
        }
        case OP_Q_LOCAL_GETM: L_OP_Q_LOCAL_GETM: {
            SpValue qo = base[rd16(ipc + 1)];
            if (qo.type == T_INSTANCE) {
                const SInstance *qi = AS_INSTANCE(qo);
                SICEnt *se = &vm->sic[((uintptr_t)ipc >> 1) & (SIC_SIZE - 1)];
                if (se->site == ipc && se->cls == qi->cls) { PUSH(se->kind == 1 ? qi->slots[se->slot] : se->fn); pc = ipc + 6; NEXT(); }
                const ICEnt *ce = ic_find(vm, qi->cls, AS_STR(proto->consts[rd16(ipc + 4)]));
                if (ce) { se->site = ipc; se->cls = qi->cls; se->kind = ce->kind; se->slot = ce->slot; se->fn = ce->fn; PUSH(ce->kind == 1 ? qi->slots[ce->slot] : ce->fn); pc = ipc + 6; NEXT(); }
            }
            goto q_deopt;
        }
        case OP_Q_UP_INC: L_OP_Q_UP_INC: {
            SCell *qu = fr->fn->up[rd16(ipc + 1)];
            int64_t qk = (int16_t)(uint16_t)rd16(ipc + 4), qr;
            if (qu->v.type != T_INT || add_ovf(qu->v.as.i, qk, &qr)) goto q_deopt;
            qu->v = v_int(qr); pc = ipc + 10; NEXT();
        }
        case OP_Q_RET_UP: L_OP_Q_RET_UP: {
            int qi = vm->nframes - 1;
            if (fr->kind == FK_NORMAL && qi > 0 && (vm->nh == 0 || vm->handlers[vm->nh - 1].frame < qi)) {
                SpValue qr = fr->fn->up[rd16(ipc + 1)]->v;
                sp = fr->base - 1;
                *sp++ = qr;
                vm->nframes = qi;
                fr--;
                pc = fr->pc;
                base = fr->base;
                proto = fr->fn->proto;
                break;
            }
            goto q_deopt;
        }
        case OP_Q_IDX_L: L_OP_Q_IDX_L: {
            SpValue qa = sp[-1], qb = base[rd16(ipc + 1)];
            if (qa.type == T_ARRAY && qb.type == T_INT) {
                const SArray *arr = AS_ARRAY(qa);
                if (qb.as.i >= 0 && qb.as.i < arr->len) { sp[-1] = array_get(arr, qb.as.i); pc = ipc + 4; NEXT(); }
            }
            goto q_deopt;
        }
        case OP_Q_SETIDX_LLL: case OP_Q_SETIDX_LLB: L_OP_Q_SETIDX_LLL: {
            SpValue qa = base[rd16(ipc + 1)], qb = base[rd16(ipc + 4)];
            if (qa.type == T_ARRAY && qb.type == T_INT) {
                SArray *arr = AS_ARRAY(qa);
                if (qb.as.i >= 0 && qb.as.i < arr->len) {
                    if (ipc[0] == OP_Q_SETIDX_LLL) {
                        array_set(vm, arr, qb.as.i, base[rd16(ipc + 7)]);
                        pc = ipc + 10;
                    } else {
                        array_set(vm, arr, qb.as.i, v_bool(ipc[6] == OP_TRUE));
                        pc = ipc + 8;
                    }
                    break;
                }
            }
            goto q_deopt;
        }
        case OP_Q_RET_MV: L_OP_Q_RET_MV: {
            const unsigned n = rd16(ipc + 1);
#if !RUN_LOOP_RECORDING
            if (lua_mv_wanted(vm, fr)) {
                for (unsigned i = 0; i < 4U; i++) vm->mv[i] = i < n ? sp[(int)i - (int)n] : v_nil();
                sp -= n;
                *sp++ = (SpValue){.type = T_UNINIT, .as.i = (int64_t)n};
                pc = ipc + 3;
                NEXT();
            }
#endif
            pc = ipc + 3;
            GCP();
            SArray *a = array_from(vm, sp - (int)n, (int64_t)n);
            sp -= n;
            PUSH(v_obj(T_ARRAY, a));
            NEXT();
        }
        case OP_Q_ONE: L_OP_Q_ONE:
            if (!RUN_LOOP_RECORDING && lua_mv_module(vm, sp[-2])) {
                const SpValue r = sp[-1];
                sp--;
                sp[-1] = r.type == T_UNINIT ? vm->mv[0] : r.type != T_ARRAY ? r : AS_ARRAY(r)->len > 0 ? array_get(AS_ARRAY(r), 0) : v_nil();
                pc = ipc + 4;
                NEXT();
            }
            if (sp[-1].type == T_UNINIT) sp[-1] = v_obj(T_ARRAY, array_from(vm, vm->mv, sp[-1].as.i));
            pc = ipc + 1;
            goto call_general;
        case OP_Q_MV1: case OP_Q_MV2: case OP_Q_MV3: case OP_Q_MV4: L_OP_Q_MV: {
            const SpValue r = *--sp;
            const int local = ipc[6] == OP_LOAD_LOCAL || ipc[6] >= OP_Q_FIRST;   /* (the load of the temporary may be quickened, that of a module variable is not) */
            if (!RUN_LOOP_RECORDING && lua_mv_module(vm, vm->slots[rd16(ipc + 4)])) {
                const int k = *ipc - OP_Q_MV1 + 1;
                const uint8_t *q = ipc + 16;
                for (int i = 0; i < k; i++, q += 16) {
                    const SpValue v = r.type == T_UNINIT ? vm->mv[i] : r.type == T_ARRAY ? (i < AS_ARRAY(r)->len ? array_get(AS_ARRAY(r), i) : v_nil()) : i == 0 ? r : v_nil();
                    if (*q == OP_STORE_LOCAL) base[rd16(q + 1)] = v; else vm->slots[rd16(q + 1)] = v;
                }
                pc = q - 13;
                NEXT();
            }
            {
                const SpValue v = r.type == T_UNINIT ? v_obj(T_ARRAY, array_from(vm, vm->mv, r.as.i)) : r;
                if (local) base[rd16(ipc + 1)] = v; else vm->slots[rd16(ipc + 1)] = v;
            }
            pc = ipc + 3;
            NEXT();
        }
        case OP_Q_LOAD2: L_OP_Q_LOAD2: sp[0] = base[rd16(ipc + 1)]; sp[1] = base[rd16(ipc + 4)]; sp += 2; pc = ipc + 6; NEXT();
        case OP_Q_LL_IDX: L_OP_Q_LL_IDX: {
            SpValue qa = base[rd16(ipc + 1)], qb = base[rd16(ipc + 4)];
            if (qa.type == T_ARRAY && qb.type == T_INT) {
                const SArray *arr = AS_ARRAY(qa);
                if (qb.as.i >= 0 && qb.as.i < arr->len) { PUSH(array_get(arr, qb.as.i)); pc = ipc + 7; NEXT(); }
            } else if (qa.type == T_NATIVE) {
                SpValue qr;
                if (typed_peek(qa, qb, &qr)) { PUSH(qr); pc = ipc + 7; NEXT(); }
            }
            goto q_deopt;
        }
        q_deopt:
            /* run the original first instruction; the rest follow normally */
            pc = ipc + 1;
            switch (ipc[0]) {
            case OP_Q_RANGE_NEXT_ST: goto q_range_next;
            case OP_Q_SI_ADD: case OP_Q_SI_SUB: case OP_Q_SI_MUL: goto q_smallint;
            case OP_Q_SI_LT_JF: case OP_Q_SI_LE_JF: case OP_Q_SI_GT_JF: case OP_Q_SI_GE_JF: case OP_Q_SI_EQ_JF: case OP_Q_SI_NE_JF:
            case OP_Q_IL_ADD: case OP_Q_IL_MUL: goto q_smallint;
            case OP_Q_ADD_ST: case OP_Q_ADD_STM: goto q_add;
            case OP_Q_SUB_ST: case OP_Q_SUB_STM: goto q_sub;
            case OP_Q_MUL_ST: goto q_mul;
            case OP_Q_ACC_IM: case OP_Q_ACC_LM:
            case OP_Q_ACC_IM_MOD: case OP_Q_ACC_IM_MUL: case OP_Q_ACC_IM_SUB: goto q_load_module;
            case OP_Q_ACC_I_MOD: case OP_Q_ACC_I_MUL: case OP_Q_ACC_I_SUB: goto q_load_local;
            case OP_Q_UP_INC: case OP_Q_RET_UP: goto q_load_upval;
            default: goto q_load_local;
            }

        /* every byte value has a case, so the compiler needs no range check before the jump table */
        case 0xED: case 0xEE: case 0xEF: case 0xF0: case 0xF1: case 0xF2:
        case 0xF3: case 0xF4: case 0xF5: case 0xF6: case 0xF7: case 0xF8: case 0xF9: case 0xFA:
        case 0xFB: case 0xFC: case 0xFD: case 0xFE: case 0xFF:
            SYNC();
            vm_fatal(vm, RS_ERROR, "internal error: invalid opcode 0x%02X (reserved)", (unsigned)pc[-1]);
        default:
            SYNC();
            vm_fatal(vm, RS_ERROR, "internal error: invalid opcode 0x%02X", (unsigned)pc[-1]);
        }
        continue;

    do_call: {
        TICK();
        if (sp[-nargs - 1].type == T_CLASS) {
            SClass *cc = AS_CLASS(sp[-nargs - 1]);
            if (cc->fast == 0) vm_class_analyze(cc);
            if (cc->fast == 1 && call_kind == FK_NORMAL) {
                /* construction fast path (see vm_class_analyze) */
                GCP();
                SInstance *ci = vm_new_instance(vm, cc);
                if (cc->dflt)
                    for (int i = 0; i < ci->nslots; i++) ci->slots[i] = cc->dflt[i];
                SpValue *cf = sp - nargs - 1;
                if (!cc->init) {
                    if (nargs > 0) {
                        SYNC();
                        (void)vm_set_error(vm, E_TYPE, "%s() takes no arguments but %d were given", cc->name->dp, nargs);
                        RAISE();
                    }
                    *cf = v_obj(T_INSTANCE, ci);
                    sp = cf + 1;
                    continue;
                }
                for (int i = nargs; i > 0; i--) cf[i + 1] = cf[i];
                cf[1] = v_obj(T_INSTANCE, ci);
                cf[0] = v_obj(T_FUNCTION, cc->init);
                sp++;
                nargs++;
                call_kind = FK_CTOR;
                call_uev = cf[1];
            } else {
                sp[-nargs - 1] = v_obj(T_FUNCTION, cc->ctor);
            }
        }
            /* call the value at sp[-nargs-1] */
            SpValue *fv = sp - nargs - 1;
            if (fv->type != T_FUNCTION) {
                if (!vm->lua) {
                    (void)vm_set_error(vm, E_TYPE, "'%s' object is not callable", type_name(*fv));
                    RAISE();
                }
                SpValue callee = *fv;
                if (lua_callee(vm, &callee)) RAISE();
                for (int i = nargs; i >= 0; i--) fv[i + 1] = fv[i];
                *fv = callee;
                nargs++;
                sp++;
            }
            SFunc *f = AS_FUNC(*fv);
            if (f->nat) {
                const NativeDesc *d = f->nat;
                if (nargs == 1 && fv[1].type == T_FLOAT && d >= math_fns && d < math_fns + math_fns_count) {
                    double mr;
                    if (math_fast1(d, fv[1].as.f, &mr)) { sp = fv; PUSH(v_float(mr)); continue; }
                }
                if (vm->lua && d->max_args >= 0 && nargs > d->max_args) { sp -= nargs - d->max_args; nargs = d->max_args; }   /* Lua ignores surplus arguments */
                if (nargs < d->min_args || (d->max_args >= 0 && nargs > d->max_args)) {
                    (void)vm_set_error(vm, E_TYPE, "%s() takes %s%d argument%s but %d %s given", d->name,
                                       d->max_args == d->min_args ? "" : (nargs < d->min_args ? "at least " : "at most "),
                                       nargs < d->min_args ? d->min_args : d->max_args,
                                       (nargs < d->min_args ? d->min_args : d->max_args) == 1 ? "" : "s", nargs,
                                       nargs == 1 ? "was" : "were");
                    RAISE();
                }
                SpValue ret = v_nil();
                GCP();
                SYNC();
                if (!RUN_LOOP_RECORDING && ((*pc >= OP_Q_ONE && *pc <= OP_Q_MV4) || ((*pc == OP_RETURN || (*pc == OP_TRY_END && pc[1] == OP_RETURN)) && lua_mv_wanted(vm, fr))) && lua_many(d)) vm->mv_ask = 1;
                int nr = d->fn(vm, nargs, fv + 1, &ret);
                left = vm->ileft;
                if (nr == 1) RAISE();
                if (nr == 3) { *fv = ret; goto do_call; }   /* the function in ret is to be called with the same arguments (L.eq) */
                sp = fv;
                if (nr == 2 && vm->sw_kind == SW_YIELD) {   /* Lua's coroutine.yield */
                    vm->sw_kind = SW_NONE;
                    SYNC();
                    for (int i = 0; i < vm->nframes; i++)
                        if (vm->frames[i].kind != FK_NORMAL && vm->frames[i].kind != FK_CTOR && vm->frames[i].kind != FK_DROP) {
                            (void)vm_set_error(vm, E_RUNTIME, "attempt to yield across C-call boundary");
                            RAISE();
                        }
                    vm->cur_co->wants = 1U;
                    const SpValue yr = co_suspend(vm, vm->sw_val);
                    vm->sw_val = v_nil();
                    sp = vm->sp;
                    LOAD_FRAME();
                    if (vm->co_out) { vm->co_out = 0; vm->bret = yr; RET(RS_OK); }
                    PUSH(yr);
                    continue;
                }
                if (nr == 2) goto do_resume;
                PUSH(ret);
                continue;
            }
            Proto *p = f->proto;
            if (vm->lua) {   /* missing arguments are nil, surplus ones are dropped */
                if (sp + p->nrequired + 8 > vm->stack_end) {
                    SYNC();
                    vm_fatal(vm, RS_MEMORY, "operand stack limit exceeded");
                }
                while (nargs < p->nrequired) { *sp++ = v_nil(); nargs++; }
                if (!p->has_rest && nargs > p->nparams) { sp -= nargs - p->nparams; nargs = p->nparams; }
            }
            if (nargs < p->nrequired) {
                (void)vm_set_error(vm, E_TYPE, "%s() missing %d required argument%s", p->name ? p->name : "<anonymous>",
                                   p->nrequired - nargs, p->nrequired - nargs == 1 ? "" : "s");
                RAISE();
            }
            if (!p->has_rest && nargs > p->nparams) {
                (void)vm_set_error(vm, E_TYPE, "%s() takes at most %d argument%s but %d were given",
                                   p->name ? p->name : "<anonymous>", p->nparams, p->nparams == 1 ? "" : "s", nargs);
                RAISE();
            }
            while (vm->lua && (vm->nframes >= vm->max_frames || fv + 1 + p->nlocals + p->max_stack + 8 > vm->stack_end)) {   /* an error like any other there */
                const ptrdiff_t at = fv - vm->stack;
                SYNC();
                if (!co_grow(vm)) { (void)vm_set_error(vm, E_RUNTIME, "stack overflow"); RAISE(); }
                sp = vm->sp;
                fv = vm->stack + at;
                LOAD_FRAME();
            }
            if (vm->nframes >= vm->max_frames) {
                SYNC();
                vm_fatal(vm, RS_MEMORY, "call depth limit exceeded (%d)", vm->max_frames);
            }
            SpValue *nb = fv + 1;
            if (nb + p->nlocals + p->max_stack + 8 > vm->stack_end) {
                SYNC();
                vm_fatal(vm, RS_MEMORY, "operand stack limit exceeded");
            }
            int filled = nargs < p->nparams ? nargs : p->nparams;
            int lit_defaults = 0;   /* every missing argument has a literal default: store them here and enter after the default prologue */
            if (nargs < p->nparams && p->ndefaults > 0 && (p->defk_state == 1 || (p->defk_state == 0 && proto_const_defaults(p)))) {
                for (int i = nargs; i < p->nparams; i++) nb[i] = p->defk[i - p->nrequired];
                filled = p->nparams;
                lit_defaults = 1;
            }
            if (p->has_rest) {
                int extra = nargs > p->nparams ? nargs - p->nparams : 0;
                /* the in-flight error of a deferred call is only in a C local until the frame exists */
                vm->pend_obj = call_uev;
                GCP();
                vm->pend_obj = v_nil();
                SArray *ra = array_from(vm, nb + p->nparams, extra);
                for (int i = filled; i < p->nlocals; i++) nb[i] = v_nil();
                nb[p->nparams] = v_obj(T_ARRAY, ra);
            } else {
                for (int i = filled; i < p->nlocals; i++) nb[i] = v_nil();
            }
            fr->pc = pc;
            Frame *nf = &vm->frames[vm->nframes++];
            nf->fn = f;
            nf->base = nb;
            nf->kind = call_kind;
            nf->uev = call_uev;
            nf->dbase = vm->ndr;
            call_kind = FK_NORMAL;
            call_uev = v_nil();
            uint32_t entry = 0;
            if (lit_defaults) entry = p->default_pcs[p->ndefaults];
            else if (p->ndefaults > 0) {
                int k = nargs - p->nrequired;
                if (k > p->ndefaults) k = p->ndefaults;
                entry = p->default_pcs[k];
            }
            nf->pc = p->code + entry;
            sp = nb + p->nlocals;
#if SP_JIT && !RUN_LOOP_RECORDING
            if ((nf->kind == FK_NORMAL || nf->kind == FK_CTOR || nf->kind == FK_DROP) &&
                (p->has_rest ? (p->ndefaults == 0 && nargs >= p->nparams)    /* the rest array is built above, as the unit expects */
                             : ((nargs == p->nparams && p->ndefaults == 0) || (p->ndefaults > 0 && (lit_defaults || (nargs == p->nparams && (p->defk_state ? p->defk_state == 1 : proto_const_defaults(p)))))))) {
                JitUnit *ju = p->junit;     /* methods and constructors reach compiled code here */
                if (!ju) {
                    if (p->jcall > 1) p->jcall--;
                    else ju = jit_call_hot(vm, f, nb);
                }
                if (ju) {
                    const int nfr = vm->nframes, drop = nf->kind == FK_DROP;
                    SYNC();
                    if (__builtin_expect(jit_run(vm, ju, nb) == JIT_YIELDED, 0)) goto co_yielded;
                    left = vm->ileft;
                    sp = vm->sp;
                    if (drop && vm->nframes < nfr) sp--;
                }
            }
#endif
            LOAD_FRAME();
#if SP_JIT && !RUN_LOOP_RECORDING
            if (__builtin_expect(vm->side_req_p != NULL, 0)) SIDE_REQ_SWITCH();
#endif
            continue;
    }

    do_resume: {
        SCoroutine *co = vm->sw_co;
        SYNC();
        vm->sw_kind = SW_NONE;
        exec_save(vm, &co->caller);
        co->resumer = vm->cur_co;
        if (vm->cur_co) vm->cur_co->status = CO_NORMAL;
        vm->cur_co = co;
        co->status = CO_RUNNING;
        exec_load(vm, &co->st);
        co->depth = vm->native_depth;
        if (!co->started) {
            co->started = 1;
            SFunc *f = co->fn;
            Proto *p = f->proto;
            if (vm->stack + 1 + p->nlocals + p->max_stack + 8 > vm->stack_end)
                vm_fatal(vm, RS_MEMORY, "coroutine stack is too small for its function");
            vm->stack[0] = v_obj(T_FUNCTION, f);
            SpValue *nb = vm->stack + 1;
            for (int i = 0; i < p->nlocals; i++) nb[i] = v_nil();
            if (p->has_rest) nb[p->nparams] = v_obj(T_ARRAY, vm_new_array(vm, 0));
            if (co->lua_mode != 0U) {   /* the values of the first resume are the function's arguments */
                const SArray *av = vm->sw_n < 0 ? AS_ARRAY(vm->sw_val) : NULL;
                const int64_t an = av ? av->len : vm->sw_n;
                for (int64_t i = 0; i < an && i < p->nparams; i++) nb[i] = av ? array_get(av, i) : vm->sw_val;
                if (p->has_rest) for (int64_t i = p->nparams; i < an; i++) (void)array_push(vm, AS_ARRAY(nb[p->nparams]), av ? array_get(av, i) : vm->sw_val);
            }
            Frame *nf = &vm->frames[0];
            nf->fn = f;
            nf->base = nb;
            nf->pc = p->code + (p->ndefaults > 0 ? p->default_pcs[0] : 0u);
            nf->kind = FK_NORMAL;
            nf->dbase = 0;
            nf->uev = v_nil();
            vm->nframes = 1;
            vm->sp = nb + p->nlocals;
        } else if (co->waiting && !co->closing) {   /* it waits for one it resumed itself (co_suspend): that one goes on */
            vm->sw_co = co->waiting;
            co->waiting = NULL;
            sp = vm->sp;
            goto do_resume;
        } else if (co->jr != NULL) {   /* it stopped in compiled code */
            const SpValue v = co->lua_mode == 0U || vm->sw_n == 0 ? v_obj(T_ARRAY, vm->lua_none) : vm->sw_val;
            vm->sw_val = v_nil();
            if (jit_co_resume(vm, co, v) == JIT_YIELDED) goto co_yielded;
            left = vm->ileft;
        } else if (co->wants) {
            co->wants = 0;
            *vm->sp++ = co->lua_mode == 0U || vm->sw_n == 0 ? v_obj(T_ARRAY, vm->lua_none) : vm->sw_val;
        }
        vm->sw_val = v_nil();
        sp = vm->sp;
        LOAD_FRAME();
        if (co->closing) {
            vm->pend_obj = v_obj(T_ERROR, vm_make_error(vm, E_CLOSE, vm_new_string(vm, "Close", 5), vm_new_string(vm, "coroutine closed", 16)));
            ev = take_pending(vm);
            goto unwind;
        }
        continue;
    }

    co_yielded: {   /* a coroutine stopped inside compiled code: its resumer goes on, the values are on its stack (or in bret for vm_co_run) */
        left = vm->ileft;
        if (vm->co_out) { vm->co_out = 0; RET(RS_OK); }
        sp = vm->sp;
        LOAD_FRAME();
        continue;
    }

    start_defer: {
        if (sp + vm->drecs[vm->ndr - 1].nvals + 8 > vm->stack_end) {
            SYNC();
            vm_fatal(vm, RS_MEMORY, "operand stack limit exceeded");
        }
        DeferRec r = vm->drecs[--vm->ndr];
        vm->ndv -= r.nvals;
        SpValue *fv = sp;
        for (int i = 0; i < r.nvals; i++) *sp++ = vm->dvals[vm->ndv + i];
        int dn = r.nvals - 1;
        if (r.method || AS_FUNC(*fv)->nat) {
            /* natives run inline; their result is discarded */
            SpValue ret = v_nil();
            int err;
            SYNC();
            if (r.method) {
                int found = 0;
                err = lib_invoke_builtin_method_s(vm, fv[0], r.method, r.nvals, fv, &ret, &found);
                left = vm->ileft;
            } else {
                err = AS_FUNC(*fv)->nat->fn(vm, dn, fv + 1, &ret);
                left = vm->ileft;
                if (err == 2) {
                    vm->sw_kind = SW_NONE;
                    err = vm_set_error(vm, E_RUNTIME, "coroutines cannot be switched from a deferred call");
                }
            }
            sp = fv;
            if (err) {
                if (defer_mode == FK_DEFER_RUN) goto raise;
                ev = combine_errors(vm, defer_ev, take_pending(vm));
                goto unwind;
            }
            if (defer_mode == FK_DEFER_RUN) {
                pc = ipc;
                continue;
            }
            ev = defer_ev;
            goto unwind;
        }
        nargs = dn;
        call_kind = defer_mode;
        call_uev = defer_mode == FK_DEFER_UNWIND ? defer_ev : v_nil();
        goto do_call;
    }

    raise:
        SYNC();
        fr->pc = ipc;
        ev = take_pending(vm);
        /* A call that failed before its frame existed (wrong arity...) still holds its frame's kind and uev: the next call must not get them
         * (a constructor's would return the instance instead of its result). A deferred call run by an error gives that error back. */
        if (call_kind == FK_DEFER_UNWIND) ev = combine_errors(vm, call_uev, ev);
        call_kind = FK_NORMAL;
        call_uev = v_nil();
    unwind:
        for (;;) {
            int top = vm->nframes - 1;
            fr = &vm->frames[top];
            int is_panic = uncatchable(AS_ERROR(ev));
            Handler *h = NULL;
            if (is_panic)   /* a panic passes the `catch` handlers by, not the `finally` ones */
                while (vm->nh > 0 && vm->handlers[vm->nh - 1].frame == top && !vm->handlers[vm->nh - 1].fin) vm->nh--;
            if (vm->nh > 0 && vm->handlers[vm->nh - 1].frame == top) h = &vm->handlers[vm->nh - 1];
            int stop = h ? h->ddepth : fr->dbase;
            if (vm->ndr > stop) {
                defer_mode = FK_DEFER_UNWIND;
                defer_ev = ev;
                vm->sp = sp;
                goto start_defer;
            }
            if (h) {
                Handler hh = *h;
                vm->nh--;
                base = fr->base;
                proto = fr->fn->proto;
                sp = hh.sp;
                PUSH(ev);
                pc = hh.pc;
                fr->pc = pc;
                break;
            }
            if (fr->kind == FK_BOUNDARY) {
                while (vm->nh > 0 && vm->handlers[vm->nh - 1].frame >= top) vm->nh--;
                vm->pend_obj = ev;
                vm->sp = fr->base - 1;
                vm->nframes--;
                RET(RS_ERROR);
            }
            if (top == 0 && vm->cur_co) {
                SCoroutine *co = vm->cur_co;
                int closed = AS_ERROR(ev)->code == E_CLOSE;
                const int lua1 = co->lua_mode == 1U && !closed && !is_panic;
                co->status = CO_DEAD;
                exec_load(vm, &co->caller);
                vm->cur_co = co->resumer;
                if (vm->cur_co) vm->cur_co->status = CO_RUNNING;
                vm_co_release(vm, co);
                sp = vm->sp;
                LOAD_FRAME();
                if (closed) {
                    PUSH(v_nil());
                    break;
                }
                if (co->nested && !lua1) {   /* the resumer is compiled code: it raises the error itself (l_cogo) */
                    co->nested = 0;
                    co->err = ev;
                    if ((co->h.marked & 6U) == 2U) gc_remember(vm, &co->h);
                    RET(RS_ERROR);
                }
                if (lua1) {   /* coroutine.resume: false and the error's value */
                    SpValue er[2] = {v_bool(0), v_nil()};
                    lua_errval(vm, ev, &er[1]);
                    if (co->nested) { co->nested = 0; vm->bret = v_obj(T_ARRAY, array_from(vm, er, 2)); RET(RS_OK); }
                    PUSH(v_obj(T_ARRAY, array_from(vm, er, 2)));
                    break;
                }
                if (co->lua_mode == 2U) { SYNC(); ev = lua_wrap_error(vm, ev); }
                continue;
            }
            if (top == 0) {
                vm->sp = sp;
                if (is_panic) {
                    (void)snprintf(vm->fatal_msg, sizeof vm->fatal_msg, "%s", AS_ERROR(ev)->message->dp);
                    vm->fatal_status = RS_PANIC;
                    RET(RS_PANIC);
                }
                vm->uncaught = ev;
                RET(AS_ERROR(ev)->code == E_PERM ? RS_PERM : RS_ERROR);
            }
            if (fr->kind == FK_DEFER_UNWIND) ev = combine_errors(vm, fr->uev, ev);
            while (vm->nh > 0 && vm->handlers[vm->nh - 1].frame >= top) vm->nh--;
            sp = fr->base - 1;
            vm->nframes--;
        }
    }
#undef LOAD_FRAME
#undef U8
#undef U16
#undef I32
#undef PUSH
#undef SYNC
#undef GCP
#undef RAISE
}
#undef nargs
#undef call_kind
#undef defer_mode
#undef call_uev
#undef ev
#undef defer_ev
#undef RET
#undef TICK
#undef JIT_HOOK
#undef OP_HOOK
#undef SIDE_REQ
#undef SIDE_REQ_SWITCH
#undef TRACE_STEP
#undef NEXT

