#include <stdio.h>
#include <math.h>
typedef struct{double x,y,z,vx,vy,vz,m;}B;
static B b[5]={{0,0,0,0,0,0,39.47},{4.84,-1.16,-.10,.6,2.81,-.02,.037},{8.34,4.12,-.4,-1.01,1.82,.008,.011},{12.89,-15.11,-.22,1.08,.86,-.01,.0017},{15.37,-25.9,.179,.979,.594,-.034,.002}};
static void adv(int n,double dt){for(int i=0;i<n;i++){B*p=&b[i];for(int j=i+1;j<n;j++){B*q=&b[j];double dx=p->x-q->x,dy=p->y-q->y,dz=p->z-q->z;double d2=dx*dx+dy*dy+dz*dz;double mag=dt/(d2*sqrt(d2));p->vx-=dx*q->m*mag;p->vy-=dy*q->m*mag;p->vz-=dz*q->m*mag;q->vx+=dx*p->m*mag;q->vy+=dy*p->m*mag;q->vz+=dz*p->m*mag;}}for(int i=0;i<n;i++){b[i].x+=dt*b[i].vx;b[i].y+=dt*b[i].vy;b[i].z+=dt*b[i].vz;}}
int main(){for(int i=0;i<200000;i++)adv(5,.01);printf("%.6f\n",b[0].x);return 0;}
