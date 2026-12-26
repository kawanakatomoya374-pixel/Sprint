#include <stdio.h>
typedef struct{float x,y,z;}V;static V add(V a,V b){V r={a.x+b.x,a.y+b.y,a.z+b.z};return r;}static V mul(V a,float k){return (V){a.x*k,a.y*k,a.z*k};}static float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
typedef struct{int a,b;}P;static P sw(P p){P q={p.b,p.a+1};return q;}
int main(){V p={0,0,0},v={1,2,3};float s=0;P q={1,2};for(int i=0;i<3000000;i++){p=add(p,mul(v,.001f));if(dot(p,p)>100)p=mul(p,.1f);s+=p.x;q=sw(q);}printf("%.3f %d %d\n",s,q.a,q.b);return 0;}
