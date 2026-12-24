/* a backward "goto err" looked like a loop: strength reduction there lost the i++ done outside it */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef enum { M_a, M_b, M_c, M__MAX } Mode;
typedef struct { void *d; Mode mode; int x; void *fp; int pad[4]; const char *outname; char **args; } Ctx;
static const char *const names[] = {"a", "b", "c", NULL};
static void usage(void) { int i; fprintf(stderr, "usage\n"); for (i = 0; i < M__MAX; i++) fprintf(stderr, "  %s\n", names[i]); exit(1); }
static Mode parsemode(const char *m) { int i; for (i = 0; names[i]; i++) if (!strcmp(m, names[i])) return (Mode)i; usage(); return (Mode)-1; }
static void parseargs(Ctx *ctx, char **argv) {
  const char *a; int i;
  ctx->mode = (Mode)-1; ctx->outname = "-";
  for (i = 1; (a = argv[i]) != NULL; i++) {
    if (a[0] != '-') break;
    switch (a[1]) {
    case '-': if (a[2]) goto err; i++; goto ok;
    case '\0': goto ok;
    case 'm': i++; if (a[2] || argv[i] == NULL) goto err; ctx->mode = parsemode(argv[i]); break;
    case 'o': i++; if (a[2] || argv[i] == NULL) goto err; ctx->outname = argv[i]; break;
    default: err: usage(); break;
    }
  }
ok:
  ctx->args = argv+i;
  if (ctx->mode == (Mode)-1) goto err;
}
int main(void) {
  char *v[] = {"p", "-m", "b", "-o", "out", "f1", "f2", NULL};
  Ctx c; parseargs(&c, v);
  printf("%d %s %s\n", c.mode, c.outname, c.args[0]); return 0;
}
