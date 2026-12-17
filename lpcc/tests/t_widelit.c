#include <wchar.h>
#include <uchar.h>
#include <stdio.h>
int main(){ int w[]=L"hi\x263A"; unsigned short s[]=u"ab"; unsigned U[]=U"c\U0001F600"; const char *u8=u8"é"; wchar_t c=L'x'; char16_t c16=u'y';
 printf("%d %d %d %d %d %d\n",w[0],w[2],(int)sizeof w,(int)sizeof s,(int)sizeof U,u8[0]&255); return 0;}
