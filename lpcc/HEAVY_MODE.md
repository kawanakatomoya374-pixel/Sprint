# Heavy optimisation mode (`-O2`) — design

Status: design only. Nothing here is implemented yet. Default LPCC (`-O`, `-O1`, none) stays as it is: one thread, one pass over the source, the IR path described in `IR_PLAN.md`.

## 1. Goal and budget

* `-O2` / `-O3` select the heavy mode. Today they are accepted and mapped to the default (`lpcc_main.c`, `lpcc_opt = 1`); heavy would be `lpcc_opt = 2`.
* Compile time must stay within **4× TCC** (the user's rule of thumb). Memory stays modest; the compiler stays single-threaded.
* Measured today (sqlite3.c, 9 MB amalgamation, this container): LPCC default 0.158 s (of which the IR path costs 0.058 s over `-fno-ir`'s 0.101 s), `gcc -O2` 18.4 s. TCC is not installed here; `TCC_ANALYSIS.md` has its numbers for small inputs. Treat **≈0.4 s for sqlite3.c** as the working ceiling until TCC is measured on the same file, and put it in the test suite as a time guard.
* Generated code target: close the gap to gcc -O2 that remains after the IR work. Measured on SQLite (callgrind, same script): whole run 497M instructions vs 280M for gcc; `sqlite3VdbeExec` 140M vs 91M, `balance_nonroot` 32M vs 16M, `BtreeIndexMoveto` 23M vs 13M. Lua `luaV_execute` is about 1.6× gcc. Static instruction counts are about equal, so the loss is in what the hot paths execute, not in code volume.

## 2. What the disassembly comparison showed (the evidence the design rests on)

Many small things, none worth more than ~1% alone. Single-patch attempts (store of a constant as an immediate, dropping an immediate reload after a spill store, not hoisting `base+const` in LICM) each moved the instruction count by under 1% and were reverted. What is left is structural:

1. **Allocation.** Linear scan over 5 caller-saved + 5 callee-saved registers, whole-interval spilling by weight. A value that is live across a call and loses the weight race lives in memory for its whole life, even in the stretches between calls. Parameters of small functions end up spilled for the same reason (e.g. `vdbeRecordCompareString`: its two parameters sit on the stack).
2. **Copy chains.** Three-address IR becomes `mov %rax,%rsi; mov %rsi,%r12`; call results are copied from `rax` into an allocated register and then again into their single consumer.
3. **Selection is per instruction.** No memory operands for ALU ops (`add reg,[mem]`), no `cmp [mem],imm`, `setcc` + `test` instead of a branch on the flags in about 6 places per big function, no fused address arithmetic across basic blocks.
4. **Redundancy across blocks.** `ir_cse_loads` and the pure-op CSE are block-local; the same `p->field` is reloaded in each arm.
5. **Layout.** Many `jmp` to a shared exit; cold error paths sit inline with hot code.

## 3. Pieces, in the order I would build them

Each piece is a separate switch (`LPCC_H_<name>=0` disables it for bisecting), is off in the default mode, and is kept only if the SQLite instruction count and at least one wall-clock benchmark improve (the standing "no measurable change → revert" rule).

### H1. Allocator: coalescing and live-range splitting  (largest expected win)
* Add **copy hints**: for `MOV d,s`, call results, and parameters, prefer the same register for both ends; remove the move when they coincide. Targets points 1–2 above.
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
