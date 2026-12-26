#include <stdio.h>
#include <math.h>
#define N 300
static double A(int i,int j){return 1.0/((i+j)*(i+j+1)/2+i+1);}
static void mul(const double*v,double*o){for(int i=0;i<N;i++){double s=0;for(int j=0;j<N;j++)s+=A(i,j)*v[j];o[i]=s;}}
static void mulT(const double*v,double*o){for(int i=0;i<N;i++){double s=0;for(int j=0;j<N;j++)s+=A(j,i)*v[j];o[i]=s;}}
int main(){static double u[N],v[N],t[N];for(int i=0;i<N;i++)u[i]=1;for(int i=0;i<10;i++){mul(u,t);mulT(t,v);mul(v,t);mulT(t,u);}double a=0,b=0;for(int i=0;i<N;i++){a+=u[i]*v[i];b+=v[i]*v[i];}printf("%.9f\n",sqrt(a/b));return 0;}
