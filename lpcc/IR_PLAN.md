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
   A vector register that gets spilled restores the scalar IR saved before vectorisation (`ir_snap`) and allocates that instead; only a function without a snapshot bails.
4. Linear-scan allocation (`ir_alloc`): live ranges stretched over loops, callee-saved registers for ranges that cross calls, caller-saved otherwise, furthest-end spilling, frameless leaf functions.
5. Emission with the existing encoder; the IR instruction is 64 bytes (call arguments and their ABI info, or a jump table, share one `args` block).

Switches: `-O0`, `-fno-ir`, `-fno-vec`; `LPCC_IR=0`, `LPCC_NOVEC=1`, `LPCC_IR_STAT=1`, `LPCC_IR_DUMP=1`, `LPCC_IR_MAX=N`.
Tests: `LPCC_NATIVE=build/lpcc sh lpcc/tests/run.sh` (every `t_*.c` against gcc's output), `sh lpcc/tests/selfhost.sh` (LPCC compiles itself; the result must reproduce itself bit for bit).

## The passes added in 2026-12 (`lpcc_opt.inc`)

Order in `ir_opt`: `ir_selfloop` (self tail calls) -> `ir_rotate` -> `ir_lvn(1)`, `ir_dce` -> `ir_memx` -> `ir_thread` (with `ir_lvn(0)`, `ir_dce0`) -> `ir_unroll1` -> `ir_sroa` -> `ir_lvn(2)` for functions with loops below 500 instructions -> `ir_bytes` -> `ir_gprom` -> `ir_coalesce`
-> the loop passes above -> `ir_lvn(2)`, `ir_dce`, `ir_coalesce` -> `ir_taildup`; then `ir_vec` -> `ir_late` (conditional moves, `*p++`, fusing, `ir_jj`, exits) -> `ir_slot_trim` -> `ir_alloc` -> emission through `hp_emit` -> `ir_shorten`.

* `ir_lvn(mode)`: value numbering. 1: the shape the builder made; 0: within extended basic blocks; 2: over the dominator tree, memory included.
* `ir_renum` (after the first `ir_dce`): the registers that are left are numbered from 0 again, so every table per register is smaller. The constant tables of the builder move along. It does not change the output.
* Inlining: up to 40 IR instructions anywhere, up to 70 if the name is written at most 4 times in the program (`LPCC_FEW`), up to 300 for a static function with one call. More than that (70 everywhere) cost 4 % compile time and made SQLite slower.
* `ir_dce` does a liveness analysis, but only for registers with several definitions; for the others a count of the readers is enough. `ir_dce0` only counts uses and is what runs between the passes. After `ir_sroa` it has to be the full one (`structs` gets 11 % slower otherwise).
* `ir_gprom`: a global that a loop reads and writes lives in a register over the loop, if nothing in the loop can alias it.
* `IrIns.vol`: set by `ir_new` for memory accesses and calls in a statement that names something volatile. Every pass that merges, moves or drops loads and stores has to look at it.
* Allocation works on live ranges with holes (`rg_build`), joins copies first (`ru_join`), places units by weight per length, and `ra_swap` then gives a heavy value that found no register one of the callee-saved ones, if what lives there is worth less.

To find the pass behind a difference: `LPCC_XM` (bit mask: 2 middle LVN, 4 self tail calls, 64 memx, 4096 byte loads, 8192 threading, 16384 jump to jump, 32768 call targets in r11, 65536 one load for `c ? p->x : p->y`, 131072 globals in registers, 262144 `ra_swap`, 524288 `*p++`, 1048576 `ir_renum`), `LPCC_LVN`, `LPCC_LATE`.
Bench: `python3 lpcc/tests/bench/run.py -i -c "gcc OLD build/lpcc"`.

Compile time: half of the extra time is branch mispredictions (27M -> 51M on SQLite by callgrind's model), spread flat over all passes; the instructions went from 2.29G to 2.76G and are back at 2.26G (branch-free `ir_count_uses`, a table for `ox_mask`, `ir_renum`, swapping buffers instead of copying them, liveness for few registers, less inlining); mispredictions are at 43M, which is why the time (370 ms) is not back at the old 270 ms. Tried without enough gain: no final `ir_lvn` in functions without loops (-2.7 % compile, SQLite +0.35 %), no `ir_lvn` after threading (-3 %, +0.5 %), malloc settings against page faults (0), a profile-guided build (0), a branch-free `ir_dce` and label scan (-2.5 % mispredictions, +2 % instructions, time unchanged), cleaning a function before it is saved for inlining (+14 % compile, one bench much slower), leaving `ir_lvn` out after threading when another one follows (-1 %, SQLite +0.6 %).

## Older numbers (before 2026-12; the current ones are in `README.md`)

Instruction counts (valgrind, millions; LPCC / TCC / gcc -O2): sort 46 / 112 / 41, str 956 / 1441 / 838, prime 30 / 116 / 28, mat 136 / 951 / 109, h2 74 / 123 / 60.
Compile time, LPCC's own 5300 lines, best of 5: IR 36 ms, `-fno-ir` 17.5 ms, TCC about 14 ms (measured in an earlier session; TCC is not installed on the current machine).

Where the IR compile time goes (callgrind, 222 M instructions): `ir_opt` 41 % (of which induction variables 10 %, `ir_licm` 6 %), `ir_alloc` 10 %, builder 13 %, lexing + preprocessing 10 %, emission about 9 %, the rest is the one-pass front end.
The one-pass path needs about 100 M for the same file, so the IR costs 120 M extra, three quarters of it in the optimiser.

## Compile-time work so far (instructions for LPCC compiling itself, 301.8 M -> 221.9 M)

Worked: induction pass rewrites several loops per scan and patches def indexes, label positions and use counts in place instead of restarting (-15 %); one block insert per rewrite; 64-byte instructions (-1.4 %, -3 % wall);
one scan for use counts + definitions without the operand array (-2.9 %); induction candidates checked against a use count in a window instead of first / last use arrays (-3.8 %);
in-place def / label updates (-3.0 %); live ranges extended over a collected list of backward jumps (-1.9 %); counting sort of the intervals and skipping vregs no loop touches (-0.9 %).
Tried and reverted (no gain or worse): early exit of the induction pass when nothing can match; fewer optimiser passes (-0.8 %, code 2 KB bigger); table driven `ir_uses` (+3 %); `inline` on `ir_uses` (0);
16-bit `nargs` / `ntab` (0); reusing the analysis across the two phases (-0.08 %); window scan for dead counters (+3 %); IR only for functions with loops or small bodies (-4 % at 40 tokens, not worth the code quality);
dropping the first `ir_licm` of the loop phase (-3.9 % instructions, but matrix multiply gets 80 % slower: `lpcc/tests/bench/run.sh` is the guard against this kind of trade); one shared block for the allocator tables (+0.1 %);
`-O3` or other gcc flags for building lpcc itself (within noise); multi-threaded optimisation (design only; dropped because it adds CPU work, memory and power, which is against the point of the project).

## Plan: optimiser rewrite around one maintained analysis (measured ceiling first)

The idea: keep one analysis object (`uses[]`, `defs[]`, `di[]`) for the whole of `ir_opt`, change it only through a few helpers (kill an instruction, retarget an operand, insert a block), run the peepholes in
one forward sweep, remove dead code in one backward sweep that decrements operand use counts (so chains vanish without extra passes), and let `ir_licm` / `ir_ivsr` / `ir_lftr` / `ir_cse_loads` read the same tables.

Measured before starting: capping every phase at ONE pass (which throws away optimisation quality) lowers the benchmark compile from 223.5 M to 213.4 M instructions, only 4.5 %. So eliminating repeated passes and
dead-code cascades can give at most about 10 M. The rest of `ir_opt` is the cost of the first pass itself, spread over about eight loops of roughly 1 M each (counting, address folding, constant extension, load / extension
merging, CSE, compaction, ...); fusing them would save loop overhead, an estimated 3-5 % in total, not the 40 % that the original target of 91 M -> 50 M assumed.
That target is withdrawn. Realistic next steps, each only if it measures lower (acceptance: tests + selfhost + the 43 test binaries byte-identical + lower instruction count of the frozen benchmark compile):
fuse the first-pass loops of `ir_opt` (3-5 %), cheaper induction pass setup (`ir_iv_try` is 10 %, `ir_licm` 6 %: both are scans per loop over the whole loop body), a smaller builder / allocator (13 % / 10 %).
Together these might reach about 200 M (IR compile about 2.4x TCC). A 2x TCC IR compile would need a different design (e.g. optimising only loop bodies, or a cheaper allocation scheme), and that costs code quality;
until then `-fno-ir` (about 1.2x TCC) is the answer when compile time matters more than run time.

Later (not compile time): range / restrict checks for pointer-argument matrix products, 8 / 16-bit lanes, shifts, conditional assignment loops,
`-ffast-math`-only float reductions, `unsigned long` <-> float conversions, VLAs, `_Bool`, `long double`, `_Complex`, `_Thread_local`, atomics in the IR path.

## Pointer-argument matrix products (added)

`ir_split32` rewrites `sext(x + j)` (32-bit counter j, invariant x) as `sext(x) + sext(j)`; `ir_split_idx` rewrites `[base + (j + inv)*s]` as `[(base + inv*s) + j*s]` in the loop entry, so every access of a loop indexes the same counter and `ir_vec_loop` can fire. `ir_iv_try` leaves indexes that only feed memory operands to it. Spilled vector registers now retry the scalar IR instead of dropping the function to the one-pass path.

Measured (instructions, gcc -O2 in brackets): axpy-form matrix product with `double *` arguments and int indices 26.6M -> 9.4M [14.6M]; long indices 16.2M -> 9.4M; dot + axpy together 49.3M -> 28.6M [26.8M]. Cost: compile instructions 221.2M -> 236.1M (+6.7%) for LPCC compiling itself; the six benchmarks are unchanged.
