# LPCC

LPCC (Low Power C Compiler) is a C89 / C99 / C11 compiler (the known gaps are listed below) built the way TinyCC is: one pass, no syntax tree, x86-64 machine code is written while the parser reads, little CPU and memory.
On top of that front end sits an optional function-level IR backend (`lpcc/cc/lpcc_ir.inc`, on by default at `-O1`): the functions it can handle are turned into virtual-register code, optimised, register-allocated and vectorised;
every other function, and `-O0` / `-fno-ir`, takes the plain one-pass path. Single threaded on purpose: the point is less work, not more cores (see `IR_PLAN.md`).
It is written in C (`lpcc/cc/lpcc.c`, one file, no dependencies). It was first written in Sprint to measure the language (400 ms for a 3000 line program); the C version needs 17 ms (TCC: 17 ms), so the Sprint compiler was removed.

## Use

- command line: `make build/lpcc`, then `build/lpcc prog.c -o prog [-c] [-Idir]` (`-c`: relocatable `.o` that gcc / ld can link)
- from Sprint: the native module `lpcc` (`lpcc/c/lpcc_mod.c`): `lpcc.compile(source, "prog.c", obj, "dir1:dir2")` -> `{elf, size, code_size}`. Every compilation runs in a forked child, and `#include "file"` follows the program's
  `--allow-read` directories. `lpcc/tools/lpcc.sp` is the command line on top of it: `sprint run --allow-read=. --allow-write=DIR lpcc/tools/lpcc.sp prog.c -o prog`
- `make lpcc-test` compiles the programs of `lpcc/tests` with both and compares them with gcc (inline asm: Intel syntax, so it is compared with stored output)

## What it supports

char short int long (long long = long), signed / unsigned, float, double and 80-bit long double, `_Complex`, pointers, arrays (1-D variable length arrays too), struct / union (by value as argument and result, System V
classification, anonymous members, bit-fields), enum, typedef, function pointers, variadic functions (System V `va_list`, also `va_arg` of structs), all statements and operators, casts, `sizeof`, compound literals,
designated initializers, the preprocessor (`#define` with parameters, `#` and `##`, `__LINE__`, `__FILE__`, `#if` family, `#include "file"`; `<...>` headers are the built-in ones), C11: `_Static_assert`,
`_Generic`, `_Alignof`, `_Noreturn` (`_Alignas`, `_Thread_local`, `_Atomic` are accepted and ignored). Constant folding and strength reduction (`x*8` -> shift) happen in the one pass.

Output: a static Linux x86-64 executable with a small built-in libc (stdio / string / stdlib subset, compiled lazily: only the functions the program names, raw syscalls), or a relocatable ELF object.
GNU extensions: statement expressions `({ ... })`, computed goto (`&&label`, `goto *p`), `__attribute__((aligned))`, `#pragma pack`.

With `-hosted`, inline asm is read in AT&T syntax as gcc does (a template that starts with `.intel_syntax` stays Intel); it covers the common integer instructions and the SSE/AVX/AES/SHA ones used by `<immintrin.h>`.

Inline asm (without `-hosted`): `asm [volatile] ("template" : outputs : inputs : clobbers);` in Intel syntax (`;` separates instructions, `%0` / `%[name]` name the operands; constraints `r a c d S D m i`, digits, `=` `+`), assembled by a
small built-in assembler: mov add sub and or xor cmp test lea imul mul div idiv neg not inc dec shl shr sar rol ror push pop xchg movzx movsx movsxd bswap setcc cmovcc cpuid rdtsc syscall nop ... Labels and jumps inside a template (including `loop` / `jrcxz`) and references to symbols by name work.
AVX/AVX2/FMA (VEX encoding, `xmm0-15` / `ymm0-15`): vmovups/vmovaps/vmovdqu/vmovdqa, vadd/vsub/vmul/vdiv/vmax/vmin/vsqrt (ps/pd/ss/sd), vpadd/vpsub/vpmulld/vpand/vpor/vpxor/vpcmp*, vbroadcastss/vpbroadcast*, vfmadd{132,213,231}, vextract/vinsert f128/i128, vpermq/vpermd/vpshufd/vpshufb, vhaddps, vzeroupper ... (3-operand and `vaddps ymm0, [mem]` forms; AVX-512/EVEX is not supported).

## Numbers

| 3062 line program (395 KB) | LPCC | TCC 0.9.27 | gcc -O0 |
|---|---|---|---|
| compile time (`-fno-ir`; the default takes about 10x as long, see "The IR backend") | 17 ms | 17 ms | 1900 ms |
| generated program (fib(36) + 1e8 loop) | 0.12-0.16 s | 0.30 s | 0.34 s |
| code size | 445 KB | 404 KB | 555 KB |

Code generation optimizations (no -O2, single pass): register variables (rbx, r12-r15) for hot int/pointer locals and parameters, direct `cmp/add/sub reg, imm|reg` operands, call arguments moved straight into argument registers, 16-byte call alignment tracked at compile time (no stack save/restore), `mov eax, n` only for variadic/unprototyped callees, jump-to-next elimination, constant folding and strength reduction.

## C11 and the built-in headers

Supported on top of C99: `_Static_assert`, `_Generic`, `_Alignof`/`_Alignas` (locals up to 16 bytes, struct members), `_Noreturn`, anonymous structs/unions, `_Bool` conversions, multi-dimensional VLAs (also as parameters), `case a ... b:`, `0b` literals, `typeof`/`__typeof__`, `_Atomic(T)`, `u8"" u"" U"" L""` strings and `u'' U'' L''` constants (UTF-8 source characters and `\u`/`\U` escapes are decoded), hexadecimal floating constants, `__func__`, `_Pragma(...)` (ignored), the predefined `__STDC_VERSION__ 201112L`, `__DATE__`, `__TIME__`.

Built-in headers (compiled only when included, no files needed): `stdint.h inttypes.h limits.h float.h stdbool.h stdalign.h stdnoreturn.h iso646.h errno.h locale.h assert.h`, `stdlib.h string.h ctype.h stdio.h` (buffered files: `fopen fclose fread fwrite fseek ftell fgets getline ungetc tmpfile remove rename perror`, `printf`/`scanf` families with exact floating point output), `math.h tgmath.h` (double/float/long double names), `time.h` (UTC only), `setjmp.h`, `signal.h`, `stdatomic.h` (lock-prefixed CAS: `atomic_fetch_*`, `exchange`, `compare_exchange`, flags, fences), `threads.h` (clone + futex: threads, mutexes, condition variables, `call_once`, `tss_*`), `wchar.h wctype.h uchar.h` (UTF-8 locale), `unistd.h fcntl.h` subsets. Library functions are compiled lazily: only the ones a program uses end up in the executable.

SIMD: `<immintrin.h>` (and `emmintrin.h` etc.) has the common SSE2..SSE4, AVX2, AES, PCLMUL and SHA intrinsics, generated by `tools/gen_immintrin.py`; no AVX-512.
**128-bit vectors** (`__m128`, `__m128i`, `__m128d`): a local whose address is not taken and whose members are not used lives in an XMM register (up to 12 per function, the rest stay in memory; live ones are saved around calls; a function with inline asm keeps all of them in memory). The intrinsics are macros over the builtins `__lp_v_load`, `__lp_v_store` and `__lp_v_<mnemonic>`.
Vectors passed to or returned from functions, or kept in arrays and structs, still go through memory, and **256-bit (AVX2) intrinsics always do**, so they are much slower than with gcc. The vectors are structs in the ABI: do not pass them between LPCC- and gcc-compiled objects, and use intrinsics rather than operators on them.
Measured (MB/s, 2026-12): `sprintssl/c/accel.c` built with LPCC: SHA-256 598 (gcc -O2: 1335), AES-GCM 150 (gcc: 2843), ChaCha20-Poly1305 31 (gcc: 884; AVX2 code). A ChaCha20 block function with 16 live SSE vectors: about 490 (gcc -O2: about 880; the same in plain C with LPCC: about 440).

Known gaps: `__STDC_NO_COMPLEX__` is still defined although `_Complex` works (code that tests the macro skips its complex parts), `_Thread_local` is an ordinary static (no per-thread copy), `_Atomic`-qualified objects use plain loads/stores/operators (use the `atomic_*` functions between threads), `__int128` needs the IR backend (`-O1` and up), `%#g`/`%a` in printf, `setlocale` only knows "C", `localtime` is UTC, wide `printf`/`scanf` families, `fenv.h`.

## Optimisation levels

`-O1` (the default; `-Os` means the same; `-O2`/`-O3` is the heavy mode: more inlining and optimisation for more compile time): the IR backend where it applies, and in the one-pass path register variables, direct operands, argument registers, 32-bit division, jump layout. `-fno-ir`: only the one-pass path. `-O0`: no register variables (every local lives in the frame; much slower code, useful for debugging with a debugger). The Sprint module takes the level as the fifth argument: `lpcc.compile(src, name, obj, dirs, level)`.
The benchmark (fib(36) + 1e8 loop): gcc -O0 0.35 s, TCC 0.30 s, LPCC -O0 0.37 s, LPCC -O1 0.13-0.16 s, gcc -O1 0.12 s, gcc -O2 0.06 s. (These are from the one-pass generator; for the IR backend see "Where LPCC stands".)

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

## Third-party projects built with LPCC (compatibility check)

Objects are compiled by LPCC (`-D__GNUC__=4 -D__GNUC_MINOR__=8` for projects that probe GCC), linked by the system `cc`.

| project | result |
|---|---|
| Lua 5.4.7 | builds, runs; a mixed script 15.4 ms vs 13.4 ms with gcc -O2 (204M instructions vs 185M) |
| LuaJIT 2.1 | builds entirely with LPCC (needs `.eh_frame`), JIT works; fib(32) 0.013 s vs 0.020 s of the system LuaJIT |
| SQLite 3.46.0 amalgamation | builds in about 0.37 s (`-fno-ir` 0.10 s, TCC 0.064 s, gcc -O2 about 24 s); identical output to the gcc build on a script with joins, indexes, window functions, JSON, VACUUM and integrity_check; run time 50 ms, the same as with gcc -O2 (599M instructions vs 556M), code size 30 % smaller |
| Sprint itself | all 20+ C files built by LPCC; the test suite gives the same result as the gcc build (829 passed) and the benchmarks run at the same speed |

What these found (all fixed, with tests in `lpcc/tests/t_compat1.c`, `t_sqlite_fixes.c`): parameters were not counted as definitions (constant folding, immediates), values defined in a rotated loop condition were not live around the back edge, `sizeof`/`typeof` left stale peephole records, `++c` on narrow objects, elided braces in local initializers, `.eh_frame`, and many preprocessor and header gaps.

## Where LPCC stands against gcc -O2 and TCC

39 small C programs (`lpcc/tests/bench/c`: ciphers, sorting, hashing, matrices, string work, interpreters, recursion, floating point ...), measured with `python3 lpcc/tests/bench/run.py` (2026-12, shared 4-core machine; geometric means, gcc -O2 = 1):

| | gcc -O2 | gcc -O1 | LPCC | TCC 0.9.27 |
|---|---|---|---|---|
| run time | 1 | 1.07 | **0.98** | 2.72 |
| instructions executed (`-i`) | 1 | | **1.09** | 3.04 |

The run time includes the start of the program, and most of them run for 3 to 50 ms: an LPCC program is static and starts faster, which flatters it by a few percent; the instruction count is the fairer number.
Two runs of the time table differ by about 3 %, and single programs by up to 40 %.

Clearly behind gcc -O2 (instructions): `strfn` 3.5x (LPCC's own string functions use SSE2, glibc's AVX2), `lex` 1.7x, `fsum` and `matf` 1.5x, `structs` 1.5x, `lcs` 1.3x. By time: `strfn` 2.1x, `rec` (plain recursion; gcc unrolls it into itself) 2.0x, `json`, `nbody` and `tree` 1.3x.
Ahead of it: `alloc` 0.4x (LPCC's malloc), `life` 0.7x, `aes`, `image`, `fannkuch`, `floyd` 0.85x.

In the one-pass path (`-fno-ir`, and functions the IR cannot take): floating point expressions are evaluated in xmm8-xmm13 and hot `float`/`double` locals live in xmm14/xmm15 (stored around calls); array indexing keeps the base in r8-r10; dense `switch` statements use a jump table.

## The IR backend

Passes (`lpcc_ir.inc` and `lpcc_opt.inc`; `IR_PLAN.md` has the details): expression and statement builder with `&&` / `||` turned into jumps, inlining of small functions, self tail calls as loops, loop rotation,
value numbering over the dominator tree (common expressions, loads and stores, constants, ranges), small `memcpy` / `memset` as moves, jump threading, unrolling of short counted loops, scalar replacement of structs and arrays, byte loads joined into one, globals kept in registers over loops, loop-invariant code motion,
induction-variable strength reduction with loop-test replacement, address-mode folding, an SSE2 vectoriser (element-wise `float` / `double` / `int` / `long` loops with a run-time overlap check, integer sum and dot
reductions, one outer-loop case for matrix multiply; a function whose vector registers do not fit goes back to the scalar IR), conditional moves, memory operands and read-modify-write instructions, register allocation on live ranges with holes and copy joining, `push` / `pop` prologues without a frame pointer, short jumps.
A `volatile` access is made exactly as written; the rest of its function is optimised as usual.
A function the backend cannot take (`asm`, `_Atomic`, `_Generic`, `va_list` functions, unsupported conversions, ...) silently falls back to the one-pass path, so correctness never depends on it.
Floating point reductions are not vectorised (the result would change; gcc does not either without `-ffast-math`).

Switches: `-O0` (no IR, no register variables), `-fno-ir` (one-pass path, register variables kept), `-fno-vec`; environment `LPCC_IR=0`, `LPCC_NOVEC=1`, and for debugging `LPCC_IR_STAT=1` (which functions went through the IR
and why the others did not), `LPCC_IR_DUMP=1` (optimised IR), `LPCC_IR_MAX=N` (IR for the first N functions only, to bisect a miscompile).

Compile time (CPU time, minimum of 25, same machine; TCC on SQLite and gcc measured earlier, on a quieter machine):

| | LPCC | LPCC `-O2` | LPCC `-fno-ir` | TCC 0.9.27 | gcc -O2 |
|---|---|---|---|---|---|
| SQLite (one 9 MB file) | 370 ms | about 440 ms | 103 ms | 64 ms | about 24 s |
| LPCC itself (one file) | 206 ms | about 255 ms | 28 ms | 22 ms | |

The IR path costs 5 to 10 times the time of TCC. In 2026-12 it first became about 1.5 times slower (SQLite 270 -> 420 ms) in exchange for code that runs 1.8 times as fast on the 39 programs, and then 12 to 15 % faster again (370 ms) with the same code quality. It misses the target of 4x TCC; `-fno-ir` is the fast-compile mode at 1.1 to 1.8x TCC. Where the time goes and what was tried is in `IR_PLAN.md`.

## Third-party builds and embedding

* Built with LPCC and checked against the gcc builds: Lua 5.4, LuaJIT, Sprint, SQLite, zlib 1.3.1 (`minigzip` output byte-identical) and **OpenSSL 3.0.15** (`no-asm no-threads no-shared`, libcrypto + libssl + the `openssl` app; linking is done by gcc/ld since LPCC emits objects with `-c`).
  * OpenSSL: digests (md5, sha1/512, sha3, blake2), AES/ChaCha/DES/Camellia, RSA-2048 and ECDSA P-256 and Ed25519 signatures verified by the system `openssl`, X.509 generation, and a TLS 1.3 handshake in both directions all give the same results as the gcc build. Whole-tree build with `-j1`: 35 s (gcc -O3: 144 s). Speed is lower than gcc (sha256 about 4.8× slower, RSA-2048 sign about 2.8×; LPCC has no `__int128`, so the 32-bit limb paths are used).
  * Bugs found by this port and fixed: constant expressions ignored unsigned 64-bit values (`SIZE_MAX / sizeof(void *) < INT_MAX` was 0), a dead parameter shared a register with a live one, and static initialisers such as `(T *)tab[1]` of a 2-D array.
* **Embedding files** (an image, say): `#embed "file"` (C23) expands to the bytes as a comma-separated list; `lpcc --embed file [name] [-o out.h]` writes `const unsigned char name[] = {...}; const unsigned long name_len = N;`. Test: `lpcc/tests/embed/`.

## `__int128`

`__int128`, `unsigned __int128`, `__int128_t`, `__uint128_t` and `__SIZEOF_INT128__` are supported **in the IR backend** (the default at `-O1` and up; the one-pass backend of `-O0` / `-fno-ir` reports an error instead of miscompiling).

* A temporary is a pair of 64-bit virtual registers (`IrE.h` is the high half); a variable, struct member, array element or global lives in 16 bytes of memory.
* `+ - * & | ^ ~ unary-`, comparisons, `?:`, conversions to and from every integer type and constant shifts are inlined (`add`/carry through `setb`, `*` through a new `B_MULH` = `mul rcx`; a zero-extended operand drops its cross terms). `/ %` and variable shifts are calls to `__udivti3`, `__divti3`, `__ashlti3`... (built-in library functions, pulled in only when the file mentions `__int128`).
* Passed and returned like a 16-byte struct of two integers (SysV): two registers, `rax:rdx` for the result.
* Not supported: conversions to and from `float`/`double`, `++`/`--`, bit-fields, 16-byte literals, `printf` of a 128-bit value (cast the halves).
* Tests: `lpcc/tests/t_int128.c`, `t_int128_calls.c` (output compared with gcc).
* Side effects found while doing this for OpenSSL: a function defined without `static` after a `static` declaration now keeps internal linkage (C11 6.2.2); OpenSSL's curve25519/448, P-224/256/384/521 and poly1305 now use their 64-bit `__int128` code paths, and RSA/ECDSA/Ed25519/Ed448/X25519 still verify against the system `openssl`.

## AArch64 (`-target aarch64`)

Android / ARM64 objects. A function with only integer work (no floating point) is compiled from the IR straight to AArch64,
with its own register allocation (`lpcc_irarm64.inc`; `LPCC_A64IR=0` turns this off). Any other function is generated as
x86-64 and then rewritten instruction by instruction (`lpcc_arm64.inc`); an instruction the rewrite does not know is an
error. The x86-64 output is unchanged.

```sh
NDK=/path/to/android-ndk; TC=$NDK/toolchains/llvm/prebuilt/linux-x86_64
lpcc -target aarch64 -c -hosted --sysroot=$TC/sysroot file.c -o file.o
$TC/bin/aarch64-linux-android28-clang -static file.o -o prog          # link with the NDK
ANDROID_NDK=$NDK sh lpcc/tests/arm64.sh                               # run under qemu-aarch64, compare with clang
```

Test result: 111 passed, 8 failed, 13 skipped. LPCC built for AArch64 (then `-target aarch64` is the default) and LPCC built by
LPCC produce the same objects. Not run on a device yet.

Under qemu-aarch64, best of 3 (qemu's times are only a rough guide to a real core); "translated" is `-O1` with
`LPCC_A64IR=0`:

| | `-O0` | `-O1` translated | `-O1` | clang `-O0` | clang `-O2` |
|---|---|---|---|---|---|
| sieve | 602 ms | 270 ms | 219 ms | 419 ms | 223 ms |
| fib(32) | 127 ms | 95 ms | 83 ms | 91 ms | 55 ms |
| 200x200 matrix product (double) | 538 ms | 401 ms | 405 ms | 443 ms | 351 ms |
| hash table | 735 ms | 691 ms | 705 ms | 720 ms | 701 ms |

Code size of the integer programs: sieve 352 -> 192 bytes, fib 424 -> 188, hash 564 -> 376. The straight path only chooses
registers and instructions: no scheduling, no address-mode search, no tail calls. `-O2` measured the same as `-O1`.

Not done:
- `.o` output only (`-c`); no vectorisation, no tail calls, no jump tables; a function that passes or takes
  arguments on the stack stays on the one-pass path.
- Refused with an error: `long double`, inline asm, atomics, external functions that take or return a struct,
  `v*printf` / `v*scanf`, floating and integer arguments on the stack in one call. `complex.h` (`creal`) and
  `__builtin_isnan` are missing with bionic's headers.
- `__int128` needs the IR backend, as on x86-64.
- `char` is signed (Android's clang makes it unsigned).

One of the failures also happens on x86-64 with `-fno-ir`: a braced initialiser of a `_Complex` member or variable drops the
imaginary part (`t_complex_b`).
