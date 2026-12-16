# LPCC: function-level IR + register allocation (plan)

Goal: gcc -O2 speed 70-85 % on integer/pointer code, compile time <= 2x TCC, memory small. The one-pass code generator stays as the fallback
(any function the IR path cannot handle is compiled the old way, so correctness never depends on the new path).

## Shape
1. Parse a function body into a compact expression tree (arena, no malloc per node) instead of emitting code on the fly.
   The existing parser is reused: a mode flag makes `binary/unary/assign/...` build nodes; statements build a CFG of basic blocks.
2. Lower to a linear three-address IR over virtual registers (i32/i64/ptr/f64), memory ops explicit, calls explicit.
3. Passes (each linear time): constant folding, copy propagation, local CSE, dead code, loop-invariant code motion (loops found from
   back edges), strength reduction of `a[i][k]` addressing, inlining of small static functions (IR level, before allocation).
4. Linear-scan register allocation over live intervals: callee-saved regs for intervals crossing calls, caller-saved otherwise;
   spill with furthest-end heuristic. xmm registers allocated the same way for doubles.
5. Emit x86-64 with the existing encoder (`rm_mem`, `sse`, ...), then jump threading / peephole.

## Steps (each ends with all tests passing and a commit)
- S1: IR data structures + printer + a function-subset checker (`ir_ok(fn)`: ints/pointers/doubles, no VLA/struct values/bitfields/asm/setjmp).
- S2: tree builder for expressions and statements of the subset; lowering; emit without optimisation (must equal old results on the test suite).
- S3: linear-scan allocation (replaces hot-name register selection for IR functions).
- S4: LICM + addressing strength reduction (target: matrix multiply inner loop).
- S5: inliner for small static functions (target: qsort `swap`).
- S6: widen the subset (structs by value, bitfields, VLAs) or keep falling back.

Fallback rule: IR is on for `-O1` only; `LPCC_IR=0` environment / `-fno-ir` switches it off for comparisons.
