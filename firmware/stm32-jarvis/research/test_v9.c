#include "bp_live.h"
#include <assert.h>
#include <stdio.h>
int main(void){
 int32_t cuff[30]; uint8_t valid[30];
 bp_live_reset();
 for(unsigned i=0;i<30;i++){cuff[i]=(30-i)*100;valid[i]=1;}
 bp_result r=bp_cuff_stats30(cuff,valid,30);
 assert(r.valid && r.sys==230 && r.dia==80 && !r.pulse);
 printf("descending: SYS DEMO=%d DIA DEMO=%d\n",r.sys,r.dia);
 for(unsigned i=0;i<30;i++)cuff[i]=0;
 r=bp_cuff_stats30(cuff,valid,30);assert(r.valid && !r.sys && !r.dia);
 for(unsigned i=0;i<30;i++)cuff[i]=1000;
 r=bp_cuff_stats30(cuff,valid,30);assert(r.valid && r.sys==100 && r.dia==100);
 valid[4]=0;r=bp_cuff_stats30(cuff,valid,30);assert(!r.valid);
 r=bp_cuff_stats30(cuff,valid,29);assert(!r.valid);
 puts("PASS: zero, equal values, missing sample, short window");
 return 0;
}
