#include <stdio.h>
static int run(const unsigned char *pc){
    static const void *tbl[] = {&&op_inc, &&op_dbl, &&op_end};
    int acc=1, n=0;
#define NEXT goto *tbl[*pc++]
    NEXT;
op_inc: acc+=1; n++; NEXT;
op_dbl: acc*=2; n++; NEXT;
op_end: return acc*100+n;
}
void *f9(int);
int main(){
    printf("%d %d\n", f9(1)==0, f9(0)!=0);
    unsigned char prog[]={0,1,1,0,2};
    printf("%d\n",run(prog));
    void *p=&&here; int x=0;
    if(!x){x=1; goto *p;}
    x=99;
here: printf("x=%d\n",x);
    void *a[2]={&&l0,&&l1};
    for(int i=0;i<2;i++){ goto *a[i]; l0: printf("l0\n"); continue; l1: printf("l1\n"); }
    return 0;
}
void *f9(int x){ if(x) goto L; return &&L; L: return 0; }
