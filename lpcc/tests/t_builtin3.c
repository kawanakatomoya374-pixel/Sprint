#include <stdio.h>
enum { E1 = 3 };
struct A { int x; }; struct B { int x; };
_Static_assert(__builtin_types_compatible_p(int, int), "a");
_Static_assert(!__builtin_types_compatible_p(int, long), "b");
_Static_assert(!__builtin_types_compatible_p(struct A, struct B), "c");
_Static_assert(__builtin_constant_p(5 * E1), "d");
#define IS_ARR(a) (!__builtin_types_compatible_p(__typeof__(a), __typeof__(&(a)[0])))
int g(int v) { return __builtin_constant_p(v) ? 1 : 0; }
int main(void) {
    int x = 1, arr[4];
    char *p = 0;
    printf("%d %d %d\n", __builtin_constant_p(7), __builtin_constant_p(x), __builtin_constant_p(sizeof(int) + 1));
    printf("%d %d %d\n", __builtin_types_compatible_p(char *, char *), __builtin_types_compatible_p(char *, int *), __builtin_types_compatible_p(unsigned, int));
    printf("%d %d %d\n", IS_ARR(arr), IS_ARR(p), g(3));
    return 0;
}
