#!/bin/sh
# the .eh_frame of an object LPCC wrote must let the unwinder walk through its functions (needs gcc to link and the glibc unwinder)
cd "$(dirname "$0")/../.."
T=${TMPDIR:-/tmp}/lpcc-eh.$$; mkdir -p "$T"
cat > "$T/a.c" <<'EOC'
#include <stdio.h>
struct _Unwind_Context;
typedef int (*uw_fn)(struct _Unwind_Context *, void *);
int _Unwind_Backtrace(uw_fn, void *);
unsigned long _Unwind_GetIP(struct _Unwind_Context *);
static int depth, named;
static int cb(struct _Unwind_Context *c, void *p) { depth++; if (_Unwind_GetIP(c)) named++; return 0; }
__attribute__((noinline)) int c3(int x) { _Unwind_Backtrace(cb, 0); return x + 1; }
__attribute__((noinline)) int c2(int x) { int a[8]; for (int i = 0; i < 8; i++) a[i] = x + i; return c3(a[3]) + a[1]; }
__attribute__((noinline)) int c1(int x) { return c2(x) * 2; }
int main(void) { int r = c1(1); printf("%d %s\n", r, depth >= 5 ? "ok" : "short"); return 0; }
EOC
if ! command -v gcc >/dev/null 2>&1; then echo "eh: skipped (no gcc)"; rm -rf "$T"; exit 0; fi
build/lpcc -c "$T/a.c" -o "$T/a.o" && gcc "$T/a.o" -o "$T/a" && "$T/a" | grep -q " ok$" && echo "eh: unwinding ok" || echo "eh: FAIL"
rm -rf "$T"
