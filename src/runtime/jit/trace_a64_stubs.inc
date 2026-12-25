/* generated: unimplemented AArch64 trace atoms fail the trace (it is not compiled) */
#ifndef TA64_HAVE_ta_stencil
static int ta_stencil(TraceAsm *a, int sid, const TracePatch *patch) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_jmp
static int ta_jmp(TraceAsm *a, unsigned label) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_jcc
static int ta_jcc(TraceAsm *a, uint8_t cc, unsigned label) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_resolve
static int ta_resolve(TraceAsm *a) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_sse_rr
static int ta_sse_rr(TraceAsm *a, uint8_t prefix, uint8_t op, uint8_t reg, uint8_t rm, int w) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_sse_loc
static int ta_sse_loc(TraceAsm *a, uint8_t op, uint8_t x, uint32_t local) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_sse_r10
static int ta_sse_r10(TraceAsm *a, uint8_t op, uint8_t x) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_sse_base
static int ta_sse_base(TraceAsm *a, uint8_t op, uint8_t x, uint8_t base, uint32_t disp) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_local_type_guard
static int ta_local_type_guard(TraceAsm *a, uint32_t local, uint8_t expected_type) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_local_load_reg
static int ta_local_load_reg(TraceAsm *a, uint32_t local, uint8_t dst) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_local_store_reg
static int ta_local_store_reg(TraceAsm *a, uint32_t local, uint8_t src) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_reg_mov
static int ta_reg_mov(TraceAsm *a, uint8_t dst, uint8_t src) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_mov32
static int ta_mov32(TraceAsm *a, uint8_t dst, uint8_t src) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_reg_imm
static int ta_reg_imm(TraceAsm *a, uint8_t dst, uint64_t value) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_reg_binop
static int ta_reg_binop(TraceAsm *a, uint8_t dst, uint8_t src, uint8_t opcode) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_reg_imul
static int ta_reg_imul(TraceAsm *a, uint8_t dst, uint8_t src) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_reg_neg
static int ta_reg_neg(TraceAsm *a, uint8_t dst) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_reg_cmp
static int ta_reg_cmp(TraceAsm *a, uint8_t left, uint8_t right) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_reg_setcc
static int ta_reg_setcc(TraceAsm *a, uint8_t dst, uint8_t cc) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_reg_test
static int ta_reg_test(TraceAsm *a, uint8_t reg) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_fdiv_zero_guard
static int ta_fdiv_zero_guard(TraceAsm *a) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_div_guard
static int ta_div_guard(TraceAsm *a) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_shift_imm
static int ta_shift_imm(TraceAsm *a, uint8_t reg, uint8_t ext, uint8_t count) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_ror32_imm
static int ta_ror32_imm(TraceAsm *a, uint8_t reg, uint8_t count) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_r10_shift_cl
static int ta_r10_shift_cl(TraceAsm *a, uint8_t ext) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_alu_imm
static int ta_alu_imm(TraceAsm *a, uint8_t reg, uint8_t ext, int32_t imm) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_imul_imm
static int ta_imul_imm(TraceAsm *a, uint8_t dst, uint8_t src, int32_t imm) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_alu_mem
static int ta_alu_mem(TraceAsm *a, uint8_t reg, uint8_t opcode, uint32_t slot) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_imul_mem
static int ta_imul_mem(TraceAsm *a, uint8_t reg, uint32_t slot) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_ab_bounds
static int ta_ab_bounds(TraceAsm *a, uint8_t ra, uint8_t rb) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_ab_addr
static int ta_ab_addr(TraceAsm *a, uint8_t ra, uint8_t rb) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_ab_tag
static int ta_ab_tag(TraceAsm *a, uint8_t tag) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_ab_load
static int ta_ab_load(TraceAsm *a, uint8_t dst) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_pk_access
static int ta_pk_access(TraceAsm *a, uint8_t ra, uint8_t rb, uint8_t reg, int store) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_xt_notpacked
static int ta_xt_notpacked(TraceAsm *a, uint8_t ra) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_xt_is
static int ta_xt_is(TraceAsm *a, uint8_t ra, uint8_t tag) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_note_store
static int ta_note_store(TraceAsm *a, uint8_t ra, uint8_t tag) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_ab_store
static int ta_ab_store(TraceAsm *a, uint8_t tag, uint8_t src) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_field_tagcmp
static int ta_field_tagcmp(TraceAsm *a, uint8_t ra, uint32_t slot, uint8_t tag) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_field_load
static int ta_field_load(TraceAsm *a, uint8_t dst, uint8_t ra, uint32_t slot) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_field_store
static int ta_field_store(TraceAsm *a, uint8_t src, uint8_t ra, uint32_t slot, uint8_t tag) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_new_inst
static int ta_new_inst(TraceAsm *a, uint8_t dst, uint64_t cls) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_new_inst_raw
static int ta_new_inst_raw(TraceAsm *a, uint64_t cls, int table) { (void)a; (void)cls; (void)table; return 0; }
#endif
#ifndef TA64_HAVE_ta_push
static int ta_push(TraceAsm *a, uint8_t reg) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_sload
static int ta_sload(TraceAsm *a, uint8_t dst, uint8_t ra, uint8_t rb) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_leaf_call
static int ta_leaf_call(TraceAsm *a, uint8_t dst, uint8_t ra, uint8_t rb, uint64_t fn) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_gc_check
static int ta_gc_check(TraceAsm *a) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_mem_load
static int ta_mem_load(TraceAsm *a, uint8_t dst, uint8_t ra, uint32_t off) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_class_guard_to_off
static int ta_class_guard_to_off(TraceAsm *a, uint8_t ra, uint64_t cls, unsigned target, int32_t off) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_ccall
static int ta_ccall(TraceAsm *a, uint64_t fn, uint32_t slot, uint32_t tag) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_cmp_mem_imm
static int ta_cmp_mem_imm(TraceAsm *a, uint32_t slot, int32_t imm) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_plain
static int ta_plain(TraceAsm *a, int sid) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_fcmp_ne_guard
static int ta_fcmp_ne_guard(TraceAsm *a, unsigned target) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_load_budget
static int ta_load_budget(TraceAsm *a) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_store_budget
static int ta_store_budget(TraceAsm *a) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_emit_prologue
static int ta_emit_prologue(TraceAsm *a, size_t frame_size) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_emit_epilogue
static int ta_emit_epilogue(TraceAsm *a, size_t frame_size) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_return
static int ta_return(TraceAsm *a, uint32_t token) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_trace_touch
static int ta_trace_touch(TraceAsm *a, TraceRuntimeCells *runtime) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_deopt_link
static int ta_deopt_link(TraceAsm *a, TraceRuntimeCells *runtime) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_trace_exit
static int ta_trace_exit(TraceAsm *a, uint32_t token, TraceRuntimeCells *runtime) { (void)a; return 0; }
#endif
#ifndef TA64_HAVE_ta_raw_bytes
static int ta_raw_bytes(TraceAsm *a, const uint8_t *b, size_t n) { (void)a; (void)b; (void)n; return 0; }   /* x86-64 code of the C calls inside traces */
#endif
