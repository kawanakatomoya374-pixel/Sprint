#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(){
 const char *fn="/tmp/lpcc_ftest.txt"; FILE *f=fopen(fn,"w"); if(!f){puts("open fail");return 1;}
 for(int i=0;i<2000;i++) fprintf(f,"line %d %5.2f\n",i,i*0.5);
 fputs("end\n",f); fputc('Z',f); fwrite("abc",1,3,f); fclose(f);
 f=fopen(fn,"r"); char b[100]; int n=0; long sum=0; double dsum=0;
 while(fgets(b,sizeof b,f)){ int a; double d; if(sscanf(b,"line %d %lf",&a,&d)==2){sum+=a;dsum+=d;} n++; }
 printf("%d %ld %g eof=%d\n",n,sum,dsum,feof(f));
 fseek(f,0,SEEK_END); long sz=ftell(f); printf("size %ld\n",sz);
 fseek(f,-6,SEEK_END); int c=fgetc(f); printf("%c ",c); ungetc('Q',f); {int q=fgetc(f); printf("%c %ld\n",q,ftell(f));}
 rewind(f); fread(b,1,10,f); b[10]=0; printf("[%s] %ld\n",b,ftell(f)); fclose(f);
 f=fopen(fn,"a"); fputs("appended\n",f); fclose(f);
 f=fopen(fn,"r+"); fseek(f,0,SEEK_END); printf("%ld\n",ftell(f)); fseek(f,5,SEEK_SET); fputs("XX",f); fseek(f,0,SEEK_SET); fgets(b,100,f); printf("%s",b); fclose(f);
 char *line=0; size_t cap=0; f=fopen(fn,"r"); ssize_t k=getline(&line,&cap,f); printf("%zd %s",k,line); fclose(f); free(line);
 int x,y; char s[20],t[20]; float fl; unsigned u; char ch;
 int r=sscanf("  42 -17 hello wor ld 3.5e2 ff 0x1F %","%d %d %s %s%*s %f %x %i",&x,&y,s,t,&fl,&u,&n);
 printf("%d %d %d %s %s %g %u %d\n",r,x,y,s,t,fl,u,n);
 r=sscanf("abc123def","%[a-z]%d%c",s,&x,&ch); printf("%d %s %d %c\n",r,s,x,ch);
 r=sscanf("12:34:56","%d:%d:%d",&x,&y,&n); printf("%d %d %d %d\n",r,x,y,n);
 r=sscanf("x","%d",&x); printf("%d\n",r); r=sscanf("","%d",&x); printf("%d\n",r);
 sscanf("12345678","%3d%n%d",&x,&y,&n); printf("%d %d %d\n",x,y,n);
 printf("%d\n",remove(fn)); printf("%d\n",remove(fn)); f=fopen("/nonexistent/x","r"); printf("%d\n",f==NULL);
 printf("big %d\n", (int)fprintf(stdout,"%1000s","x")); 
 FILE *g=tmpfile(); fputs("tmp data",g); rewind(g); fgets(b,100,g); puts(b); fclose(g);
 return 0;}
