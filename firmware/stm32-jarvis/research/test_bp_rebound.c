#include "bp_live.h"
#include <stdio.h>
#include <math.h>
int main(void){
 bp_live_reset();
 for(unsigned i=0;i<550;i++){
 double p=180.0-i*0.24;
 double a=5.0*exp(-pow((p-95.0)/35.0,2));
 int raw=(int)round((p+a*sin(2*3.141592653589793*1.2*i*.12))/0.750062);
 bp_live_add(i*120,(int)round(raw*7.50062));
 }
 for(unsigned i=550;i<850;i++)bp_live_add(i*120,1750);
 bp_result r=bp_live_finish();printf("fixture: valid=%d SYS=%d DIA=%d MAP=%d BPM=%d\n",r.valid,r.sys,r.dia,r.map,r.pulse);
 if(!r.valid)return 1;
 bp_live_reset();for(unsigned i=0;i<550;i++)bp_live_add(i*120,1800-i*2);
 r=bp_live_finish();printf("no pulse: valid=%d\n",r.valid);return r.valid?2:0;
}
