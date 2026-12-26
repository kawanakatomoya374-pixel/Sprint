#!/bin/sh
# LPCC inside Sprint OS (QEMU): compile a C program on the OS and run it there; then the compiler compiles itself on the OS and the new one compiles the program again.
# Needs the Sprint OS checkout in os/, musl-gcc and qemu.  usage: sh lpcc/tests/sprintos.sh   (OSCC=... is passed to make)
cd "$(dirname "$0")/../.."
[ -f os/os.mk ] || { echo "sprintos: no Sprint OS checkout in os/, skipped"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
make -s ${OSCC:+OSCC="$OSCC"} build/os/sprintos-lxrun.img build/os/lpcc > "$T/make.log" 2>&1 || { tail -5 "$T/make.log"; exit 1; }
(cat lpcc/cc/lpcc.c; echo 'int chmod(const char*p,unsigned m){return 0;}'; sed '/#include/d' lpcc/cc/lpcc_main.c) > "$T/self.c"
cp lpcc/cc/prelude.inc lpcc/cc/lpcc_ir.inc lpcc/cc/lpcc_opt.inc "$T"/
cp lpcc/tests/sprintos/hello.c "$T/hello.c"
cp lpcc/tests/sprintos/mremap.c "$T/mremap.c"
timeout 900 python3 os/tests/pack_run.py --img build/os/sprintos-lxrun.img --disk-mb 64 --mem 1024 --timeout 800 \
    --files "build/os/lpcc:/lpcc,$T/hello.c:/hello.c,$T/self.c:/self.c,$T/prelude.inc:/prelude.inc,$T/lpcc_ir.inc:/lpcc_ir.inc,$T/lpcc_opt.inc:/lpcc_opt.inc,$T/mremap.c:/mremap.c" \
    -- /lpcc /mremap.c -o /mremap -- /mremap -- /lpcc /hello.c -o /hello -- /hello -- /lpcc -DLPCC_DEFAULT_PIE /self.c -o /lpcc2 -- /lpcc2 /hello.c -o /hello2 -- /hello2 > "$T/run.log" 2>&1
n=$(grep -c "hello from LPCC on Sprint OS: sum=5050 pi=3.1416" "$T/run.log")
if [ "$n" = 2 ] && grep -q "mremap neighbours ok" "$T/run.log"; then echo "sprintos: compile, run and self-compile ok"; else grep -v '^\[' "$T/run.log" | tail -20; echo "sprintos: FAIL"; exit 1; fi
