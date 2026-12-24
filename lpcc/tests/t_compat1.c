/* fixes found while building Lua and LuaJIT with LPCC */
#include <stdio.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* 0x##a##b token pasting with pp-numbers */
#define U64x(hi, lo) 0x##hi##lo##ULL

/* offsetof inside a cast in a static initializer */
typedef struct { int a; struct { int p; long q; } l; } G;
static const uint8_t ofs[3] = {
#define FL(n, o) (uint8_t)(o),
FL(a, offsetof(G, a))
FL(b, offsetof(G, l.q))
#undef FL
0 };

/* x += 0 ? a : b */
static int tern(int n, int sz) { int nsp = 1; nsp += 0 ? sz : n * 8; return nsp; }

/* a 4 byte member at offset 4 of a register variable compared with an immediate */
typedef struct { unsigned nkn, nkgc; } FS;
static int bad_;
static void el(FS *fs, unsigned l) { bad_ += 1; }
static void fixC(FS *fs, int *arr, int n) {
    unsigned i;
    if (fs->nkn > 65536) el(fs, 1);
    if (fs->nkgc > 65536) el(fs, 1);
    for (i = 0; i < (unsigned)n; i++) arr[i] = (int)i;
}

/* sizeof of an array member / element / string literal */
typedef struct { int a; uint16_t vh[64]; int level; } LS;
static long szm(LS *ls) { memset(ls->vh, 0xff, sizeof(ls->vh)); return ls->vh[5] + (long)sizeof("_G") + (long)sizeof(((LS *)0)->vh); }

/* goto into the middle of a loop made by another goto: nothing may be hoisted out */
static int gt(int a, int c) {
    unsigned nd[8];
    int e = a, k = 0;
    nd[1] = 1;
    if (c > 10) {
        if (a != 0) {
            nd[0] = 0x100000 | (unsigned)c;
            e = c - 5;
            goto load;
          failed:
            e = a + 2;
            k = 100;
        }
    }
    nd[0] = (unsigned)e & 0xfffff;
    if (e == 0) e++; else nd[0] |= 0x100000;
    e -= 1043;
  load:
    if (k == 0 && c > 20) { k = 1; goto failed; }
    return (int)nd[0] + e + k;
}

int compat2(void);
int main(void) {
    unsigned long a = U64x(a0d27757, 0a345b8c);
    int arr[4]; FS fs = {5, 7}; LS ls;
    printf("%lx %lx\n", a, (unsigned long)U64x(764a296c, 5d4aa64f));
    printf("%d %d\n", ofs[1], ofs[2]);
    printf("%d\n", tern(3, 9));
    fixC(&fs, arr, 4); printf("%d %d\n", bad_, arr[3]);
    printf("%ld\n", szm(&ls));
    printf("%d %d %d %d\n", gt(3, 5), gt(3, 12), gt(0, 30), gt(2, 25));
    compat2();
    return 0;
}

/* a pp-number such as 2e pasted as a hex digit pair, and x -= (c) ? a : b */
#define XO_(o) ((unsigned)(0xfc | (0x##o << 24)))
int compat2(void) {
    char *p = (char *)0x1000; int lnk = 0;
    p -= (1 && !lnk) ? 6 : 5;
    printf("%x %x %lx\n", XO_(2e), XO_(4e), (unsigned long)p);
    return 0;
}
