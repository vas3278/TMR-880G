#ifndef TR_V3_POWER_H
#define TR_V3_POWER_H
#include <stdint.h>
/* Experimental VHF correction from measured F4HWN curves.
 * Units: Hz, tenths of a watt, PA DAC counts. No factory writes.
 * Preserve reference frequency interpolation to isolate power scaling.
 * Never extrapolate PA above measured reference HIGH. */
static inline unsigned tr_v3_power_lerp(unsigned a,unsigned b,unsigned n,unsigned d){
 return (unsigned)((int)a+((int)b-(int)a)*(int)n/(int)d);
}
static inline unsigned tr_v3_power_target(uint32_t hz,unsigned step,const unsigned ref[3]){
 if(step>2)return 0;
 unsigned n=hz<=145625000u?0:hz>=156300000u?10675u:(hz-145625000u)/1000u;
 const unsigned lo[3]={9,30,64},hi[3]={12,56,100};
 unsigned w[3];for(unsigned j=0;j<3;j++)w[j]=tr_v3_power_lerp(lo[j],hi[j],n,10675u);
 unsigned t=step==0?10:step==1?30:tr_v3_power_lerp(60,100,n,10675u);
 if(t<=w[0])return ref[0]*t/w[0];
 for(unsigned j=1;j<3;j++)if(t<=w[j])return tr_v3_power_lerp(ref[j-1],ref[j],t-w[j-1],w[j]-w[j-1]);
 return ref[2];
}
static inline uint8_t tr_v3_power_reference(uint8_t v,unsigned level){
 unsigned p=level==0?(unsigned)v*4/6:level==1?(unsigned)v*3/4:(unsigned)v+24;
 return p>254?254:(uint8_t)p;
}
#endif
