#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
static uint64_t rng = 88172645463325252ull;
static uint64_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return rng; }
#define PG 4096
static int fails;
static void check(const char *what, int ok) { if (!ok) { printf("FAIL %s\n", what); fails++; } }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    size_t pages = 16384;                                     /* 64 MB */
    uint8_t *a = mmap(0, pages * PG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    printf("a = %p\n", (void *)a);
    check("mmap", a != MAP_FAILED);
    uint8_t *mark = calloc(pages, 1);
    for (int i = 0; i < 6000; i++) { size_t p = rnd() % pages; a[p * PG + (p % 4000)] = (uint8_t)(p | 1); mark[p] = 1; }
    int bad = 0;
    for (size_t p = 0; p < pages; p++) {
        for (size_t o = 0; o < PG; o += 509) {
            uint8_t v = a[p * PG + o];
            uint8_t want = (mark[p] && o == (p % 4000)) ? (uint8_t)(p | 1) : 0;
            if (o != p % 4000 && v != 0) bad++;
            else if (o == p % 4000 && v != want) bad++;
        }
        if (mark[p] && a[p * PG + (p % 4000)] != (uint8_t)(p | 1)) bad++;
    }
    check("random touches then scan", bad == 0);
    /* munmap a hole and touch around it */
    munmap(a + 1000 * PG, 100 * PG);
    a[999 * PG] = 7; a[1100 * PG] = 9;
    check("around hole", a[999 * PG] == 7 && a[1100 * PG] == 9);
    /* fork and copy on write in both */
    for (size_t p = 0; p < 2000; p++) if (p < 1000 || p >= 1100) a[p * PG + 1] = (uint8_t)(p * 3);
    pid_t c = fork();
    if (c == 0) {
        int cb = 0;
        for (size_t p = 0; p < 2000; p++) { if (p >= 1000 && p < 1100) continue; if (a[p * PG + 1] != (uint8_t)(p * 3)) cb++; a[p * PG + 1] = (uint8_t)(p * 5); }
        for (size_t p = 0; p < 2000; p++) if ((p < 1000 || p >= 1100) && a[p * PG + 1] != (uint8_t)(p * 5)) cb++;
        _exit(cb == 0 ? 0 : 1);
    }
    int st = 0;
    waitpid(c, &st, 0);
    check("child cow", WEXITSTATUS(st) == 0);
    int pb = 0;
    for (size_t p = 0; p < 2000; p++) if ((p < 1000 || p >= 1100) && a[p * PG + 1] != (uint8_t)(p * 3)) pb++;
    check("parent unchanged after child writes", pb == 0);
    /* mremap growth with data */
    uint8_t *m = mmap(0, 64 * PG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    for (size_t p = 0; p < 64; p++) memset(m + p * PG, (int)(p + 1), PG);
    uint8_t *m2 = mremap(m, 64 * PG, 4096 * PG, MREMAP_MAYMOVE);
    check("mremap", m2 != MAP_FAILED);
    int mb = 0;
    for (size_t p = 0; p < 64; p++) for (size_t o = 0; o < PG; o += 97) if (m2[p * PG + o] != (uint8_t)(p + 1)) mb++;
    for (size_t p = 64; p < 4096; p += 13) if (m2[p * PG + 5] != 0) mb++;
    check("mremap contents", mb == 0);
    printf(fails ? "memstress: %d FAILED\n" : "memstress: ok (%d)\n", fails);
    return fails != 0;
}
