# Heavy optimisation mode (`-O2`) — design

Status: `-O2`/`-O3` select the heavy mode (`lpcc_opt = 2`); see section 7 for what is built and measured. Default LPCC (`-O`, `-O1`, none) stays as it is: one thread, one pass over the source, the IR path described in `IR_PLAN.md`.

(2026-12: many of the passes designed here are now part of the default mode. The time budget below is not met any more: SQLite takes about 0.37 s by default and 0.44 s with `-O2`, TCC 0.064 s. Current numbers are in `README.md`.)

## 1. Goal and budget

* `-O2` / `-O3` select the heavy mode. Today they are accepted and mapped to the default (`lpcc_main.c`, `lpcc_opt = 1`); heavy would be `lpcc_opt = 2`.
* Compile time must stay within **4× TCC** (the user's rule of thumb). Memory stays modest; the compiler stays single-threaded.
* Measured today (sqlite3.c, 9 MB amalgamation, this container): LPCC default 0.158 s (of which the IR path costs 0.058 s over `-fno-ir`'s 0.101 s), `gcc -O2` 18.4 s. TCC 0.9.27 (installed from the distro, `tcc -c sqlite3.c`) takes **0.064 s**, so LPCC default is already 2.5× TCC and the 4× ceiling is **≈0.26 s**: the heavy mode has about +0.10 s to spend, not +0.25 s. Put that in the test suite as a time guard. `LPCC_IR_TIME=1` now prints where the IR path spends its time on sqlite3.c: build 0.019, **opt 0.041**, vec 0.001, alloc 0.013, emit 0.006 s. `ir_opt` is the fattest pass; making it cheaper is the first way to buy budget.
* Generated code target: close the gap to gcc -O2 that remains after the IR work. Measured on SQLite (callgrind, same script): whole run 497M instructions vs 280M for gcc; `sqlite3VdbeExec` 140M vs 91M, `balance_nonroot` 32M vs 16M, `BtreeIndexMoveto` 23M vs 13M. Lua `luaV_execute` is about 1.6× gcc. Static instruction counts are about equal, so the loss is in what the hot paths execute, not in code volume.

## 2. What the disassembly comparison showed (the evidence the design rests on)

Many small things, none worth more than ~1% alone. Single-patch attempts (store of a constant as an immediate, dropping an immediate reload after a spill store, not hoisting `base+const` in LICM) each moved the instruction count by under 1% and were reverted. What is left is structural:

1. **Allocation.** Linear scan over 5 caller-saved + 5 callee-saved registers, whole-interval spilling by weight. A value that is live across a call and loses the weight race lives in memory for its whole life, even in the stretches between calls. Parameters of small functions end up spilled for the same reason (e.g. `vdbeRecordCompareString`: its two parameters sit on the stack).
2. **Copy chains.** Three-address IR becomes `mov %rax,%rsi; mov %rsi,%r12`; call results are copied from `rax` into an allocated register and then again into their single consumer.
3. **Selection is per instruction.** No memory operands for ALU ops (`add reg,[mem]`), no `cmp [mem],imm`, `setcc` + `test` instead of a branch on the flags in about 6 places per big function, no fused address arithmetic across basic blocks.
4. **Redundancy across blocks.** `ir_cse_loads` and the pure-op CSE are block-local; the same `p->field` is reloaded in each arm.
5. **Layout.** Many `jmp` to a shared exit; cold error paths sit inline with hot code.

### 2b. Dynamic profile of `sqlite3VdbeExec` by instruction class (callgrind `--dump-instr`, LPCC vs gcc, instructions executed)

| class | LPCC | gcc |
|---|---|---|
| load/store through a pointer (`mov` with memory operand, not `rbp`) | 41.3M | 16.5M |
| `mov` to/from stack slots | 11.8M | 1.3M |
| `mov $imm,reg` | 5.1M | 0.9M |
| compare/test + jcc | 26.7M | 21.8M |
| `mov reg,reg` | **5.3M** | 7.6M |
| everything else | ≈51M | ≈44M |

Findings: (a) **register-to-register copies are not the gap** — LPCC executes fewer of them than gcc, so plain copy coalescing was tried (two-address hints for BIN/UN/EXT/LOAD results) and changed the whole-run instruction count by 0.1%; dropped. (b) The loss is memory traffic: operands that live on the stack are loaded into a scratch, used once, and the pointers that reach struct fields are themselves reloaded from the stack before each access. gcc keeps the hot pointers in registers and fuses loads into ALU/compare instructions. (c) The dispatch loop alone is ~36M of the 141M: `nVmStep++` through the stack, `for(;1;)` evaluated as `mov $1; test; jne` (fixed: constant conditions fold, −3% on this function), a redundant sign extension before the switch, and a 6-instruction jump-table sequence where 4 would do.

## 3. Pieces, in the order I would build them

Each piece is a separate switch (`LPCC_H_<name>=0` disables it for bisecting), is off in the default mode, and is kept only if the SQLite instruction count and at least one wall-clock benchmark improve (the standing "no measurable change → revert" rule).

### H1. Allocator: live-range splitting first, colouring second  (largest expected win)
* Copy hints already exist (`MOV`, parameters, call arguments); adding two-address hints gained nothing (§2b), so coalescing is not a work item by itself. The work is in the next two bullets: more values in registers, for more of their life.
* **Split at calls**: a value that is live across a call and cannot get a callee-saved register is kept in a caller-saved register between calls and stored/reloaded around each call (spill only at call sites), instead of living in memory throughout.
* Optional second stage for functions below a size cap (say 600 IR instructions, which covers most of SQLite): interference graph + Chaitin–Briggs colouring with the same hints. Linear scan stays for larger functions, so the budget guard in §4 can always fall back.
* Expected: removes most of the `mov` chains and parameter spills; the biggest single contributor to `sqlite3VdbeExec` and `luaV_execute`.

### H2. Instruction selection: pattern table over the existing IR
* No new IR. Add a post-allocation (or in-emit) matcher with a small table of patterns: `LOAD → BIN` becomes a memory operand, `LOAD → CMP` becomes `cmp [mem],reg/imm`, `SETCC → CJMP` becomes a flags branch, `BIN add/shl chains → LEA`, `STORE const → imm store`, `BIN d=s op c` picks two-address form with `d == s` to avoid the copy.
* This is the "precomputed table" idea (BURS-like) but limited to the cases measured above; a full BURS rewrite is not justified by the numbers.

### H3. Redundancy elimination across blocks
* Dominator tree over the existing labels/jumps; dominator-scoped value numbering for pure ops and for loads with no intervening store/call (alias classes: frame slot, global, pointer-to-field by (base,offset)).
* Replaces the block-local `ir_cse_loads`. Cost is linear in IR size.

### H4. Inliner and loop work
* Raise the inline limits (60 IR instructions and 2 calls today) to ~200 instructions in heavy mode; inline a callee at all its static call sites if it has one, never recursively.
* Small counted loops: unroll ×2–×4 when the body is under ~20 instructions (the vectoriser already handles the simple array cases).
* Strength-reduce `i*const` index math in loops (partly done by `ir_split_idx`).

### H5. Layout
* Move blocks that end in `ret` after an error call (`sqlite3CorruptError`-style, noreturn or called only on a rare branch) to the end of the function; jump-to-jump threading; merge identical tails. Mostly an I-cache and branch-predictor effect, so it needs wall-clock measurement, not instruction counts.

## 4. Keeping inside the budget

* **Time guard in the compiler**: the heavy pipeline measures its own cost per function (IR instruction count × pass weight, not `clock()`, so output stays deterministic). Above a per-function cap it runs the default pipeline for that function; above a per-file cap it does so for the rest of the file. No output depends on machine speed.
* **Measure before building**: a `LPCC_IR_TIME=1` print of per-pass time (new, tiny) to know where the 0.058 s goes today and what H1–H3 will cost. Budget split proposal for sqlite3.c: H1 ≤ 0.12 s, H2 ≤ 0.04 s, H3 ≤ 0.05 s, H4 ≤ 0.05 s, H5 ≤ 0.02 s, on top of 0.158 s, which lands near 0.43 s; anything that overshoots gets a size cap, not removal.
* **Regression suite**: `lpcc/tests/run.sh` and `selfhost.sh` also run with `-O2` (the compiler must reach its fixed point in heavy mode too), plus the SQLite and Lua builds from the third-party list with output compared against the gcc builds.

## 5. Decisions and rejected options

* **Sea of Nodes**: rejected. It needs a global scheduler and a different IR; the measured losses are allocation and selection, which the current linear IR can fix.
* **Copy-and-patch**: rejected. It trades code quality for compile speed, the opposite of this mode.
* **Full BURS / tree-parsing selector**: deferred. H2's table covers the measured cases at a fraction of the work; revisit if H1–H3 leave a visible selection gap.
* **Multithreading**: no. LPCC stays single-threaded ("Low Power").
* **Order**: time print (30 lines) → H1 hints/coalescing → H2 → H1 split at calls → H3 → H1 colouring if still short → H4 → H5. After each, re-run the SQLite instruction count and wall time and record it in this file.

## 6. Success criteria

* sqlite3.c compiles in ≤ 4× TCC's time.
* SQLite benchmark within ~1.25× of gcc -O2 (today ≈ 1.55×); `luaV_execute` within ~1.25× (today 1.6×).
* Default mode is byte-identical to today's output, so none of the existing numbers (bench `sort 52.1 prime 45.7 mat 8.9 str 55.7 h2 5.1 vec 27.1`) change.

## 7. Status and measurements (after the implementation round)

Built, and on in the default mode because they paid for themselves there: caller-saved split around calls (H1), memory operands and read-modify-write on spilled values (H2), frame-pointer-free frames with rbp allocatable, r11 allocatable, 4-instruction jump-table dispatch, tail duplication of tiny blocks that end in a jump (H5), LICM limited in loops over 150 IR instructions. SQLite whole-run instructions went from 497M to 439M (gcc: 280M); Lua fib wall time 0.50 to 0.59 s on the `-O2` build with tail duplication measured at 0.617 to 0.590.

Heavy mode (`-O2`): so far only H4 inlining, with the limit raised from 60 to 100 IR instructions and the candidate table from 64 to 512 functions. SQLite instructions 439.1M to 431.8M (-1.7%), text +13%, compile time 0.22 to 0.25 s (inside the 0.26 s budget), wall time of the SQLite script unchanged, Lua fib -2.9%. Raising the limit to 200 gives -2.2% instructions for +22% text.

Tried and not kept (no measurable gain, per the standing rule): H3 as an extended-basic-block extension of `ir_cse_loads` (a label with a single jump inherits the loads available at that jump; +0.1% instructions, worse); block-local register cache of spilled values (-0.25%); rdx as a home for spilled values (0%); a second allocator with live-range holes is not worth it: the spilled values of the dispatch loop are 160 slots with a flat use distribution (top 25 = 74%), and the remaining stack traffic needs more registers, not smarter assignment.

Bugs found by the experiments and fixed: LICM did not see jump-table entries into a loop (Duff's device); a value read before its definition in a rotated loop was not live from the loop head.

Loop unrolling x2 (any small innermost rotated loop: copy of body plus an inverted exit test, no trip count needed) was built and measured under `-O2`: SQLite +3.9% instructions (431.8M to 448.5M), bench mat 8.9 to 9.8, str 54.7 to 56.1, vec 27.1 to 29.5. The saved back-edge branch does not pay for the extra register pressure and the repeated condition; gcc -O2 does not unroll either. Dropped.

Open: dominator-scoped value numbering with alias classes (H3 proper), profile-free block ordering of cold paths (H5), and the time guard of section 4.
