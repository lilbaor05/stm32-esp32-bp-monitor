#include "filter.h"
static int32_t hist[3], avg[3], sum, ema_q8;
static unsigned hi, ai, initialized;
void filter_reset(void) { initialized=0; hi=0; ai=0; sum=0; ema_q8=0; }
static int32_t median3(int32_t a,int32_t b,int32_t c) {
    int32_t t;
    if(a>b){t=a;a=b;b=t;} if(b>c){t=b;b=c;c=t;} if(a>b){t=a;a=b;b=t;} return b;
}
int32_t filter_update(int32_t sample) {
    if(!initialized){
        for(unsigned i=0;i<3;i++){hist[i]=sample;avg[i]=sample;}
        sum=3*sample; ema_q8=sample*256; initialized=1; return sample;
    }
    hist[hi]=sample; hi=(hi+1)%3;
    int32_t m=median3(hist[0],hist[1],hist[2]);
    sum-=avg[ai]; avg[ai]=m; sum+=m; ai=(ai+1)%3;
    int32_t target=(sum*256)/3;
    ema_q8+=(target-ema_q8)/2;
    return (ema_q8>=0?ema_q8+128:ema_q8-128)/256;
}
