#include <stdio.h>
enum{PUSH,ADD,SUB,LT,JZ,JMP,LD,ST,MUL,HALT};
static int run(const int*c){int st[64],*sp=st,r[8]={0},pc=0;for(;;){switch(c[pc++]){case PUSH:*sp++=c[pc++];break;case ADD:sp--;sp[-1]+=*sp;break;case SUB:sp--;sp[-1]-=*sp;break;case MUL:sp--;sp[-1]*=*sp;break;case LT:sp--;sp[-1]=sp[-1]<*sp;break;case JZ:{int t=c[pc++];if(!*--sp)pc=t;break;}case JMP:pc=c[pc];break;case LD:*sp++=r[c[pc++]];break;case ST:r[c[pc++]]=*--sp;break;case HALT:return r[1];}}}
int main(){int c[]={PUSH,0,ST,0,PUSH,0,ST,1,LD,0,PUSH,2000000,LT,JZ,31,LD,1,LD,0,PUSH,3,MUL,ADD,ST,1,LD,0,PUSH,1,ADD,ST,0,JMP,8,HALT};c[14]=34;c[33-0]=8;printf("%d\n",run(c));return 0;}
