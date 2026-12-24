#include <stdio.h>
inline int unused_inl(int x) { return x * 5; }
inline int unused_calls(int x) { return unused_inl(x) + 1; }
inline int proto_inl(int x) { return x + 2; }
int proto_inl(int x);                      /* a plain declaration: an external definition too */
extern inline int ext_inl(int x) { return x + 3; }
static inline int st_inl(int x) { return proto_inl(x) * 2 + ext_inl(x); }
int regular(int x) { return x - 1; }
int (*fp)(int) = proto_inl;
int main(void) {
    printf("%d %d %d\n", st_inl(3), regular(10), fp(1));
    return 0;
}
