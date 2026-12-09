#include "bp_live.h"
#include <math.h>
#include <stdio.h>
static bp_result fixture(double start,double end,int oscillation){
 int32_t cuff[30]={0};uint8_t valid[30]={0};
 bp_live_reset();
 for(unsigned i=0;i<250;i++){
  double p=start+(end-start)*i/249.0;
  double a=oscillation?5.0*exp(-pow((p-95.0)/35.0,2)):0;
  int raw=(int)round((p+a*sin(2*3.141592653589793*1.2*i*.12))/0.750062);
  int32_t v=(int)round(raw*7.50062);
  bp_live_add(i*120,v);
  cuff[i*120/1000]=v; valid[i*120/1000]=1;
 }
 return bp_live_finish30(cuff,valid,30);
}
int main(void){
 bp_result a=fixture(180,48,1),b=fixture(95,95,1),c=fixture(180,48,0);
 printf("full: %d %d %d\npulse only: %d %d %d\nno oscillation: %d %d %d\n",a.sys,a.dia,a.pulse,b.sys,b.dia,b.pulse,c.sys,c.dia,c.pulse);
 return !(a.sys>a.dia && a.dia>0 && a.pulse>0 && !b.sys && !b.dia && b.pulse>0 && !c.sys && !c.dia && !c.pulse);
}
