#include <stdio.h>
struct opaque;
extern const struct opaque *get(void);
extern struct opaque gobj;
static int cmpp(const struct opaque *a, const struct opaque *b) { return a == b; }
int test(void) { return cmpp(&gobj, get()) + 2 * (&gobj != 0); }
struct opaque { int x; } gobj = {3};
const struct opaque *get(void) { return &gobj; }
int main(void) { printf("%d\n", test()); return 0; }
