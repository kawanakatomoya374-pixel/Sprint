# TCC source analysis (what TCC does, what LPCC does, what is worth taking)

Read: TinyCC `mob` (github.com/TinyCC/tinycc, shallow clone). Sizes: `tccgen.c` 9116 lines, `x86_64-gen.c` 2296, `tccpp.c` 3962, `tccelf.c` 4768, `libtcc.c` 2265, `tcc.h` 2035.
Only the parts named below were read closely (`gen_opi`, `gv`, `gfunc_call`, `gfunc_prolog`, `gjmp_cond`, `gsym_addr`, `gen_op`, constants in `tcc.h`); the rest (assembler, bound checker, other targets) was not.

## 1. Structure of TCC

* **One pass, no AST, no IR.** The parser calls the code generator while it parses, exactly like LPCC.
* **Value stack (`vstack`, 512 entries).** Every expression operand is a `SValue {type, r, r2, c}`: `r` says where the value is: a register, `VT_CONST` (an immediate, possibly a symbol), `VT_LOCAL` (a frame offset), `VT_LVAL` (it is the *address*, so the value still has to be loaded), `VT_CMP` (the value is in the CPU flags), `VT_JMP`/`VT_JMPI` (the value is a pending jump chain). Code is emitted late: `gv(rc)` ("get value into a register of class rc") materialises the top of the stack only when an instruction needs it.
* **Register classes.** x86-64 has 25 pseudo registers (`RC_INT`, `RC_FLOAT`, `RC_RAX`..`RC_R11`, xmm0-7, st0). Only rax, rcx, rdx, rsi, rdi, r8-r11 and xmm0-7 are allocatable temporaries. `get_reg` picks a free one or spills the oldest vstack entry (`save_reg`). **There are no register variables**: every local lives in the frame, and every local read is a load.
* **Flags are a value.** A comparison pushes `VT_CMP`; `gjmp_cond`/`gtst` turn it straight into `jcc`, and only if the value is really needed does it emit `setcc`. LPCC reproduces this with `set_end`/`last_lab` fusion.
* **Jump lists live in the code itself.** A forward jump's rel32 slot holds the *previous* jump to the same target, so a label is a linked list through the code buffer (`gsym_addr` walks it and patches). No side tables, no per-label objects: this is why TCC needs so little memory. (LPCC keeps `fixl` pairs + `labpos`: simpler, more memory, and it needed the `insert_code` shifting that TCC avoids by reserving the prologue.)
* **Prologue is reserved and patched.** `FUNC_PROLOG_SIZE` = 11 bytes are skipped at function start and filled at `gfunc_epilog`, when the frame size is known. LPCC does the same for `sub rsp, N`.
* **Constants.** `gen_opic` folds constant operands; `gen_opi` has immediate forms (`83 /r ib`, `81 /r id`); float constants go to `.rodata` and are loaded with `movss/movsd` from memory; `nocode_wanted` suppresses code for `sizeof`, dead branches and constant `if`s.
* **Calls.** `gfunc_call` first `save_regs` (spill every live temp), classifies each argument per the SysV classification (`classify_x86_64_arg`), pushes stack arguments, then loads register arguments from the vstack.
* **Preprocessor (`tccpp.c`).** Tokens are `int`s; identifiers are interned in a hash table of 16384 buckets (`TOK_HASH_SIZE`) whose entries hold the macro definition, the symbol chain for C scopes and the keyword code, i.e. the same "one record per identifier" idea LPCC's `Id` uses. Macro bodies are stored as token strings (`TokenString`).
* **Output.** The ELF writer works on sections (`Section` = growable buffer + relocations), and `-run` relocates in memory.

## 2. The code TCC produces (measured, `fib`)

```
push rbp; mov rbp,rsp; sub rsp,0x10; mov [rbp-8],rdi
mov eax,[rbp-8]; cmp eax,2; jge L; jmp ret
mov eax,[rbp-8]; sub eax,1; mov [rbp-0xc],eax; mov eax,[rbp-0xc]; mov rdi,rax; call fib
mov ecx,[rbp-8]; sub ecx,2; mov [rbp-0xc],eax; mov [rbp-0x10],ecx; mov eax,[rbp-0x10]; mov rdi,rax; call fib
mov ecx,[rbp-0xc]; add ecx,eax; jmp ret ... leave; ret
```

Observations: 32-bit ops where the type is `int` (smaller encodings than LPCC's 64-bit + `movsxd`), but spills temporaries to the frame around every call and stores/reloads each argument; the whole function keeps nothing in registers. That is why LPCC with register variables and direct argument registers is about 2x faster on call/loop code.

## 3. Compile speed and memory (same machine, 3062-line / 395 KB file `big.c`)

| | compile time | max RSS |
|---|---|---|
| TCC 0.9.27 (`tcc big.c -o x`) | 11.8 ms | 12.5 MB |
| LPCC (now) | 14.0 ms | 12.8 MB |
| LPCC before the optimisation work | 13.0 ms | - |

* LPCC is **not** faster to compile than TCC. Earlier notes in this repository said "equal"; with repeated measurements TCC is ~15-20% faster. (An earlier version of my numbers, 17 ms vs 17 ms, came from a loaded machine.)
* While reading TCC I measured the LPCC compile time and found a regression of mine: register-variable support called `insert_code`, which shifted *every label and symbol fixup of the whole file* for each function (quadratic: 22.7 ms). Limiting it to the current function's labels brought it back to 14.0 ms (commit with this file).

## 4. What is worth taking from TCC, what is not

| TCC technique | LPCC status | verdict |
|---|---|---|
| lazy value stack (`VT_LVAL`, `VT_CONST`, `VT_CMP`) | partial: `lv` kinds 0-4, `simple_operand`, set/jcc fusion | the remaining gap; a full vstack would give TCC-like operand folding but is a rewrite of the expression code |
| jump lists threaded through rel32 slots | `fixl` vector | would cut memory and the `insert_code` complexity; moderate work |
| 32-bit instructions for `int` | 64-bit ops + `movsxd` (division now 32-bit) | worth it: smaller code; needs a per-type operand-size flag in `i_alu`/`i_mov_rr`/loads |
| immediate forms | done (`cmp/add/sub/and/or/xor reg, imm`) | - |
| float constants from `.rodata` | `movabs rax, bits` | minor |
| `nocode_wanted` for dead branches | not done | cheap win for `if (0)` / `sizeof` |
| register variables | LPCC has them, TCC does not | LPCC advantage |
| no register allocation, spill everything around calls | LPCC keeps callee-saved registers | LPCC advantage |

Conclusion: TCC's small size comes from (1) 32-bit encodings for `int`, (2) late code emission through the value stack, and (3) in-code jump chains. Its speed of generated code is poor by design. LPCC already beats it on generated-code speed; the code-size gap (LPCC 445 KB vs TCC 404 KB on `big.c`) can mostly be closed by (1) and (2).
