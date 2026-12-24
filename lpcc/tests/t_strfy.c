#include <stdio.h>
#define MAJ 1
#define MIN    5
#define VER MAJ.MIN.MIN
#define Q(x) #x
#define XQ(x) Q(x)
#define F(a, b) a+b
int main(void) { puts(XQ(VER)); puts(XQ(F(MAJ,MIN))); puts(XQ(MAJ .  MIN)); puts(XQ( x=MIN )); return 0; }
