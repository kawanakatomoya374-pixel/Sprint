# LPCC

LPCC (Low Power C Compiler) is a C89 / C99 (subset) compiler written in Sprint, built the way TinyCC is: one pass, no syntax tree, x86-64 machine code is written while the parser reads. Self-contained like SprintSSL: nothing outside this folder is needed except the Sprint interpreter (`stdlib` bundles `lpcc/sp/lpcc.sp` as the module `lpcc`).

| Part | Where | What |
|---|---|---|
| `sp/lpcc.sp` | the compiler | lexer, preprocessor, parser + code generator, x86-64 encoder, ELF writers (executable and relocatable object), small built-in libc |
| `tools/lpcc.sp` | command line | `sprint run --allow-read=. --allow-write=DIR lpcc/tools/lpcc.sp prog.c -o prog` (static executable), `... prog.c -c -o prog.o` (relocatable object for gcc / ld), `-Idir` include path |
| `tests/` | `run.sh` | every `t_*.c` is compiled as an executable and as an object (linked with gcc) and must print the same and exit with the same code as gcc (`make lpcc-test`) |

```
import lpcc
let r = lpcc.compile(source, "prog.c", {read: read_file_or_nil, dirs: [""], obj: false})
fs.write_bytes("prog", r.elf)
```

* Types: char short int long (long long = long), signed / unsigned, float, double (long double = double), pointers, arrays, struct / union, enum, typedef, function pointers.
* ABI: System V x86-64 (integer and xmm argument registers, stack arguments, 16-byte aligned calls, struct classification for by-value arguments and results, `va_list` with register save area). Objects therefore link with code made by gcc.
* Preprocessor: `#define` (with parameters), `#undef`, `#if` / `#ifdef` / `#elif` / `#else` / `#endif`, `#include "file"`; `<...>` headers are the built-in ones.
* Speed: no assembler, no AST, a table driven byte lexer, built-in libc functions compiled only when the program names them. A 3000 line program (870 KB of code) compiles in about 0.33 s and 31 MB (gcc -O0: 1.8 s); a small one in a few milliseconds. Tokens are shared, finished functions are kept in byte buffers, simple operands skip the stack and comparisons feed the branch directly (-22% code).
* Also: bit-fields, anonymous struct / union members, designated initializers (any order, nested), compound literals, `#` / `##` / `__LINE__` / `__FILE__`, variable length arrays (one dimension), `va_arg` of structs.
* Not supported: complex numbers, long double precision, multi-dimensional VLAs, `-O` optimisation (code is TCC-like, a stack machine).
* The built-in libc (executable mode only) is a small subset: exit write read strlen puts putchar getchar mem* str* atoi malloc (brk) free calloc printf / vprintf (`%d %u %x %c %s %p %f %e %g`, width, precision for floats; no `-` flag).

## Optimizations and inline assembly

- Constant folding of integer expressions (`2*3+1`, `sizeof`, enum constants, unary `-`/`~`) and strength reduction (`x*8` → shift, unsigned `/ 2^n` → shift, `% 2^n` → and) in the one pass; no AST needed.
- Inline asm: `asm [volatile] ("template" : outputs : inputs : clobbers);` in **Intel syntax** (NASM style, `;` separates instructions, `%0`/`%[name]` operands). Constraints `r a c d S D m i` and digits, `=`/`+` modifiers. It needs the assembler module, so use `lpcc/tools/lpcc_asm.sp` (about 40 ms extra startup); the plain `lpcc.sp` tool reports a clear error. Tests: `lpcc/tests/asm/`.
- Measured: folding did not reduce compile time (callgrind 392M → 401M Ir on med.c, the checks cost about what they save); it only makes the generated code smaller/faster.
- Not done: converting tokens to int-coded records. The profile shows string comparison at ~0.6% and field access ~8%, so the gain would be small versus the rewrite risk.

## C11 subset

`_Static_assert` (file and block scope), `_Generic` (type-based selection, only the chosen branch is compiled), `_Alignof`, `_Noreturn`, `_Thread_local` / `_Atomic` / `_Alignas` (accepted and ignored: single-threaded, natural alignment), plus anonymous struct/union members. Test: `lpcc/tests/t_c11.c`.

## Native version (lpcc/cc/lpcc.c)

The same compiler written in C (one file, no dependencies): `make build/lpcc`, then `build/lpcc prog.c -o prog [-c] [-Idir]`.
It has the same design and output as the Sprint version (one pass, direct x86-64, System V ABI, built-in lazy libc, `.o` output) and passes the same test programs
(`make lpcc-test` runs both). Not in the native version: inline `asm` (use `lpcc/tools/lpcc_asm.sp`).

| 3062 line program (395 KB) | native LPCC | TCC 0.9.27 | Sprint LPCC | gcc -O0 |
|---|---|---|---|---|
| compile time | 17 ms | 17 ms | 400 ms | 1900 ms |
| generated program (fib + 1e8 loop) | 0.30 s | 0.30 s | 0.31 s | 0.34 s |
| code size | 678 KB | 404 KB | 678 KB | 555 KB |
