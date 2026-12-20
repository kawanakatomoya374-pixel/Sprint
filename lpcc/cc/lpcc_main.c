/* lpcc_main.c: the command line of the native LPCC.   build/lpcc prog.c -o prog [-c] [-Idir] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int lpcc_compile_buf(const char *src, size_t n, const char *name, int obj, const char *dirs, unsigned char **out, size_t *outn, int *code_size, char *errbuf, size_t errcap);

extern int lpcc_opt, lpcc_san, lpcc_vec, lpcc_noir, lpcc_novec;
int main(int argc, char **argv) {
    const char *in = NULL, *out = "a.out";
    int obj = 0;
    char dirs[4096] = "";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "-c")) obj = 1;
        else if (!strncmp(argv[i], "-fsanitize=", 11)) lpcc_san = 1;
        else if (!strcmp(argv[i], "-mavx2") || !strcmp(argv[i], "-march=native")) lpcc_vec = 1;
        else if (!strcmp(argv[i], "-fno-ir")) lpcc_noir = 1;
        else if (!strcmp(argv[i], "-fno-vec")) lpcc_novec = 1;
        else if (!strcmp(argv[i], "-O0")) lpcc_opt = 0;
        else if (!strcmp(argv[i], "-O") || !strcmp(argv[i], "-O1") || !strcmp(argv[i], "-O2") || !strcmp(argv[i], "-O3") || !strcmp(argv[i], "-Os")) lpcc_opt = 1;
        else if (!strncmp(argv[i], "-I", 2)) {
            const char *d = argv[i][2] ? argv[i] + 2 : (i + 1 < argc ? argv[++i] : "");
            if (strlen(dirs) + strlen(d) + 2 < sizeof dirs) { if (*dirs) strcat(dirs, ":"); strcat(dirs, d); }
        } else if (argv[i][0] == '-') { fprintf(stderr, "lpcc: unknown option %s\n", argv[i]); return 2; }
        else in = argv[i];
    }
    if (!in) { fprintf(stderr, "usage: lpcc prog.c [-o out] [-c] [-Idir] [-O0|-O1] [-fno-ir] [-fno-vec]\n"); return 2; }
    FILE *f = fopen(in, "rb");
    if (!f) { fprintf(stderr, "lpcc: cannot read %s\n", in); return 1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *src = malloc((size_t)n + 1);
    size_t got = fread(src, 1, (size_t)n, f);
    fclose(f);
    unsigned char *res;
    size_t rn;
    int csize;
    char err[512];
    if (lpcc_compile_buf(src, got, in, obj, dirs, &res, &rn, &csize, err, sizeof err)) { fprintf(stderr, "lpcc: %s: %s\n", in, err); return 1; }
    f = fopen(out, "wb");
    if (!f) { fprintf(stderr, "lpcc: cannot write %s\n", out); return 1; }
    fwrite(res, 1, rn, f);
    fclose(f);
    if (!obj) chmod(out, 0755);
    return 0;
}
