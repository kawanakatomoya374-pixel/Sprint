#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
static void *map(size_t n) { return mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); }
int main(void) {
    size_t K = 64 << 10;
    char *b = map(K), *a = map(K);          /* b lies below a */
    memset(b, 'b', K); memset(a, 'a', K);
    char *a2 = mremap(a, K, 4 * K, MREMAP_MAYMOVE);      /* a is the newest mapping: it may grow where it is */
    memset(a2, 'A', 4 * K);
    char *b2 = mremap(b, K, 4 * K, MREMAP_MAYMOVE);      /* b cannot: it moves */
    memset(b2 + K, 'B', 3 * K);
    for (size_t i = 0; i < 4 * K; i++) if (a2[i] != 'A') { printf("a damaged at %zu (%c) a=%p..%p b=%p\n", i, a2[i], (void *)a2, (void *)(a2 + 4 * K), (void *)b2); return 1; }
    printf("mremap neighbours ok\n");
    return 0;
}
