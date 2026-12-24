#include <stdio.h>
#include <string.h>
static char g[8] = {"glob"};
struct s { char n[8]; int v; };
/* small functions take the other code path */
static int slot(char *out, int code) {
    int n = 0;
    switch (code) {
    default:
        if (code == 350) { char buffer[24] = { "Accept-ranges: bytes" }; strcpy(out, buffer); n = (int)strlen(buffer); }
    }
    return n;
}
static int member(void) { struct s e = {{"inner"}, 7}; struct s f = {"plain", 8}; return e.n[4] + f.n[4] + e.v + f.v; }
int main(void) {
    char out[32];
    int n = slot(out, 350);
    printf("%d %s %d\n", n, out, member());
    char a[24] = {"Accept-ranges: bytes"};
    char b[] = {"unsized"};
    static char c[10] = {"static"};
    unsigned char d[6] = {"ab"};
    struct s e = {{"inner"}, 7}, f = {"plain", 8};
    const char *p[2] = {"x", "y"};
    printf("%s|%s|%s|%s|%s|%s|%d|%s|%d|%s%s %zu %zu\n", g, a, b, c, d, e.n, e.v, f.n, f.v, p[0], p[1], sizeof b, strlen(a));
    return 0;
}
