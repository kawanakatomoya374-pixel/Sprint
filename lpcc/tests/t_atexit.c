#include <stdio.h>
#include <stdlib.h>
void a(void){puts("a");} void b(void){puts("b");}
int main(){atexit(a);atexit(b);puts("main");return 0;}
