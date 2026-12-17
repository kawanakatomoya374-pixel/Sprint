#include <stdio.h>
#include <time.h>
int main(){ time_t t=1700000000; struct tm *g=gmtime(&t); char b[300];
 strftime(b,300,"%Y-%m-%d %H:%M:%S %a %A %b %B %j %U %W %p %I %e|%c|%D|%y %u %w",g); puts(b);
 printf("%ld %d %d %d\n",timegm(g),g->tm_yday,g->tm_wday,g->tm_year);
 time_t t2=-86400*400; g=gmtime(&t2); strftime(b,300,"%F %T",g); puts(b);
 struct tm x={0}; x.tm_year=124;x.tm_mon=1;x.tm_mday=29; t=timegm(&x); printf("%ld %d\n",t,x.tm_wday);
 printf("%s",ctime(&(time_t){86400*365}));
 time_t n=time(0); clock_t c=clock(); struct timespec ts; timespec_get(&ts,TIME_UTC);
 printf("%d %d %d\n", n>1700000000, c>=0, ts.tv_sec>1700000000); printf("%f\n",difftime(10,4));
 return 0;}
