/* LPCC_NOOBJ: wide-character library is LPCC built-in */
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>
#include <uchar.h>
#include <string.h>
int main(){ wchar_t a[20]=L"hello", b[]=L"world"; wcscat(a,L" "); wcscat(a,b);
 printf("%d %d %d\n",(int)wcslen(a),(int)wcslen(b),wcscmp(L"abc",L"abd")); 
 char buf[64]; mbstate_t st={0}; const wchar_t *p=b; size_t n=wcsrtombs(buf,&p,64,&st); printf("%zu\n",n);
 wchar_t back[20]; const char *q=buf; size_t m=mbsrtowcs(back,&q,20,&st); printf("%zu %d\n",m,wcscmp(back,b));
 printf("%d %d %d %c\n",!!iswalpha(L'a'),!!iswdigit(L'5'),!!iswspace(L' '),(int)towupper(L'q'));
 wchar_t *e; printf("%ld %g\n",wcstol(L"123abc",&e,10),wcstod(L"2.5x",0));
 printf("%d\n",(int)(wcschr(a,L'w')-a)); char16_t s16[]=u"x\U0001F600"; char32_t s32[]=U"\u00e9z"; printf("%d %x %x %x\n",(int)sizeof s16,s16[1],s16[2],s32[0]);
 putwchar(L'A'); putwchar(L'\n'); return 0;}
