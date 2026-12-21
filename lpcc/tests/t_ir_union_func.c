#include <stdio.h>
int main(void) { const union { long one; char little; } e = { 1 }; printf("%d %s\n", e.little, __func__); return 0; }
