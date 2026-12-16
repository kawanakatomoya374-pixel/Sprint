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
AVX/AVX2/FMA (VEX encoding, `xmm0-15` / `ymm0-15`): vmovups/vmovaps/vmovdqu/vmovdqa, vadd/vsub/vmul/vdiv/vmax/vmin/vsqrt (ps/pd/ss/sd), vpadd/vpsub/vpmulld/vpand/vpor/vpxor/vpcmp*, vbroadcastss/vpbroadcast*, vfmadd{132,213,231}, vextract/vinsert f128/i128, vpermq/vpermd/vpshufd/vpshufb, vhaddps, vzeroupper ... (3-operand and `vaddps ymm0, [mem]` forms; AVX-512/EVEX is not supported).

## Numbers

| 3062 line program (395 KB) | LPCC | TCC 0.9.27 | gcc -O0 |
|---|---|---|---|
| compile time | 17 ms | 17 ms | 1900 ms |
| generated program (fib(36) + 1e8 loop) | 0.12-0.16 s | 0.30 s | 0.34 s |
| code size | 445 KB | 404 KB | 555 KB |

Code generation optimizations (no -O2, single pass): register variables (rbx, r12-r15) for hot int/pointer locals and parameters, direct `cmp/add/sub reg, imm|reg` operands, call arguments moved straight into argument registers, 16-byte call alignment tracked at compile time (no stack save/restore), `mov eax, n` only for variadic/unprototyped callees, jump-to-next elimination, constant folding and strength reduction.

## C11 and the built-in headers

Supported on top of C99: `_Static_assert`, `_Generic`, `_Alignof`/`_Alignas` (locals up to 16 bytes, struct members), `_Noreturn`, anonymous structs/unions, `_Bool` conversions, multi-dimensional VLAs (also as parameters), `case a ... b:`, `0b` literals, `typeof`/`__typeof__`, `_Atomic(T)`, `u8"" u"" U"" L""` strings and `u'' U'' L''` constants (UTF-8 source characters and `\u`/`\U` escapes are decoded), hexadecimal floating constants, `__func__`, `_Pragma(...)` (ignored), the predefined `__STDC_VERSION__ 201112L`, `__DATE__`, `__TIME__`.

Built-in headers (compiled only when included, no files needed): `stdint.h inttypes.h limits.h float.h stdbool.h stdalign.h stdnoreturn.h iso646.h errno.h locale.h assert.h`, `stdlib.h string.h ctype.h stdio.h` (buffered files: `fopen fclose fread fwrite fseek ftell fgets getline ungetc tmpfile remove rename perror`, `printf`/`scanf` families with exact floating point output), `math.h tgmath.h` (double/float/long double names), `time.h` (UTC only), `setjmp.h`, `signal.h`, `stdatomic.h` (lock-prefixed CAS: `atomic_fetch_*`, `exchange`, `compare_exchange`, flags, fences), `threads.h` (clone + futex: threads, mutexes, condition variables, `call_once`, `tss_*`), `wchar.h wctype.h uchar.h` (UTF-8 locale), `unistd.h fcntl.h` subsets. Library functions are compiled lazily: only the ones a program uses end up in the executable.

Known gaps: `long double` is a plain `double` (`sizeof` 8), no `_Complex`/`complex.h` (`__STDC_NO_COMPLEX__` is 1), `_Thread_local` is an ordinary static (no per-thread copy), `_Alignas` above 16 on locals is ignored, `_Atomic`-qualified objects use plain loads/stores/operators (use the `atomic_*` functions between threads), `%#g`/`%a` in printf, `setlocale` only knows "C", `localtime` is UTC, wide `printf`/`scanf` families, `fenv.h`.

## Optimisation levels

`-O1` (the default; `-O2`/`-O3`/`-Os` are accepted and mean the same): register variables, direct operands, argument registers, 32-bit division, jump layout. `-O0`: no register variables (every local lives in the frame; much slower code, useful for debugging with a debugger). The Sprint module takes the level as the fifth argument: `lpcc.compile(src, name, obj, dirs, level)`.
The benchmark (fib(36) + 1e8 loop): gcc -O0 0.35 s, TCC 0.30 s, LPCC -O0 0.37 s, LPCC -O1 0.13-0.16 s, gcc -O1 0.12 s, gcc -O2 0.06 s. Floating point code is about 1.5-2x slower than TCC / gcc -O1.

## Memory and CPU (measured with a tiny fork/exec launcher, max RSS and user+sys time, best of 15)

| | LPCC | TCC 0.9.27 |
|---|---|---|
| 3062-line file: max RSS | 5.9 MB | 4.9 MB |
| 3062-line file: CPU time | 10.2 ms | 9.1 ms |
| small program (hello): max RSS | 2.1 MB | 3.0 MB |
| small program (hello): CPU time | 1.2 ms | 3.1 ms |

LPCC uses less memory and CPU than TCC for small programs (no libc to link, no crt files), and about 10-20% more for a big file. How it got from 10.8 MB / 13.2 ms down: 16-byte tokens (string length kept in front of the characters), the program's own token array is handed back to the OS (`madvise`) while it is preprocessed and parsed, long token runs are macro-expanded in pieces, the output vector is reserved instead of grown, closed scopes reuse their symbols.

## Sanitizer (`-fsanitize=undefined`), `lpcc.run`

`build/lpcc prog.c -fsanitize=undefined -o prog` (Sprint module: level `-1`, `lpcc.compile(src, name, false, dirs, -1)`) inserts checks: signed `+ - *` overflow, division and modulo by zero, shift counts outside the type width, null pointer loads and stores, and indexes outside an array of known size. A failing check prints `lpcc: runtime error: ... (line N)` and aborts. It turns register variables off and is for executables only (ignored with `-c`). Not checked: `++`/`--`, pointer arithmetic overflow, out-of-bounds through plain pointers, use after free.
`lpcc.run(source, name, dirs, capture)` compiles and runs a program in one step, with no file written (the image goes through a memfd): returns the exit status, or `{code, out}` with `capture = true`. It runs machine code, so it needs `--allow-asm`.

## Hot reload (live coding)

`lpcc.live_start(src, name, dirs)` runs a program in a child process and returns a handle; `lpcc.live_reload(h, src, name, dirs)` compiles a new version and, only if it compiles, replaces the child (a compile error leaves the running version alone); `lpcc.live_wait(h)` is -1 while it runs, else the exit status; `lpcc.live_stop(h)`. All need `--allow-asm`.
The state that has to survive a reload lives in `void *live_state(size_t n)` (built-in libc): a block of a shared memfd mapped at a fixed address, zeroed the first time and kept across versions, so it must not contain pointers into the program's code. This is a process swap, not a function-level patch: the old process is stopped (SIGTERM) and the new one starts in about a millisecond. `lpcc/tools/lpcc_live.sp prog.c` watches the file and reloads it when it changes.

## Auto-vectorisation (`-mavx2`, opt-in)

`for (int i = 0; i < n; i++) x[i] = y[i] op z[i];` (float / int / unsigned arrays or pointers, `op` = `+ - *`, optional braces) gets an AVX2 prelude
in front of the ordinary scalar loop: 8 elements per step, then the scalar loop finishes the tail. A run-time check lets the vector path run only if
`x` equals `y`/`z` or is at least 32 bytes away from them (otherwise scalar semantics are kept exactly). The output needs a CPU with AVX2, hence the
flag (`-mavx2` / `-march=native`; Sprint module level 2). Only this one loop shape is recognised; everything else compiles as before.
Measured (4096-element float multiply + int add, 200 000 rounds): LPCC 3.76 s, LPCC `-mavx2` 0.27 s, gcc -O2 (no vectoriser) 0.63 s.

## Where LPCC stands against gcc -O2 and TCC (run-time, min of 7 runs, noisy shared machine)

| program | gcc -O2 | TCC | LPCC | LPCC speed relative to gcc -O2 |
|---|---|---|---|---|
| quicksort 5 x 2M ints | 0.66 s | 1.17 s | 0.89 s | ~74 % |
| sieve of Eratosthenes 5e7 | 0.31 s | 0.55 s | 0.32 s | ~99 % |
| hash table probing + string hashing | 0.56 s | 0.98 s | 0.93 s | ~60 % (about half of it is `sprintf`) |
| 300x300 double matrix multiply | 0.026 s | 0.163 s | 0.086 s | ~30 % (gcc vectorises and hoists the row address; LPCC does neither) |
| string hash loop | 0.149 s | | 0.281 s | ~53 % |

Instruction counts (valgrind, small inputs, millions): quicksort 62 / TCC 112 / gcc 41, sieve 34 / 116 / 28, hash 1228 / 1441 / 838, matrix 463 / 951 / 109, string hash 93 / 123 / 60.
Compile time: the 57 test programs together take 0.062 s with LPCC and 0.109 s with TCC (limit set for this work: at most 2x TCC).

Floating point expressions are evaluated in xmm8-xmm13 and hot `float`/`double` locals live in xmm14/xmm15 (stored around calls); array indexing keeps the base in r8-r10; dense `switch` statements use a jump table.

Integer / pointer code is at 60-100 % of gcc -O2. What is left needs an IR: hoisting loop invariants, inlining small functions, allocating registers across calls and vectorising floating point loops.
