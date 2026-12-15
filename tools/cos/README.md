# sp-cosrun: C-OS compatibility layer (ring 3)

Runs a C-OS program (`.c-os`, an x86-64 ELF that talks to the kernel with `int $0x80`) as an ordinary Linux-ABI process. No kernel support is used.

* Maps the ELF, applies RELATIVE/64/GLOB_DAT/JUMP_SLOT relocations, builds the System V stack (argv, envp, auxv).
* Rewrites every `int $0x80` (`cd 80`) in executable segments to `ud2`; the SIGILL handler emulates the C-OS system call (native numbers of `src/kernel/syscall.c` in the C-OS tree) and resumes after it.
* The program's TLS (C-OS `SYS_SET_TLS`) lives in FS; the handler switches to the runner's own FS while it emulates, per thread.
* Threads are host threads (`SYS_THREAD_*`, futex).

Build: `musl-gcc -static-pie -O2 -pthread -o sp-cosrun tools/cos/sp-cosrun.c`. Run: `sp-cosrun PROGRAM.c-os [ARGS]` (`COS_TRACE=1` logs every call).

Done: memory (brk/sbrk/mmap/munmap/mprotect), console write, whole-file read/write, fd file I/O, mkdir/unlink/rename/stat, time, TLS, threads, futex, getpid/gettid, sleep/yield.
Shared libraries: `DT_NEEDED` is resolved at start-up (search: `DT_RUNPATH`/`DT_RPATH`, the requester's directory, `/lib:/usr/lib:/`), with global symbol lookup, COPY/GLOB_DAT/JUMP_SLOT/64/RELATIVE/IRELATIVE relocations, static TLS (variant II, `DTPMOD64`/`DTPOFF64`/`TPOFF64`), and the C-OS link map published through AUX tag `0x434F5300` so libcos runs constructors/destructors. `cos_dlopen`/`cos_dlsym` work (dependencies are loaded; a library with `PT_TLS` cannot be opened after start-up, as in C-OS). IFUNC slots are recorded in the link map and left 0.
Not done: GUI windows, sockets/HTTP, spawn/wait, signals, dlclose unloading, `DLCTL` ADDR/NEXT, IPC/shm, audio. Unknown calls print `unimplemented C-OS syscall N` and return -1.

`tests/cos/*.c-os` are built from the C-OS tree (`tools/cos-cc`) and run by `make os-linux-test`.
