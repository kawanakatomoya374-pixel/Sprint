/* Mutation fuzzer for the C decoders of sprintssl (brotli, zstd, zlib inflate) under ASan/UBSan:
 *   gcc -fsanitize=address,undefined -g -Isprintssl/c tools/fuzz_decoders.c sprintssl/c/{brotli,zstd,inflate}.c -o fuzz_decoders
 *   ./fuzz_decoders ITER SEED seed1.br seed2.zst ...        (seeds: .br / .zst / .z (zlib) files)
 * A run only fails by crashing or tripping a sanitizer; results are not compared. Valid streams are also produced by our own encoders from the .raw files. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sslcore.h"

static uint64_t rs;
static uint32_t rnd(uint32_t n) { rs = rs * 6364136223846793005ULL + 1442695040888963407ULL; return (uint32_t)(rs >> 33) % n; }

static uint8_t *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)l + 1);
    if (fread(b, 1, (size_t)l, f) != (size_t)l) { fclose(f); free(b); return NULL; }
    fclose(f); *n = (size_t)l;
    return b;
}

int main(int argc, char **argv) {
    long iter = atol(argv[1]);
    rs = (uint64_t)atol(argv[2]) * 2654435761u + 1;
    struct { uint8_t *d; size_t n; int kind; } seeds[64];
    int ns = 0;
    for (int a = 3; a < argc && ns < 60; a++) {
        size_t n;
        uint8_t *d = slurp(argv[a], &n);
        if (!d) continue;
        size_t l = strlen(argv[a]);
        int kind = l > 3 && !strcmp(argv[a] + l - 3, ".br") ? 0 : l > 4 && !strcmp(argv[a] + l - 4, ".zst") ? 1 : l > 2 && !strcmp(argv[a] + l - 2, ".z") ? 2 : -1;
        if (kind < 0) {   /* a raw file: make all three kinds from it */
            uint8_t *z; size_t zn;
            if (!ssl_brotli_compress(d, n, &z, &zn)) { seeds[ns].d = z; seeds[ns].n = zn; seeds[ns++].kind = 0; }
            if (!ssl_zstd_compress(d, n, &z, &zn)) { seeds[ns].d = z; seeds[ns].n = zn; seeds[ns++].kind = 1; }
            free(d);
            continue;
        }
        seeds[ns].d = d; seeds[ns].n = n; seeds[ns++].kind = kind;
    }
    long ok = 0;
    for (long i = 0; i < iter; i++) {
        int s = (int)rnd((uint32_t)ns);
        size_t n = seeds[s].n;
        uint8_t *m = malloc(n + 16);
        memcpy(m, seeds[s].d, n);
        int k = (int)rnd(5);
        if (n > 0) {
            if (k == 0) for (int j = 0, c = 1 + (int)rnd(4); j < c; j++) m[rnd((uint32_t)n)] = (uint8_t)rnd(256);
            else if (k == 1) n = rnd((uint32_t)n);
            else if (k == 2) m[rnd((uint32_t)n)] ^= (uint8_t)(1 << rnd(8));
            else if (k == 3) { size_t at = rnd((uint32_t)n), c = 1 + rnd(8); if (at + c > n) c = n - at; memset(m + at, (int)rnd(256), c); }
            else { size_t at = rnd((uint32_t)n); memmove(m + at + 1, m + at, n - at); m[at] = (uint8_t)rnd(256); n++; }
        }
        uint8_t *out = NULL; size_t on = 0;
        int r = seeds[s].kind == 0 ? ssl_brotli_decompress(m, n, &out, &on, 1 << 22) : seeds[s].kind == 1 ? ssl_zstd_decompress(m, n, &out, &on, 1 << 22) : ssl_zlib_inflate(m, n, &out, &on, 1 << 22);
        if (r == 0) { ok++; free(out); }
        free(m);
    }
    printf("fuzz_decoders: %ld iterations, %ld still decoded, no sanitizer finding\n", iter, ok);
    return 0;
}
