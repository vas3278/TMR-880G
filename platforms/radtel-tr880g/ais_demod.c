#include "ais_demod.h"
#include <string.h>
void rt_ais_demod_reset(RtAisDemod*s){memset(s,0,sizeof *s);}
int rt_ais_demod_sample(RtAisDemod*s,int16_t sample,uint32_t now,RtAisMessage*m){
 /* IIR DC estimate, tau about 128 samples (25.6 symbols). Initialize
    from first sample; acquisition preamble allows convergence. */
 int32_t x=(int32_t)sample*256;
 if(!s->samples)s->dc_q8=x;
 else s->dc_q8+=(x-s->dc_q8)/128;
 int32_t centered=(x-s->dc_q8)/256;
 s->samples++;s->sum-=s->hist[s->index];s->hist[s->index]=centered;s->sum+=centered;s->index=(uint8_t)((s->index+1)%3);
 unsigned p=s->phase_index;s->phase_index=(uint8_t)((p+1)%RT_AIS_PHASES);
 if(s->filled<3){s->filled++;return 0;}
 int r=rt_ais_symbol(&s->phase[p],s->sum>=0,now,m);
 if(r<0){s->bad++;return 0;} /* Other timing hypotheses can still succeed. */
 if(r>0){s->frames++;memset(s->phase,0,sizeof s->phase);return 1;}
 return 0;
}
bool rt_ais_demod_busy(const RtAisDemod*s){
 /* HDLC flag is a candidate only. Bounded scheduler hold protects against noise. */
 for(unsigned i=0;i<RT_AIS_PHASES;i++)if(s->phase[i].in_frame)return true;
 return false;
}
