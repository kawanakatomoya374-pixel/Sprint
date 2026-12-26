#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static const char*p;static int cnt,dep;static double sum;
static void ws(void){while(*p==' '||*p=='\n'||*p=='\t')p++;}
static void val(void){ws();cnt++;switch(*p){case '{':p++;dep++;ws();while(*p!='}'){val();ws();if(*p==':')p++;val();ws();if(*p==',')p++;ws();}p++;dep--;break;case '[':p++;ws();while(*p!=']'){val();ws();if(*p==',')p++;ws();}p++;break;case '"':p++;while(*p!='"'){if(*p=='\\')p++;p++;}p++;break;case 't':p+=4;break;case 'f':p+=5;break;case 'n':p+=4;break;default:{int neg=0;double v=0,f=.1;if(*p=='-'){neg=1;p++;}while(*p>='0'&&*p<='9')v=v*10+(*p++-'0');if(*p=='.'){p++;while(*p>='0'&&*p<='9'){v+=(*p++-'0')*f;f*=.1;}}sum+=neg?-v:v;}}}
int main(){static char b[60000];int n=0;b[n++]='[';for(int i=0;i<800;i++){n+=sprintf(b+n,"%s{\"id\": %d, \"name\": \"item %d\", \"v\": [%d.5, -%d, true, null]}",i?", ":"",i,i,i*3,i);}b[n++]=']';b[n]=0;for(int i=0;i<200;i++){p=b;val();}printf("%d %.3f\n",cnt,sum);return 0;}
