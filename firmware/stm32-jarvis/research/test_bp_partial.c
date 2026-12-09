#include "bp_live.h"
#include <stdio.h>
#include <math.h>
static bp_result fixture(unsigned count, double start, double slope){
    bp_live_reset();
    for(unsigned i=0;i<count;i++){
        double p=start-i*slope;
        double a=5.0*exp(-pow((p-95.0)/35.0,2));
        int raw=(int)round((p+a*sin(2*3.141592653589793*1.2*i*.12))/0.750062);
        bp_live_add(i*120,(int)round(raw*7.50062));
    }
    return bp_live_finish();
}
int main(void){
    bp_result a=fixture(390,180.0,.24); /* truncated before DIA crossing */
    printf("partial A: SYS=%d DIA=%d PULSE=%d valid=%d\n",a.sys,a.dia,a.pulse,a.valid);
    bp_result b=fixture(450,105.0,.15); /* starts after SYS crossing */
    printf("partial B: SYS=%d DIA=%d PULSE=%d valid=%d\n",b.sys,b.dia,b.pulse,b.valid);
    bp_result c=fixture(160,95.0,0.0); /* no pressure descent */
    printf("pulse-only: SYS=%d DIA=%d PULSE=%d valid=%d\n",c.sys,c.dia,c.pulse,c.valid);
    return !(a.sys>0 && a.dia==0 && b.sys==0 && b.dia>0 && c.sys==0 && c.dia==0 && c.pulse>0);
}
