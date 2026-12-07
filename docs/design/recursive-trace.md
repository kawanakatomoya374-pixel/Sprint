# Recursive calls: where the cost is, and what a recursive trace would take

Status: design investigation (2026-12). Numbers are callgrind instruction counts on this machine; luajit is not installed here, so comparisons with LuaJIT are by reasoning, not measurement.

## 1. What exists today

| path | used for | cost per call |
|---|---|---|
| pure native (`jit_pure.c`): frameless, self-recursive integer arithmetic | `fib`, `depth`, `ackermann`, `fact` shaped functions, now also when called from compiled loops (`jh_pure`) | ~18 instructions (`fib(30)`: 49M for 2.7M calls) |
| unit self call (`ST_ucall_s*`, `UCK_BODY` in stencils.S) | any recursive function the region JIT compiles as a unit; mutual recursion (`call_mutual_rec`: 77 per call) | ~67-77: guard 6 + Frame stores 8 + nil-fill of locals + `call`/`ret` of the native frame + return path ~10 + the body |
| interpreter CALL | everything else (non-int arguments, errors, first calls) | 100-200 |
| trace JIT | loops only; callees are inlined up to depth 3 (`call nesting`), recursion is refused (`callee shape`/depth) | - |

Before this session's `jh_pure` change a compiled loop calling `fib(15)` took 67 instructions per call (533M for 4000 x 1973 calls); it now takes 18 (144M). The two "pure" micros (`recursion_fib`, `recursion_deep`) therefore no longer show a call-cost gap; what remains is recursion that is not pure integer code: mutual recursion, recursion that allocates or touches tables / instances (tree walks, `hanoi` with array moves), recursion with float or string arguments.

## 2. What the 67-77 instructions buy

Each unit-to-unit call keeps the interpreter-visible state exact, because any exit (error, guard failure, stack limit) hands the innermost `Frame` to the interpreter:

- a `Frame` record (`fn`, `base`, `pc`, `kind`, `dbase`, `uev`) is written for every call (8 stores);
- the callee's locals beyond its arguments are nil-filled;
- the native stack (`call`/`ret` plus two pushes) mirrors the Frame chain;
- tick, frame-count and stack-limit guards (6).

Earlier analysis (slow-spots E): lazily initialising `uev`/`kind`/`dbase` saves a few percent but is unsafe, because exits read them. That conclusion stands.

## 3. What a LuaJIT-style recursive trace would be

LuaJIT records a trace through a recursive call and either (up-recursion) links the trace to itself as the call returns past the trace's start, or (down-recursion) unrolls to a bounded depth and keeps frames in a contiguous Lua stack area that the trace addresses with a base pointer; no per-call native frame is created and no per-call Frame record is written except by snapshot restore. For Sprint that would need:

1. trace IR with a frame model: `CALL`/`RETURN` as IR operations that move a virtual base register (today callees are inlined with a fixed `fl[blvl]` local table and a depth limit of 3);
2. snapshots that describe a *chain* of frames (per frame: function, resume pc, base offset, slot map). Today a snapshot describes one frame (`SpJitSnapshot`, `slot_count`);
3. exit stubs that rebuild N `Frame` records and N local windows from registers (the same machinery as `ta_materialize` for sunk objects, but per frame);
4. recording support for returns past the loop header (up-recursion) and a link/stitch step between the entry trace and the recursive trace;
5. GC: values in the virtual frames must be roots until an exit (`jit_trace_site` currently roots one frame);
6. the budget/tick and stack-limit checks per virtual call.

Expected gain: LuaJIT-class code runs a recursive call in roughly 10-25 instructions. Against the 67-77 of a unit self call that is 3-4x on call-dominated recursion, but only for the call overhead; bodies that allocate or index are unchanged.

Cost: items 1-5 touch the three most delicate parts of the trace JIT (IR verification, snapshots, exit restore); I estimate several thousand lines of new code plus a long tail of exit-path tests (error in the middle of a deep chain, GC at an exit, coroutine yield inside recursion, `--no-jit`/`SPRINT_JIT_THRESHOLD=1` equivalence).

## 4. Cheaper options, in order of return per effort

1. **Done:** compiled call sites reach `jit_pure` natives (-73% on the two pure micros).
2. **Extend what "pure" accepts.** The pure compiler only needs integer arithmetic, comparisons, `and`/`or` and self calls. Candidates that stay frameless: mutual recursion between two pure functions (`ev`/`od`), several-argument functions with a float or bool result, and early returns inside `if` chains. `call_mutual_rec` (77 per call today) would drop to ~18. Small to medium work, contained in `jit_pure.c`, with the existing "redo" contract as the safety net.
3. **Shorter unit self call.** Merge the three guards into one compare against a precomputed limit (frame count + stack bytes in one register-relative check) and skip the nil-fill when `nlocals == nargs` (already special-cased: `ST_ucall_s0`). Saves roughly 6-8 of 67 (about 10%); low risk.
4. **Recursive traces (section 3).** Large; only worth it if real programs are dominated by non-pure recursion, which the 114 `tools/bench` programs do not show (recursion appears in `ackermann`, `bintrees`, `hanoi`-like tests, and those are either pure or allocation-bound).

## 5. Recommendation

Do item 2 next (mutual recursion and two-function pure groups), then item 3 if call-bound recursion is still visible in a profile. Do not start the recursive trace: its benefit is limited to call overhead in non-pure recursion, its cost is the largest of any item on the list, and the benchmark set does not contain a program that would pay for it.

## 6. Follow-up decision (item 2 and 3 of section 4)

- **Mutual recursion in the pure compiler: not done.** `jit_pure.c` compiles one function per code blob and resolves the callee as "the module variable that holds this very function"; a group needs the body generator split out of the monolithic compile function, one label per member, a fixup pass across members and an entry check per member. `jit_pure_a64.c` is a second, separate implementation that would need the same change, and nothing here can run AArch64 code. The only program that gains is `call_mutual_rec` (0.4M calls, 77 -> ~18 instructions per call), so the cost and the untestable half do not pay.
- **Unit self-call guard merge: not done** for the same reason on the stencil side (`stencils.S` and the textually maintained `stencils_a64.h`), for about 10% of a path that real programs reach only through non-pure recursion.
- What is left on the recursion list is therefore the Frame-based floor (67-77 instructions per non-pure call) and the recursive trace of section 3, which stays unrecommended.
