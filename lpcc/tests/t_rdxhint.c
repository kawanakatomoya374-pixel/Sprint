/* a value hinted into the register of its copy source must not get rdx when its life holds a division */
#include <stdio.h>
typedef struct C0 { unsigned n; unsigned nr; } C0;
typedef struct H { struct H *next; unsigned key; struct H *ln, *lp; C0 *c; } H;
typedef struct { unsigned n; H **tab; } C;
__attribute__((noinline)) H *stage2(C *c, unsigned key, int flag) { static H h; h.key = key * 100 + flag; return &h; }
static inline H *pin(H *p) { p->lp->ln = p->ln; p->ln->lp = p->lp; p->ln = 0; p->c->nr--; return p; }
static H *nomutex(void *p, unsigned key, int flag) {
    C *c = p; H *pg = c->tab[key % c->n];
    while (pg && pg->key != key) pg = pg->next;
    if (pg) { if (pg->ln) return pin(pg); else return pg; } else if (flag) return stage2(c, key, flag); else return 0;
}
void *fetch(void *p, unsigned key, int flag) { return nomutex(p, key, flag); }
int main(void) { H *t[5] = {0}; C c = {5, t}; H *r = fetch(&c, 10, 2); printf("%u %d\n", r ? r->key : 0, fetch(&c, 10, 0) == 0); return 0; }
