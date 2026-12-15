# sp-cosrun: C-OS compatibility layer (ring 3)

Runs a C-OS program (`.c-os`, an x86-64 ELF that talks to the kernel with `int $0x80`) as an ordinary Linux-ABI process. No kernel support is used.

* Maps the ELF, applies RELATIVE/64/GLOB_DAT/JUMP_SLOT relocations, builds the System V stack (argv, envp, auxv).
* Rewrites every `int $0x80` (`cd 80`) in executable segments to `ud2`; the SIGILL handler emulates the C-OS system call (native numbers of `src/kernel/syscall.c` in the C-OS tree) and resumes after it.
* The program's TLS (C-OS `SYS_SET_TLS`) lives in FS; the handler switches to the runner's own FS while it emulates, per thread.
* Threads are host threads (`SYS_THREAD_*`, futex).

Build: `musl-gcc -static-pie -O2 -pthread -o sp-cosrun tools/cos/sp-cosrun.c`. Run: `sp-cosrun PROGRAM.c-os [ARGS]` (`COS_TRACE=1` logs every call).

Done: memory (brk/sbrk/mmap/munmap/mprotect), console write, whole-file read/write, fd file I/O, mkdir/unlink/rename/stat, time, TLS, threads, futex, getpid/gettid, sleep/yield.
Shared libraries: `DT_NEEDED` is resolved at start-up (search: `DT_RUNPATH`/`DT_RPATH`, the requester's directory, `/lib:/usr/lib:/`), with global symbol lookup, COPY/GLOB_DAT/JUMP_SLOT/64/RELATIVE/IRELATIVE relocations, static TLS (variant II, `DTPMOD64`/`DTPOFF64`/`TPOFF64`), and the C-OS link map published through AUX tag `0x434F5300` so libcos runs constructors/destructors. `cos_dlopen`/`cos_dlsym` work (dependencies are loaded; a library with `PT_TLS` cannot be opened after start-up, as in C-OS). IFUNC slots are recorded in the link map and left 0.
Windows: the C-OS `WIN2` calls (`cos_win2_create/present/present_rects/poll/wait/close/input/screen_size`) are mapped onto SprintOS game windows: the program's pixel buffer is a shared file `/dev/shm/glwin*` that guid shows as a desktop window (header, pixels from byte 16384, an input ring from byte 64). Keys (scan codes -> C-OS special keys, typed characters), pointer position, buttons and wheel come back as `cos_win_event_t`. `SP_COSGUI=1 python3 tools/linux/build_firefox_disk.py ...` builds a desktop disk that runs `tests/cos/guitest.c-os` (SP_COSPROG= another program). Limits: the title bar says "Game" (guid has no title in the protocol), sizes 8..2000, no resize/fullscreen/grab, no `WIN2_VIDEO*`, and the legacy `WIN_*` calls (WIN_CREATE/FILL/TEXT) are not done.
Not done: sockets/HTTP, spawn/wait, signals, dlclose unloading, `DLCTL` ADDR/NEXT, IPC/shm, audio. Unknown calls print `unimplemented C-OS syscall N` and return -1.

`tests/cos/*.c-os` are built from the C-OS tree (`tools/cos-cc`) and run by `make os-linux-test`.
