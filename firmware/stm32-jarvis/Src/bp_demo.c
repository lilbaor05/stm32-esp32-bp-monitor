#include "bp_demo.h"
/* Synthetic fixture only: never accepts sensor input. 50 Hz virtual clock. */
bp_result bp_demo_run(void) {
    const int pressure[]={180,160,140,120,100,90,80,60,40};
    const int amplitude[]={10,20,35,50,85,100,70,30,10};
    int env[9]={0}, peak=0, sum=0, intervals=0, prev=-1;
    int baseline=0, lp=0, before=0, older=0;
    int s=-1,d=-1;
    bp_result r={0,0,0,0,0};
    /* Repeated triangular pulses, period 42 samples; independent virtual input. */
    for(int k=0;k<9;k++) {
        baseline=pressure[k]*100; lp=0; before=0; older=0;
        for(int j=0;j<210;j++) {
            int phase=j%42;
            int raw=pressure[k]*100+amplitude[k]*(phase<=21?phase:42-phase);
            baseline+=(raw-baseline)/32; /* slow baseline estimate */
            lp+=(raw-baseline-lp)/4; /* low pass of baseline-removed signal */
            if(j>=42 && before>older && before>=lp && before>0) {
                int t=k*210+j-1;
                if(prev>=0 && t-prev>=38 && t-prev<=46) {sum+=t-prev;intervals++;}
                prev=t;
                if(j>=84 && before>env[k]) env[k]=before;
            }
            older=before;before=lp;
        }
        if(env[k]>env[peak]) peak=k;
    }
    if(peak==0||peak==8||!intervals||!env[peak]) return r;
    int a=env[peak]*50/100,b=env[peak]*70/100;
    for(int i=peak;i>0;i--) if(env[i]>=a && env[i-1]<a) {
        s=pressure[i-1]+(pressure[i]-pressure[i-1])*(a-env[i-1])/(env[i]-env[i-1]);break;
    }
    for(int i=peak;i<8;i++) if(env[i]>=b && env[i+1]<b) {
        d=pressure[i]+(pressure[i+1]-pressure[i])*(b-env[i])/(env[i+1]-env[i]);break;
    }
    if(s>pressure[peak] && d>=0 && d<pressure[peak] && sum>0) {
        r.sys=s;r.dia=d;r.map=pressure[peak];r.pulse=(3000*intervals+sum/2)/sum;r.valid=1;
    }
    return r;
}
