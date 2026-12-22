#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct node { int v; struct node *next; };
int main(void) {
    struct node *h = 0;
    for (int i = 1; i <= 100; i++) { struct node *n = malloc(sizeof *n); n->v = i; n->next = h; h = n; }
    long s = 0; while (h) { s += h->v; struct node *n = h->next; free(h); h = n; }
    char b[64]; snprintf(b, sizeof b, "hello from LPCC on Sprint OS: sum=%ld pi=%.4f", s, 3.14159265);
    puts(b);
    FILE *f = fopen("/out.txt", "w"); fprintf(f, "%zu\n", strlen(b)); fclose(f);
    f = fopen("/out.txt", "r"); int n = 0; fscanf(f, "%d", &n); fclose(f); printf("file round trip %d\n", n);
    return 0;
}
