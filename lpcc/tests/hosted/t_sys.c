#include <stdio.h>
#include <pthread.h>
#include <sys/stat.h>
static void*f(void*p){return p;}
int main(){pthread_t t;void*r;pthread_create(&t,0,f,(void*)7);pthread_join(t,&r);struct stat s;stat("/etc/passwd",&s);printf("%ld %d\n",(long)r,s.st_size>0);return 0;}
