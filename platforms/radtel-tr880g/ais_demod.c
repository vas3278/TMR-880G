#include "ais_demod.h"
#include <string.h>
#define WIN 100u /* five 2400 Hz periods, 20 symbols */
#define HISTORY_MASK (RT_AIS_HISTORY-1u)
#define PERIOD_Q8 (5u*256u)
#define PERIOD_Q16 (5*65536)
#define MAX_TRACK_SYMBOLS 1500u
#define HINT_AHEAD 128
#define HINT_AGE 192
/* Q6 sine/cosine; Fs=5*9600, training after NRZI is ++--.
 * O(1) rolling quadrature and energy sums; no floating point or FFT. */
static const int8_t sine[20]={0,20,38,52,61,64,61,52,38,20,0,-20,-38,-52,-61,-64,-61,-52,-38,-20};
static int32_t clamp(int32_t x,int32_t lo,int32_t hi){return x<lo?lo:x>hi?hi:x;}
static int32_t abs32(int32_t x){return x<0?-x:x;}
static int32_t get(const RtAisDemod *s,uint32_t i){return s->pcm[i&HISTORY_MASK];}
static int32_t interp(const RtAisDemod *s,uint32_t q){
 uint32_t k=q>>8;int32_t a=get(s,k),b=get(s,k+1u);
 return a*256+(b-a)*(int32_t)(q&255u);
}
static int32_t sym_q8(const RtAisDemod *s,uint32_t q){
 return (interp(s,q-256u)+interp(s,q)+interp(s,q+256u))/3;
}
void rt_ais_demod_reset(RtAisDemod*s){memset(s,0,sizeof *s);}
void rt_ais_demod_hint(RtAisDemod*s,uint32_t sample){
 /* DMA can be ahead of consumer. Reject stale or impossible cursor; caller
    invalidates the whole epoch on gap. Repeated high levels are not events. */
 int32_t delta=(int32_t)(sample-s->samples);
 if(delta<-HINT_AGE||delta>512)return;
 s->hint_sample=sample;s->hint_valid=true;s->modem_hints++;
}
static bool hint_near(RtAisDemod*s,uint32_t k){
 if(!s->hint_valid)return false;
 int32_t d=(int32_t)(k-s->hint_sample);
 if(d>HINT_AGE){s->hint_valid=false;return false;}
 return d>=-HINT_AHEAD;
}
static void release_lock(RtAisDemod*s){
 s->locked=s->track_flag=false;s->track_symbols=0;memset(&s->locked_bits,0,sizeof s->locked_bits);
}
/* Seed the bit decoder with the actual pre-trigger samples, not imaginary
 * training bits. Search all 5 sample phases and 4 cyclic patterns; inverted
 * discriminator sign is immaterial to NRZI. */
static void acquire(RtAisDemod*s,uint32_t k,bool assisted){
 uint32_t first=k-(WIN-1u);
 int32_t dc=s->tone_sum*256/(int32_t)WIN;
 int32_t best=-1,best_amp=0;unsigned offset=0;
 for(unsigned p=0;p<5;p++){
  int32_t v[19];
  for(unsigned j=0;j<19;j++)v[j]=sym_q8(s,(first+1u+p+j*5u)<<8)-dc;
  for(unsigned shift=0;shift<4;shift++){
   int32_t corr=0;for(unsigned j=0;j<19;j++)corr+=((j+shift)&2u)?-v[j]:v[j];
   corr=abs32(corr);
   if(corr>best){best=corr;best_amp=corr/19;offset=p;}
  }
 }
 if(best_amp<4*256)return;
 release_lock(s);
 s->locked=true;s->lock_sample=k;s->period_q16=PERIOD_Q16;
 s->track_dc_q8=dc;s->track_amp_q8=best_amp;
 /* Replay training using selected phase. No FCS is accepted from history. */
 uint32_t c=first+1u+offset;
 RtAisMessage unused;
 for(unsigned j=0;j<19;j++,c+=5u){
  int32_t level=sym_q8(s,c<<8)-dc;
  (void)rt_ais_symbol(&s->locked_bits,level>=0,0,&unused);
  s->prev_level=level;s->track_prev=true;
 }
 s->next_q8=c<<8;
 s->preambles++;if(assisted)s->assisted_preambles++;
 s->hint_valid=false;
}
/* Use preamble DC and amplitude instead of a moving average through long
 * runs. A transition-directed zero-crossing loop adjusts fractional phase and
 * the sample/symbol period. All gains and corrections are bounded. */
static int track(RtAisDemod*s,uint32_t k,uint32_t now,RtAisMessage*m){
 if(!s->locked)return 0;
 uint32_t q=s->next_q8;
 if((int32_t)((k<<8)-q)<512)return 0; /* wait for interpolation + late sample */
 int32_t v=sym_q8(s,q)-s->track_dc_q8,amp=s->track_amp_q8;
 bool level=v>=0;
 int32_t correction=0;
 if(s->track_prev&&(s->prev_level>=0)!=level&&abs32(v)>amp/3&&abs32(s->prev_level)>amp/3){
  uint32_t half=(uint32_t)((s->period_q16+256)>>9);
  int32_t mid=interp(s,q-half)-s->track_dc_q8;
  correction=clamp((level?-mid:mid)*32/(amp?amp:1),-48,48);
  s->period_q16=clamp(s->period_q16+correction*8,PERIOD_Q16-5*655,PERIOD_Q16+5*655);
 }
 s->next_q8=q+(uint32_t)((s->period_q16+128)>>8)+(uint32_t)correction;
 /* Conservative decision-directed DC and gain; never learn from a weak
    symbol, clip, or the preamble's own transition samples. */
 if(s->track_prev&&(s->prev_level>=0)==level&&abs32(v)>amp/2&&abs32(v)<amp*2){
  int32_t residual=v-(level?amp:-amp);
  s->track_dc_q8+=clamp(residual,-amp/4,amp/4)/128;
  s->track_amp_q8=clamp(amp+(abs32(v)-amp)/128,4*256,4096*256);
 }
 s->prev_level=v;s->track_prev=true;s->track_symbols++;
 int r=rt_ais_symbol(&s->locked_bits,level,now,m);
 if(s->locked_bits.in_frame)s->track_flag=true;
 if(r||(!s->track_flag&&s->track_symbols>40)||s->track_symbols>MAX_TRACK_SYMBOLS)release_lock(s);
 return r;
}
static void observe(RtAisDemod*s,int16_t sample,uint32_t k){
 int32_t v=sample/8,old=s->tone_filled>=WIN?get(s,k-WIN):0,delta=v-old;
 if(s->tone_filled<WIN)s->tone_filled++;
 s->pcm[k&HISTORY_MASK]=(int16_t)v;
 unsigned p=s->tone_phase;s->tone_phase=(uint8_t)((p+1u)%20u);
 s->tone_i+=delta*sine[(p+5u)%20u];s->tone_q+=delta*sine[p];
 s->tone_sum+=delta;s->tone_sq+=v*v-old*old;
 if(s->tone_filled<WIN||p%5u!=4u)return;
 /* E of centered samples times N. Using integer Q6 tone amplitudes avoids
    overflow even at full PCM range. 1000 = perfect sinusoid, not SNR. */
 int64_t e=(int64_t)WIN*s->tone_sq-(int64_t)s->tone_sum*s->tone_sum;
 if(e<(int64_t)WIN*WIN*16){s->corr=0;return;}
 int64_t iq=(int64_t)s->tone_i*s->tone_i+(int64_t)s->tone_q*s->tone_q;
 int64_t score=2000*iq/(4096*e);
 s->corr=(uint16_t)(score>1000?1000:score);
 bool hint=hint_near(s,k);
 /* Never lock using CMX alone. Its detector only lowers the acquisition
    threshold; CRC + valid frame remains mandatory on both paths. */
 if(!s->locked&&s->corr>=(hint?420u:600u))acquire(s,k,hint&&s->corr<600u);
}
int rt_ais_demod_sample(RtAisDemod*s,int16_t sample,uint32_t now,RtAisMessage*m){
 uint32_t k=s->samples++;
 if(!s->adaptive_disabled)observe(s,sample,k);
 int r=s->adaptive_disabled?0:track(s,k,now,m);
 if(r<0)s->bad++;
 bool adaptive_good=r>0;
 /* Previous five-phase slicer is an independent safety net, including
    without modem or if the preamble was partially missed. */
 int32_t x=(int32_t)sample*256;
 if(!k)s->dc_q8=x;
 else s->dc_q8+=(x-s->dc_q8)/128;
 int32_t centered=(x-s->dc_q8)/256;
 s->sum-=s->hist[s->index];s->hist[s->index]=centered;s->sum+=centered;s->index=(uint8_t)((s->index+1)%3);
 unsigned p=s->phase_index;s->phase_index=(uint8_t)((p+1)%RT_AIS_PHASES);
 if(adaptive_good){s->adaptive_frames++;goto good;}
 if(s->filled<3){s->filled++;return 0;}
 if(s->baseline_disabled)return 0;
 r=rt_ais_symbol(&s->phase[p],s->sum>=0,now,m);
 if(r<0){s->bad++;return 0;}
 if(r>0){s->baseline_frames++;goto good;}
 return 0;
good:
 s->frames++;memset(s->phase,0,sizeof s->phase);release_lock(s);
 s->hint_valid=false;return 1;
}
bool rt_ais_demod_busy(const RtAisDemod*s){
 if(s->locked&&s->track_flag)return true;
 for(unsigned i=0;i<RT_AIS_PHASES;i++)if(s->phase[i].in_frame)return true;
 return false;
}
