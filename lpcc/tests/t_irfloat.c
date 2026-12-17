#include <stdio.h>
typedef struct { float x, y; } V2;
typedef struct { float x, y, z; } V3;
static V2 add2(V2 a, V2 b){ V2 r; r.x=a.x+b.x; r.y=a.y+b.y; return r; }
static float len3(V3 v){ return v.x*v.x + v.y*v.y + v.z*v.z; }
static float many(float a,float b,float c,float d,float e,float f,float g,float h,float i,float j){ return a+b*2+c*3+d*4+e*5+f*6+g*7+h*8+i*9+j*10; }
static float g_f = 2.5f;
static float tern(float a, float b){ return a > b ? a : b; }
static int cmpf(float a, float b){ int r=0; if(a<b) r|=1; if(a<=b) r|=2; if(a==b) r|=4; if(a!=b) r|=8; if(a>b) r|=16; if(a>=b) r|=32; return r; }
static double widen(float f){ return f; }
static float narrow(double d){ return (float)d; }
static unsigned long toul(float f){ return (unsigned long)f; }
static float fromi(int i, unsigned u, long l){ return i + u + l; }
int main(){
  V2 a={1,2}, b={0.5f,0.25f}; V2 c=add2(a,b); printf("%g %g\n", c.x, c.y);
  V3 v={1,2,3}; printf("%g\n", len3(v));
  printf("%g\n", many(1,2,3,4,5,6,7,8,9,10));
  g_f *= 2; g_f += 1; printf("%g\n", g_f);
  printf("%g %g\n", tern(1,2), tern(3,-1));
  printf("%d %d %d %d\n", cmpf(1,2), cmpf(2,2), cmpf(3,2), cmpf(0.0f/0.0f, 1));
  printf("%.9f %g %lu %g\n", widen(0.1f), narrow(1.0/3.0), toul(123.9f), fromi(-3, 4u, 100000000000L));
  float acc=0; for(int i=1;i<=10;i++) acc += 1.0f/i; printf("%.6f\n", acc);
  return 0; }
