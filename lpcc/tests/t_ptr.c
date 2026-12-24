#include <stdio.h>
#include <string.h>
struct node { int v; struct node *next; };
struct pair { char a; long b; short c; };
union u { int i; char c[4]; };
int sum(int *p, int n) { int s = 0; while (n--) s += *p++; return s; }
void swap(int *a, int *b) { int t = *a; *a = *b; *b = t; }
int main(void) {
    int arr[6] = {5, 3, 8, 1, 9, 2};
    int *p = arr + 2;
    struct node n3 = {3, 0}, n2 = {2, &n3}, n1 = {1, &n2};
    struct node *q;
    int tot = 0;
    struct pair pr;
    union u un;
    int m[2][3] = {{1, 2, 3}, {4, 5, 6}};
    char buf[16] = "abc";
    printf("%d %d %d\n", *p, p[1], (int)(p - arr));
    printf("%d\n", sum(arr, 6));
    swap(&arr[0], &arr[5]);
    printf("%d %d\n", arr[0], arr[5]);
    for (q = &n1; q; q = q->next) tot += q->v;
    printf("%d\n", tot);
    printf("%d %d\n", (int)sizeof(pr), (int)sizeof(struct node));
    un.i = 0x01020304;
    printf("%d %d\n", un.c[0], un.c[3]);
    printf("%d %d\n", m[1][2], m[0][1]);
    strcat(buf, "def");
    printf("%s %d\n", buf, (int)strlen(buf));
    printf("%d\n", (int)sizeof(arr) / (int)sizeof(arr[0]));
    return 0;
}
