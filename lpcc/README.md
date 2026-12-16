# LPCC

LPCC (Low Power C Compiler) is a C89 / C99 / part of C11 compiler built the way TinyCC is: one pass, no syntax tree, x86-64 machine code is written while the parser reads, little CPU and memory.
It is written in C (`lpcc/cc/lpcc.c`, one file, no dependencies). It was first written in Sprint to measure the language (400 ms for a 3000 line program); the C version needs 17 ms (TCC: 17 ms), so the Sprint compiler was removed.

## Use

- command line: `make build/lpcc`, then `build/lpcc prog.c -o prog [-c] [-Idir]` (`-c`: relocatable `.o` that gcc / ld can link)
- from Sprint: the native module `lpcc` (`lpcc/c/lpcc_mod.c`): `lpcc.compile(source, "prog.c", obj, "dir1:dir2")` -> `{elf, size, code_size}`. Every compilation runs in a forked child, and `#include "file"` follows the program's
  `--allow-read` directories. `lpcc/tools/lpcc.sp` is the command line on top of it: `sprint run --allow-read=. --allow-write=DIR lpcc/tools/lpcc.sp prog.c -o prog`
- `make lpcc-test` compiles the programs of `lpcc/tests` with both and compares them with gcc (inline asm: Intel syntax, so it is compared with stored output)

## What it supports

char short int long (long long = long), signed / unsigned, float and double (long double = double), pointers, arrays (1-D variable length arrays too), struct / union (by value as argument and result, System V
classification, anonymous members, bit-fields), enum, typedef, function pointers, variadic functions (System V `va_list`, also `va_arg` of structs), all statements and operators, casts, `sizeof`, compound literals,
designated initializers, the preprocessor (`#define` with parameters, `#` and `##`, `__LINE__`, `__FILE__`, `#if` family, `#include "file"`; `<...>` headers are the built-in ones), C11: `_Static_assert`,
`_Generic`, `_Alignof`, `_Noreturn` (`_Alignas`, `_Thread_local`, `_Atomic` are accepted and ignored). Constant folding and strength reduction (`x*8` -> shift) happen in the one pass.

Output: a static Linux x86-64 executable with a small built-in libc (stdio / string / stdlib subset, compiled lazily: only the functions the program names, raw syscalls), or a relocatable ELF object.
Not supported: complex numbers, long double precision, multi-dimensional VLAs.

Inline asm: `asm [volatile] ("template" : outputs : inputs : clobbers);` in Intel syntax (`;` separates instructions, `%0` / `%[name]` name the operands; constraints `r a c d S D m i`, digits, `=` `+`), assembled by a
small built-in assembler: mov add sub and or xor cmp test lea imul mul div idiv neg not inc dec shl shr sar rol ror push pop xchg movzx movsx movsxd bswap setcc cmovcc cpuid rdtsc syscall nop ... (no labels inside a template).

## Numbers

| 3062 line program (395 KB) | LPCC | TCC 0.9.27 | gcc -O0 |
|---|---|---|---|
| compile time | 17 ms | 17 ms | 1900 ms |
| generated program (fib(36) + 1e8 loop) | 0.15-0.19 s | 0.30 s | 0.34 s |
| code size | 530 KB | 404 KB | 555 KB |

Code generation optimizations (no -O2, single pass): register variables (rbx, r12-r15) for hot int/pointer locals and parameters, direct `cmp/add/sub reg, imm|reg` operands, call arguments moved straight into argument registers, 16-byte call alignment tracked at compile time (no stack save/restore), `mov eax, n` only for variadic/unprototyped callees, jump-to-next elimination, constant folding and strength reduction.
