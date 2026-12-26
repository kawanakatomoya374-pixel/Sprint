/* LPCC_NOOBJ: tests LPCC's own memchr, strlen, strchr and strcmp, both the SSE2 and the AVX2 paths, against plain loops next to unreadable pages */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
static int sg(int x){return x<0?-1:x>0;}
static void run(int simd){
#ifdef __LPCC__
 extern int __simd; if(simd)__simd=simd;
#endif
 (void)simd;
 /* two pages between two that cannot be read */
 unsigned char*m=mmap(0,4*4096,3,0x22,-1,0),*n=mmap(0,4*4096,3,0x22,-1,0);
 mprotect(m,4096,0);mprotect(m+3*4096,4096,0);mprotect(n,4096,0);mprotect(n+3*4096,4096,0);
 unsigned char*lo=m+4096,*hi=m+3*4096,*lo2=n+4096,*hi2=n+3*4096;
 unsigned r=1;long bad=0;
#define R (r=r*1103515245+12345,r>>8)
 for(int it=0;it<40000;it++){
  int len=R%(it%10?300:6000);int end=R&1;
  unsigned char*p=end?hi-len:lo+R%64;
  for(int i=0;i<len;i++)p[i]=1+R%(it&2?3:250);
  /* memchr */
  int c=R%4?R%5:(len?p[R%len]:7);size_t k=len?R%(len+1):0; if(R%2)k=len;
  unsigned char*w=0;for(size_t i=0;i<k;i++)if(p[i]==c){w=p+i;break;}
  if(memchr(p,c,k)!=w)bad++;
  /* a count past the object, the byte is found before the end */
  if(len){int j=R%len;unsigned char*f=0;for(int i=0;i<=j;i++)if(p[i]==p[j]){f=p+i;break;}if(memchr(p,p[j],(size_t)-1)!=f)bad++;}
  /* strcmp */
  if(len){p[len-1]=0;
   {int want=0;while(p[want])want++;if(strlen((char*)p)!=(size_t)want)bad++;
    int ch=R%3?p[R%len]:R%6;char*f=0;for(int i=0;i<=want;i++)if(p[i]==(unsigned char)ch){f=(char*)p+i;break;}if(strchr((char*)p,ch)!=f)bad++;}
   int end2=R&1;unsigned char*q=end2?hi2-len:lo2+R%64;memcpy(q,p,len);
   if(R%3){int j=R%len;q[j]=R%3?q[j]+1:0; if(j==len-1)q[j]=0;}
   int i=0;while(p[i]&&p[i]==q[i])i++;
   if(sg(strcmp((char*)p,(char*)q))!=sg(p[i]-q[i]))bad++;
   if(sg(strcmp((char*)q,(char*)p))!=sg(q[i]-p[i]))bad++;
   if(strnlen((char*)p,(size_t)-1)!=strlen((char*)p))bad++;
  }
 }
 /* memcpy, memmove, memset and strstr */
 for(int it=0;it<20000;it++){
  static unsigned char w[2048],v[2048],x[2048];
  int len=R%700,d=R%300,s=R%300,k=R%2;
  for(int i=0;i<1100;i++)w[i]=v[i]=x[i]=R;
  if(k){memmove(w+d,w+s,len);for(int i=0;i<len;i++)v[d+i]=x[s+i];}
  else if(R&1){memset(w+d,it,len);for(int i=0;i<len;i++)v[d+i]=it;}
  else{memcpy(w+d,x+s,len);for(int i=0;i<len;i++)v[d+i]=x[s+i];}
  if(memcmp(w,v,1100))bad++;
  int hl=1+R%600,nl=R%(it%7?8:80);unsigned char*p=hi-hl,nd[96];
  for(int i=0;i<hl-1;i++)p[i]='a'+R%3;p[hl-1]=0;
  for(int i=0;i<nl;i++)nd[i]='a'+R%3;nd[nl]=0;
  if(it%3==0&&nl<hl-1){int j=R%(hl-1-nl);memcpy(p+j,nd,nl);}
  char*f=0;for(int i=0;i<hl;i++){int j=0;while(j<nl&&p[i+j]==nd[j])j++;if(j==nl){f=(char*)p+i;break;}}
  if(strstr((char*)p,(char*)nd)!=f)bad++;
 }
 printf("bad=%ld\n",bad);}
int main(){run(0);run(1);return 0;}
