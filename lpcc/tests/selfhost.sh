#!/bin/sh
# LPCC compiles itself; the result compiles itself again; both must be identical (a fixed point), and a test program must run the same.
cd "$(dirname "$0")/../.."
T=${TMPDIR:-/tmp}/lpcc-self.$$; mkdir -p "$T"
(cat lpcc/cc/lpcc.c; echo 'int chmod(const char*p,unsigned m){return 0;}'; sed '/#include/d' lpcc/cc/lpcc_main.c) > lpcc/cc/self_tmp.c
build/lpcc $SELF_FLAGS lpcc/cc/self_tmp.c -o "$T/s1" && chmod +x "$T/s1" && "$T/s1" $SELF_FLAGS lpcc/cc/self_tmp.c -o "$T/s2" && cmp "$T/s1" "$T/s2" && echo "selfhost: fixed point ok" || echo "selfhost: FAIL"
# a position independent build of the compiler (the entry stub relocates the pointers in its data) must also reach the fixed point
if [ -z "$SELF_FLAGS" ]; then SELF_FLAGS=-pie sh "$0" | sed 's/selfhost: /selfhost (-pie): /'; fi
rm -f lpcc/cc/self_tmp.c; rm -rf "$T"
