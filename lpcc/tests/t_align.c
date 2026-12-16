#include <stdio.h>
#include <stddef.h>
#include <stdalign.h>
struct S { char c; _Alignas(16) char d; int e; };
int main(){ printf("%d %d %d %d\n",(int)sizeof(struct S),(int)offsetof(struct S,d),(int)alignof(struct S),(int)alignof(max_align_t)); 
  return 0;}
