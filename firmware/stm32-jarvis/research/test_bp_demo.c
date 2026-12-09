#include <stdio.h>
#include "bp_demo.h"
int main(void){bp_result r=bp_demo_run(); printf("SIMULATED ONLY: valid=%d SYS=%d DIA=%d MAP=%d PULSE=%d\n",r.valid,r.sys,r.dia,r.map,r.pulse);return !(r.valid && r.sys>r.map && r.map>r.dia && r.pulse>=70 && r.pulse<=73);}
