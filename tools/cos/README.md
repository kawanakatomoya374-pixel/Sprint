# sp-cosrun: C-OS compatibility layer (ring 3)

Runs a C-OS program (`.c-os`, an x86-64 ELF that talks to the kernel with `int $0x80`) as an ordinary Linux-ABI process. No kernel support is used.

* Maps the ELF, applies RELATIVE/64/GLOB_DAT/JUMP_SLOT relocations, builds the System V stack (argv, envp, auxv).
* Rewrites every `int $0x80` (`cd 80`) in executable segments to `ud2`; the SIGILL handler emulates the C-OS system call (native numbers of `src/kernel/syscall.c` in the C-OS tree) and resumes after it.
* The program's TLS (C-OS `SYS_SET_TLS`) lives in FS; the handler switches to the runner's own FS while it emulates, per thread.
* Threads are host threads (`SYS_THREAD_*`, futex).

Build: `musl-gcc -static-pie -O2 -pthread -o sp-cosrun tools/cos/sp-cosrun.c`. Run: `sp-cosrun PROGRAM.c-os [ARGS]` (`COS_TRACE=1` logs every call).

Done: memory (brk/sbrk/mmap/munmap/mprotect), console write, whole-file read/write, fd file I/O, mkdir/unlink/rename/stat, time, TLS, threads, futex, getpid/gettid, sleep/yield.
Not done: GUI windows, sockets/HTTP, spawn/wait, signals, shared libraries (`DT_NEEDED`), IPC/shm, audio, `SYS_DLOPEN`. Unknown calls print `unimplemented C-OS syscall N` and return -1.

`tests/cos/*.c-os` are built from the C-OS tree (`tools/cos-cc`) and run by `make os-linux-test`.
