/* LPCC_NOOBJ: uses the LPCC built-in <stdatomic.h> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdalign.h>
#include <stdnoreturn.h>
#include <stdatomic.h>
#include <uchar.h>
#include <assert.h>
#include <ctype.h>

struct S { int k; union { int i; float f; }; struct { int a, b; }; };
static_assert(sizeof(int32_t) == 4, "int32_t");
noreturn void stop(void) { exit(0); }
int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

int main(void) {
    struct S s = {0};
    s.i = 5; s.a = 3; s.b = 4;
    printf("%d %d %d\n", s.i, s.a, s.b);
    alignas(16) char buf[16];
    printf("%d %d\n", (int)alignof(double), (int)(((uintptr_t)buf % 16) == 0));
    printf("%s\n", __func__);
    const char *u8s = u8"hi";
    printf("%s %d %d\n", u8s, (int)sizeof(u"ab"), (int)sizeof(U"abc"));
    char16_t c16 = u'x'; char32_t c32 = U'y';
    printf("%d %d\n", (int)c16, (int)c32);
    double h = 0x1.8p1;
    printf("%.1f\n", h);
    int64_t a64 = INT64_MAX; uint8_t b8 = 255; bool tf = true;
    printf("%" PRId64 " %d %d\n", a64, b8, tf);
    atomic_int ai = 0;
    atomic_fetch_add(&ai, 5);
    atomic_store(&ai, atomic_load(&ai) + 1);
    printf("%d\n", (int)atomic_load(&ai));
    char out[64];
    snprintf(out, sizeof out, "[%-6d|%6d|%-4s|%+d|%5.1f]", 42, 42, "ab", 7, 2.25);
    printf("%s\n", out);
    sprintf(out, "%x %o %c %s", 255, 8, 'z', "end");
    printf("%s\n", out);
    fprintf(stdout, "%ld %lu\n", -5L, 7UL);
    char t[32] = "abc";
    strncat(t, "defgh", 2);
    printf("%s %d %s %s\n", t, (int)strlen(t), strstr(t, "cd"), strrchr(t, 'c'));
    printf("%c%c %d %ld\n", toupper('a'), tolower('B'), isalpha('x') != 0, strtol("0x1f", NULL, 0));
    int arr[5] = {5, 2, 9, 1, 7};
    qsort(arr, 5, sizeof(int), cmp_int);
    printf("%d %d %d %d %d\n", arr[0], arr[1], arr[2], arr[3], arr[4]);
    assert(arr[0] == 1);
    stop();
    return 1;
}
