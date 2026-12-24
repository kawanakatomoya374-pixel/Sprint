#include <stdio.h>
void addb(unsigned char *a, const unsigned char *b, const unsigned char *c, long n){ for(long i=0;i<n;i++) a[i]=b[i]+c[i]; }
void subb(signed char *a, const signed char *b, signed char k, long n){ for(long i=0;i<n;i++) a[i]=b[i]-k; }
void addh(short *a, const short *b, short k, long n){ for(long i=0;i<n;i++) a[i]=b[i]*3+k; }
void xorh(unsigned short *a, const unsigned short *b, const unsigned short *c, long n){ for(long i=0;i<n;i++) a[i]=(b[i]^c[i])|7; }
void andb(unsigned char *a, const unsigned char *b, long n){ for(long i=0;i<n;i++) a[i]=b[i]&0x5a; }
int main(void){
  static unsigned char b[300],c[300],a1[300],a2[300]; static signed char sb[300], sa[300]; static short hb[300], ha[300]; static unsigned short ub[300],uc[300],ua[300];
  for(int i=0;i<300;i++){ b[i]=i*7+3; c[i]=i*13+1; sb[i]=i*5-100; hb[i]=i*311-9000; ub[i]=i*997; uc[i]=i*31+5; }
  long h=0;
  for(long n=0;n<70;n+=3){ addb(a1,b,c,n); subb(sa,sb,(signed char)(n*3),n); addh(ha,hb,(short)(n*77),n); xorh(ua,ub,uc,n); andb(a2,b,n);
    for(long i=0;i<n;i++) h=h*31+a1[i]+sa[i]*3+ha[i]*5+ua[i]*7+a2[i]; }
  addb(a1+1,b+1,c+1,299); for(int i=0;i<300;i++) h=h*131+a1[i];
  /* in place and overlapping operands: the run-time alias check must fall back to the scalar loop */
  for(int i=0;i<300;i++) a1[i]=i*3;
  addb(a1,a1,a1,200); for(int i=0;i<300;i++) h=h*131+a1[i];
  for(int i=0;i<300;i++) a1[i]=i*5+1;
  addb(a1+3,a1,a1+1,100); for(int i=0;i<300;i++) h=h*131+a1[i];
  for(int i=0;i<300;i++) ua[i]=i*9;
  xorh(ua+2,ua,uc,150); for(int i=0;i<300;i++) h=h*131+ua[i];
  printf("%ld\n",h); return 0; }
