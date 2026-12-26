/* the character classes are expanded in place */
#include <stdio.h>
#include <ctype.h>
#undef isblank
static int own; 
int isblank(int c) { own++; return c == 'q'; }
#define T(f, c) (f(c) != 0)
int main(void) {
    unsigned long h = 5381;
    int n[9] = {0};
    for (int c = -1; c < 256; c++) {
        int m = T(isdigit, c) | T(isspace, c) << 1 | T(isupper, c) << 2 | T(islower, c) << 3 | T(isalpha, c) << 4 | T(isalnum, c) << 5 | T(isxdigit, c) << 6;
        for (int k = 0; k < 7; k++) n[k] += m >> k & 1;
        h = h * 33 + (unsigned)m * 7 + (unsigned)(toupper(c) + 3 * tolower(c));
        if (isspace(c) || !isalnum(c) && isblank(c)) h ^= 5;
        if (isalpha(c) && !isxdigit(c)) h += 9;
    }
    printf("%lx %d", h, own);
    for (int k = 0; k < 7; k++) printf(" %d", n[k]);
    int (*fp)(int) = toupper;
    printf(" %d %c%c%c\n", isblank('q'), fp('x'), toupper('y'), tolower('Z'));
    return 0;
}
