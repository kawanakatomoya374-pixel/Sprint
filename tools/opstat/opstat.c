/* Dynamic bytecode statistics of the interpreter: build with -DSP_OPSTAT (see tools/opstat/build.sh); prints the most frequent opcodes and
 * opcode pairs / triples at exit (SPRINT_OPSTAT_TOP=n lines, default 25) to stderr. Run with --no-jit to see what the interpreter itself executes. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sp.h"
static const struct { int op; const char *name; } NAMES[] = {
#include "opstat_names.inc"
    {-1, NULL}};
static const char *nm(unsigned op) { for (int i = 0; NAMES[i].name; i++) if (NAMES[i].op == (int)op) return NAMES[i].name; return "?"; }
static uint64_t cnt1[256], cnt2[65536];
static uint64_t *cnt3;
static unsigned p1, p2;
static int registered;
typedef struct { uint64_t n; unsigned k; } Ent;
static int cmp(const void *a, const void *b) { const Ent *x = a, *y = b; return x->n < y->n ? 1 : x->n > y->n ? -1 : 0; }
static void dump(void) {
    const char *t = getenv("SPRINT_OPSTAT_TOP");
    int top = t ? atoi(t) : 25;
    uint64_t total = 0;
    for (int i = 0; i < 256; i++) total += cnt1[i];
    Ent *e = malloc(sizeof(Ent) * (1u << 24));
    size_t n;
    (void)fprintf(stderr, "opstat total %llu\n", (unsigned long long)total);
    n = 0; for (unsigned i = 0; i < 256; i++) if (cnt1[i]) { e[n].n = cnt1[i]; e[n++].k = i; }
    qsort(e, n, sizeof *e, cmp);
    for (int i = 0; i < top && (size_t)i < n; i++) (void)fprintf(stderr, "op   %5.2f%% %s\n", 100.0 * (double)e[i].n / (double)total, nm(e[i].k));
    n = 0; for (unsigned i = 0; i < 65536; i++) if (cnt2[i]) { e[n].n = cnt2[i]; e[n++].k = i; }
    qsort(e, n, sizeof *e, cmp);
    for (int i = 0; i < top && (size_t)i < n; i++) (void)fprintf(stderr, "pair %5.2f%% %s %s\n", 100.0 * (double)e[i].n / (double)total, nm(e[i].k >> 8), nm(e[i].k & 255));
    n = 0; for (unsigned i = 0; i < (1u << 24); i++) if (cnt3[i]) { e[n].n = cnt3[i]; e[n++].k = i; }
    qsort(e, n, sizeof *e, cmp);
    for (int i = 0; i < top && (size_t)i < n; i++) (void)fprintf(stderr, "tri  %5.2f%% %s %s %s\n", 100.0 * (double)e[i].n / (double)total, nm(e[i].k >> 16), nm((e[i].k >> 8) & 255), nm(e[i].k & 255));
    free(e);
}
void opstat_note(unsigned op) {
    if (!registered) { registered = 1; cnt3 = calloc(1u << 24, sizeof(uint64_t)); (void)atexit(dump); }
    cnt1[op]++;
    cnt2[(p1 << 8) | op]++;
    cnt3[(p2 << 16) | (p1 << 8) | op]++;
    p2 = p1; p1 = op;
}
