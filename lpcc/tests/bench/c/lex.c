#include <stdio.h>
#include <string.h>
#include <ctype.h>
static const char*src="int main(void) { int x = 42; while (x > 0) { x = x - 1; /* c */ foo(x, \"str\", 'c'); } return x + 0x1f; } // end\n";
int main(){long n=0,h=0;for(int r=0;r<30000;r++){const char*p=src;while(*p){if(isspace((unsigned char)*p)){p++;continue;}if(isalpha((unsigned char)*p)||*p=='_'){const char*q=p;while(isalnum((unsigned char)*p)||*p=='_')p++;h+=p-q;if(p-q==5&&!memcmp(q,"while",5))h+=7;}else if(isdigit((unsigned char)*p)){long v=0;if(p[0]=='0'&&p[1]=='x'){p+=2;while(isxdigit((unsigned char)*p)){int c=*p++;v=v*16+(c<='9'?c-'0':(c|32)-'a'+10);}}else while(isdigit((unsigned char)*p))v=v*10+*p++-'0';h+=v;}else if(*p=='"'||*p=='\''){char c=*p++;while(*p!=c)p++;p++;}else if(*p=='/'&&p[1]=='*'){p+=2;while(p[0]!='*'||p[1]!='/')p++;p+=2;}else if(*p=='/'&&p[1]=='/'){while(*p!='\n')p++;}else p++;n++;}}printf("%ld %ld\n",n,h);return 0;}
