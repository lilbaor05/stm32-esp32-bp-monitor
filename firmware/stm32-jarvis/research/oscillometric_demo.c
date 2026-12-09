/* Offline synthetic envelope demonstration only. Not a medical algorithm. */
#include <stdio.h>
#include <stddef.h>
static double cross(double p0,double p1,double a0,double a1,double target){
 return p0+(p1-p0)*(target-a0)/(a1-a0);
}
int main(void){
 const double p[]={180,160,140,120,100,90,80,60,40};
 const double a[]={0.1,0.2,0.35,0.5,0.85,1.0,0.7,0.3,0.1};
 const size_t n=sizeof(p)/sizeof(p[0]); size_t m=0;
 for(size_t i=1;i<n;i++) if(a[i]>a[m])m=i;
 double sys=0,dia=0; int s=0,d=0;
 for(size_t i=m;i>0;i--) if(a[i]>=0.5*a[m] && a[i-1]<0.5*a[m]){sys=cross(p[i-1],p[i],a[i-1],a[i],0.5*a[m]);s=1;break;}
 for(size_t i=m;i+1<n;i++) if(a[i]>=0.7*a[m] && a[i+1]<0.7*a[m]){dia=cross(p[i],p[i+1],a[i],a[i+1],0.7*a[m]);d=1;break;}
 if(!s||!d){puts("Incomplete synthetic envelope");return 1;}
 printf("SIMULATED ONLY: SYS %.1f DIA %.1f MAP %.1f\n",sys,dia,p[m]);
 return 0;
}
