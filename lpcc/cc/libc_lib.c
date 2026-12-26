//@ __ctz64 : 
int __ctz64(unsigned long x) { int n = 0; while (!(x & 255)) { x >>= 8; n += 8; } while (!(x & 1)) { x >>= 1; n++; } return n; }

//@ exit : atexit
void __fini(int);
void exit(int c) { __fini(c); for (;;) ; }
//@ write : 
long write(int fd, const void *buf, size_t n) { return __syscall(1, fd, (long)buf, n); }
//@ read : 
long read(int fd, void *buf, size_t n) { return __syscall(0, fd, (long)buf, n); }
//@ __simd_init : 
int __simd;                             /* 0: not asked yet, 1: SSE2 only, 2: AVX2 and the system saves the registers */
int __simd_init(void) {
    unsigned a, b, c, d, lo = 0, hi;
    int v = 1;
    __asm__ volatile(".intel_syntax\n cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0), "c"(0));
    if (a >= 7) {
        __asm__ volatile(".intel_syntax\n cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(1), "c"(0));
        if ((c >> 27 & 3) == 3) {       /* OSXSAVE, AVX */
            __asm__ volatile(".intel_syntax\n xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
            __asm__ volatile(".intel_syntax\n cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(7), "c"(0));
            if ((lo & 6) == 6 && (b & 32)) v = 2;
        }
    }
    return __simd = v;
}
//@ strlen : __simd_init
extern int __simd;
int __simd_init(void);
size_t strlen(const char *s) {          /* aligned reads never cross into another page */
    size_t r;
    if ((__simd ? __simd : __simd_init()) == 2) {
        __asm__ volatile(".intel_syntax\n"
            "mov ecx, eax\n and ecx, 31\n mov rdx, rax\n and rdx, -32\n vpxor xmm0, xmm0, xmm0\n"
            "vpcmpeqb ymm1, ymm0, [rdx]\n vpmovmskb r8d, ymm1\n shr r8d, cl\n test r8d, r8d\n jnz 3f\n"
            "1: add rdx, 32\n test edx, 127\n jz 2f\n vpcmpeqb ymm1, ymm0, [rdx]\n vpmovmskb r8d, ymm1\n test r8d, r8d\n jz 1b\n jmp 4f\n"
            "2: vmovdqa ymm1, [rdx]\n vpminub ymm1, ymm1, [rdx+32]\n vmovdqa ymm2, [rdx+64]\n vpminub ymm2, ymm2, [rdx+96]\n vpminub ymm1, ymm1, ymm2\n"
            "vpcmpeqb ymm1, ymm1, ymm0\n vpmovmskb r8d, ymm1\n add rdx, 128\n test r8d, r8d\n jz 2b\n sub rdx, 160\n"
            "5: add rdx, 32\n vpcmpeqb ymm1, ymm0, [rdx]\n vpmovmskb r8d, ymm1\n test r8d, r8d\n jz 5b\n"
            "4: bsf r8d, r8d\n sub rdx, rax\n lea rax, [rdx+r8]\n jmp 6f\n"
            "3: bsf eax, r8d\n"
            "6: vzeroupper\n"
            : "=a"(r) : "a"(s) : "rcx", "rdx", "r8", "xmm0", "xmm1", "xmm2", "memory", "cc");
        return r;
    }
    __asm__ volatile(".intel_syntax\n"
        "mov ecx, eax\n and ecx, 15\n mov rdx, rax\n and rdx, -16\n pxor xmm0, xmm0\n"
        "movdqa xmm1, [rdx]\n pcmpeqb xmm1, xmm0\n pmovmskb r8d, xmm1\n shr r8d, cl\n test r8d, r8d\n jnz 3f\n"
        "1: add rdx, 16\n test edx, 63\n jz 2f\n movdqa xmm1, [rdx]\n pcmpeqb xmm1, xmm0\n pmovmskb r8d, xmm1\n test r8d, r8d\n jz 1b\n jmp 4f\n"
        "2: movdqa xmm1, [rdx]\n pminub xmm1, [rdx+16]\n movdqa xmm2, [rdx+32]\n pminub xmm2, [rdx+48]\n pminub xmm1, xmm2\n"
        "pcmpeqb xmm1, xmm0\n pmovmskb r8d, xmm1\n add rdx, 64\n test r8d, r8d\n jz 2b\n sub rdx, 80\n"
        "5: add rdx, 16\n movdqa xmm1, [rdx]\n pcmpeqb xmm1, xmm0\n pmovmskb r8d, xmm1\n test r8d, r8d\n jz 5b\n"
        "4: bsf r8d, r8d\n sub rdx, rax\n lea rax, [rdx+r8]\n jmp 6f\n"
        "3: bsf eax, r8d\n"
        "6:\n" : "=a"(r) : "a"(s) : "rcx", "rdx", "r8", "xmm0", "xmm1", "xmm2", "memory", "cc");
    return r;
}
//@ memcpy : __simd_init
extern int __simd;
int __simd_init(void);
void *memcpy(void *d, const void *s, size_t n) {
    struct v { unsigned long a, b; };           /* copied through an SSE register */
    char *a = d; const char *b = s;
    if (n > 128 && (__simd ? __simd : __simd_init()) == 2) {
        __asm__ volatile(".intel_syntax\n"              /* forward, and the last 32 bytes are read first: memmove counts on it */
            "vmovdqu ymm5, [rsi+rcx-32]\n lea r8, [rdi+rcx-32]\n"
            "1: vmovdqu ymm1, [rsi]\n vmovdqu ymm2, [rsi+32]\n vmovdqu ymm3, [rsi+64]\n vmovdqu ymm4, [rsi+96]\n"
            "vmovdqu [rdi], ymm1\n vmovdqu [rdi+32], ymm2\n vmovdqu [rdi+64], ymm3\n vmovdqu [rdi+96], ymm4\n"
            "add rsi, 128\n add rdi, 128\n sub rcx, 128\n cmp rcx, 128\n ja 1b\n"
            "cmp rcx, 32\n jbe 3f\n"
            "2: vmovdqu ymm1, [rsi]\n vmovdqu [rdi], ymm1\n add rsi, 32\n add rdi, 32\n sub rcx, 32\n cmp rcx, 32\n ja 2b\n"
            "3: vmovdqu [r8], ymm5\n vzeroupper\n" : : "D"(a), "S"(b), "c"(n) : "rdi", "rsi", "rcx", "r8", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "memory", "cc");
    } else if (n >= 16) {
        struct v t = *(const struct v *)(b + n - 16);
        char *e = a + n - 16;
        while (n > 64) {
            ((struct v *)a)[0] = ((const struct v *)b)[0]; ((struct v *)a)[1] = ((const struct v *)b)[1];
            ((struct v *)a)[2] = ((const struct v *)b)[2]; ((struct v *)a)[3] = ((const struct v *)b)[3];
            a += 64; b += 64; n -= 64;
        }
        while (n > 16) { *(struct v *)a = *(const struct v *)b; a += 16; b += 16; n -= 16; }
        *(struct v *)e = t;
    } else if (n >= 8) { unsigned long x = *(unsigned long *)b, y = *(unsigned long *)(b + n - 8); *(unsigned long *)a = x; *(unsigned long *)(a + n - 8) = y; }
    else if (n >= 4) { unsigned x = *(unsigned *)b, y = *(unsigned *)(b + n - 4); *(unsigned *)a = x; *(unsigned *)(a + n - 4) = y; }
    else if (n >= 2) { unsigned short x = *(unsigned short *)b, y = *(unsigned short *)(b + n - 2); *(unsigned short *)a = x; *(unsigned short *)(a + n - 2) = y; }
    else if (n) *a = *b;
    return d;
}
//@ memmove : memcpy
void *memmove(void *d, const void *s, size_t n) {
    struct v { unsigned long a, b; };
    char *a = d; const char *b = s;
    if (a <= b || a >= b + n || n < 16) return memcpy(d, s, n);
    struct v h = *(const struct v *)b;
    while (n > 16) { n -= 16; *(struct v *)(a + n) = *(const struct v *)(b + n); }
    *(struct v *)a = h;
    return d;
}
//@ memset : __simd_init
extern int __simd;
int __simd_init(void);
void *memset(void *d, int c, size_t n) {
    struct v { unsigned long a, b; } t;
    char *a = d;
    unsigned long v = (unsigned long)(c & 255) * 0x0101010101010101UL;
    if (n > 64 && (__simd ? __simd : __simd_init()) == 2) {
        __asm__ volatile(".intel_syntax\n"
            "movq xmm1, rax\n vpbroadcastb ymm1, xmm1\n vmovdqu [rdi+rcx-32], ymm1\n vmovdqu [rdi+rcx-64], ymm1\n"
            "1: vmovdqu [rdi], ymm1\n vmovdqu [rdi+32], ymm1\n add rdi, 64\n sub rcx, 64\n cmp rcx, 64\n ja 1b\n"
            "vzeroupper\n" : : "D"(a), "a"(v), "c"(n) : "rdi", "rcx", "xmm1", "memory", "cc");
    } else if (n >= 16) {
        char *e = a + n - 16;
        t.a = v; t.b = v;
        while (n > 64) { ((struct v *)a)[0] = t; ((struct v *)a)[1] = t; ((struct v *)a)[2] = t; ((struct v *)a)[3] = t; a += 64; n -= 64; }
        while (n > 16) { *(struct v *)a = t; a += 16; n -= 16; }
        *(struct v *)e = t;
    } else if (n >= 8) { *(unsigned long *)a = v; *(unsigned long *)(a + n - 8) = v; }
    else if (n >= 4) { *(unsigned *)a = (unsigned)v; *(unsigned *)(a + n - 4) = (unsigned)v; }
    else if (n >= 2) { *(unsigned short *)a = (unsigned short)v; *(unsigned short *)(a + n - 2) = (unsigned short)v; }
    else if (n) *a = (char)c;
    return d;
}
//@ memcmp : __ctz64
int __ctz64(unsigned long);
int memcmp(const void *x, const void *y, size_t n) {
    const unsigned char *a = x, *b = y;
    if (n >= 32) {
        long left;                              /* 16-byte blocks not known to be equal */
        __asm__ volatile(".intel_syntax\n"
            "1: movdqu xmm0, [rsi]\n movdqu xmm1, [rdi]\n pcmpeqb xmm0, xmm1\n pmovmskb eax, xmm0\n cmp eax, 65535\n jne 2f\n"
            "add rsi, 16\n add rdi, 16\n sub rcx, 1\n jnz 1b\n"
            "2:\n" : "=c"(left) : "S"(a), "D"(b), "c"((long)(n >> 4)) : "rax", "xmm0", "xmm1", "memory", "cc");
        size_t d = ((n >> 4) - left) << 4;
        a += d; b += d; n -= d;
    }
    while (n >= 8) {
        unsigned long p = *(const unsigned long *)a, q = *(const unsigned long *)b;
        if (p != q) { int k = __ctz64(p ^ q) & 56; return (int)(p >> k & 255) - (int)(q >> k & 255); }
        a += 8; b += 8; n -= 8;
    }
    while (n--) { if (*a != *b) return *a - *b; a++; b++; }
    return 0;
}
//@ strcmp : __ctz64 __strcmp_long
int __ctz64(unsigned long);
int __strcmp_long(const char *, const char *);
int strcmp(const char *a, const char *b) {      /* sixteen bytes at a time, as long as neither read crosses into the next page */
    for (int t = 0; t < 2; t++) {               /* most strings end or differ early */
        if (((unsigned long)a & 4095) > 4088 || ((unsigned long)b & 4095) > 4088) break;
        unsigned long x = *(const unsigned long *)a, y = *(const unsigned long *)b, z = ((x - 0x0101010101010101UL) & ~x & 0x8080808080808080UL) | (x ^ y);
        if (z) { int k = __ctz64(z) & 56; return (int)(x >> k & 255) - (int)(y >> k & 255); }
        a += 8; b += 8;
    }
    return __strcmp_long(a, b);
}
//@ __strcmp_long : __ctz64 __simd_init
int __ctz64(unsigned long);
extern int __simd;
int __simd_init(void);
int __strcmp_long(const char *a, const char *b) {
    for (;;) {
        unsigned long p = 4096 - ((unsigned long)a & 4095), q = 4096 - ((unsigned long)b & 4095);
        long i = 0;
        if (q < p) p = q;
        if (p >= 32 && (__simd ? __simd : __simd_init()) == 2) {
            int m;
            __asm__ volatile(".intel_syntax\n"
                "vpxor xmm0, xmm0, xmm0\n cmp rcx, 2\n jb 1f\n"       /* 64 bytes a turn; the loop below finds the place */
                "3: vmovdqu ymm1, [rsi+rdx]\n vmovdqu ymm3, [rsi+rdx+32]\n vpcmpeqb ymm2, ymm1, [rdi+rdx]\n vpcmpeqb ymm4, ymm3, [rdi+rdx+32]\n"
                "vpminub ymm2, ymm2, ymm1\n vpminub ymm4, ymm4, ymm3\n vpminub ymm2, ymm2, ymm4\n vpcmpeqb ymm2, ymm2, ymm0\n vpmovmskb eax, ymm2\n"
                "test eax, eax\n jnz 1f\n add rdx, 64\n sub rcx, 2\n cmp rcx, 2\n jae 3b\n test rcx, rcx\n jz 2f\n"
                "1: vmovdqu ymm1, [rsi+rdx]\n vpcmpeqb ymm2, ymm1, [rdi+rdx]\n vpminub ymm2, ymm2, ymm1\n vpcmpeqb ymm2, ymm2, ymm0\n vpmovmskb eax, ymm2\n"
                "test eax, eax\n jnz 2f\n add rdx, 32\n sub rcx, 1\n jnz 1b\n"
                "2: vzeroupper\n" : "=a"(m), "=d"(i) : "S"(a), "D"(b), "d"(0L), "c"(p >> 5) : "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "memory", "cc");
            a += i; b += i;
            if (m) { m = __ctz64((unsigned)m); return (unsigned char)a[m] - (unsigned char)b[m]; }
        } else if (p >>= 4) {
            int m;
            __asm__ volatile(".intel_syntax\n"
                "pxor xmm0, xmm0\n"
                "cmp rcx, 2\n jb 1f\n"        /* 32 bytes a turn; the loop below finds the place */
                "3: movdqu xmm1, [rsi+rdx]\n movdqu xmm2, [rdi+rdx]\n movdqu xmm3, [rsi+rdx+16]\n movdqu xmm4, [rdi+rdx+16]\n"
                "pcmpeqb xmm2, xmm1\n pcmpeqb xmm4, xmm3\n pminub xmm2, xmm1\n pminub xmm4, xmm3\n pminub xmm2, xmm4\n pcmpeqb xmm2, xmm0\n pmovmskb eax, xmm2\n"
                "test eax, eax\n jnz 1f\n add rdx, 32\n sub rcx, 2\n cmp rcx, 2\n jae 3b\n"
                "test rcx, rcx\n jnz 1f\n jmp 2f\n"
                "1: movdqu xmm1, [rsi+rdx]\n movdqu xmm2, [rdi+rdx]\n pcmpeqb xmm2, xmm1\n pminub xmm2, xmm1\n pcmpeqb xmm2, xmm0\n pmovmskb eax, xmm2\n"
                "test eax, eax\n jnz 2f\n add rdx, 16\n sub rcx, 1\n jnz 1b\n"
                "2:\n" : "=a"(m), "=d"(i) : "S"(a), "D"(b), "d"(0L), "c"(p) : "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "memory", "cc");
            a += i; b += i;
            if (m) { m = __ctz64(m); return (unsigned char)a[m] - (unsigned char)b[m]; }
        } else {
            for (; i < 16; i++) if (a[i] != b[i] || !a[i]) return (unsigned char)a[i] - (unsigned char)b[i];
            a += 16; b += 16;
        }
    }
}
//@ strncmp : 
int strncmp(const char *a, const char *b, size_t n) {
    while (n) {
        if (n >= 8 && ((unsigned long)a & 4095) <= 4088 && ((unsigned long)b & 4095) <= 4088) {
            unsigned long x = *(const unsigned long *)a;
            if (x == *(const unsigned long *)b) { if ((x - 0x0101010101010101UL) & ~x & 0x8080808080808080UL) return 0; a += 8; b += 8; n -= 8; continue; }
        }
        for (int k = 0; k < 8 && n; k++, n--, a++, b++) if (*a != *b || !*a) return (unsigned char)*a - (unsigned char)*b;
    }
    return 0;
}
//@ strcpy : strlen memcpy
char *strcpy(char *d, const char *s) { return memcpy(d, s, strlen(s) + 1); }
//@ strcat : strcpy strlen
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
//@ strchr : __simd_init
extern int __simd;
int __simd_init(void);
char *strchr(const char *s, int c) {
    char *r;
    if ((__simd ? __simd : __simd_init()) == 2) {
        __asm__ volatile(".intel_syntax\n"
            "movd xmm3, ecx\n vpbroadcastb ymm3, xmm3\n vpxor xmm0, xmm0, xmm0\n mov ecx, eax\n and ecx, 31\n mov rdx, rax\n and rdx, -32\n"
            "vmovdqa ymm1, [rdx]\n vpxor ymm2, ymm1, ymm3\n vpminub ymm1, ymm1, ymm2\n vpcmpeqb ymm1, ymm1, ymm0\n vpmovmskb r8d, ymm1\n"
            "shr r8d, cl\n shl r8d, cl\n test r8d, r8d\n jnz 4f\n"
            "1: add rdx, 32\n test edx, 127\n jz 2f\n"
            "5: vmovdqa ymm1, [rdx]\n vpxor ymm2, ymm1, ymm3\n vpminub ymm1, ymm1, ymm2\n vpcmpeqb ymm1, ymm1, ymm0\n vpmovmskb r8d, ymm1\n test r8d, r8d\n jz 1b\n"
            "4: bsf r8d, r8d\n lea rax, [rdx+r8]\n jmp 6f\n"
            "2: vmovdqa ymm1, [rdx]\n vpxor ymm2, ymm1, ymm3\n vpminub ymm1, ymm1, ymm2\n"
            "vmovdqa ymm4, [rdx+32]\n vpxor ymm2, ymm4, ymm3\n vpminub ymm4, ymm4, ymm2\n vpminub ymm1, ymm1, ymm4\n"
            "vmovdqa ymm4, [rdx+64]\n vpxor ymm2, ymm4, ymm3\n vpminub ymm4, ymm4, ymm2\n vpminub ymm1, ymm1, ymm4\n"
            "vmovdqa ymm4, [rdx+96]\n vpxor ymm2, ymm4, ymm3\n vpminub ymm4, ymm4, ymm2\n vpminub ymm1, ymm1, ymm4\n"
            "vpcmpeqb ymm1, ymm1, ymm0\n vpmovmskb r8d, ymm1\n add rdx, 128\n test r8d, r8d\n jz 2b\n"
            "sub rdx, 128\n jmp 5b\n"
            "6: vzeroupper\n"
            : "=a"(r) : "a"(s), "c"(c & 255) : "rdx", "r8", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "memory", "cc");
        return *r == (char)c ? r : 0;
    }
    __asm__ volatile(".intel_syntax\n"
        "movq xmm3, rcx\n punpcklbw xmm3, xmm3\n pshuflw xmm3, xmm3, 0\n punpcklqdq xmm3, xmm3\n"
        "mov ecx, eax\n and ecx, 15\n mov rdx, rax\n and rdx, -16\n pxor xmm0, xmm0\n"
        "movdqa xmm1, [rdx]\n movdqa xmm2, xmm1\n pxor xmm2, xmm3\n pminub xmm1, xmm2\n pcmpeqb xmm1, xmm0\n pmovmskb r8d, xmm1\n"
        "shr r8d, cl\n shl r8d, cl\n test r8d, r8d\n jnz 4f\n"
        "1: add rdx, 16\n test edx, 63\n jz 2f\n"
        "5: movdqa xmm1, [rdx]\n movdqa xmm2, xmm1\n pxor xmm2, xmm3\n pminub xmm1, xmm2\n pcmpeqb xmm1, xmm0\n pmovmskb r8d, xmm1\n test r8d, r8d\n jz 1b\n"
        "4: bsf r8d, r8d\n lea rax, [rdx+r8]\n jmp 6f\n"
        "2: movdqa xmm1, [rdx]\n movdqa xmm4, [rdx+16]\n movdqa xmm5, [rdx+32]\n movdqa xmm6, [rdx+48]\n"
        "movdqa xmm2, xmm1\n pxor xmm2, xmm3\n pminub xmm1, xmm2\n"
        "movdqa xmm2, xmm4\n pxor xmm2, xmm3\n pminub xmm1, xmm4\n pminub xmm1, xmm2\n"
        "movdqa xmm2, xmm5\n pxor xmm2, xmm3\n pminub xmm1, xmm5\n pminub xmm1, xmm2\n"
        "movdqa xmm2, xmm6\n pxor xmm2, xmm3\n pminub xmm1, xmm6\n pminub xmm1, xmm2\n"
        "pcmpeqb xmm1, xmm0\n pmovmskb r8d, xmm1\n add rdx, 64\n test r8d, r8d\n jz 2b\n"
        "sub rdx, 64\n jmp 5b\n"
        "6:\n" : "=a"(r) : "a"(s), "c"(c & 255) : "rdx", "r8", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "memory", "cc");
    return *r == (char)c ? r : 0;
}
//@ abs : 
int abs(int x) { return x < 0 ? -x : x; }
//@ isdigit : 
int isdigit(int c) { return (unsigned)c - '0' < 10; }
//@ isspace : 
int isspace(int c) { return c == ' ' | (unsigned)c - 9 < 5; }
//@ atoi : isspace isdigit
int atoi(const char *s) {
    int n = 0, neg = 0;
    while (isspace(*s)) s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    while (isdigit(*s)) { n = n * 10 + (*s - '0'); s++; }
    return neg ? -n : n;
}
//@ malloc : 
static char *__brk_cur;
static char *__brk_end;
static void *__fl[80];              /* free blocks per size class */
static size_t __csz(int c) { return c < 64 ? 16 * (size_t)(c + 1) : (size_t)1024 << (c - 63); }
static int __cls(size_t n) {
    if (n <= 1024) return n ? (int)((n + 15) / 16) - 1 : 0;
    int c = 64; size_t s = 2048;
    while (s < n) { s <<= 1; c++; }
    return c;
}
void *malloc(size_t n) {
    if (n > ((size_t)1 << 20)) {                          /* big: its own mapping, header = {length, 1} */
        size_t len = (n + 16 + 4095) & ~4095UL;
        long m = __syscall6(9, 0, len, 3, 0x22, -1, 0);
        if (m < 0 && m > -4096) return 0;
        ((size_t *)m)[0] = len; ((size_t *)m)[1] = 1;
        return (char *)m + 16;
    }
    int c = __cls(n);
    if (__fl[c]) { void *p = __fl[c]; __fl[c] = *(void **)p; return p; }
    size_t need = 16 + __csz(c);
    if (__brk_cur == 0) { __brk_cur = (char *)__syscall(12, 0, 0, 0); __brk_end = __brk_cur; }
    if (__brk_cur + need > __brk_end) {
        size_t grow = (need + 262143) & ~262143UL;
        char *ne = (char *)__syscall(12, (long)(__brk_end + grow), 0, 0);
        if (ne != __brk_end + grow) return 0;
        __brk_end = ne;
    }
    char *p = __brk_cur;
    __brk_cur += need;
    ((size_t *)p)[0] = __csz(c); ((size_t *)p)[1] = 0;
    return p + 16;
}
//@ free : malloc
void free(void *p) {
    if (!p) return;
    size_t *h = (size_t *)((char *)p - 16);
    if (h[1] == 1) { __syscall(11, (long)h, h[0], 0); return; }
    if (h[1] == 2) { free((void *)h[0]); return; }
    int c = __cls(h[0]);
    *(void **)p = __fl[c]; __fl[c] = p;
}
//@ calloc : malloc memset
void *calloc(size_t a, size_t b) {
    if (b && a > (size_t)-1 / b) return 0;
    char *p = malloc(a * b);
    if (p && ((size_t *)p)[-1] != 1) memset(p, 0, a * b);
    return p;
}
//@ realloc : malloc free memcpy
void *realloc(void *p, size_t n) {
    if (!p) return malloc(n);
    if (n == 0) { free(p); return 0; }
    size_t *h = (size_t *)((char *)p - 16);
    size_t have = h[1] == 2 ? 0 : h[0] - (h[1] == 1 ? 16 : 0);
    if (h[1] == 2) { have = 0; }
    if (n <= have) return p;
    void *q = malloc(n);
    if (!q) return 0;
    memcpy(q, p, have ? have : n);
    free(p);
    return q;
}
//@ aligned_alloc : malloc
void *aligned_alloc(size_t al, size_t n) {
    if (al <= 16) return malloc(n);
    char *raw = malloc(n + al + 16);
    if (!raw) return 0;
    char *q = (char *)(((unsigned long)raw + 16 + al - 1) & ~(al - 1));
    ((size_t *)q)[-2] = (size_t)raw; ((size_t *)q)[-1] = 2;
    return q;
}
//@ posix_memalign : aligned_alloc
int posix_memalign(void **out, size_t al, size_t n) { void *p = aligned_alloc(al, n); if (!p) return 12; *out = p; return 0; }
//@ __oc : write
static char *__so;
static long __sn, __sc;
static int __ofd = 1;
static char __ob[512];
static int __on;
static void __oflush(void) { if (__on) { write(__ofd, __ob, __on); __on = 0; } }
static void __oc(int c) {
    if (__so) { if (__sn + 1 < __sc) __so[__sn] = c; __sn++; return; }
    if (__on == 512) __oflush();
    __ob[__on++] = c;
}
//@ __put_num : __oc
static void __ow(const char *p, long n) {
    if (__so && __sn + n < __sc) { char *d = __so + __sn; for (long i = 0; i < n; i++) d[i] = p[i]; __sn += n; return; }
    for (long i = 0; i < n; i++) __oc(p[i]);
}
static int __put_num(unsigned long v, int base, int width, int zero, int neg, int upper) {
    char buf[24];
    int n = 24, count = 0;
    if (v == 0) buf[--n] = '0';
    if (base == 10) {
        while (v) { unsigned long q = (v >> 32) == 0 ? (v * 0xCCCCCCCDUL) >> 35 : v / 10; buf[--n] = (char)('0' + (v - q * 10)); v = q; }
    } else {
        int sh = base == 16 ? 4 : 3, msk = base - 1;
        while (v) { int d = (int)(v & msk); buf[--n] = d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10; v >>= sh; }
    }
    if (neg) buf[--n] = '-';
    int len = 24 - n;
    while (width > len) { __oc(zero ? '0' : ' '); width--; count++; }
    __ow(buf + n, len);
    return count + len;
}
//@ __put_dbl : __oc
/* exact binary -> decimal: digs gets the decimal digits of |v|, *pt the number of digits before the point (may be <= 0) */
static int __exact(double v, char *digs, int *pt) {
    union { double d; unsigned long u; } x; x.d = v;
    unsigned long m = x.u & 0xfffffffffffffUL; int e = (int)((x.u >> 52) & 0x7ff);
    if (e) m |= 1UL << 52; else e = 1;
    int e2 = e - 1075, k = 0, i, n = 0;
    if (m == 0) { digs[0] = '0'; *pt = 1; return 1; }
    unsigned int w[100]; int len = 0;
    while (m) { w[len++] = (unsigned int)(m % 1000000000UL); m /= 1000000000UL; }
    int mulc, rem;
    if (e2 >= 0) { mulc = 2; rem = e2; } else { mulc = 5; rem = -e2; k = -e2; }
    unsigned long big = mulc == 2 ? 536870912UL : 1220703125UL;
    int per = mulc == 2 ? 29 : 13;
    while (rem > 0) {
        int t = rem >= per ? per : rem; unsigned long f = big;
        if (t < per) { f = 1; for (i = 0; i < t; i++) f *= mulc; }
        rem -= t;
        unsigned long c = 0;
        for (i = 0; i < len; i++) { unsigned long q = (unsigned long)w[i] * f + c; w[i] = (unsigned int)(q % 1000000000UL); c = q / 1000000000UL; }
        while (c) { w[len++] = (unsigned int)(c % 1000000000UL); c /= 1000000000UL; }
    }
    char tmp[12];
    for (i = len - 1; i >= 0; i--) {
        unsigned int q = w[i]; int j = 9;
        for (; j > 0; j--) { tmp[j - 1] = '0' + q % 10; q /= 10; }
        int st = 0;
        if (i == len - 1) while (st < 8 && tmp[st] == '0') st++;
        for (j = st; j < 9; j++) digs[n++] = tmp[j];
    }
    *pt = n - k;
    return n;
}
/* keep the first 'keep' digits, rounding to nearest-even on the exact value */
static int __rnd(char *d, int n, int *pt, int keep) {
    if (keep >= n) return n;
    if (keep < 0) { d[0] = '0'; *pt = 1; return 1; }
    int up = 0, i;
    if (d[keep] > '5') up = 1;
    else if (d[keep] == '5') {
        int more = 0;
        for (i = keep + 1; i < n; i++) if (d[i] != '0') more = 1;
        up = more || (keep > 0 && ((d[keep - 1] - '0') & 1));
    }
    n = keep;
    if (up) {
        i = n - 1;
        while (i >= 0 && d[i] == '9') { d[i] = '0'; i--; }
        if (i >= 0) d[i]++;
        else { for (i = n; i > 0; i--) d[i] = d[i - 1]; d[0] = '1'; (*pt)++; if (keep == 0) n = 1; }
    }
    if (n == 0) { d[0] = '0'; *pt = 1; n = 1; }
    return n;
}
static int __put_dbl(double v, int prec, int width, int zero, int conv) {
    char out[1500], dg[900];
    int n = 0, i, count = 0, upper = 0, pt, nd;
    union { double d; unsigned long u; } sg; sg.d = v;
    if (conv == 'E' || conv == 'G' || conv == 'F') { upper = 1; conv += 32; }
    if (prec < 0) prec = 6;
    if (prec > 340) prec = 340;
    if (sg.u >> 63) { out[n++] = '-'; sg.u &= 0x7fffffffffffffffUL; v = sg.d; }
    if (v != v) { out[n++] = upper ? 'N' : 'n'; out[n++] = upper ? 'A' : 'a'; out[n++] = upper ? 'N' : 'n'; zero = 0; }
    else if (v - v != 0 && v == v) { out[n++] = upper ? 'I' : 'i'; out[n++] = upper ? 'N' : 'n'; out[n++] = upper ? 'F' : 'f'; zero = 0; }
    else {
        nd = __exact(v, dg, &pt);
        int isz = dg[0] == '0';
        int style = conv, trim = 0;
        if (conv == 'g') {
            int P = prec == 0 ? 1 : prec, ptc = pt, ndc = nd;
            char cp[900]; for (i = 0; i < nd; i++) cp[i] = dg[i];
            ndc = __rnd(cp, ndc, &ptc, P);
            int X = isz ? 0 : ptc - 1;
            trim = 1;
            if (X < -4 || X >= P) { style = 'e'; prec = P - 1; } else { style = 'f'; prec = P - 1 - X; }
        }
        if (style == 'f') {
            nd = __rnd(dg, nd, &pt, pt + prec);
            if (pt <= 0) out[n++] = '0';
            else for (i = 0; i < pt; i++) out[n++] = i < nd ? dg[i] : '0';
            int fs = n; out[n++] = '.';
            for (i = 0; i < prec; i++) { int ix = pt + i; out[n++] = ix >= 0 && ix < nd ? dg[ix] : '0'; }
            if (trim) { while (n > fs + 1 && out[n - 1] == '0') n--; }
            if (n == fs + 1) n--;
        } else {
            nd = __rnd(dg, nd, &pt, prec + 1);
            int x = isz ? 0 : pt - 1;
            out[n++] = dg[0];
            int fs = n; out[n++] = '.';
            for (i = 1; i <= prec; i++) out[n++] = i < nd ? dg[i] : '0';
            if (trim) { while (n > fs + 1 && out[n - 1] == '0') n--; }
            if (n == fs + 1) n--;
            out[n++] = upper ? 'E' : 'e';
            out[n++] = x < 0 ? '-' : '+';
            if (x < 0) x = -x;
            if (x >= 100) out[n++] = '0' + x / 100;
            out[n++] = '0' + (x / 10) % 10;
            out[n++] = '0' + x % 10;
        }
    }
    int sign = out[0] == '-';
    if (zero && sign) { __oc('-'); count++; width--; for (i = 0; i + 1 < n; i++) out[i] = out[i + 1]; n--; }
    while (width > n) { __oc(zero ? '0' : ' '); width--; count++; }
    for (i = 0; i < n; i++) { __oc(out[i]); count++; }
    return count;
}
//@ __va_ld : 
static double __va_ld(va_list ap) { return (double)va_arg(ap, long double); }
//@ __vfmt : __put_num __put_dbl __oc strlen __va_ld
static int __vfmt(const char *fmt, va_list ap) {
    int count = 0;
    while (*fmt) {
        if (*fmt != '%') { __oc(*fmt++); count++; continue; }
        fmt++;
        int zero = 0, width = 0, lng = 0, ldb = 0, left = 0, plus = 0;
        for (;;) {
            if (*fmt == '0') zero = 1;
            else if (*fmt == '-') left = 1;
            else if (*fmt == '+') plus = 1;
            else if (*fmt == ' ' || *fmt == '#') ;
            else break;
            fmt++;
        }
        if (*fmt == '*') { width = va_arg(ap, int); fmt++; if (width < 0) { left = 1; width = -width; } }
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        int prec = -1;
        if (*fmt == '.') {
            fmt++; prec = 0;
            if (*fmt == '*') { prec = va_arg(ap, int); fmt++; }
            while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); fmt++; }
        }
        while (*fmt == 'l' || *fmt == 'z' || *fmt == 'L' || *fmt == 'h' || *fmt == 'j' || *fmt == 't') { if (*fmt != 'h') lng = 1; if (*fmt == 'L') ldb = 1; fmt++; }
        char c = *fmt++;
        if (c == 0) break;
        if (c == '%') { __oc('%'); count++; continue; }
        char *saved = __so; long ssn = __sn, ssc = __sc;
        char tmp[1520];
        int w = width;
        if (left) { __so = tmp; __sn = 0; __sc = sizeof tmp; width = 0; zero = 0; }
        int n = 0;
        if (c == 'f' || c == 'g' || c == 'F' || c == 'e' || c == 'E' || c == 'G') {
            double d = ldb ? __va_ld(ap) : va_arg(ap, double);
            if (plus && d >= 0) { __oc('+'); n++; if (width > 0) width--; }
            n += __put_dbl(d, prec, width, zero, c);
        } else if (c == 'd' || c == 'i') {
            long v = lng ? va_arg(ap, long) : va_arg(ap, int);
            if (plus && v >= 0) { __oc('+'); n++; if (width > 0) width--; }
            n += __put_num(v < 0 ? -(unsigned long)v : v, 10, width, zero, v < 0, 0);
        } else if (c == 'u') {
            unsigned long v = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            n += __put_num(v, 10, width, zero, 0, 0);
        } else if (c == 'x' || c == 'X') {
            unsigned long v = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            n += __put_num(v, 16, width, zero, 0, c == 'X');
        } else if (c == 'o') {
            unsigned long v = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            n += __put_num(v, 8, width, zero, 0, 0);
        } else if (c == 'p') {
            unsigned long v = va_arg(ap, unsigned long);
            __oc('0'); __oc('x'); n += 2 + __put_num(v, 16, 0, 0, 0, 0);
        } else if (c == 'c') {
            int ch = va_arg(ap, int);
            while (width > 1) { __oc(' '); width--; n++; }
            __oc(ch); n++;
        } else if (c == 's') {
            const char *str = va_arg(ap, const char *);
            if (!str) str = "(null)";
            int len = strlen(str);
            if (prec >= 0 && prec < len) len = prec;
            while (width > len) { __oc(' '); width--; n++; }
            for (int k = 0; k < len; k++) __oc(str[k]);
            n += len;
        } else { __oc('%'); __oc(c); n += 2; }
        if (left) {
            long got = __sn < (long)sizeof tmp ? __sn : (long)sizeof tmp - 1;
            __so = saved; __sn = ssn; __sc = ssc;
            for (long k = 0; k < got; k++) __oc(tmp[k]);
            for (long k = got; k < w; k++) { __oc(' '); n++; }
        }
        count += n;
    }
    return count;
}
//@ vprintf : __vfmt __oflush
int vprintf(const char *fmt, va_list ap) { __ofd = 1; int r = __vfmt(fmt, ap); __oflush(); return r; }
//@ printf : vprintf
int printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vprintf(fmt, ap);
}
//@ fprintf : vfprintf
int fprintf(FILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vfprintf(f, fmt, ap);
}
//@ vsnprintf : __vfmt
int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    char *saved = __so; long ssn = __sn, ssc = __sc;
    __so = buf; __sn = 0; __sc = cap;
    int r = __vfmt(fmt, ap);
    if (cap > 0) buf[__sn < (long)cap ? __sn : (long)cap - 1] = 0;
    __so = saved; __sn = ssn; __sc = ssc;
    return r;
}
//@ snprintf : vsnprintf
int snprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vsnprintf(buf, cap, fmt, ap);
}
//@ sprintf : vsnprintf
int sprintf(char *buf, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vsnprintf(buf, 1000000000, fmt, ap);
}
//@ strncpy : strnlen memcpy memset
char *strncpy(char *d, const char *s, size_t n) { size_t l = strnlen(s, n); memcpy(d, s, l); if (l < n) memset(d + l, 0, n - l); return d; }
//@ strncat : strlen
char *strncat(char *d, const char *s, size_t n) { char *p = d + strlen(d); while (n-- && *s) *p++ = *s++; *p = 0; return d; }
//@ strrchr : strlen
char *strrchr(const char *s, int c) {
    unsigned long m = (unsigned long)(c & 255) * 0x0101010101010101UL;
    size_t n = strlen(s) + 1;
    while (n >= 8) {
        unsigned long y = *(const unsigned long *)(s + n - 8) ^ m;
        if ((y - 0x0101010101010101UL) & ~y & 0x8080808080808080UL) break;
        n -= 8;
    }
    while (n--) if (s[n] == (char)c) return (char *)(s + n);
    return 0;
}
//@ strstr : strchr strlen strnlen __ctz64 __simd_init
int __ctz64(unsigned long);
extern int __simd;
int __simd_init(void);
char *strstr(const char *h, const char *n) {    /* sixteen places at a time: the first and the last byte of the needle must match */
    if (!*n) return (char *)h;
    if (!n[1]) return strchr(h, *n);
    size_t l = strlen(n) - 1, k = 0, step = 512;     /* h[0 .. k) holds no terminator */
    int end = 0;
    for (;;) {
        while (!end && k < l + 64) { size_t g = strnlen(h + k, step); end = g < step; k += g; if (step < 4096) step *= 2; }
        if (k < l + 16) break;
        unsigned m;
        if (k - l >= 32 && (__simd ? __simd : __simd_init()) == 2) {      /* the same, 32 places at a time */
            size_t cnt = (k - l) >> 5;
            __asm__ volatile(".intel_syntax\n"
                "movq xmm3, r8\n vpbroadcastb ymm3, xmm3\n movq xmm4, r9\n vpbroadcastb ymm4, xmm4\n"
                "1: vpcmpeqb ymm1, ymm3, [rsi]\n vpcmpeqb ymm2, ymm4, [rsi+rdx]\n vpand ymm1, ymm1, ymm2\n vpmovmskb eax, ymm1\n"
                "test eax, eax\n jnz 2f\n add rsi, 32\n sub rcx, 1\n jnz 1b\n"
                "2: vzeroupper\n" : "=a"(m), "=c"(cnt) : "S"(h), "d"(l), "c"(cnt), "r8"((long)(unsigned char)n[0]), "r9"((long)(unsigned char)n[l]) : "xmm1", "xmm2", "xmm3", "xmm4", "memory", "cc");
            size_t d = (((k - l) >> 5) - cnt) << 5;
            h += d; k -= d;
            if (!m) continue;
            for (; m; m &= m - 1) {
                const char *p = h + __ctz64(m);
                size_t i = 1;
                while (i < l && p[i] == n[i]) i++;
                if (i >= l) return (char *)p;
            }
            h += 32; k -= 32;
            continue;
        }
        size_t cnt = (k - l) >> 4;
        __asm__ volatile(".intel_syntax\n"
            "movq xmm3, r8\n punpcklbw xmm3, xmm3\n pshuflw xmm3, xmm3, 0\n punpcklqdq xmm3, xmm3\n"
            "movq xmm4, r9\n punpcklbw xmm4, xmm4\n pshuflw xmm4, xmm4, 0\n punpcklqdq xmm4, xmm4\n"
            "1: movdqu xmm1, [rsi]\n movdqu xmm2, [rsi+rdx]\n pcmpeqb xmm1, xmm3\n pcmpeqb xmm2, xmm4\n pand xmm1, xmm2\n pmovmskb eax, xmm1\n"
            "test eax, eax\n jnz 2f\n add rsi, 16\n sub rcx, 1\n jnz 1b\n"
            "2:\n" : "=a"(m), "=c"(cnt) : "S"(h), "d"(l), "c"(cnt), "r8"((long)(unsigned char)n[0]), "r9"((long)(unsigned char)n[l]) : "xmm1", "xmm2", "xmm3", "xmm4", "memory", "cc");
        size_t d = (((k - l) >> 4) - cnt) << 4;
        h += d; k -= d;
        if (!m) continue;
        for (; m; m &= m - 1) {
            const char *p = h + __ctz64(m);
            size_t i = 1;
            while (i < l && p[i] == n[i]) i++;
            if (i >= l) return (char *)p;
        }
        h += 16; k -= 16;
    }
    for (; k > l; h++, k--) {
        size_t i = 0;
        while (i <= l && h[i] == n[i]) i++;
        if (i > l) return (char *)h;
    }
    return 0;
}
//@ memchr : __simd_init
extern int __simd;
int __simd_init(void);
void *memchr(const void *s, int c, size_t n) {    /* aligned reads never cross into another page */
    if (!n) return 0;
    void *r;
    if ((__simd ? __simd : __simd_init()) == 2) {
        __asm__ volatile(".intel_syntax\n"
            "movd xmm3, eax\n vpbroadcastb ymm3, xmm3\n"
            "mov ecx, esi\n and ecx, 31\n and rsi, -32\n vpcmpeqb ymm1, ymm3, [rsi]\n vpmovmskb eax, ymm1\n shr eax, cl\n"
            "test eax, eax\n jz 1f\n bsf eax, eax\n cmp rax, rdx\n jae 9f\n add rax, rsi\n add rax, rcx\n jmp 8f\n"
            "1: mov r8d, 32\n sub r8, rcx\n cmp rdx, r8\n jbe 9f\n sub rdx, r8\n add rsi, 32\n"
            "2: test esi, 127\n jz 4f\n"
            "3: vpcmpeqb ymm1, ymm3, [rsi]\n vpmovmskb eax, ymm1\n test eax, eax\n jnz 6f\n add rsi, 32\n sub rdx, 32\n ja 2b\n jmp 9f\n"
            "4: cmp rdx, 128\n jb 3b\n"
            "5: vpcmpeqb ymm1, ymm3, [rsi]\n vpcmpeqb ymm2, ymm3, [rsi+32]\n vpcmpeqb ymm4, ymm3, [rsi+64]\n vpcmpeqb ymm5, ymm3, [rsi+96]\n"
            "vpor ymm1, ymm1, ymm2\n vpor ymm4, ymm4, ymm5\n vpor ymm1, ymm1, ymm4\n vpmovmskb eax, ymm1\n test eax, eax\n jnz 3b\n"
            "add rsi, 128\n sub rdx, 128\n jz 9f\n cmp rdx, 128\n jae 5b\n jmp 3b\n"
            "6: bsf eax, eax\n cmp rax, rdx\n jae 9f\n add rax, rsi\n jmp 8f\n"
            "9: xor eax, eax\n"
            "8: vzeroupper\n"
            : "=a"(r) : "a"(c & 255), "S"(s), "d"(n) : "rcx", "rsi", "rdx", "r8", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "memory", "cc");
        return r;
    }
    __asm__ volatile(".intel_syntax\n"
        "movq xmm3, rax\n punpcklqdq xmm3, xmm3\n"
        "mov ecx, esi\n and ecx, 15\n and rsi, -16\n movdqa xmm1, [rsi]\n pcmpeqb xmm1, xmm3\n pmovmskb eax, xmm1\n shr eax, cl\n"
        "test eax, eax\n jz 1f\n bsf eax, eax\n cmp rax, rdx\n jae 9f\n add rax, rsi\n add rax, rcx\n jmp 8f\n"
        "1: mov r8d, 16\n sub r8, rcx\n cmp rdx, r8\n jbe 9f\n sub rdx, r8\n add rsi, 16\n"
        "2: test esi, 63\n jz 4f\n"
        "3: movdqa xmm1, [rsi]\n pcmpeqb xmm1, xmm3\n pmovmskb eax, xmm1\n test eax, eax\n jnz 6f\n add rsi, 16\n sub rdx, 16\n ja 2b\n jmp 9f\n"
        "4: cmp rdx, 64\n jb 3b\n"
        "5: movdqa xmm1, [rsi]\n movdqa xmm2, [rsi+16]\n movdqa xmm4, [rsi+32]\n movdqa xmm5, [rsi+48]\n"
        "pcmpeqb xmm1, xmm3\n pcmpeqb xmm2, xmm3\n pcmpeqb xmm4, xmm3\n pcmpeqb xmm5, xmm3\n"
        "por xmm1, xmm2\n por xmm4, xmm5\n por xmm1, xmm4\n pmovmskb eax, xmm1\n test eax, eax\n jnz 3b\n"
        "add rsi, 64\n sub rdx, 64\n jz 9f\n cmp rdx, 64\n jae 5b\n jmp 3b\n"
        "6: bsf eax, eax\n cmp rax, rdx\n jae 9f\n add rax, rsi\n jmp 8f\n"
        "9: xor eax, eax\n"
        "8:\n" : "=a"(r) : "a"((unsigned long)(c & 255) * 0x0101010101010101UL), "S"(s), "d"(n) : "rcx", "rsi", "rdx", "r8", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "memory", "cc");
    return r;
}
//@ strdup : malloc strlen memcpy
char *strdup(const char *s) { size_t n = strlen(s) + 1; char *p = malloc(n); memcpy(p, s, n); return p; }
//@ toupper : 
int toupper(int c) { return c - (((unsigned)c - 'a' < 26) << 5); }
//@ tolower : 
int tolower(int c) { return c + (((unsigned)c - 'A' < 26) << 5); }
//@ isalpha : 
int isalpha(int c) { return ((unsigned)c | 32) - 'a' < 26; }
//@ isalnum : 
int isalnum(int c) { return (((unsigned)c | 32) - 'a' < 26) | ((unsigned)c - '0' < 10); }
//@ isupper : 
int isupper(int c) { return (unsigned)c - 'A' < 26; }
//@ islower : 
int islower(int c) { return (unsigned)c - 'a' < 26; }
//@ isxdigit : 
int isxdigit(int c) { return ((unsigned)c - '0' < 10) | (((unsigned)c | 32) - 'a' < 6); }
//@ isprint : 
int isprint(int c) { return (unsigned)c - 32 < 95; }
//@ ispunct : isprint isalnum
int ispunct(int c) { return isprint(c) && c != ' ' && !isalnum(c); }
//@ labs : 
long labs(long x) { return x < 0 ? -x : x; }
//@ strtol : isalnum
long strtol(const char *s, char **end, int base) {
    long v = 0; int neg = 0;
    while (*s == ' ' || *s == '\t' || *s == '\n') s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { s += 2; base = 16; }
    else if (base == 0 && s[0] == '0') base = 8;
    else if (base == 0) base = 10;
    for (;; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;
        else break;
        if (d >= base) break;
        v = v * base + d;
    }
    if (end) *end = (char *)s;
    return neg ? -v : v;
}
//@ atol : strtol
long atol(const char *s) { return strtol(s, 0, 10); }
//@ __rand_state : 
static unsigned long __rs = 1;
//@ srand : __rand_state
void srand(unsigned int s) { __rs = s; }
//@ rand : __rand_state
int rand(void) { __rs = __rs * 6364136223846793005UL + 1442695040888963407UL; return (int)((__rs >> 33) & 0x7fffffff); }
//@ abort : exit
void abort(void) { exit(134); }
//@ __assert_fail : fprintf abort __stderr
void __assert_fail(const char *e, const char *file, int line) { fprintf(&__stderr, "%s:%d: assertion failed: %s\n", file, line, e); abort(); }
//@ qsort : memcpy
static void __qswap(char *a, char *b, size_t sz) { char t; while (sz--) { t = *a; *a++ = *b; *b++ = t; } }
void qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *)) {
    char *a = base;
    while (n > 1) {
        if (n < 12) {                                              /* insertion sort */
            for (size_t i = 1; i < n; i++) for (size_t j = i; j > 0 && cmp(a + (j - 1) * sz, a + j * sz) > 0; j--) __qswap(a + (j - 1) * sz, a + j * sz, sz);
            return;
        }
        __qswap(a, a + (n / 2) * sz, sz);                          /* pivot (the middle) to the front */
        size_t i = 1, j = n - 1;
        for (;;) {
            while (i <= j && cmp(a + i * sz, a) < 0) i++;
            while (i <= j && cmp(a + j * sz, a) > 0) j--;
            if (i >= j) break;
            __qswap(a + i * sz, a + j * sz, sz);
            i++; j--;
        }
        __qswap(a, a + j * sz, sz);
        if (j < n - j - 1) { qsort(a, j, sz, cmp); a += (j + 1) * sz; n -= j + 1; }
        else { qsort(a + (j + 1) * sz, n - j - 1, sz, cmp); n = j; }
    }
}
//@ __ub_fail : fprintf abort __stderr
void __ub_fail(int kind, int line) {
    const char *m = "undefined behavior";
    if (kind == 1) m = "signed integer overflow";
    else if (kind == 2) m = "division by zero";
    else if (kind == 3) m = "shift exponent out of range";
    else if (kind == 4) m = "null pointer dereference";
    else if (kind == 5) m = "array index out of bounds";
    fprintf(&__stderr, "lpcc: runtime error: %s (line %d)\n", m, line);
    abort();
}
//@ live_state : __syscall6 calloc
/* A block of memory that survives a reload (hot reload, lpcc.live_*): the host passes a memfd as file 3 and the block is mapped at a fixed address.
   Without a host it is plain zeroed memory. The block must not hold pointers into the program's code. */
void *live_state(size_t n) {
    n = (n + 4095) & ~4095UL;
    long r = __syscall(77, 3, n, 0);                       /* ftruncate(3, n): fails when there is no host */
    if (r == 0) {
        long m = __syscall6(9, 0x20000000, n, 3, 0x11, 3, 0);   /* mmap(0x20000000, n, PROT_READ|PROT_WRITE, MAP_SHARED|MAP_FIXED, 3, 0) */
        if (m == 0x20000000) return (void *)m;
    }
    return calloc(1, n);
}
//@ usleep : 
int usleep(unsigned int us) { long ts[2]; ts[0] = us / 1000000; ts[1] = (long)(us % 1000000) * 1000; __syscall(35, (long)ts, 0, 0); return 0; }
//@ sleep : usleep
unsigned int sleep(unsigned int s) { usleep(s * 1000000u); return 0; }
//@ __errno_location : 
static int __errno_v;
int *__errno_location(void) { return &__errno_v; }
//@ setlocale : 
char *setlocale(int cat, const char *loc) { return "C"; }
//@ localeconv : 
struct lconv { char *decimal_point; char *thousands_sep; char *grouping; char *int_curr_symbol; char *currency_symbol; char *mon_decimal_point; char *mon_thousands_sep; char *mon_grouping; char *positive_sign; char *negative_sign; char int_frac_digits; char frac_digits; char p_cs_precedes; char p_sep_by_space; char n_cs_precedes; char n_sep_by_space; char p_sign_posn; char n_sign_posn; char int_p_cs_precedes; char int_n_cs_precedes; char int_p_sep_by_space; char int_n_sep_by_space; char int_p_sign_posn; char int_n_sign_posn; };
struct lconv *localeconv(void) {
    static struct lconv l;
    l.decimal_point = "."; l.thousands_sep = ""; l.grouping = ""; l.int_curr_symbol = ""; l.currency_symbol = ""; l.mon_decimal_point = ""; l.mon_thousands_sep = ""; l.mon_grouping = ""; l.positive_sign = ""; l.negative_sign = "";
    l.int_frac_digits = l.frac_digits = l.p_cs_precedes = l.p_sep_by_space = l.n_cs_precedes = l.n_sep_by_space = l.p_sign_posn = l.n_sign_posn = 127;
    return &l;
}
//@ isblank : 
int isblank(int c) { return c == ' ' || c == '\t'; }
//@ iscntrl : 
int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
//@ isgraph : 
int isgraph(int c) { return c > 32 && c < 127; }
//@ isascii : 
int isascii(int c) { return c >= 0 && c < 128; }
//@ llabs : 
long long llabs(long long x) { return x < 0 ? -x : x; }
//@ imaxabs : 
long imaxabs(long x) { return x < 0 ? -x : x; }
//@ div : 
typedef struct { int quot, rem; } div_t;
div_t div(int a, int b) { div_t r; r.quot = a / b; r.rem = a % b; return r; }
//@ ldiv : 
typedef struct { long quot, rem; } ldiv_t;
ldiv_t ldiv(long a, long b) { ldiv_t r; r.quot = a / b; r.rem = a % b; return r; }
//@ lldiv : 
typedef struct { long long quot, rem; } lldiv_t;
lldiv_t lldiv(long long a, long long b) { lldiv_t r; r.quot = a / b; r.rem = a % b; return r; }
//@ imaxdiv : 
typedef struct { long quot, rem; } imaxdiv_t;
imaxdiv_t imaxdiv(long a, long b) { imaxdiv_t r; r.quot = a / b; r.rem = a % b; return r; }
//@ strtoull : isalnum __errno_location
unsigned long strtoull(const char *s, char **end, int base) {
    unsigned long v = 0; int neg = 0, any = 0, over = 0;
    const char *st = s;
    while (*s == ' ' || (*s >= 9 && *s <= 13)) s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && isalnum(s[2])) { s += 2; base = 16; }
    else if (base == 0 && s[0] == '0') base = 8;
    else if (base == 0) base = 10;
    for (;; s++) {
        int d;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;
        else break;
        if (d >= base) break;
        any = 1;
        if (v > (0xFFFFFFFFFFFFFFFFUL - d) / base) over = 1;
        v = v * base + d;
    }
    if (end) *end = (char *)(any ? s : st);
    if (over) { *__errno_location() = 34; return 0xFFFFFFFFFFFFFFFFUL; }
    return neg ? -v : v;
}
//@ strtoul : strtoull
unsigned long strtoul(const char *s, char **end, int base) { return strtoull(s, end, base); }
//@ strtoumax : strtoull
unsigned long strtoumax(const char *s, char **end, int base) { return strtoull(s, end, base); }
//@ strtoll : strtoull
long long strtoll(const char *s, char **end, int base) {
    const char *p = s; int neg = 0;
    while (*p == ' ' || (*p >= 9 && *p <= 13)) p++;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    unsigned long v = strtoull(p, end, base);
    if (end && *end == p) *end = (char *)s;
    if (!neg && v > 0x7FFFFFFFFFFFFFFFUL) { *__errno_location() = 34; return 0x7FFFFFFFFFFFFFFFL; }
    if (neg && v > 0x8000000000000000UL) { *__errno_location() = 34; return -0x7FFFFFFFFFFFFFFFL - 1; }
    return neg ? (long long)(0 - v) : (long long)v;
}
//@ strtoimax : strtoll
long strtoimax(const char *s, char **end, int base) { return strtoll(s, end, base); }
//@ atoll : strtoll
long long atoll(const char *s) { return strtoll(s, 0, 10); }
//@ strtod : isdigit isspace __errno_location
double strtod(const char *s, char **end) {
    static const double p10[] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    const char *st = s;
    while (isspace(*s)) s++;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    double r;
    if ((s[0] == 'i' || s[0] == 'I') && (s[1] == 'n' || s[1] == 'N') && (s[2] == 'f' || s[2] == 'F')) {
        s += 3;
        if ((s[0] == 'i' || s[0] == 'I') && (s[1] == 'n' || s[1] == 'N') && (s[2] == 'i' || s[2] == 'I') && (s[3] == 't' || s[3] == 'T') && (s[4] == 'y' || s[4] == 'Y')) s += 5;
        union { double d; unsigned long u; } x; x.u = 0x7FF0000000000000UL;
        if (end) *end = (char *)s;
        return neg ? -x.d : x.d;
    }
    if ((s[0] == 'n' || s[0] == 'N') && (s[1] == 'a' || s[1] == 'A') && (s[2] == 'n' || s[2] == 'N')) {
        union { double d; unsigned long u; } x; x.u = 0x7FF8000000000000UL;
        if (end) *end = (char *)(s + 3);
        return x.d;
    }
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {                       /* hexadecimal floating constant */
        const char *q = s + 2; double m = 0; int any = 0, e2 = 0;
        while (1) { int d = *q >= '0' && *q <= '9' ? *q - '0' : (*q | 32) >= 'a' && (*q | 32) <= 'f' ? (*q | 32) - 'a' + 10 : -1; if (d < 0) break; m = m * 16 + d; any = 1; q++; }
        if (*q == '.') { q++; while (1) { int d = *q >= '0' && *q <= '9' ? *q - '0' : (*q | 32) >= 'a' && (*q | 32) <= 'f' ? (*q | 32) - 'a' + 10 : -1; if (d < 0) break; m = m * 16 + d; e2 -= 4; any = 1; q++; } }
        if (any) {
            if (*q == 'p' || *q == 'P') { int en = 0, es = 1; q++; if (*q == '-') { es = -1; q++; } else if (*q == '+') q++; while (isdigit(*q)) { en = en * 10 + (*q - '0'); q++; } e2 += es * en; }
            while (e2 > 0) { m *= 2; e2--; } while (e2 < 0) { m /= 2; e2++; }
            if (end) *end = (char *)q;
            return neg ? -m : m;
        }
    }
    unsigned long mant = 0; int nd = 0, ex = 0, any = 0, dropped = 0;
    while (isdigit(*s)) { any = 1; if (nd < 19) { mant = mant * 10 + (*s - '0'); if (mant) nd++; } else { ex++; if (*s != '0') dropped = 1; } s++; }
    if (*s == '.') { s++; while (isdigit(*s)) { any = 1; if (nd < 19) { mant = mant * 10 + (*s - '0'); if (mant) nd++; ex--; } else if (*s != '0') dropped = 1; s++; } }
    if (!any) { if (end) *end = (char *)st; return 0; }
    if (*s == 'e' || *s == 'E') {
        const char *q = s + 1; int es = 1, en = 0, ed = 0;
        if (*q == '-') { es = -1; q++; } else if (*q == '+') q++;
        while (isdigit(*q)) { if (en < 100000) en = en * 10 + (*q - '0'); q++; ed = 1; }
        if (ed) { ex += es * en; s = q; }
    }
    (void)dropped;
    r = (double)mant;
    if (mant != 0) {
        while (ex > 0) { int k = ex > 22 ? 22 : ex; r *= p10[k]; ex -= k; union { double d; unsigned long u; } mx; mx.u = 0x7FEFFFFFFFFFFFFFUL; if (r > mx.d) { union { double d; unsigned long u; } x; x.u = 0x7FF0000000000000UL; *__errno_location() = 34; r = x.d; break; } }
        while (ex < 0) { int k = -ex > 22 ? 22 : -ex; r /= p10[k]; ex += k; if (r == 0) { *__errno_location() = 34; break; } }
    }
    if (end) *end = (char *)s;
    return neg ? -r : r;
}
//@ atof : strtod
double atof(const char *s) { return strtod(s, 0); }
//@ strtof : strtod
float strtof(const char *s, char **end) { return (float)strtod(s, end); }
//@ strtold : strtod
long double strtold(const char *s, char **end) { return strtod(s, end); }
//@ bsearch : 
void *bsearch(const void *key, const void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *)) {
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        const char *e = (const char *)base + mid * sz;
        int c = cmp(key, e);
        if (c == 0) return (void *)e;
        if (c < 0) hi = mid; else lo = mid + 1;
    }
    return 0;
}
//@ _Exit : 
void _Exit(int c) { __syscall(231, c, 0, 0); for (;;) ; }
//@ atexit : 
void (*__flushhook)(void);
static void (*__atx[32])(void);
static int __natx;
void __fini(int c) { while (__natx > 0) __atx[--__natx](); if (__flushhook) __flushhook(); __syscall(231, c, 0, 0); for (;;) ; }
int atexit(void (*f)(void)) { if (__natx >= 32) return -1; __atx[__natx++] = f; return 0; }
//@ at_quick_exit : 
static void (*__aqx[32])(void);
static int __naqx;
int at_quick_exit(void (*f)(void)) { if (__naqx >= 32) return -1; __aqx[__naqx++] = f; return 0; }
//@ quick_exit : at_quick_exit _Exit
void quick_exit(int c) { while (__naqx > 0) __aqx[--__naqx](); _Exit(c); }
//@ getenv : 
extern char **__environ;
char *getenv(const char *name) {
    if (!__environ) return 0;
    size_t n = 0;
    while (name[n]) n++;
    for (char **e = __environ; *e; e++) {
        size_t i = 0;
        while (i < n && (*e)[i] == name[i]) i++;
        if (i == n && (*e)[n] == '=') return *e + n + 1;
    }
    return 0;
}
//@ system : 
int system(const char *cmd) {
    if (!cmd) return 1;
    long pid = __syscall(57, 0, 0, 0);                      /* fork */
    if (pid < 0) return -1;
    if (pid == 0) {
        const char *argv[4]; argv[0] = "sh"; argv[1] = "-c"; argv[2] = cmd; argv[3] = 0;
        extern char **__environ;
        __syscall(59, (long)"/bin/sh", (long)argv, (long)__environ);
        __syscall(60, 127, 0, 0);
    }
    int st = 0;
    __syscall6(61, pid, (long)&st, 0, 0, 0, 0);               /* wait4 */
    return st;
}
//@ strpbrk : strcspn
char *strpbrk(const char *s, const char *set) { s += strcspn(s, set); return *s ? (char *)s : 0; }
//@ strspn : 
size_t strspn(const char *s, const char *set) {
    if (!*set) return 0;
    if (!set[1]) { size_t n = 0; while (s[n] == *set) n++; return n; }
    unsigned long t[4] = {0, 0, 0, 0};          /* one bit for each byte value */
    for (const unsigned char *p = (const unsigned char *)set; *p; p++) t[*p >> 6] |= 1UL << (*p & 63);
    const unsigned char *q = (const unsigned char *)s;
    while (t[*q >> 6] >> (*q & 63) & 1) q++;
    return q - (const unsigned char *)s;
}
//@ strcspn : strlen strchr
size_t strcspn(const char *s, const char *set) {
    if (!*set) return strlen(s);
    if (!set[1]) { const char *e = strchr(s, *set); return e ? (size_t)(e - s) : strlen(s); }
    unsigned long t[4] = {1, 0, 0, 0};          /* one bit for each byte value; the terminator stops it as well */
    for (const unsigned char *p = (const unsigned char *)set; *p; p++) t[*p >> 6] |= 1UL << (*p & 63);
    const unsigned char *q = (const unsigned char *)s;
    while (!(t[*q >> 6] >> (*q & 63) & 1)) q++;
    return q - (const unsigned char *)s;
}
//@ strtok_r : strspn strcspn
char *strtok_r(char *s, const char *delim, char **save) {
    if (!s) s = *save;
    if (!s) return 0;
    s += strspn(s, delim);
    if (!*s) { *save = 0; return 0; }
    char *e = s + strcspn(s, delim);
    if (*e) { *e = 0; *save = e + 1; } else *save = 0;
    return s;
}
//@ strtok : strtok_r
char *strtok(char *s, const char *delim) { static char *sv; return strtok_r(s, delim, &sv); }
//@ strcoll : strcmp
int strcoll(const char *a, const char *b) { return strcmp(a, b); }
//@ strxfrm : strlen strcpy memcpy
size_t strxfrm(char *d, const char *s, size_t n) { size_t l = strlen(s); if (n) { if (l < n) strcpy(d, s); else { memcpy(d, s, n - 1); d[n - 1] = 0; } } return l; }
//@ strerror : 
char *strerror(int e) {
    switch (e) {
    case 0: return "Success"; case 1: return "Operation not permitted"; case 2: return "No such file or directory"; case 4: return "Interrupted system call";
    case 5: return "Input/output error"; case 9: return "Bad file descriptor"; case 11: return "Resource temporarily unavailable"; case 12: return "Cannot allocate memory";
    case 13: return "Permission denied"; case 17: return "File exists"; case 20: return "Not a directory"; case 21: return "Is a directory"; case 22: return "Invalid argument";
    case 24: return "Too many open files"; case 28: return "No space left on device"; case 32: return "Broken pipe"; case 33: return "Numerical argument out of domain";
    case 34: return "Numerical result out of range"; case 84: return "Invalid or incomplete multibyte or wide character";
    }
    return "Unknown error";
}
//@ strnlen : memchr
size_t strnlen(const char *s, size_t n) { const char *e = memchr(s, 0, n); return e ? (size_t)(e - s) : n; }
//@ strndup : malloc strnlen memcpy
char *strndup(const char *s, size_t n) { size_t l = strnlen(s, n); char *p = malloc(l + 1); if (!p) return 0; memcpy(p, s, l); p[l] = 0; return p; }
//@ strcasecmp : tolower
int strcasecmp(const char *a, const char *b) { while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; } return tolower((unsigned char)*a) - tolower((unsigned char)*b); }
//@ strncasecmp : tolower
int strncasecmp(const char *a, const char *b, size_t n) { while (n && *a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; n--; } return n ? tolower((unsigned char)*a) - tolower((unsigned char)*b) : 0; }
//@ memccpy : 
void *memccpy(void *d, const void *s, int c, size_t n) { char *a = d; const char *b = s; while (n--) { *a = *b++; if (*a++ == (char)c) return a; } return 0; }
//@ mblen : 
int mblen(const char *s, size_t n) { if (!s) return 0; unsigned char c = *s; if (!c) return 0; int l = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : -1; return l > (int)n ? -1 : l; }
//@ mbtowc : mblen
int mbtowc(int *w, const char *s, size_t n) {
    if (!s) return 0;
    int l = mblen(s, n);
    if (l <= 0) return l;
    unsigned char c = *s;
    int v = l == 1 ? c : l == 2 ? c & 0x1F : l == 3 ? c & 0x0F : c & 7;
    for (int i = 1; i < l; i++) v = (v << 6) | (s[i] & 0x3F);
    if (w) *w = v;
    return l;
}
//@ wctomb : 
int wctomb(char *s, int w) {
    if (!s) return 0;
    unsigned v = (unsigned)w;
    if (v < 0x80) { s[0] = (char)v; return 1; }
    if (v < 0x800) { s[0] = (char)(0xC0 | (v >> 6)); s[1] = (char)(0x80 | (v & 0x3F)); return 2; }
    if (v < 0x10000) { s[0] = (char)(0xE0 | (v >> 12)); s[1] = (char)(0x80 | ((v >> 6) & 0x3F)); s[2] = (char)(0x80 | (v & 0x3F)); return 3; }
    s[0] = (char)(0xF0 | (v >> 18)); s[1] = (char)(0x80 | ((v >> 12) & 0x3F)); s[2] = (char)(0x80 | ((v >> 6) & 0x3F)); s[3] = (char)(0x80 | (v & 0x3F)); return 4;
}
//@ mbstowcs : mbtowc
size_t mbstowcs(int *d, const char *s, size_t n) { size_t k = 0; while (1) { int w; int l = mbtowc(&w, s, 4); if (l < 0) return (size_t)-1; if (l == 0) { if (d && k < n) d[k] = 0; return k; } if (d) { if (k >= n) return k; d[k] = w; } k++; s += l; } }
//@ wcstombs : wctomb memcpy
size_t wcstombs(char *d, const int *s, size_t n) { size_t k = 0; char b[4]; while (1) { int l = wctomb(b, *s); if (*s == 0) { if (d && k < n) d[k] = 0; return k; } if (d) { if (k + l > n) return k; memcpy(d, b, l); d += l; } k += l; s++; } }
//@ __pnan : 
double __pnan(void) { union { double d; unsigned long u; } v; v.u = 0x7ff8000000000000UL; return v.d; }
//@ fabs : 
double fabs(double x) { union { double d; unsigned long u; } v; v.d = x; v.u &= 0x7fffffffffffffffUL; return v.d; }
//@ __signbit : 
int __signbit(double x) { union { double d; unsigned long u; } v; v.d = x; return (int)(v.u >> 63); }
//@ __fpclass : 
int __fpclass(double x) {
    union { double d; unsigned long u; } v; v.d = x;
    unsigned long e = (v.u >> 52) & 0x7ff, m = v.u & 0xfffffffffffffUL;
    if (e == 0x7ff) return m ? 0 : 1;
    if (e == 0) return m ? 3 : 2;
    return 4;
}
//@ copysign : 
double copysign(double x, double y) { union { double d; unsigned long u; } a, b; a.d = x; b.d = y; a.u = (a.u & 0x7fffffffffffffffUL) | (b.u & 0x8000000000000000UL); return a.d; }
//@ sqrt : __sqrt
double __sqrt(double);
double sqrt(double x) { return __sqrt(x); }
//@ floor : 
double __floor(double); double floor(double x) { return __floor(x); }
//@ ceil : 
double __ceil(double); double ceil(double x) { return __ceil(x); }
//@ trunc : 
double __trunc(double); double trunc(double x) { return __trunc(x); }
//@ rint : 
double __rint(double); double rint(double x) { return __rint(x); }
//@ nearbyint : rint
double rint(double); double nearbyint(double x) { return rint(x); }
//@ round : trunc
double trunc(double);
double round(double x) { double t = trunc(x), d = x - t; if (d >= 0.5) t += 1.0; else if (d <= -0.5) t -= 1.0; return t; }
//@ lround : round
double round(double); long lround(double x) { return (long)round(x); }
//@ llround : round
double round(double); long long llround(double x) { return (long long)round(x); }
//@ lrint : rint
double rint(double); long lrint(double x) { return (long)rint(x); }
//@ llrint : rint
double rint(double); long long llrint(double x) { return (long long)rint(x); }
//@ ldexp : 
double ldexp(double x, int e) {
    union { double d; unsigned long u; } v;
    if (x == 0.0 || x != x || x - x != 0.0) return x;
    while (e > 1000) { v.u = (unsigned long)(1023 + 1000) << 52; x *= v.d; e -= 1000; if (x - x != 0.0) return x; }
    while (e < -1000) { v.u = (unsigned long)(1023 - 1000) << 52; x *= v.d; e += 1000; if (x == 0.0) return x; }
    v.u = (unsigned long)(1023 + e) << 52; return x * v.d;
}
//@ scalbn : ldexp
double ldexp(double, int); double scalbn(double x, int e) { return ldexp(x, e); }
//@ frexp : 
double frexp(double x, int *e) {
    union { double d; unsigned long u; } v; v.d = x; *e = 0;
    if (x == 0.0 || x != x || x - x != 0.0) return x;
    int ex = (int)((v.u >> 52) & 0x7ff);
    if (ex == 0) { v.d = x * 18014398509481984.0; ex = (int)((v.u >> 52) & 0x7ff) - 54; }
    *e = ex - 1022; v.u = (v.u & 0x800fffffffffffffUL) | ((unsigned long)1022 << 52); return v.d;
}
//@ ilogb : frexp
double frexp(double, int *); int ilogb(double x) { int e; if (x == 0.0 || x != x) return -2147483647 - 1; frexp(x, &e); return e - 1; }
//@ logb : ilogb
int ilogb(double); double logb(double x) { return (double)ilogb(x); }
//@ modf : trunc copysign
double trunc(double); double copysign(double, double); double modf(double x, double *ip) { double t = trunc(x); *ip = t; if (x - x != 0.0) return x != x ? x : copysign(0.0, x); return x - t; }
//@ fmod : ldexp fabs frexp __pnan
double __pnan(void);
double fabs(double); double ldexp(double, int); double frexp(double, int *);
double fmod(double x, double y) {
    if (y == 0.0 || x - x != 0.0 || y != y) return __pnan();
    if (y - y != 0.0) return x;
    double ax = fabs(x), ay = fabs(y);
    if (ax < ay) return x;
    int ex, ey; frexp(ax, &ex); frexp(ay, &ey);
    for (int d = ex - ey; d >= 0; d--) { double s = ldexp(ay, d); if (ax >= s) ax -= s; }
    return x < 0 ? -ax : ax;
}
//@ remainder : fmod trunc fabs copysign
double trunc(double); double copysign(double, double);
double fmod(double, double); double fabs(double);
double remainder(double x, double y) {
    double r = fmod(x, y), ay = fabs(y);
    if (r - r != 0.0) return r;
    double ar = fabs(r);
    if (ar > ay * 0.5 || (ar == ay * 0.5 && fmod(trunc((x - r) / ay), 2.0) != 0.0)) r -= copysign(ay, r);
    return r;
}
//@ fmin : 
double fmin(double a, double b) { if (a != a) return b; if (b != b) return a; return a < b ? a : b; }
//@ fmax : 
double fmax(double a, double b) { if (a != a) return b; if (b != b) return a; return a > b ? a : b; }
//@ fdim : 
double fdim(double a, double b) { return a > b ? a - b : 0.0; }
//@ fma : 
double fma(double x, double y, double z) { return x * y + z; }
//@ nan : 
double nan(const char *s) { return 0.0 / 0.0; }
//@ nextafter : 
double nextafter(double x, double y) {
    union { double d; long l; } v; v.d = x;
    if (x != x || y != y) return x + y;
    if (x == y) return y;
    if (x == 0.0) { v.l = 1; return y > 0 ? v.d : -v.d; }
    if ((x < y) == (x > 0)) v.l++; else v.l--;
    return v.d;
}
//@ exp : ldexp
double ldexp(double, int);
double exp(double x) {
    if (x != x) return x;
    if (x > 709.8) return 1.0 / 0.0;
    if (x < -745.2) return 0.0;
    double kd = x * 1.4426950408889634074; int k = (int)(kd < 0 ? kd - 0.5 : kd + 0.5);
    double r = (x - k * 6.93147180369123816490e-01) - k * 1.90821492927058770002e-10;
    double t = 1.0, s = 1.0;
    for (int i = 1; i < 18; i++) { t *= r / i; s += t; }
    return ldexp(s, k);
}
//@ exp2 : exp
double exp(double); double exp2(double x) { return exp(x * 0.69314718055994530942); }
//@ expm1 : exp
double exp(double); double expm1(double x) {
    if (x > -0.25 && x < 0.25) { double t = x, s = x; for (int i = 2; i < 20; i++) { t *= x / i; s += t; } return s; }
    return exp(x) - 1.0;
}
//@ log : frexp __pnan
double __pnan(void);
double frexp(double, int *);
double log(double x) {
    if (x != x || x < 0.0) return __pnan();
    if (x == 0.0) return -1.0 / 0.0;
    if (x - x != 0.0) return x;
    int k; double m = frexp(x, &k);
    if (m < 0.70710678118654752440) { m *= 2.0; k--; }
    double f = m - 1.0, s = f / (2.0 + f), s2 = s * s, t = s, sum = s;
    for (int i = 3; i < 41; i += 2) { t *= s2; sum += t / i; }
    return k * 6.93147180369123816490e-01 + (2.0 * sum + k * 1.90821492927058770002e-10);
}
//@ log2 : log
double log(double); double log2(double x) { return log(x) * 1.4426950408889634074; }
//@ log10 : log
double log(double); double log10(double x) { return log(x) * 0.43429448190325182765; }
//@ log1p : log
double log(double); double log1p(double x) {
    if (x > -0.25 && x < 0.25) { double s = x / (2.0 + x), s2 = s * s, t = s, sum = s; for (int i = 3; i < 41; i += 2) { t *= s2; sum += t / i; } return 2.0 * sum; }
    return log(1.0 + x);
}
//@ pow : exp log copysign trunc fmod fabs __pnan __signbit
double __pnan(void);
double copysign(double, double); int __signbit(double);
double exp(double); double log(double); double fabs(double); double trunc(double); double fmod(double, double);
double pow(double x, double y) {
    if (y == 0.0) return 1.0;
    if (x == 1.0) return 1.0;
    if (x != x || y != y) return x + y;
    int yint = (y == trunc(y)), yodd = yint && fabs(y) < 9007199254740992.0 && fmod(y, 2.0) != 0.0;
    if (x == 0.0) {
        if (y < 0) return yodd ? copysign(1.0 / 0.0, x) : 1.0 / 0.0;
        return yodd ? x : 0.0;
    }
    if (y - y != 0.0) { double ax = fabs(x); if (ax == 1.0) return 1.0; return (ax > 1.0) == (y > 0) ? 1.0 / 0.0 : 0.0; }
    if (x - x != 0.0) { if (x > 0) return y > 0 ? x : 0.0; return y > 0 ? (yodd ? x : 1.0 / 0.0) : (yodd ? -0.0 : 0.0); }
    if (yint && (fabs(y) <= 64.0 || (x == trunc(x) && fabs(y) <= 1073741824.0))) {
        long n = (long)fabs(y); double b = x, r = 1.0;
        while (n) { if (n & 1) r *= b; n >>= 1; if (n) b *= b; }
        return y < 0 ? 1.0 / r : r;
    }
    if (x < 0) { if (!yint) return __pnan(); double r = exp(y * log(-x)); return yodd ? -r : r; }
    return exp(y * log(x));
}
//@ cbrt : pow fabs
double pow(double, double); double fabs(double);
double cbrt(double x) {
    if (x == 0.0 || x != x || x - x != 0.0) return x;
    double a = fabs(x), r = pow(a, 1.0 / 3.0);
    r = r - (r * r * r - a) / (3.0 * r * r);
    return x < 0 ? -r : r;
}
//@ hypot : sqrt fabs
double sqrt(double); double fabs(double);
double hypot(double x, double y) {
    x = fabs(x); y = fabs(y);
    if (x - x != 0.0 && x == x) return x; if (y - y != 0.0 && y == y) return y;
    if (x < y) { double t = x; x = y; y = t; }
    if (x == 0.0) return 0.0;
    double r = y / x; return x * sqrt(1.0 + r * r);
}
//@ __sincos_k : 
static double __sk(double x) { double x2 = x * x, t = x, s = x; for (int i = 1; i < 14; i++) { t *= -x2 / ((2 * i) * (2 * i + 1)); s += t; } return s; }
static double __ck(double x) { double x2 = x * x, t = 1.0, s = 1.0; for (int i = 1; i < 14; i++) { t *= -x2 / ((2 * i - 1) * (2 * i)); s += t; } return s; }
static int __rp(double x, double *r) {
    double kd = x * 0.63661977236758134308; long k = (long)(kd < 0 ? kd - 0.5 : kd + 0.5);
    double d = k;
    *r = ((x - d * 1.57079632673412561417e+00) - d * 6.07710050630396597660e-11) - d * 2.02226624879595063154e-21;
    return (int)(k & 3);
}
//@ sin : __sincos_k __pnan
double __pnan(void);
static double __sk(double); static double __ck(double); static int __rp(double, double *);
double sin(double x) {
    if (x != x || x - x != 0.0) return __pnan();
    double r; int q = __rp(x, &r);
    switch (q) { case 0: return __sk(r); case 1: return __ck(r); case 2: return -__sk(r); default: return -__ck(r); }
}
//@ cos : __sincos_k __pnan
double __pnan(void);
static double __sk(double); static double __ck(double); static int __rp(double, double *);
double cos(double x) {
    if (x != x || x - x != 0.0) return __pnan();
    double r; int q = __rp(x, &r);
    switch (q) { case 0: return __ck(r); case 1: return -__sk(r); case 2: return -__ck(r); default: return __sk(r); }
}
//@ tan : sin cos
double sin(double); double cos(double); double tan(double x) { return sin(x) / cos(x); }
//@ atan : 
double atan(double x) {
    if (x != x) return x;
    int neg = x < 0; if (neg) x = -x;
    double r;
    if (x - x != 0.0) r = 1.57079632679489661923;
    else {
        int inv = x > 1.0; if (inv) x = 1.0 / x;
        int hi = x > 0.41421356237309504880; if (hi) x = (x - 1.0) / (x + 1.0);
        double x2 = x * x, t = x, s = x;
        for (int i = 1; i < 30; i++) { t *= -x2; s += t / (2 * i + 1); }
        if (hi) s += 0.78539816339744830962;
        r = inv ? 1.57079632679489661923 - s : s;
    }
    return neg ? -r : r;
}
//@ atan2 : atan __signbit
int __signbit(double);
double atan(double);
double atan2(double y, double x) {
    if (x != x || y != y) return x + y;
    if (y == 0.0) { if (x > 0 || (x == 0.0 && !__signbit(x))) return y; return __signbit(y) ? -3.14159265358979323846 : 3.14159265358979323846; }
    if (x == 0.0) return y > 0 ? 1.57079632679489661923 : -1.57079632679489661923;
    if (x - x != 0.0 && y - y != 0.0) { double q = x > 0 ? 0.78539816339744830962 : 2.35619449019234492885; return y > 0 ? q : -q; }
    if (x - x != 0.0) { if (x > 0) return y > 0 ? 0.0 : -0.0; return y > 0 ? 3.14159265358979323846 : -3.14159265358979323846; }
    if (y - y != 0.0) return y > 0 ? 1.57079632679489661923 : -1.57079632679489661923;
    double a = atan(y / x);
    if (x > 0) return a;
    return y > 0 ? a + 3.14159265358979323846 : a - 3.14159265358979323846;
}
//@ asin : atan2 sqrt __pnan
double __pnan(void);
double atan2(double, double); double sqrt(double);
double asin(double x) { if (x > 1.0 || x < -1.0 || x != x) return __pnan(); return atan2(x, sqrt((1.0 - x) * (1.0 + x))); }
//@ acos : atan2 sqrt __pnan
double __pnan(void);
double atan2(double, double); double sqrt(double);
double acos(double x) { if (x > 1.0 || x < -1.0 || x != x) return __pnan(); return atan2(sqrt((1.0 - x) * (1.0 + x)), x); }
//@ sinh : exp expm1
double exp(double); double expm1(double);
double sinh(double x) { if (x - x != 0.0) return x; double a = x < 0 ? -x : x, r; if (a < 0.25) { double e = expm1(a); r = 0.5 * (e + e / (e + 1.0)); } else if (a > 709.0) r = exp(a - 0.6931471805599453) ; else r = 0.5 * (exp(a) - 1.0 / exp(a)); return x < 0 ? -r : r; }
//@ cosh : exp
double exp(double);
double cosh(double x) { if (x - x != 0.0) return x * x; double a = x < 0 ? -x : x; if (a > 709.0) return exp(a - 0.6931471805599453); double e = exp(a); return 0.5 * (e + 1.0 / e); }
//@ tanh : expm1
double expm1(double);
double tanh(double x) { if (x != x) return x; double a = x < 0 ? -x : x; if (a > 20.0) return x < 0 ? -1.0 : 1.0; double e = expm1(2.0 * a), r = e / (e + 2.0); return x < 0 ? -r : r; }
//@ asinh : log sqrt
double log(double); double sqrt(double);
double asinh(double x) { if (x - x != 0.0) return x; double a = x < 0 ? -x : x, r = a > 1e8 ? log(a) + 0.6931471805599453 : log(a + sqrt(a * a + 1.0)); return x < 0 ? -r : r; }
//@ acosh : log sqrt __pnan
double __pnan(void);
double log(double); double sqrt(double);
double acosh(double x) { if (x < 1.0) return __pnan(); if (x > 1e8) return log(x) + 0.6931471805599453; return log(x + sqrt(x * x - 1.0)); }
//@ atanh : log1p __pnan
double __pnan(void);
double log1p(double);
double atanh(double x) { if (x > 1.0 || x < -1.0) return __pnan(); return 0.5 * log1p(2.0 * x / (1.0 - x)); }
//@ tgamma : exp log sin floor __pnan
double __pnan(void);
double exp(double); double log(double); double sin(double); double floor(double);
double tgamma(double x) {
    static const double g[9] = {0.99999999999980993, 676.5203681218851, -1259.1392167224028, 771.32342877765313, -176.61502916214059, 12.507343278686905, -0.13857109526572012, 9.9843695780195716e-6, 1.5056327351493116e-7};
    if (x != x) return x;
    if (x == floor(x)) { if (x <= 0) return __pnan(); if (x < 24) { double r = 1; for (int i = 2; i < (int)x; i++) r *= i; return r; } }
    if (x < 0.5) return 3.14159265358979323846 / (sin(3.14159265358979323846 * x) * tgamma(1.0 - x));
    x -= 1.0; double a = g[0], t = x + 7.5;
    for (int i = 1; i < 9; i++) a += g[i] / (x + i);
    return 2.5066282746310002 * exp((x + 0.5) * log(t) - t) * a;
}
//@ lgamma : tgamma log fabs
double log(double); double tgamma(double); double fabs(double);
double lgamma(double x) { return log(fabs(tgamma(x))); }
//@ erf : exp
double exp(double);
double erf(double x) {
    if (x != x) return x;
    double a = x < 0 ? -x : x, r;
    if (a > 6.0) r = 1.0;
    else if (a < 2.5) { double t = a, s = a, x2 = a * a; for (int n = 1; n < 80; n++) { t *= -x2 / n; s += t / (2 * n + 1); } r = 1.1283791670955126 * s; }
    else { double f = 0.0; for (int k = 60; k >= 1; k--) f = k * 0.5 / (a + f); r = 1.0 - exp(-a * a) / (1.7724538509055159 * (a + f)); }
    return x < 0 ? -r : r;
}
//@ erfc : erf exp
double erf(double); double exp(double);
double erfc(double x) {
    if (x < 2.5) return 1.0 - erf(x);
    double f = 0.0; for (int k = 60; k >= 1; k--) f = k * 0.5 / (x + f);
    return exp(-x * x) / (1.7724538509055159 * (x + f));
}
//@ sinf : sin
double sin(double); float sinf(float a) { return (float)sin((double)a); }
//@ sinl : sin
double sin(double); long double sinl(long double a) { return (long double)sin((double)a); }
//@ cosf : cos
double cos(double); float cosf(float a) { return (float)cos((double)a); }
//@ cosl : cos
double cos(double); long double cosl(long double a) { return (long double)cos((double)a); }
//@ tanf : tan
double tan(double); float tanf(float a) { return (float)tan((double)a); }
//@ tanl : tan
double tan(double); long double tanl(long double a) { return (long double)tan((double)a); }
//@ asinf : asin
double asin(double); float asinf(float a) { return (float)asin((double)a); }
//@ asinl : asin
double asin(double); long double asinl(long double a) { return (long double)asin((double)a); }
//@ acosf : acos
double acos(double); float acosf(float a) { return (float)acos((double)a); }
//@ acosl : acos
double acos(double); long double acosl(long double a) { return (long double)acos((double)a); }
//@ atanf : atan
double atan(double); float atanf(float a) { return (float)atan((double)a); }
//@ atanl : atan
double atan(double); long double atanl(long double a) { return (long double)atan((double)a); }
//@ sinhf : sinh
double sinh(double); float sinhf(float a) { return (float)sinh((double)a); }
//@ sinhl : sinh
double sinh(double); long double sinhl(long double a) { return (long double)sinh((double)a); }
//@ coshf : cosh
double cosh(double); float coshf(float a) { return (float)cosh((double)a); }
//@ coshl : cosh
double cosh(double); long double coshl(long double a) { return (long double)cosh((double)a); }
//@ tanhf : tanh
double tanh(double); float tanhf(float a) { return (float)tanh((double)a); }
//@ tanhl : tanh
double tanh(double); long double tanhl(long double a) { return (long double)tanh((double)a); }
//@ asinhf : asinh
double asinh(double); float asinhf(float a) { return (float)asinh((double)a); }
//@ asinhl : asinh
double asinh(double); long double asinhl(long double a) { return (long double)asinh((double)a); }
//@ acoshf : acosh
double acosh(double); float acoshf(float a) { return (float)acosh((double)a); }
//@ acoshl : acosh
double acosh(double); long double acoshl(long double a) { return (long double)acosh((double)a); }
//@ atanhf : atanh
double atanh(double); float atanhf(float a) { return (float)atanh((double)a); }
//@ atanhl : atanh
double atanh(double); long double atanhl(long double a) { return (long double)atanh((double)a); }
//@ expf : exp
double exp(double); float expf(float a) { return (float)exp((double)a); }
//@ expl : exp
double exp(double); long double expl(long double a) { return (long double)exp((double)a); }
//@ exp2f : exp2
double exp2(double); float exp2f(float a) { return (float)exp2((double)a); }
//@ exp2l : exp2
double exp2(double); long double exp2l(long double a) { return (long double)exp2((double)a); }
//@ expm1f : expm1
double expm1(double); float expm1f(float a) { return (float)expm1((double)a); }
//@ expm1l : expm1
double expm1(double); long double expm1l(long double a) { return (long double)expm1((double)a); }
//@ logf : log
double log(double); float logf(float a) { return (float)log((double)a); }
//@ logl : log
double log(double); long double logl(long double a) { return (long double)log((double)a); }
//@ log2f : log2
double log2(double); float log2f(float a) { return (float)log2((double)a); }
//@ log2l : log2
double log2(double); long double log2l(long double a) { return (long double)log2((double)a); }
//@ log10f : log10
double log10(double); float log10f(float a) { return (float)log10((double)a); }
//@ log10l : log10
double log10(double); long double log10l(long double a) { return (long double)log10((double)a); }
//@ log1pf : log1p
double log1p(double); float log1pf(float a) { return (float)log1p((double)a); }
//@ log1pl : log1p
double log1p(double); long double log1pl(long double a) { return (long double)log1p((double)a); }
//@ sqrtf : sqrt
double sqrt(double); float sqrtf(float a) { return (float)sqrt((double)a); }
//@ sqrtl : sqrt
double sqrt(double); long double sqrtl(long double a) { return (long double)sqrt((double)a); }
//@ cbrtf : cbrt
double cbrt(double); float cbrtf(float a) { return (float)cbrt((double)a); }
//@ cbrtl : cbrt
double cbrt(double); long double cbrtl(long double a) { return (long double)cbrt((double)a); }
//@ fabsf : fabs
double fabs(double); float fabsf(float a) { return (float)fabs((double)a); }
//@ fabsl : fabs
double fabs(double); long double fabsl(long double a) { return (long double)fabs((double)a); }
//@ floorf : floor
double floor(double); float floorf(float a) { return (float)floor((double)a); }
//@ floorl : floor
double floor(double); long double floorl(long double a) { return (long double)floor((double)a); }
//@ ceilf : ceil
double ceil(double); float ceilf(float a) { return (float)ceil((double)a); }
//@ ceill : ceil
double ceil(double); long double ceill(long double a) { return (long double)ceil((double)a); }
//@ truncf : trunc
double trunc(double); float truncf(float a) { return (float)trunc((double)a); }
//@ truncl : trunc
double trunc(double); long double truncl(long double a) { return (long double)trunc((double)a); }
//@ roundf : round
double round(double); float roundf(float a) { return (float)round((double)a); }
//@ roundl : round
double round(double); long double roundl(long double a) { return (long double)round((double)a); }
//@ rintf : rint
double rint(double); float rintf(float a) { return (float)rint((double)a); }
//@ rintl : rint
double rint(double); long double rintl(long double a) { return (long double)rint((double)a); }
//@ nearbyintf : nearbyint
double nearbyint(double); float nearbyintf(float a) { return (float)nearbyint((double)a); }
//@ nearbyintl : nearbyint
double nearbyint(double); long double nearbyintl(long double a) { return (long double)nearbyint((double)a); }
//@ logbf : logb
double logb(double); float logbf(float a) { return (float)logb((double)a); }
//@ logbl : logb
double logb(double); long double logbl(long double a) { return (long double)logb((double)a); }
//@ erff : erf
double erf(double); float erff(float a) { return (float)erf((double)a); }
//@ erfl : erf
double erf(double); long double erfl(long double a) { return (long double)erf((double)a); }
//@ erfcf : erfc
double erfc(double); float erfcf(float a) { return (float)erfc((double)a); }
//@ erfcl : erfc
double erfc(double); long double erfcl(long double a) { return (long double)erfc((double)a); }
//@ tgammaf : tgamma
double tgamma(double); float tgammaf(float a) { return (float)tgamma((double)a); }
//@ tgammal : tgamma
double tgamma(double); long double tgammal(long double a) { return (long double)tgamma((double)a); }
//@ lgammaf : lgamma
double lgamma(double); float lgammaf(float a) { return (float)lgamma((double)a); }
//@ lgammal : lgamma
double lgamma(double); long double lgammal(long double a) { return (long double)lgamma((double)a); }
//@ atan2f : atan2
double atan2(double, double); float atan2f(float a, float b) { return (float)atan2((double)a, (double)b); }
//@ atan2l : atan2
double atan2(double, double); long double atan2l(long double a, long double b) { return (long double)atan2((double)a, (double)b); }
//@ powf : pow
double pow(double, double); float powf(float a, float b) { return (float)pow((double)a, (double)b); }
//@ powl : pow
double pow(double, double); long double powl(long double a, long double b) { return (long double)pow((double)a, (double)b); }
//@ fmodf : fmod
double fmod(double, double); float fmodf(float a, float b) { return (float)fmod((double)a, (double)b); }
//@ fmodl : fmod
double fmod(double, double); long double fmodl(long double a, long double b) { return (long double)fmod((double)a, (double)b); }
//@ hypotf : hypot
double hypot(double, double); float hypotf(float a, float b) { return (float)hypot((double)a, (double)b); }
//@ hypotl : hypot
double hypot(double, double); long double hypotl(long double a, long double b) { return (long double)hypot((double)a, (double)b); }
//@ fminf : fmin
double fmin(double, double); float fminf(float a, float b) { return (float)fmin((double)a, (double)b); }
//@ fminl : fmin
double fmin(double, double); long double fminl(long double a, long double b) { return (long double)fmin((double)a, (double)b); }
//@ fmaxf : fmax
double fmax(double, double); float fmaxf(float a, float b) { return (float)fmax((double)a, (double)b); }
//@ fmaxl : fmax
double fmax(double, double); long double fmaxl(long double a, long double b) { return (long double)fmax((double)a, (double)b); }
//@ fdimf : fdim
double fdim(double, double); float fdimf(float a, float b) { return (float)fdim((double)a, (double)b); }
//@ fdiml : fdim
double fdim(double, double); long double fdiml(long double a, long double b) { return (long double)fdim((double)a, (double)b); }
//@ copysignf : copysign
double copysign(double, double); float copysignf(float a, float b) { return (float)copysign((double)a, (double)b); }
//@ copysignl : copysign
double copysign(double, double); long double copysignl(long double a, long double b) { return (long double)copysign((double)a, (double)b); }
//@ remainderf : remainder
double remainder(double, double); float remainderf(float a, float b) { return (float)remainder((double)a, (double)b); }
//@ remainderl : remainder
double remainder(double, double); long double remainderl(long double a, long double b) { return (long double)remainder((double)a, (double)b); }
//@ nextafterf : nextafter
double nextafter(double, double); float nextafterf(float a, float b) { return (float)nextafter((double)a, (double)b); }
//@ nextafterl : nextafter
double nextafter(double, double); long double nextafterl(long double a, long double b) { return (long double)nextafter((double)a, (double)b); }
//@ ldexpf : ldexp
double ldexp(double,int); float ldexpf(float a, int e) { return (float)ldexp((double)a, e); }
//@ scalbnf : ldexp
double ldexp(double,int); float scalbnf(float a, int e) { return (float)ldexp((double)a, e); }
//@ frexpf : frexp
double frexp(double,int*); float frexpf(float a, int *e) { return (float)frexp((double)a, e); }
//@ modff : modf
double modf(double,double*); float modff(float a, float *ip) { double d; double r = modf((double)a, &d); *ip = (float)d; return (float)r; }
//@ fmaf : fma
double fma(double,double,double); float fmaf(float a, float b, float c) { return (float)fma((double)a,(double)b,(double)c); }
//@ lroundf : lround
long lround(double); long lroundf(float a) { return lround((double)a); }
//@ llroundf : llround
long long llround(double); long long llroundf(float a) { return llround((double)a); }
//@ lrintf : lrint
long lrint(double); long lrintf(float a) { return lrint((double)a); }
//@ llrintf : llrint
long long llrint(double); long long llrintf(float a) { return llrint((double)a); }
//@ ilogbf : ilogb
int ilogb(double); int ilogbf(float a) { return ilogb((double)a); }
//@ nanf : nan
double nan(const char*); float nanf(const char *s) { return (float)nan(s); }
//@ ldexpl : ldexp
double ldexp(double,int); long double ldexpl(long double a, int e) { return (long double)ldexp((double)a, e); }
//@ scalbnl : ldexp
double ldexp(double,int); long double scalbnl(long double a, int e) { return (long double)ldexp((double)a, e); }
//@ frexpl : frexp
double frexp(double,int*); long double frexpl(long double a, int *e) { return (long double)frexp((double)a, e); }
//@ modfl : modf
double modf(double,double*); long double modfl(long double a, long double *ip) { double d; double r = modf((double)a, &d); *ip = (long double)d; return (long double)r; }
//@ fmal : fma
double fma(double,double,double); long double fmal(long double a, long double b, long double c) { return (long double)fma((double)a,(double)b,(double)c); }
//@ lroundl : lround
long lround(double); long lroundl(long double a) { return lround((double)a); }
//@ llroundl : llround
long long llround(double); long long llroundl(long double a) { return llround((double)a); }
//@ lrintl : lrint
long lrint(double); long lrintl(long double a) { return lrint((double)a); }
//@ llrintl : llrint
long long llrint(double); long long llrintl(long double a) { return llrint((double)a); }
//@ ilogbl : ilogb
int ilogb(double); int ilogbl(long double a) { return ilogb((double)a); }
//@ nanl : nan
double nan(const char*); long double nanl(const char *s) { return (long double)nan(s); }
//@ time : 
long time(long *t) { struct { long s, n; } ts; __syscall(228, 0, (long)&ts, 0); if (t) *t = ts.s; return ts.s; }
//@ clock_gettime : 
int clock_gettime(int id, void *ts) { return (int)__syscall(228, id, (long)ts, 0); }
//@ timespec_get : clock_gettime
int clock_gettime(int, void *);
int timespec_get(void *ts, int base) { return base == 1 && clock_gettime(0, ts) == 0 ? base : 0; }
//@ clock : clock_gettime
int clock_gettime(int, void *);
long clock(void) { struct { long s, n; } ts; if (clock_gettime(2, &ts)) return -1; return ts.s * 1000000 + ts.n / 1000; }
//@ difftime : 
double difftime(long a, long b) { return (double)(a - b); }
//@ nanosleep : 
int nanosleep(const void *req, void *rem) { return (int)__syscall(35, (long)req, (long)rem, 0); }
//@ gmtime_r : 
struct tm *gmtime_r(const long *tp, struct tm *o) {
    long t = *tp, days = t / 86400, rem = t % 86400;
    if (rem < 0) { rem += 86400; days--; }
    o->tm_hour = (int)(rem / 3600); o->tm_min = (int)(rem % 3600 / 60); o->tm_sec = (int)(rem % 60);
    long w = (days + 4) % 7; if (w < 0) w += 7; o->tm_wday = (int)w;
    long z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, y = yoe + era * 400, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    int d = (int)(doy - (153 * mp + 2) / 5 + 1), m = (int)(mp < 10 ? mp + 3 : mp - 9);
    if (m <= 2) y++;
    o->tm_year = (int)(y - 1900); o->tm_mon = m - 1; o->tm_mday = d;
    int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    static const int cum[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    o->tm_yday = cum[m - 1] + d - 1 + (leap && m > 2);
    o->tm_isdst = 0; o->tm_gmtoff = 0; o->tm_zone = "UTC";
    return o;
}
//@ gmtime : gmtime_r
struct tm; struct tm *gmtime_r(const long *, struct tm *);
struct tm *gmtime(const long *t) { static struct tm r; return gmtime_r(t, &r); }
//@ localtime_r : gmtime_r
struct tm; struct tm *gmtime_r(const long *, struct tm *);
struct tm *localtime_r(const long *t, struct tm *o) { return gmtime_r(t, o); }
//@ localtime : gmtime
struct tm; struct tm *gmtime(const long *);
struct tm *localtime(const long *t) { return gmtime(t); }
//@ timegm : gmtime_r
struct tm *gmtime_r(const long *, struct tm *);
long timegm(struct tm *tm) {
    long y = tm->tm_year + 1900L, m = tm->tm_mon;
    y += m / 12; m %= 12; if (m < 0) { m += 12; y--; }
    long mm = m + 1; if (mm <= 2) y--;
    long era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400, doy = (153 * (mm > 2 ? mm - 3 : mm + 9) + 2) / 5 + tm->tm_mday - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long days = era * 146097 + doe - 719468;
    long r = ((days * 24 + tm->tm_hour) * 60 + tm->tm_min) * 60 + tm->tm_sec;
    gmtime_r(&r, tm); return r;
}
//@ mktime : timegm
long timegm(struct tm *);
long mktime(struct tm *tm) { return timegm(tm); }
//@ strftime : strlen
static const char *__wd[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
static const char *__mn[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
static size_t __sfmt(char *s, size_t max, size_t n, const char *fmt, const struct tm *tm);
static size_t __sput(char *s, size_t max, size_t n, const char *x) { while (*x) { if (n + 1 < max) s[n] = *x; n++; x++; } return n; }
static size_t __snum(char *s, size_t max, size_t n, int v, int w, char pad) {
    char b[16]; int k = 0; if (v < 0) { n = __sput(s, max, n, "-"); v = -v; }
    do { b[k++] = '0' + v % 10; v /= 10; } while (v);
    while (k < w) b[k++] = pad;
    while (k) { if (n + 1 < max) s[n] = b[k - 1]; n++; k--; }
    return n;
}
static size_t __sfmt(char *s, size_t max, size_t n, const char *fmt, const struct tm *tm) {
    for (; *fmt; fmt++) {
        if (*fmt != '%') { if (n + 1 < max) s[n] = *fmt; n++; continue; }
        char c = *++fmt;
        if (c == 'E' || c == 'O') c = *++fmt;
        switch (c) {
        case 'a': n = __sput(s, max, n, __wd[tm->tm_wday % 7] ), n -= strlen(__wd[tm->tm_wday % 7]) - 3; break;
        case 'A': n = __sput(s, max, n, __wd[tm->tm_wday % 7]); break;
        case 'b': case 'h': n = __sput(s, max, n, __mn[tm->tm_mon % 12]); n -= strlen(__mn[tm->tm_mon % 12]) - 3; break;
        case 'B': n = __sput(s, max, n, __mn[tm->tm_mon % 12]); break;
        case 'c': n = __sfmt(s, max, n, "%a %b %e %H:%M:%S %Y", tm); break;
        case 'C': n = __snum(s, max, n, (tm->tm_year + 1900) / 100, 2, '0'); break;
        case 'd': n = __snum(s, max, n, tm->tm_mday, 2, '0'); break;
        case 'D': n = __sfmt(s, max, n, "%m/%d/%y", tm); break;
        case 'e': n = __snum(s, max, n, tm->tm_mday, 2, ' '); break;
        case 'F': n = __sfmt(s, max, n, "%Y-%m-%d", tm); break;
        case 'H': n = __snum(s, max, n, tm->tm_hour, 2, '0'); break;
        case 'I': n = __snum(s, max, n, tm->tm_hour % 12 ? tm->tm_hour % 12 : 12, 2, '0'); break;
        case 'j': n = __snum(s, max, n, tm->tm_yday + 1, 3, '0'); break;
        case 'm': n = __snum(s, max, n, tm->tm_mon + 1, 2, '0'); break;
        case 'M': n = __snum(s, max, n, tm->tm_min, 2, '0'); break;
        case 'n': n = __sput(s, max, n, "\n"); break;
        case 'p': n = __sput(s, max, n, tm->tm_hour >= 12 ? "PM" : "AM"); break;
        case 'r': n = __sfmt(s, max, n, "%I:%M:%S %p", tm); break;
        case 'R': n = __sfmt(s, max, n, "%H:%M", tm); break;
        case 's': n = __snum(s, max, n, 0, 1, '0'); break;
        case 'S': n = __snum(s, max, n, tm->tm_sec, 2, '0'); break;
        case 't': n = __sput(s, max, n, "\t"); break;
        case 'T': case 'X': n = __sfmt(s, max, n, "%H:%M:%S", tm); break;
        case 'u': n = __snum(s, max, n, tm->tm_wday ? tm->tm_wday : 7, 1, '0'); break;
        case 'w': n = __snum(s, max, n, tm->tm_wday, 1, '0'); break;
        case 'x': n = __sfmt(s, max, n, "%m/%d/%y", tm); break;
        case 'U': n = __snum(s, max, n, (tm->tm_yday + 7 - tm->tm_wday) / 7, 2, '0'); break;
        case 'W': n = __snum(s, max, n, (tm->tm_yday + 7 - (tm->tm_wday + 6) % 7) / 7, 2, '0'); break;
        case 'y': n = __snum(s, max, n, (tm->tm_year + 1900) % 100, 2, '0'); break;
        case 'Y': n = __snum(s, max, n, tm->tm_year + 1900, 1, '0'); break;
        case 'z': n = __sput(s, max, n, "+0000"); break;
        case 'Z': n = __sput(s, max, n, "UTC"); break;
        case '%': n = __sput(s, max, n, "%"); break;
        default: { char b[3] = {'%', c, 0}; n = __sput(s, max, n, b); }
        }
    }
    return n;
}
size_t strftime(char *s, size_t max, const char *fmt, const struct tm *tm) {
    if (!max) return 0;
    size_t n = __sfmt(s, max, 0, fmt, tm);
    if (n >= max) { s[0] = 0; return 0; }
    s[n] = 0; return n;
}
//@ asctime : strftime
struct tm; size_t strftime(char *, size_t, const char *, const struct tm *);
char *asctime(const struct tm *tm) { static char b[32]; strftime(b, sizeof b, "%a %b %e %H:%M:%S %Y\n", tm); return b; }
//@ ctime : asctime gmtime
struct tm; struct tm *gmtime(const long *); char *asctime(const struct tm *);
char *ctime(const long *t) { return asctime(gmtime(t)); }
//@ __stdin : 
FILE __stdin = {0, 0};
//@ __stdout : 
FILE __stdout = {1, 32};
//@ __stderr : 
FILE __stderr = {2, 32};
//@ __fio : write read malloc lseek memcpy
/* FILE flags: 1 eof, 2 error, 4 reading, 8 writing, 16 append, 32 unbuffered output, 64 heap FILE, 128 line/unbuffered input */
static FILE *__open[64];
static int __nopen;
static int __wflush(FILE *f) {
    if (f->wlen > 0) {
        long off = 0;
        while (off < f->wlen) { long r = write(f->fd, f->buf + off, f->wlen - off); if (r <= 0) { f->flags |= 2; f->wlen = 0; return -1; } off += r; }
    }
    f->wlen = 0; return 0;
}
static void __flushall(void) { for (int i = 0; i < __nopen; i++) if (__open[i]) __wflush(__open[i]); }
static int __rfill(FILE *f) {
    if (!f->buf) { f->buf = malloc(4096); if (!f->buf) { f->flags |= 2; return -1; } }
    if (f->flags & 8) { if (__wflush(f)) return -1; f->flags &= ~8; }
    f->flags |= 4;
    long n = read(f->fd, f->buf, (f->flags & 128) ? 1 : 4096);
    if (n < 0) { f->flags |= 2; return -1; }
    if (n == 0) { f->flags |= 1; return -1; }
    f->rpos = 0; f->rlen = (int)n; return 0;
}
static int __rdrop(FILE *f) {   /* forget buffered input: put the OS offset where the program thinks it is */
    if ((f->flags & 4) && f->rlen > f->rpos) lseek(f->fd, f->rpos - f->rlen, 1);
    f->rpos = f->rlen = 0; f->ug = 0; f->flags &= ~4; return 0;
}
//@ fgetc : __fio
int fgetc(FILE *f) {
    if (f->ug) { int c = f->ug - 1; f->ug = 0; return c; }
    if (f->rpos >= f->rlen || !(f->flags & 4)) { if (f->rpos >= f->rlen || !(f->flags & 4)) { f->rpos = f->rlen = 0; if (__rfill(f)) return -1; } }
    return (unsigned char)f->buf[f->rpos++];
}
//@ getc : fgetc
int getc(FILE *f) { return fgetc(f); }
//@ getchar : fgetc __stdin
int getchar(void) { return fgetc(&__stdin); }
//@ ungetc : __fio
int ungetc(int c, FILE *f) { if (c == -1 || f->ug) return -1; f->ug = c + 1; f->flags &= ~1; return c; }
//@ fgets : fgetc
char *fgets(char *buf, int n, FILE *f) {
    int i = 0;
    while (i + 1 < n) { int c = fgetc(f); if (c < 0) break; buf[i++] = c; if (c == '\n') break; }
    if (i == 0) return 0;
    buf[i] = 0;
    return buf;
}
//@ fread : fgetc
size_t fread(void *p, size_t sz, size_t n, FILE *f) {
    size_t total = sz * n, got = 0; char *d = p;
    if (!total) return 0;
    while (got < total) {
        if (f->ug) { d[got++] = f->ug - 1; f->ug = 0; continue; }
        if (f->rpos >= f->rlen || !(f->flags & 4)) { int c = fgetc(f); if (c < 0) break; d[got++] = c; continue; }
        size_t k = f->rlen - f->rpos; if (k > total - got) k = total - got;
        memcpy(d + got, f->buf + f->rpos, k); f->rpos += k; got += k;
    }
    return got / sz;
}
//@ __wr : __fio memcpy
static long __fwr(FILE *f, const char *p, size_t n) {
    if (f->flags & 32) { size_t off = 0; while (off < n) { long r = write(f->fd, p + off, n - off); if (r <= 0) { f->flags |= 2; return off; } off += r; } return n; }
    if (f->flags & 4) __rdrop(f);
    if (!f->buf) { f->buf = malloc(4096); if (!f->buf) { f->flags |= 2; return 0; } }
    f->flags |= 8;
    if (f->flags & 16) lseek(f->fd, 0, 2);
    if (n >= 4096) { if (__wflush(f)) return 0; size_t off = 0; while (off < n) { long r = write(f->fd, p + off, n - off); if (r <= 0) { f->flags |= 2; return off; } off += r; } return n; }
    if (f->wlen + (long)n > 4096 && __wflush(f)) return 0;
    memcpy(f->buf + f->wlen, p, n); f->wlen += (int)n;
    return n;
}
//@ fwrite : __wr
size_t fwrite(const void *p, size_t sz, size_t n, FILE *f) { if (!sz || !n) return 0; return __fwr(f, p, sz * n) / sz; }
//@ fputs : __wr strlen
int fputs(const char *s, FILE *f) { return __fwr(f, s, strlen(s)) == (long)strlen(s) ? 0 : -1; }
//@ fputc : __wr
int fputc(int c, FILE *f) { char ch = c; return __fwr(f, &ch, 1) == 1 ? (unsigned char)c : -1; }
//@ putc : fputc
int putc(int c, FILE *f) { return fputc(c, f); }
//@ putchar : fputc __stdout
int putchar(int c) { return fputc(c, &__stdout); }
//@ puts : fputs fputc __stdout
int puts(const char *s) { fputs(s, &__stdout); return fputc('\n', &__stdout) < 0 ? -1 : 0; }
//@ fflush : __fio
int fflush(FILE *f) { if (!f) { __flushall(); return 0; } return __wflush(f); }
//@ vfprintf : __vfmt __oflush __wr vsnprintf malloc free
int vfprintf(FILE *f, const char *fmt, va_list ap) {
    if (f->flags & 32) { __ofd = f->fd; int r = __vfmt(fmt, ap); __oflush(); __ofd = 1; return r; }
    long ap2[3]; ap2[0] = ((long *)ap)[0]; ap2[1] = ((long *)ap)[1]; ap2[2] = ((long *)ap)[2];
    char small[512];
    int n = vsnprintf(small, sizeof small, fmt, ap);
    if (n < (int)sizeof small) { if (n > 0) __fwr(f, small, n); return n; }
    char *big = malloc(n + 1); if (!big) return -1;
    vsnprintf(big, n + 1, fmt, ap2); __fwr(f, big, n); free(big); return n;
}
//@ fopen : __fio malloc strlen memset atexit __errno_location
FILE *fopen(const char *path, const char *mode) {
    int fl = 0, rd = 0, wr = 0, plus = 0, app = 0;
    for (const char *m = mode; *m; m++) { if (*m == '+') plus = 1; }
    if (mode[0] == 'r') { rd = 1; fl = plus ? 2 : 0; }
    else if (mode[0] == 'w') { wr = 1; fl = (plus ? 2 : 1) | 64 | 512; }
    else if (mode[0] == 'a') { wr = 1; app = 1; fl = (plus ? 2 : 1) | 64 | 1024; }
    else { *__errno_location() = 22; return 0; }
    for (const char *m = mode; *m; m++) if (*m == 'x') fl |= 128;
    int fd = (int)__syscall(2, (long)path, fl, 0666);
    if (fd < 0) { *__errno_location() = (int)-fd; return 0; }
    FILE *f = malloc(sizeof(FILE)); if (!f) return 0;
    memset(f, 0, sizeof *f); f->fd = fd; f->flags = 64 | (app ? 16 : 0);
    for (int i = 0; i < 64; i++) if (!__open[i]) { __open[i] = f; if (i >= __nopen) __nopen = i + 1; break; }
    __flushhook = __flushall;
    return f;
}
//@ fdopen : fopen memset
FILE *fdopen(int fd, const char *mode) {
    FILE *f = malloc(sizeof(FILE)); if (!f) return 0;
    memset(f, 0, sizeof *f); f->fd = fd; f->flags = 64 | (mode[0] == 'a' ? 16 : 0);
    for (int i = 0; i < 64; i++) if (!__open[i]) { __open[i] = f; if (i >= __nopen) __nopen = i + 1; break; }
    __flushhook = __flushall;
    return f;
}
//@ fclose : fopen free
int fclose(FILE *f) {
    int r = __wflush(f);
    if (f->fd > 2 || (f->flags & 64)) { if (__syscall(3, f->fd, 0, 0) < 0) r = -1; }
    for (int i = 0; i < __nopen; i++) if (__open[i] == f) __open[i] = 0;
    if (f->buf) free(f->buf);
    if (f->flags & 64) free(f);
    return r;
}
//@ freopen : fclose fopen
FILE *freopen(const char *path, const char *mode, FILE *f) {
    FILE *n = fopen(path, mode); if (!n) { fclose(f); return 0; }
    __wflush(f); __syscall(33, n->fd, f->fd, 0);   /* dup2 onto the old descriptor */
    __syscall(3, n->fd, 0, 0); n->fd = f->fd;
    f->flags = (f->flags & 32 ? 0 : 0) | (n->flags & ~64) | (f->flags & 64); f->ug = 0; f->rpos = f->rlen = f->wlen = 0;
    for (int i = 0; i < __nopen; i++) if (__open[i] == n) __open[i] = 0;
    free(n); return f;
}
//@ fseek : __fio
int fseek(FILE *f, long off, int whence) {
    if (__wflush(f)) return -1;
    if (whence == 1 && (f->flags & 4)) off -= f->rlen - f->rpos + (f->ug ? 1 : 0);
    f->rpos = f->rlen = 0; f->ug = 0; f->flags &= ~(1 | 4 | 8);
    long r = lseek(f->fd, off, whence);
    return r < 0 ? -1 : 0;
}
//@ ftell : __fio
long ftell(FILE *f) {
    long r = lseek(f->fd, 0, 1);
    if (r < 0) return -1;
    if (f->flags & 8) return r + f->wlen;
    if (f->flags & 4) r -= f->rlen - f->rpos;
    if (f->ug) r--;
    return r;
}
//@ rewind : fseek
void rewind(FILE *f) { fseek(f, 0, 0); f->flags &= ~2; }
//@ fgetpos : ftell
int fgetpos(FILE *f, long *pos) { long r = ftell(f); if (r < 0) return -1; *pos = r; return 0; }
//@ fsetpos : fseek
int fsetpos(FILE *f, const long *pos) { return fseek(f, *pos, 0); }
//@ feof : 
int feof(FILE *f) { return (f->flags & 1) != 0; }
//@ ferror : 
int ferror(FILE *f) { return (f->flags & 2) != 0; }
//@ clearerr : 
void clearerr(FILE *f) { f->flags &= ~3; }
//@ fileno : 
int fileno(FILE *f) { return f->fd; }
//@ setvbuf : 
int setvbuf(FILE *f, char *buf, int mode, size_t size) { if (mode == 2) f->flags |= 32 | 128; return 0; }
//@ setbuf : setvbuf
int setvbuf(FILE *, char *, int, size_t);
void setbuf(FILE *f, char *buf) { setvbuf(f, buf, buf ? 0 : 2, 4096); }
//@ remove : __errno_location
int remove(const char *p) { long r = __syscall(87, (long)p, 0, 0); if (r < 0) r = __syscall(84, (long)p, 0, 0); if (r < 0) { *__errno_location() = (int)-r; return -1; } return 0; }
//@ rename : __errno_location
int rename(const char *a, const char *b) { long r = __syscall(82, (long)a, (long)b, 0); if (r < 0) { *__errno_location() = (int)-r; return -1; } return 0; }
//@ perror : fprintf __stderr strerror __errno_location
char *strerror(int);
void perror(const char *s) { if (s && *s) fprintf(&__stderr, "%s: %s\n", s, strerror(*__errno_location())); else fprintf(&__stderr, "%s\n", strerror(*__errno_location())); }
//@ tmpnam : 
char *tmpnam(char *s) { static char b[32]; static int n; char *p = s ? s : b; int v = n++ + (int)(__syscall(39, 0, 0, 0) & 0xffff) * 1000; char t[12]; int k = 0; do { t[k++] = '0' + v % 10; v /= 10; } while (v); const char *pre = "/tmp/lpcc_"; int i = 0; while (*pre) p[i++] = *pre++; while (k) p[i++] = t[--k]; p[i] = 0; return p; }
//@ tmpfile : fopen tmpnam remove
FILE *fopen(const char *, const char *); char *tmpnam(char *); int remove(const char *);
FILE *tmpfile(void) { char n[32]; tmpnam(n); FILE *f = fopen(n, "w+"); if (f) remove(n); return f; }
//@ getdelim : fgetc realloc
void *realloc(void *, size_t);
ssize_t getdelim(char **line, size_t *cap, int delim, FILE *f) {
    if (!*line || !*cap) { *cap = 120; *line = malloc(*cap); if (!*line) return -1; }
    size_t n = 0;
    for (;;) {
        int c = fgetc(f);
        if (c < 0) { if (n == 0) return -1; break; }
        if (n + 2 > *cap) { *cap *= 2; char *t = realloc(*line, *cap); if (!t) return -1; *line = t; }
        (*line)[n++] = c;
        if (c == delim) break;
    }
    (*line)[n] = 0; return n;
}
//@ getline : getdelim
ssize_t getdelim(char **, size_t *, int, FILE *);
ssize_t getline(char **line, size_t *cap, FILE *f) { return getdelim(line, cap, '\n', f); }
//@ open : __errno_location
int open(const char *path, int flags, ...) {
    va_list ap; va_start(ap, flags); int mode = va_arg(ap, int);
    long r = __syscall(2, (long)path, flags, mode);
    if (r < 0) { *__errno_location() = (int)-r; return -1; } return (int)r;
}
//@ close : 
int close(int fd) { return (int)__syscall(3, fd, 0, 0); }
//@ lseek : 
long lseek(int fd, long off, int wh) { return __syscall(8, fd, off, wh); }
//@ unlink : 
int unlink(const char *p) { return (int)__syscall(87, (long)p, 0, 0); }
//@ access : 
int access(const char *p, int m) { return (int)__syscall(21, (long)p, m, 0); }
//@ getpid : 
int getpid(void) { return (int)__syscall(39, 0, 0, 0); }
//@ isatty : 
int isatty(int fd) { char t[64]; return __syscall(16, fd, 0x5401, (long)t) == 0; }
//@ dup : 
int dup(int fd) { return (int)__syscall(32, fd, 0, 0); }
//@ dup2 : 
int dup2(int a, int b) { return (int)__syscall(33, a, b, 0); }
//@ getcwd : 
char *getcwd(char *b, size_t n) { return __syscall(79, (long)b, n, 0) < 0 ? 0 : b; }
//@ chdir : 
int chdir(const char *p) { return (int)__syscall(80, (long)p, 0, 0); }
//@ __vscan : strtod strtoull isspace isdigit isalpha fgetc ungetc
/* src: kind 0 = string (p), 1 = FILE */
struct __sc { const char *p; FILE *f; int kind; int nread; int pk; };
static int __sg(struct __sc *s) {
    int c;
    if (s->pk >= 0) { c = s->pk; s->pk = -1; s->nread++; return c; }
    if (s->kind == 0) { if (!*s->p) return -1; c = (unsigned char)*s->p++; }
    else { c = fgetc(s->f); if (c < 0) return -1; }
    s->nread++; return c;
}
static void __su(struct __sc *s, int c) {
    if (c < 0) return;
    s->nread--; if (s->kind == 0) s->p--; else ungetc(c, s->f);
}
static int __vscan(struct __sc *s, const char *fmt, va_list ap) {
    int done = 0;
    s->pk = -1;
    while (*fmt) {
        if (isspace((unsigned char)*fmt)) { int c; while ((c = __sg(s)) >= 0 && isspace(c)) ; __su(s, c); fmt++; continue; }
        if (*fmt != '%') { int c = __sg(s); if (c != (unsigned char)*fmt) { __su(s, c); return done ? done : (c < 0 ? -1 : 0); } fmt++; continue; }
        fmt++;
        int supp = 0, width = 0, lng = 0, hh = 0, c;
        if (*fmt == '*') { supp = 1; fmt++; }
        while (isdigit(*fmt)) { width = width * 10 + *fmt - '0'; fmt++; }
        for (;;) {
            if (*fmt == 'l') lng++; else if (*fmt == 'h') hh++; else if (*fmt == 'z' || *fmt == 'j' || *fmt == 't') lng = 2; else if (*fmt == 'L') lng = 2; else break;
            fmt++;
        }
        char cv = *fmt++;
        if (!cv) break;
        if (cv == '%') { c = __sg(s); if (c != '%') { __su(s, c); return done; } continue; }
        if (cv == 'n') { if (!supp) { int *q = va_arg(ap, int *); *q = s->nread; } continue; }
        if (cv != 'c' && cv != '[') { while ((c = __sg(s)) >= 0 && isspace(c)) ; __su(s, c); }
        if (width == 0) width = 1 << 30;
        char buf[400]; int n = 0;
        if (cv == 'c') {
            if (width == 1 << 30) width = 1;
            char *q = supp ? 0 : va_arg(ap, char *); int k = 0;
            while (k < width && (c = __sg(s)) >= 0) { if (q) q[k] = c; k++; }
            if (k < width) { if (k == 0) return done ? done : -1; }
            if (!supp) done++;
            continue;
        }
        if (cv == 's' || cv == '[') {
            int neg = 0, set[256];
            for (int i = 0; i < 256; i++) set[i] = 0;
            if (cv == '[') {
                if (*fmt == '^') { neg = 1; fmt++; }
                if (*fmt == ']') { set[']'] = 1; fmt++; }
                while (*fmt && *fmt != ']') {
                    if (fmt[1] == '-' && fmt[2] && fmt[2] != ']') { for (int ch = (unsigned char)fmt[0]; ch <= (unsigned char)fmt[2]; ch++) set[ch] = 1; fmt += 3; }
                    else set[(unsigned char)*fmt++] = 1;
                }
                if (*fmt == ']') fmt++;
            }
            char *q = supp ? 0 : va_arg(ap, char *); int k = 0;
            while (k < width && (c = __sg(s)) >= 0) {
                int ok = cv == 's' ? !isspace(c) : (set[c] != neg);
                if (!ok) { __su(s, c); break; }
                if (q) q[k] = c; k++;
            }
            if (k == 0) return done ? done : (s->pk < 0 && s->kind == 0 && !*s->p ? -1 : 0);
            if (q) q[k] = 0;
            if (!supp) done++;
            continue;
        }
        if (cv == 'f' || cv == 'e' || cv == 'g' || cv == 'E' || cv == 'G' || cv == 'a' || cv == 'A') {
            int state = 0;
            c = __sg(s);
            if (c == '+' || c == '-') { buf[n++] = c; width--; c = __sg(s); }
            int digits = 0, dot = 0, ex = 0;
            for (;;) {
                if (c < 0 || n > 380 || width <= 0) break;
                if (isdigit(c)) { digits = 1; }
                else if (c == '.' && !dot && !ex) dot = 1;
                else if ((c == 'e' || c == 'E') && digits && !ex) { ex = 1; buf[n++] = c; width--; c = __sg(s); if (c == '+' || c == '-') { buf[n++] = c; width--; c = __sg(s); } continue; }
                else if (!digits && (c == 'i' || c == 'I' || c == 'n' || c == 'N' || c == 'a' || c == 'A' || c == 'f' || c == 'F' || c == 't' || c == 'y' || c == 'Y') ) digits = 2;
                else if (digits == 2 && isalpha(c)) ;
                else if ((digits == 0) && (c == 'x' || c == 'X')) ;
                else break;
                buf[n++] = c; width--; c = __sg(s);
            }
            __su(s, c);
            buf[n] = 0;
            if (!digits) return done ? done : (c < 0 && n == 0 ? -1 : 0);
            char *e; double d = strtod(buf, &e);
            if (!supp) { if (lng) *va_arg(ap, double *) = d; else *va_arg(ap, float *) = (float)d; done++; }
            continue;
        }
        if (cv == 'd' || cv == 'i' || cv == 'u' || cv == 'x' || cv == 'X' || cv == 'o' || cv == 'p') {
            int base = cv == 'd' || cv == 'u' ? 10 : cv == 'o' ? 8 : cv == 'i' ? 0 : 16;
            c = __sg(s);
            if (c == '+' || c == '-') { buf[n++] = c; width--; c = __sg(s); }
            int digs = 0;
            if (c == '0' && width > 1 && (base == 0 || base == 16)) {
                buf[n++] = c; width--; c = __sg(s); digs = 1;
                if ((c == 'x' || c == 'X') && width > 1 && (base == 0 || base == 16)) { buf[n++] = c; width--; c = __sg(s); base = 16; digs = 0; }
                else if (base == 0) base = 8;
            }
            if (base == 0) base = 10;
            while (c >= 0 && width > 0 && n < 390) {
                int dv = isdigit(c) ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 99;
                if (dv >= base) break;
                buf[n++] = c; width--; digs = 1; c = __sg(s);
            }
            __su(s, c);
            buf[n] = 0;
            if (!digs) return done ? done : (c < 0 ? -1 : 0);
            char *e; unsigned long v = strtoull(buf, &e, base);
            if (!supp) {
                if (cv == 'p') *va_arg(ap, void **) = (void *)v;
                else if (lng) *va_arg(ap, long *) = (long)v;
                else if (hh == 1) *va_arg(ap, short *) = (short)v;
                else if (hh >= 2) *va_arg(ap, char *) = (char)v;
                else *va_arg(ap, int *) = (int)v;
                done++;
            }
            continue;
        }
        return done;
    }
    return done;
}
//@ vsscanf : __vscan
int vsscanf(const char *str, const char *fmt, va_list ap) { struct __sc s; s.p = str; s.f = 0; s.kind = 0; s.nread = 0; return __vscan(&s, fmt, ap); }
//@ sscanf : vsscanf
int sscanf(const char *str, const char *fmt, ...) { va_list ap; va_start(ap, fmt); return vsscanf(str, fmt, ap); }
//@ vfscanf : __vscan
int vfscanf(FILE *f, const char *fmt, va_list ap) { struct __sc s; s.p = 0; s.f = f; s.kind = 1; s.nread = 0; return __vscan(&s, fmt, ap); }
//@ fscanf : vfscanf
int fscanf(FILE *f, const char *fmt, ...) { va_list ap; va_start(ap, fmt); return vfscanf(f, fmt, ap); }
//@ vscanf : vfscanf __stdin
int vscanf(const char *fmt, va_list ap) { return vfscanf(&__stdin, fmt, ap); }
//@ scanf : vscanf
int scanf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); return vscanf(fmt, ap); }
//@ sigaction : __errno_location __syscall6
void __sigreturn(void);
int sigaction(int sig, const struct sigaction *act, struct sigaction *old) {
    struct { void *h; unsigned long fl; void *rest; unsigned long mask; } ks, ko;
    if (act) { ks.h = (void *)act->sa_handler; ks.fl = act->sa_flags | 0x04000000; ks.rest = (void *)__sigreturn; ks.mask = act->sa_mask.__bits[0]; }
    long r = __syscall6(13, sig, act ? (long)&ks : 0, old ? (long)&ko : 0, 8, 0, 0);
    if (r < 0) { *__errno_location() = (int)-r; return -1; }
    if (old) { old->sa_handler = (sighandler_t)ko.h; old->sa_flags = (int)ko.fl; old->sa_mask.__bits[0] = ko.mask; old->sa_restorer = 0; }
    return 0;
}
//@ signal : sigaction memset
int sigaction(int, const struct sigaction *, struct sigaction *);
sighandler_t signal(int sig, sighandler_t h) {
    struct sigaction a, o; memset(&a, 0, sizeof a); a.sa_handler = h; a.sa_flags = 0x10000000;
    if (sigaction(sig, &a, &o)) return (sighandler_t)-1;
    return o.sa_handler;
}
//@ kill : 
int kill(int pid, int sig) { return (int)__syscall(62, pid, sig, 0); }
//@ raise : kill getpid
int kill(int, int); int getpid(void);
int raise(int sig) { return kill(getpid(), sig); }
//@ alarm : 
unsigned int alarm(unsigned int s) { long v[4] = {0, 0, s, 0}, o[4]; __syscall(38, 0, (long)v, (long)o); return (unsigned)o[2]; }
//@ sigemptyset : memset
int sigemptyset(sigset_t *s) { memset(s, 0, sizeof *s); return 0; }
//@ sigfillset : memset
int sigfillset(sigset_t *s) { memset(s, 0xff, sizeof *s); return 0; }
//@ sigaddset : 
int sigaddset(sigset_t *s, int n) { s->__bits[(n - 1) / 64] |= 1UL << ((n - 1) % 64); return 0; }
//@ sigdelset : 
int sigdelset(sigset_t *s, int n) { s->__bits[(n - 1) / 64] &= ~(1UL << ((n - 1) % 64)); return 0; }
//@ sigismember : 
int sigismember(const sigset_t *s, int n) { return (s->__bits[(n - 1) / 64] >> ((n - 1) % 64)) & 1; }
//@ __a_load : 
long __a_load(const void *p, int size) {
    switch (size) { case 1: return *(volatile unsigned char *)p; case 2: return *(volatile unsigned short *)p; case 4: return *(volatile unsigned int *)p; default: return *(volatile long *)p; }
}
//@ __a_rmw : __a_load
long __cas1(void *, long, long); long __cas2(void *, long, long); long __cas4(void *, long, long); long __cas8(void *, long, long);
static long __acas(void *p, long e, long d, int size) { switch (size) { case 1: return __cas1(p, e, d); case 2: return __cas2(p, e, d); case 4: return __cas4(p, e, d); default: return __cas8(p, e, d); } }
long __a_rmw(int op, void *p, long v, int size) {
    long mask = size == 8 ? -1L : (1L << (size * 8)) - 1, old = __a_load(p, size);
    for (;;) {
        long nw;
        switch (op) { case 0: nw = v; break; case 1: nw = old + v; break; case 2: nw = old - v; break; case 3: nw = old | v; break; case 4: nw = old ^ v; break; default: nw = old & v; }
        long r = __acas(p, old, nw & mask, size);
        if (r == old) return old;
        old = r;
    }
}
//@ __a_cmpxchg : __a_rmw
long __cas1(void *, long, long); long __cas2(void *, long, long); long __cas4(void *, long, long); long __cas8(void *, long, long);
int __a_cmpxchg(void *p, void *expected, long desired, int size) {
    long mask = size == 8 ? -1L : (1L << (size * 8)) - 1, e = __a_load(expected, size), r;
    switch (size) { case 1: r = __cas1(p, e, desired & mask); break; case 2: r = __cas2(p, e, desired & mask); break; case 4: r = __cas4(p, e, desired & mask); break; default: r = __cas8(p, e, desired); }
    if (r == e) return 1;
    switch (size) { case 1: *(char *)expected = (char)r; break; case 2: *(short *)expected = (short)r; break; case 4: *(int *)expected = (int)r; break; default: *(long *)expected = r; }
    return 0;
}
//@ __thr : __a_rmw malloc free memset
long __clone(void *fn, void *stack_top, void *arg, int *tid);
long __cas4(void *, long, long);
struct __th { int tid; int pad; int (*fn)(void *); void *arg; int res; int done; char *stack; long ssz; void *tss[16]; };
static struct __th *__thl[256];
static struct __th __main_th;
static int __futex(int *u, int op, int val, const void *ts) { return (int)__syscall6(202, (long)u, op, val, (long)ts, 0, 0); }
static int __gettid(void) { return (int)__syscall(186, 0, 0, 0); }
static struct __th *__self(void) {
    int t = __gettid();
    for (int i = 0; i < 256; i++) if (__thl[i] && __thl[i]->tid == t) return __thl[i];
    if (!__main_th.tid) __main_th.tid = t;
    return &__main_th;
}
static int __tstart(void *a) { struct __th *t = a; t->res = t->fn(t->arg); return t->res; }
//@ thrd_create : __thr
int thrd_create(unsigned long *out, int (*fn)(void *), void *arg) {
    struct __th *t = malloc(sizeof *t); if (!t) return 3;
    memset(t, 0, sizeof *t); t->fn = fn; t->arg = arg; t->tid = 1;
    t->ssz = 1 << 20;
    t->stack = (char *)__syscall6(9, 0, t->ssz, 3, 0x22, -1, 0);
    if ((long)t->stack < 0 && (long)t->stack > -4096) { free(t); return 3; }
    for (int i = 0; i < 256; i++) if (!__thl[i]) { __thl[i] = t; break; }
    long r = __clone((void *)__tstart, t->stack + t->ssz, t, &t->tid);
    if (r < 0) { free(t); return 2; }
    *out = (unsigned long)t;
    return 0;
}
//@ thrd_join : __thr
int thrd_join(unsigned long th, int *res) {
    struct __th *t = (struct __th *)th;
    int v;
    while ((v = *(volatile int *)&t->tid) != 0) __futex(&t->tid, 0, v, 0);
    if (res) *res = t->res;
    __syscall(11, (long)t->stack, t->ssz, 0);
    for (int i = 0; i < 256; i++) if (__thl[i] == t) __thl[i] = 0;
    free(t); return 0;
}
//@ thrd_detach : __thr
int thrd_detach(unsigned long th) { return 0; }
//@ thrd_current : __thr
unsigned long thrd_current(void) { return (unsigned long)__self(); }
//@ thrd_equal : 
int thrd_equal(unsigned long a, unsigned long b) { return a == b; }
//@ thrd_exit : __thr
void thrd_exit(int res) { struct __th *t = __self(); t->res = res; __syscall(60, res, 0, 0); for (;;) ; }
//@ thrd_yield : 
void thrd_yield(void) { __syscall(24, 0, 0, 0); }
//@ thrd_sleep : 
int thrd_sleep(const struct timespec *d, struct timespec *rem) { return (int)__syscall(35, (long)d, (long)rem, 0); }
//@ mtx_init : 
int mtx_init(mtx_t *m, int type) { m->__s = 0; m->__t = type; m->__owner = 0; m->__cnt = 0; return 0; }
//@ mtx_lock : __thr
int mtx_lock(mtx_t *m) {
    int me = __gettid();
    if ((m->__t & 1) && m->__owner == me) { m->__cnt++; return 0; }
    for (;;) {
        long old = __cas4(&m->__s, 0, 1);
        if (old == 0) break;
        if (old == 1) __cas4(&m->__s, 1, 2);
        __futex(&m->__s, 128, 2, 0);
    }
    m->__owner = me; m->__cnt = 1; return 0;
}
//@ mtx_trylock : __thr
int mtx_trylock(mtx_t *m) {
    int me = __gettid();
    if ((m->__t & 1) && m->__owner == me) { m->__cnt++; return 0; }
    if (__cas4(&m->__s, 0, 1) != 0) return 1;
    m->__owner = me; m->__cnt = 1; return 0;
}
//@ mtx_timedlock : mtx_lock
int mtx_lock(mtx_t *);
int mtx_timedlock(mtx_t *m, const struct timespec *ts) { return mtx_lock(m); }
//@ mtx_unlock : __thr
int mtx_unlock(mtx_t *m) {
    if (--m->__cnt > 0) return 0;
    m->__owner = 0;
    long old = __cas4(&m->__s, 1, 0);
    if (old != 1) { *(volatile int *)&m->__s = 0; __cas4(&m->__s, 0, 0); __futex(&m->__s, 129, 1, 0); }
    return 0;
}
//@ mtx_destroy : 
void mtx_destroy(mtx_t *m) { }
//@ cnd_init : 
int cnd_init(cnd_t *c) { c->__seq = 0; return 0; }
//@ cnd_destroy : 
void cnd_destroy(cnd_t *c) { }
//@ cnd_signal : __thr
int cnd_signal(cnd_t *c) { __a_rmw(1, &c->__seq, 1, 4); __futex(&c->__seq, 129, 1, 0); return 0; }
//@ cnd_broadcast : __thr
int cnd_broadcast(cnd_t *c) { __a_rmw(1, &c->__seq, 1, 4); __futex(&c->__seq, 129, 0x7fffffff, 0); return 0; }
//@ cnd_wait : mtx_lock mtx_unlock
int mtx_lock(mtx_t *); int mtx_unlock(mtx_t *);
int cnd_wait(cnd_t *c, mtx_t *m) {
    int seq = *(volatile int *)&c->__seq;
    mtx_unlock(m);
    __syscall6(202, (long)&c->__seq, 128, seq, 0, 0, 0);
    return mtx_lock(m);
}
//@ cnd_timedwait : cnd_wait
int cnd_wait(cnd_t *, mtx_t *);
int cnd_timedwait(cnd_t *c, mtx_t *m, const struct timespec *ts) { return cnd_wait(c, m); }
//@ call_once : __thr
void call_once(int *f, void (*fn)(void)) {
    if (*(volatile int *)f == 2) return;
    if (__cas4(f, 0, 1) == 0) { fn(); *(volatile int *)f = 2; __futex(f, 129, 0x7fffffff, 0); return; }
    while (*(volatile int *)f != 2) __futex(f, 128, 1, 0);
}
//@ tss_create : 
static int __tssn;
int tss_create(int *k, void (*d)(void *)) { if (__tssn >= 16) return 2; *k = __tssn++; return 0; }
//@ tss_delete : 
void tss_delete(int k) { }
//@ tss_get : __thr
void *tss_get(int k) { return __self()->tss[k & 15]; }
//@ tss_set : __thr
int tss_set(int k, void *v) { __self()->tss[k & 15] = v; return 0; }
//@ wcslen : 
size_t wcslen(const wchar_t *s) { const wchar_t *p = s; while (*p) p++; return p - s; }
//@ wcscpy : 
wchar_t *wcscpy(wchar_t *d, const wchar_t *s) { wchar_t *r = d; while ((*d++ = *s++)) ; return r; }
//@ wcsncpy : 
wchar_t *wcsncpy(wchar_t *d, const wchar_t *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
//@ wcscat : wcslen
size_t wcslen(const wchar_t *);
wchar_t *wcscat(wchar_t *d, const wchar_t *s) { wchar_t *e = d + wcslen(d); while ((*e++ = *s++)) ; return d; }
//@ wcsncat : wcslen
size_t wcslen(const wchar_t *);
wchar_t *wcsncat(wchar_t *d, const wchar_t *s, size_t n) { wchar_t *e = d + wcslen(d); while (n-- && *s) *e++ = *s++; *e = 0; return d; }
//@ wcscmp : 
int wcscmp(const wchar_t *a, const wchar_t *b) { while (*a && *a == *b) { a++; b++; } return *a < *b ? -1 : *a > *b; }
//@ wcsncmp : 
int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n) { while (n && *a && *a == *b) { a++; b++; n--; } return n == 0 ? 0 : (*a < *b ? -1 : *a > *b); }
//@ wcschr : 
wchar_t *wcschr(const wchar_t *s, wchar_t c) { for (;; s++) { if (*s == c) return (wchar_t *)s; if (!*s) return 0; } }
//@ wcsrchr : 
wchar_t *wcsrchr(const wchar_t *s, wchar_t c) { const wchar_t *r = 0; for (;; s++) { if (*s == c) r = s; if (!*s) return (wchar_t *)r; } }
//@ wcsstr : 
wchar_t *wcsstr(const wchar_t *h, const wchar_t *n) {
    if (!*n) return (wchar_t *)h;
    for (; *h; h++) { const wchar_t *a = h, *b = n; while (*a && *b && *a == *b) { a++; b++; } if (!*b) return (wchar_t *)h; }
    return 0;
}
//@ wmemcpy : 
wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n) { for (size_t i = 0; i < n; i++) d[i] = s[i]; return d; }
//@ wmemmove : 
wchar_t *wmemmove(wchar_t *d, const wchar_t *s, size_t n) { if (d < s) for (size_t i = 0; i < n; i++) d[i] = s[i]; else for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1]; return d; }
//@ wmemset : 
wchar_t *wmemset(wchar_t *d, wchar_t c, size_t n) { for (size_t i = 0; i < n; i++) d[i] = c; return d; }
//@ wmemcmp : 
int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n) { for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1; return 0; }
//@ wmemchr : 
wchar_t *wmemchr(const wchar_t *s, wchar_t c, size_t n) { for (size_t i = 0; i < n; i++) if (s[i] == c) return (wchar_t *)(s + i); return 0; }
//@ wcsdup : wcslen malloc
size_t wcslen(const wchar_t *);
wchar_t *wcsdup(const wchar_t *s) { size_t n = wcslen(s) + 1; wchar_t *d = malloc(n * sizeof(wchar_t)); if (d) for (size_t i = 0; i < n; i++) d[i] = s[i]; return d; }
//@ __w2n : 
static int __w2n(const wchar_t *s, char *b, int cap) { int i = 0; while (s[i] && i < cap - 1) { b[i] = s[i] < 128 ? (char)s[i] : '?'; i++; } b[i] = 0; return i; }
//@ wcstol : __w2n strtol
long strtol(const char *, char **, int);
static int __w2n(const wchar_t *, char *, int);
long wcstol(const wchar_t *s, wchar_t **end, int base) { char b[128]; __w2n(s, b, 128); char *e; long v = strtol(b, &e, base); if (end) *end = (wchar_t *)s + (e - b); return v; }
//@ wcstoul : __w2n strtoul
unsigned long strtoul(const char *, char **, int);
static int __w2n(const wchar_t *, char *, int);
unsigned long wcstoul(const wchar_t *s, wchar_t **end, int base) { char b[128]; __w2n(s, b, 128); char *e; unsigned long v = strtoul(b, &e, base); if (end) *end = (wchar_t *)s + (e - b); return v; }
//@ wcstod : __w2n strtod
static int __w2n(const wchar_t *, char *, int);
double wcstod(const wchar_t *s, wchar_t **end) { char b[400]; __w2n(s, b, 400); char *e; double v = strtod(b, &e); if (end) *end = (wchar_t *)s + (e - b); return v; }
//@ btowc : 
wint_t btowc(int c) { return c >= 0 && c < 128 ? (wint_t)c : 0xffffffffu; }
//@ wctob : 
int wctob(wint_t c) { return c < 128 ? (int)c : -1; }
//@ mbsinit : 
int mbsinit(const mbstate_t *ps) { return !ps || ps->__n == 0; }
//@ mbrtowc : __errno_location
size_t mbrtowc(wchar_t *pw, const char *s, size_t n, mbstate_t *ps) {
    if (!s) return 0;
    if (n == 0) return (size_t)-2;
    unsigned char c = *s; int l = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 0;
    if (l == 0) { *__errno_location() = 84; return (size_t)-1; }
    if ((size_t)l > n) return (size_t)-2;
    int v = l == 1 ? c : l == 2 ? c & 0x1F : l == 3 ? c & 0x0F : c & 7;
    for (int i = 1; i < l; i++) { if ((s[i] & 0xC0) != 0x80) { *__errno_location() = 84; return (size_t)-1; } v = (v << 6) | (s[i] & 0x3F); }
    if (pw) *pw = v;
    return v == 0 ? 0 : l;
}
//@ mbrlen : mbrtowc
size_t mbrtowc(wchar_t *, const char *, size_t, mbstate_t *);
size_t mbrlen(const char *s, size_t n, mbstate_t *ps) { return mbrtowc(0, s, n, ps); }
//@ wcrtomb : __errno_location
size_t wcrtomb(char *s, wchar_t w, mbstate_t *ps) {
    if (!s) return 1;
    unsigned v = (unsigned)w;
    if (v < 0x80) { s[0] = (char)v; return 1; }
    if (v < 0x800) { s[0] = 0xC0 | (v >> 6); s[1] = 0x80 | (v & 63); return 2; }
    if (v < 0x10000) { s[0] = 0xE0 | (v >> 12); s[1] = 0x80 | ((v >> 6) & 63); s[2] = 0x80 | (v & 63); return 3; }
    if (v < 0x110000) { s[0] = 0xF0 | (v >> 18); s[1] = 0x80 | ((v >> 12) & 63); s[2] = 0x80 | ((v >> 6) & 63); s[3] = 0x80 | (v & 63); return 4; }
    *__errno_location() = 84; return (size_t)-1;
}
//@ mbsrtowcs : mbrtowc
size_t mbrtowc(wchar_t *, const char *, size_t, mbstate_t *);
size_t mbsrtowcs(wchar_t *d, const char **src, size_t n, mbstate_t *ps) {
    const char *s = *src; size_t k = 0;
    for (;;) {
        wchar_t w; size_t l = mbrtowc(&w, s, 4, ps);
        if (l == (size_t)-1 || l == (size_t)-2) return (size_t)-1;
        if (d) { if (k >= n) break; d[k] = w; }
        if (w == 0) { if (d) *src = 0; return k; }
        k++; s += l;
        if (d && k >= n) break;
    }
    *src = s; return k;
}
//@ wcsrtombs : wcrtomb
size_t wcrtomb(char *, wchar_t, mbstate_t *);
size_t wcsrtombs(char *d, const wchar_t **src, size_t n, mbstate_t *ps) {
    const wchar_t *s = *src; size_t k = 0; char b[4];
    for (;;) {
        size_t l = wcrtomb(b, *s, ps);
        if (l == (size_t)-1) return (size_t)-1;
        if (d) { if (k + l > n) break; for (size_t i = 0; i < l; i++) d[k + i] = b[i]; }
        if (*s == 0) { if (d) *src = 0; return k; }
        k += l; s++;
    }
    *src = s; return k;
}
//@ fputwc : wcrtomb fwrite
size_t wcrtomb(char *, wchar_t, mbstate_t *);
wint_t fputwc(wchar_t c, FILE *f) { char b[4]; size_t l = wcrtomb(b, c, 0); if (l == (size_t)-1) return 0xffffffffu; fwrite(b, 1, l, f); return c; }
//@ putwchar : fputwc __stdout
wint_t fputwc(wchar_t, FILE *);
wint_t putwchar(wchar_t c) { return fputwc(c, &__stdout); }
//@ fputws : fputwc
wint_t fputwc(wchar_t, FILE *);
int fputws(const wchar_t *s, FILE *f) { while (*s) if (fputwc(*s++, f) == 0xffffffffu) return -1; return 0; }
//@ fgetwc : fgetc
wint_t fgetwc(FILE *f) {
    int c = fgetc(f); if (c < 0) return 0xffffffffu;
    if (c < 0x80) return c;
    int l = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1, v = l == 3 ? c & 7 : l == 2 ? c & 15 : c & 31;
    while (l--) { int d = fgetc(f); if (d < 0) return 0xffffffffu; v = (v << 6) | (d & 63); }
    return v;
}
//@ getwchar : fgetwc __stdin
wint_t fgetwc(FILE *);
wint_t getwchar(void) { return fgetwc(&__stdin); }
//@ iswalpha : 
int iswalpha(wint_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c != 0xD7 && c != 0xF7 && c < 0x2000) || (c >= 0x3040 && c < 0xA000) || (c >= 0xAC00 && c < 0xD7A4); }
//@ iswdigit : 
int iswdigit(wint_t c) { return c >= '0' && c <= '9'; }
//@ iswalnum : iswalpha iswdigit
int iswalpha(wint_t); int iswdigit(wint_t);
int iswalnum(wint_t c) { return iswalpha(c) || iswdigit(c); }
//@ iswspace : 
int iswspace(wint_t c) { return c == ' ' || (c >= 9 && c <= 13) || c == 0x3000 || c == 0x2028 || c == 0x2029 || c == 0x85 || c == 0xA0 ? c != 0xA0 && c != 0x85 : 0; }
//@ iswupper : 
int iswupper(wint_t c) { return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7); }
//@ iswlower : 
int iswlower(wint_t c) { return (c >= 'a' && c <= 'z') || (c >= 0xDF && c <= 0xFF && c != 0xF7); }
//@ iswpunct : iswalnum
int iswalnum(wint_t);
int iswpunct(wint_t c) { return c > 32 && c < 0x7f ? !iswalnum(c) : (c >= 0xA1 && c <= 0xBF) || c == 0xD7 || c == 0xF7 || (c >= 0x2010 && c <= 0x206F); }
//@ iswprint : 
int iswprint(wint_t c) { return c >= 32 && c != 0x7f && !(c >= 0x80 && c < 0xA0); }
//@ iswgraph : iswprint
int iswprint(wint_t);
int iswgraph(wint_t c) { return iswprint(c) && c != ' '; }
//@ iswcntrl : 
int iswcntrl(wint_t c) { return c < 32 || c == 0x7f || (c >= 0x80 && c < 0xA0); }
//@ iswxdigit : 
int iswxdigit(wint_t c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
//@ iswblank : 
int iswblank(wint_t c) { return c == ' ' || c == '\t'; }
//@ towupper : 
wint_t towupper(wint_t c) { if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) return c - 32; return c; }
//@ towlower : 
wint_t towlower(wint_t c) { if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32; return c; }
//@ mbrtoc32 : mbrtowc
size_t mbrtowc(wchar_t *, const char *, size_t, mbstate_t *);
size_t mbrtoc32(char32_t *pc, const char *s, size_t n, mbstate_t *ps) { return mbrtowc((wchar_t *)pc, s, n, ps); }
//@ c32rtomb : wcrtomb
size_t wcrtomb(char *, wchar_t, mbstate_t *);
size_t c32rtomb(char *s, char32_t c, mbstate_t *ps) { return wcrtomb(s, (wchar_t)c, ps); }
//@ mbrtoc16 : mbrtowc
size_t mbrtowc(wchar_t *, const char *, size_t, mbstate_t *);
size_t mbrtoc16(char16_t *pc, const char *s, size_t n, mbstate_t *ps) {
    if (ps && ps->__n) { if (pc) *pc = (char16_t)ps->__c; ps->__n = 0; return (size_t)-3; }
    wchar_t w; size_t l = mbrtowc(&w, s, n, ps);
    if (l == (size_t)-1 || l == (size_t)-2) return l;
    if (w > 0xFFFF) { if (pc) *pc = 0xD800 + ((w - 0x10000) >> 10); if (ps) { ps->__c = 0xDC00 + ((w - 0x10000) & 0x3FF); ps->__n = 1; } return l; }
    if (pc) *pc = (char16_t)w; return l;
}
//@ c16rtomb : wcrtomb
size_t wcrtomb(char *, wchar_t, mbstate_t *);
size_t c16rtomb(char *s, char16_t c, mbstate_t *ps) {
    static mbstate_t st; if (!ps) ps = &st;
    if (c >= 0xD800 && c < 0xDC00) { ps->__c = c; ps->__n = 1; return 0; }
    if (ps->__n && c >= 0xDC00 && c < 0xE000) { ps->__n = 0; return wcrtomb(s, 0x10000 + (((unsigned)ps->__c - 0xD800) << 10) + (c - 0xDC00), 0); }
    return wcrtomb(s, c, 0);
}
//@ mmap : 
void *mmap(void *addr, size_t len, int prot, int flags, int fd, long off) { return (void *)__syscall6(9, (long)addr, len, prot, flags, fd, off); }
//@ mremap : 
void *mremap(void *old, size_t oldlen, size_t newlen, int flags, ...) { return (void *)__syscall6(25, (long)old, oldlen, newlen, flags, 0, 0); }
//@ munmap : 
int munmap(void *addr, size_t len) { return (int)__syscall(11, (long)addr, len, 0); }
//@ mprotect : 
int mprotect(void *addr, size_t len, int prot) { return (int)__syscall(10, (long)addr, len, prot); }
//@ madvise : 
int madvise(void *addr, size_t len, int advice) { return (int)__syscall(28, (long)addr, len, advice); }
//@ __udivmodti4 : 
unsigned __int128 __udivmodti4(unsigned __int128 a, unsigned __int128 b, unsigned __int128 *rem) {
    unsigned __int128 q = 0, r = 0;
    if ((unsigned long)(a >> 64) == 0 && (unsigned long)(b >> 64) == 0) {
        unsigned long x = (unsigned long)a, y = (unsigned long)b;
        if (rem) *rem = x % y;
        return x / y;
    }
    for (int i = 0; i < 128; i++) {          /* shift-subtract: one quotient bit per step */
        int top = (int)(r >> 127);
        r = (r << 1) | (a >> 127); a <<= 1; q <<= 1;
        if (top || r >= b) { r -= b; q |= 1; }
    }
    if (rem) *rem = r;
    return q;
}
//@ __udivti3 : __udivmodti4
unsigned __int128 __udivti3(unsigned __int128 a, unsigned __int128 b) { return __udivmodti4(a, b, 0); }
//@ __umodti3 : __udivmodti4
unsigned __int128 __umodti3(unsigned __int128 a, unsigned __int128 b) { unsigned __int128 r; __udivmodti4(a, b, &r); return r; }
//@ __divti3 : __udivmodti4
__int128 __divti3(__int128 a, __int128 b) {
    int neg = 0;
    unsigned __int128 x = a, y = b;
    if (a < 0) { x = -x; neg ^= 1; }
    if (b < 0) { y = -y; neg ^= 1; }
    unsigned __int128 q = __udivmodti4(x, y, 0);
    return neg ? -(__int128)q : (__int128)q;
}
//@ __modti3 : __udivmodti4
__int128 __modti3(__int128 a, __int128 b) {
    unsigned __int128 x = a, y = b, r;
    if (a < 0) x = -x;
    if (b < 0) y = -y;
    __udivmodti4(x, y, &r);
    return a < 0 ? -(__int128)r : (__int128)r;
}
//@ __ashlti3 : 
unsigned __int128 __ashlti3(unsigned __int128 a, int n) {
    n &= 127;
    if (n == 0) return a;
    unsigned long lo = (unsigned long)a, hi = (unsigned long)(a >> 64);
    if (n >= 64) { hi = lo << (n - 64); lo = 0; } else { hi = (hi << n) | (lo >> (64 - n)); lo <<= n; }
    return ((unsigned __int128)hi << 64) | lo;
}
//@ __lshrti3 : 
unsigned __int128 __lshrti3(unsigned __int128 a, int n) {
    n &= 127;
    if (n == 0) return a;
    unsigned long lo = (unsigned long)a, hi = (unsigned long)(a >> 64);
    if (n >= 64) { lo = hi >> (n - 64); hi = 0; } else { lo = (lo >> n) | (hi << (64 - n)); hi >>= n; }
    return ((unsigned __int128)hi << 64) | lo;
}
//@ __ashrti3 : 
__int128 __ashrti3(__int128 a, int n) {
    n &= 127;
    if (n == 0) return a;
    unsigned long lo = (unsigned long)a;
    long hi = (long)(a >> 64);
    if (n >= 64) { lo = (unsigned long)(hi >> (n - 64)); hi >>= 63; } else { lo = (lo >> n) | ((unsigned long)hi << (64 - n)); hi >>= n; }
    return (__int128)(((unsigned __int128)(unsigned long)hi << 64) | lo);
}
