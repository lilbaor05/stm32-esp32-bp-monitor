#include "bp_live.h"
#define CAP 1200u
#define BEATS 160u
static uint32_t ts[CAP];
static int32_t p[CAP], ac[CAP];
static unsigned n;
static bp_debug dbg;
bp_debug bp_live_debug(void){return dbg;}
void bp_live_error(void){dbg.errors++;}
static int32_t amp[BEATS], pres[BEATS], env[BEATS];
static uint32_t bt[BEATS];
void bp_live_reset(void){n=0;dbg=(bp_debug){0};}
void bp_live_add(uint32_t ms,int32_t p10){
    if(n>=CAP || p10<0 || p10>3001){bp_live_error();return;}
    if(ms>180000u || (n && (ms<=ts[n-1] || ms-ts[n-1]<50u))){bp_live_error();return;}
    ts[n]=ms;p[n++]=p10;dbg.samples=n;
    if(n>1)dbg.avg_ms=(ts[n-1]-ts[0])/(n-1);
}
static int cross(int p0,int p1,int a0,int a1,int a){
    return p0+(p1-p0)*(a-a0)/(a1-a0);
}
static unsigned detect_peaks(unsigned top,unsigned end){
    if(end<=top+2u)return 0;
    unsigned limit=end+1;
    if(ts[end]-ts[top]>(end-top)*180u){dbg.code=2;return 0;}
    for(unsigned i=top+1;i<limit;i++)if(ts[i]-ts[i-1]>300u){dbg.code=2;return 0;}
    /* Centered local linear baseline: estimate slope + intercept around each
       sample, using actual timestamps. Subtraction is a high-pass operation.
       Then a short weighted three-point smoother suppresses spikes. */
    unsigned l=top,h=top;
    for(unsigned i=top;i<limit;i++){
        while(l<i && ts[i]-ts[l]>600u)l++;
        while(h+1<limit && ts[h+1]-ts[i]<=600u)h++;
        int32_t s=0, sx=0, sy=0, sxx=0, sxy=0;
        for(unsigned j=l;j<=h;j++){
            int32_t x=((int32_t)ts[j]-(int32_t)ts[i])/20;
            int32_t y=p[j]-p[i];
            s++;sx+=x;sy+=y;sxx+=x*x;sxy+=x*y;
        }
        int32_t den=s*sxx-sx*sx;
        ac[i]=den?-(sy*sxx-sx*sxy)/den:0;
    }
    int32_t prev=ac[top];
    for(unsigned i=top+1;i+1<limit;i++){
        int32_t old=ac[i];ac[i]=(prev+2*old+ac[i+1])/4;prev=old;
    }
    unsigned m=0;int32_t trough=0;unsigned last=0;int have=0;
    for(unsigned i=top+2;i+2<limit;i++){
        if(ts[i]-ts[top]<700u || ts[end]-ts[i]<700u)continue;
        if(ac[i]<trough)trough=ac[i];
        if(ac[i]>ac[i-1] && ac[i]>=ac[i+1] && ac[i]>0){
            int32_t a=ac[i]-trough;
            if(a<4)continue;
            if(have && ts[i]-ts[last]<300u)continue;
            if(m>=BEATS){dbg.code=9;return 0;}
            amp[m]=a;pres[m]=p[i]-ac[i];bt[m]=ts[i];m++;dbg.peaks=m;
            last=i;have=1;trough=0;
        }
    }
    return m;
}
static int pulse_from_peaks(unsigned m){
    if(m<2)return 0;
    uint32_t sum=0,c=0;
    for(unsigned i=1;i<m;i++){
        uint32_t dt=bt[i]-bt[i-1];
        if(dt>=300u && dt<=1500u){sum+=dt;c++;}
    }
    if(c>=5 && c*4>=(m-1)*3)return (60000u*c+sum/2)/sum;
    return 0;
}

bp_result bp_live_finish(void){
    bp_result r={0,0,0,0,0};
    dbg.code=0;dbg.peaks=0;dbg.avg_ms=0;dbg.max_ms=0;
    if(n>1){dbg.avg_ms=(ts[n-1]-ts[0])/(n-1);for(unsigned i=1;i<n;i++)if(ts[i]-ts[i-1]>dbg.max_ms)dbg.max_ms=ts[i]-ts[i-1];}
    if(dbg.errors>n/20u){dbg.code=8;return r;}
    if(n<70 || ts[n-1]-ts[0]<8000u){dbg.code=1;return r;}
    /* Find the strongest ordered pressure decline, not just the last sample.
       Keep the original minimum span and sample count; bench research only. */
    unsigned top=0, end=0, high=0;
    int32_t best=0;
    for(unsigned i=1;i<n;i++){
        if(p[i]>p[high])high=i;
        int32_t drop=p[high]-p[i];
        if(drop>best || (drop==best && i-high>end-top)){
            best=drop;top=high;end=i;
        }
    }
    dbg.pmax=p[top];dbg.pmin=p[end];dbg.drop=best;dbg.nd=end-top+1;
    /* If the largest drop is too short, look for a sufficiently long
       ordered decline instead. Never manufacture missing crossings. */
    if(dbg.nd<65 || best<500){
        unsigned hi=0; int32_t span=0;
        for(unsigned i=64;i<n;i++){
            if(p[i-64]>p[hi])hi=i-64;
            if(p[hi]-p[i]>span){span=p[hi]-p[i];top=hi;end=i;}
        }
        best=span;
        dbg.pmax=p[top];dbg.pmin=p[end];dbg.drop=best;dbg.nd=end-top+1;
    }
    int decline_ok=(dbg.nd>=65 && best>=500);
    /* Pulse is computed independently on the longest continuous segment.
       Pressure crossings use only the selected decline, never the pulse result. */
    unsigned lo=0, plo=0, phi=0;
    for(unsigned i=1;i<n;i++){
        if(ts[i]-ts[i-1]>300u)lo=i;
        if(ts[i]-ts[lo]>ts[phi]-ts[plo]){plo=lo;phi=i;}
    }
    if(phi-plo>=2u){unsigned count=detect_peaks(plo,phi);r.pulse=pulse_from_peaks(count);}
    dbg.code=0;dbg.peaks=0;
    if(!decline_ok){dbg.code=3;return r;}
    unsigned m=detect_peaks(top,end);
    if(!m && dbg.code)return r;

    if(m<9){dbg.code=4;return r;}
    unsigned k=0;
    for(unsigned i=0;i<m;i++){
        env[i]= (i && i+1<m)?(amp[i-1]+2*amp[i]+amp[i+1])/4:amp[i];
        if(env[i]>env[k])k=i;
    }
    if(env[k]<8){dbg.code=10;return r;}
    int a=env[k]*50/100,b=env[k]*70/100,sys=-1,dia=-1;
    for(unsigned i=k;i>1;i--)if(env[i]>=a && env[i-1]<a && env[i-2]<a && pres[i-1]>pres[i]){
        sys=cross(pres[i-1],pres[i],env[i-1],env[i],a);break;}
    for(unsigned i=k;i+2<m;i++)if(env[i]>=b && env[i+1]<b && env[i+2]<b && pres[i]>pres[i+1]){
        dia=cross(pres[i],pres[i+1],env[i],env[i+1],b);break;}
    r.map=(pres[k]+5)/10;
    if(k>=2 && sys>pres[k])r.sys=(sys+5)/10;
    if(k+2<m && dia>0 && dia<pres[k])r.dia=(dia+5)/10;
    r.valid=(r.sys>0 && r.dia>0 && r.sys>r.dia);
    dbg.code=!r.sys?5:!r.dia?6:0;
    return r;
}

/* V8: use measured peak-to-trough amplitudes grouped in 1 s slots.
 * A slot without a detected beat is missing, not zero amplitude. */
static int32_t amplitude_data[BP_SLOTS];
static int32_t envelope_data[BP_SLOTS];
static uint8_t amplitude_valid[BP_SLOTS];
static unsigned slot_indices[BP_SLOTS];

static int calculate_sys(const int32_t *cuff, unsigned peak){
    int32_t target=envelope_data[slot_indices[peak]]*50/100;
    for(unsigned j=peak;j>0;j--){
        unsigned a=slot_indices[j-1], b=slot_indices[j];
        if(b-a>2u || cuff[a]<=cuff[b])continue;
        if(envelope_data[a]<target && envelope_data[b]>=target){
            int32_t v=cross(cuff[a],cuff[b],envelope_data[a],envelope_data[b],target);
            if(v>cuff[slot_indices[peak]])return (v+5)/10;
        }
    }
    return 0;
}
static int calculate_dia(const int32_t *cuff,unsigned peak,unsigned count){
    int32_t target=envelope_data[slot_indices[peak]]*70/100;
    for(unsigned j=peak;j+1<count;j++){
        unsigned a=slot_indices[j],b=slot_indices[j+1];
        if(b-a>2u || cuff[a]<=cuff[b])continue;
        if(envelope_data[a]>=target && envelope_data[b]<target){
            int32_t v=cross(cuff[a],cuff[b],envelope_data[a],envelope_data[b],target);
            if(v>0 && v<cuff[slot_indices[peak]])return (v+5)/10;
        }
    }
    return 0;
}

bp_result bp_live_finish30(const int32_t cuff[BP_SLOTS],const uint8_t valid[BP_SLOTS],unsigned count){
    bp_result r={0};
    if(count!=BP_SLOTS || n<70 || ts[n-1]-ts[0]<8000u || dbg.errors>n/20u)return r;
    for(unsigned i=0;i<BP_SLOTS;i++){amplitude_data[i]=0;envelope_data[i]=0;amplitude_valid[i]=0;}
    /* Pulse is independent of pressure trend and pressure ratio crossings. */
    unsigned lo=0, plo=0, phi=0;
    for(unsigned i=1;i<n;i++){
        if(ts[i]-ts[i-1]>300u)lo=i;
        if(ts[i]-ts[lo]>ts[phi]-ts[plo]){plo=lo;phi=i;}
    }
    if(phi>plo+2u)r.pulse=pulse_from_peaks(detect_peaks(plo,phi));
    /* Locate the strongest sufficiently long ordered decline in fast samples. */
    unsigned top=0,end=0,high=0;int32_t drop=0;
    for(unsigned i=64;i<n;i++){
        if(p[i-64]>p[high])high=i-64;
        if(p[high]-p[i]>drop){drop=p[high]-p[i];top=high;end=i;}
    }
    if(drop<500)return r;
    unsigned beats=detect_peaks(top,end);
    if(beats<7)return r;
    for(unsigned j=0;j<beats;j++){
        unsigned slot=bt[j]/1000u;
        if(slot>=BP_SLOTS || !valid[slot])continue;
        if(amp[j]>amplitude_data[slot])amplitude_data[slot]=amp[j];
        amplitude_valid[slot]=1;
    }
    unsigned k=0;
    for(unsigned i=0;i<BP_SLOTS;i++)if(amplitude_valid[i])slot_indices[k++]=i;
    if(k<7)return r;
    unsigned peak=0;
    for(unsigned j=0;j<k;j++){
        unsigned i=slot_indices[j];
        int32_t a=amplitude_data[i];
        if(j>0 && j+1<k && i-slot_indices[j-1]<=2u && slot_indices[j+1]-i<=2u)
            a=(amplitude_data[slot_indices[j-1]]+2*a+amplitude_data[slot_indices[j+1]])/4;
        envelope_data[i]=a;
        if(a>envelope_data[slot_indices[peak]])peak=j;
    }
    if(envelope_data[slot_indices[peak]]<8)return r;
    r.map=(cuff[slot_indices[peak]]+5)/10;
    r.sys=calculate_sys(cuff,peak);
    r.dia=calculate_dia(cuff,peak,k);
    r.valid=(r.sys>0 && r.dia>0 && r.sys>r.dia);
    return r;
}

/* V9: arithmetic CUFF statistics, NOT systolic/diastolic BP. */
bp_result bp_cuff_stats30(const int32_t cuff[BP_SLOTS], const uint8_t valid[BP_SLOTS], unsigned count){
    bp_result r={0};
    /* Pulse is independent and remains an experimental waveform estimate. */
    if(n>=70 && ts[n-1]-ts[0]>=8000u && dbg.errors<=n/20u){
        unsigned lo=0, plo=0, phi=0;
        for(unsigned i=1;i<n;i++){
            if(ts[i]-ts[i-1]>300u)lo=i;
            if(ts[i]-ts[lo]>ts[phi]-ts[plo]){plo=lo;phi=i;}
        }
        if(phi>plo+2u)r.pulse=pulse_from_peaks(detect_peaks(plo,phi));
    }
    /* Require all thirty actual readings; never substitute missing readings. */
    if(count!=BP_SLOTS)return r;
    int32_t sorted[BP_SLOTS];
    for(unsigned i=0;i<BP_SLOTS;i++){
        if(!valid[i])return r;
        sorted[i]=cuff[i];
    }
    for(unsigned i=1;i<BP_SLOTS;i++){
        int32_t v=sorted[i];unsigned j=i;
        while(j && sorted[j-1]>v){sorted[j]=sorted[j-1];j--;}
        sorted[j]=v;
    }
    int32_t low=0,high=0;
    for(unsigned i=0;i<15;i++){low+=sorted[i];high+=sorted[i+15];}
    /* Inputs are tenths of mmHg. Round mean to nearest whole mmHg. */
    r.dia=(low+75)/150;
    r.sys=(high+75)/150;
    r.valid=1; /* even equal or zero means are legitimate statistics */
    return r;
}
