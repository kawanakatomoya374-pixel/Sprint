# LPCC: function-level IR backend (status and plan)

Goal: generated code at 70-85 % of gcc -O2 on integer / pointer / simple floating point code, compile time at most 2x TCC, small memory, low CPU.
The one-pass code generator stays as the fallback: any function the IR path cannot take is compiled the old way, so correctness never depends on the IR.
LPCC is deliberately single threaded: a "Low Power" compiler should do less work, not spread the same work over more cores.

## Status (all in `lpcc/cc/lpcc_ir.inc`)

Pipeline per function: builder -> `ir_inl_save` (template for inlining) -> `ir_opt` -> `ir_vec` -> `ir_alloc` -> `ir_emit`.

1. Builder (`ir_block`, `ir_stmt`, `ir_expr`, ...): reuses the one-pass parser's token stream; integer / pointer / float scalars, structs by value (System V classes), calls, switch (jump tables), `&&` / `||` as jumps.
   Anything outside the subset calls `ir_bail()`, which longjmps back; tokens and labels are rewound and the one-pass path compiles the function.
   `ir_subset_ok` rejects `asm`, `_Atomic`, `_Generic`, `_Alignas`, `_Thread_local` bodies and variadic definitions before the builder starts.
2. Optimiser `ir_opt`, two phases of up to three passes each: address-mode folding (`base + idx*scale + disp`), constant extension, load+extension merging, float load folded into the arithmetic operand,
   local load CSE (`ir_cse_loads`), dead definitions (pure, unused), `t = a op b; v = t` coalescing, dead loop counters. Between the phases (only when the function has a loop): `ir_licm` (invariant code motion),
   `ir_ivsr` (induction-variable strength reduction, many rewrites per scan, indexes patched in place), `ir_lftr` (loop test on the new counter). Small functions are inlined at build time.
3. Vectoriser (`ir_vec`, before allocation): `ir_vec_loop` for flat element-wise loops over `double` / `float` / `int` / `long` (SSE2, run-time overlap check between the pointers, scalar remainder),
   integer sum and dot reductions; `ir_vec_nest` for one outer-loop shape (matrix product) when `ir_origin` proves that the written object differs from the others.
   Ops: `IR_FSPLAT`, `IR_VIOP`, `IR_VSPLATI`, `IR_VHSUM`; packed forms are `FLOAD` / `FSTORE` with `k == 8` and `FBIN` with `k | 8`. Float reductions are not vectorised (the result would change).
   A vector register that gets spilled makes the whole function bail to the one-pass path (no retry without vectorisation yet).
4. Linear-scan allocation (`ir_alloc`): live ranges stretched over loops, callee-saved registers for ranges that cross calls, caller-saved otherwise, furthest-end spilling, frameless leaf functions.
5. Emission with the existing encoder; the IR instruction is 64 bytes (call arguments and their ABI info, or a jump table, share one `args` block).

Switches: `-O0`, `-fno-ir`, `-fno-vec`; `LPCC_IR=0`, `LPCC_NOVEC=1`, `LPCC_IR_STAT=1`, `LPCC_IR_DUMP=1`, `LPCC_IR_MAX=N`.
Tests: `LPCC_NATIVE=build/lpcc sh lpcc/tests/run.sh` (every `t_*.c` against gcc's output), `sh lpcc/tests/selfhost.sh` (LPCC compiles itself; the result must reproduce itself bit for bit).

## Numbers

Instruction counts (valgrind, millions; LPCC / TCC / gcc -O2): sort 46 / 112 / 41, str 956 / 1441 / 838, prime 30 / 116 / 28, mat 136 / 951 / 109, h2 74 / 123 / 60.
Compile time, LPCC's own 5300 lines, best of 5: IR 36 ms, `-fno-ir` 17.5 ms, TCC about 14 ms (measured in an earlier session; TCC is not installed on the current machine).

Where the IR compile time goes (callgrind, 222 M instructions): `ir_opt` 41 % (of which induction variables 10 %, `ir_licm` 6 %), `ir_alloc` 10 %, builder 13 %, lexing + preprocessing 10 %, emission about 9 %, the rest is the one-pass front end.
The one-pass path needs about 100 M for the same file, so the IR costs 120 M extra, three quarters of it in the optimiser.

## Compile-time work so far (instructions for LPCC compiling itself, 301.8 M -> 221.9 M)

Worked: induction pass rewrites several loops per scan and patches def indexes, label positions and use counts in place instead of restarting (-15 %); one block insert per rewrite; 64-byte instructions (-1.4 %, -3 % wall);
one scan for use counts + definitions without the operand array (-2.9 %); induction candidates checked against a use count in a window instead of first / last use arrays (-3.8 %);
in-place def / label updates (-3.0 %); live ranges extended over a collected list of backward jumps (-1.9 %).
Tried and reverted (no gain or worse): early exit of the induction pass when nothing can match; fewer optimiser passes (-0.8 %, code 2 KB bigger); table driven `ir_uses` (+3 %); `inline` on `ir_uses` (0);
16-bit `nargs` / `ntab` (0); reusing the analysis across the two phases (-0.08 %); window scan for dead counters (+3 %); IR only for functions with loops or small bodies (-4 % at 40 tokens, not worth the code quality);
multi-threaded optimisation (design only; dropped because it adds CPU work, memory and power, which is against the point of the project).

## Plan: optimiser rewrite around one maintained analysis

The remaining cost is not one hot spot: each pass of `ir_opt` rescans the function and recomputes `uses` / `defs` / `di`, the loop passes build their own tables, and a cascade of dead code needs a pass per link.
The rewrite keeps one analysis object (`uses[]`, `defs[]`, `di[]`) for the whole of `ir_opt` and changes it only through a few helpers (kill an instruction, retarget an operand, insert a block), so that
- the peepholes (address folding, constant extension, load / extension merging, float operand folding) run in one forward sweep,
- dead code goes in one backward sweep that decrements operand use counts as it removes, so chains vanish without another pass and `changed` verification passes disappear,
- `ir_licm`, `ir_ivsr`, `ir_lftr` and `ir_cse_loads` read the same tables instead of rebuilding them.
Acceptance for every step: all tests and the selfhost fixed point pass, the 43 test binaries stay byte-identical to the previous compiler (or any difference is explained), and the instruction count of the
benchmark compile (`/tmp/bench`-style frozen input, valgrind) goes down; a step that does not measure lower is reverted.
Target: `ir_opt` from 91 M to about 50 M, total about 180 M (IR compile about 2.2x TCC). Beyond that only a smaller front end (lexer, preprocessor, builder) helps.

Later (not compile time): range / restrict checks for pointer-argument matrix products, vectorisation retry when a vector register spills, 8 / 16-bit lanes, shifts, conditional assignment loops,
`-ffast-math`-only float reductions, `unsigned long` <-> float conversions, VLAs, `_Bool`, `long double`, `_Complex`, `_Thread_local`, atomics in the IR path.
