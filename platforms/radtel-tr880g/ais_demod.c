#include "ais_demod.h"
#include <string.h>
#define WIN 100u /* five 2400 Hz periods, 20 symbols */
#define HISTORY_MASK (RT_AIS_HISTORY-1u)
#define PERIOD_Q8 (5u*256u)
#define PERIOD_Q16 (5*65536)
#define MAX_TRACK_SYMBOLS 1500u
#define AGILE_LOOK 5u
#define AGILE_MASK (RT_AIS_AGILE_HISTORY-1u)
#define SEED_SYMBOLS 19u
_Static_assert((RT_AIS_AGILE_HISTORY&AGILE_MASK)==0 && RT_AIS_AGILE_HISTORY>=2u*AGILE_LOOK+2u,"agile ring capacity");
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
static void release_slow(RtAisDemod*s){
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
 release_slow(s);
 memset(&s->agile,0,sizeof s->agile);
 s->locked=!s->slow_disabled;s->lock_sample=k;s->period_q16=PERIOD_Q16;
 s->track_dc_q8=dc;s->track_amp_q8=best_amp;
 /* Replay training using selected phase. No FCS is accepted from history. */
 uint32_t c=first+1u+offset;
 RtAisMessage unused;RtAisAgile *f=&s->agile;
 f->active=!s->agile_disabled;f->level_live=f->delta_live=f->active;f->period_q16=PERIOD_Q16;
 f->upper=dc+best_amp;f->lower=dc-best_amp;
 int32_t noise=0;
 for(unsigned j=0;j<SEED_SYMBOLS;j++,c+=5u){
  int32_t raw=sym_q8(s,c<<8),level=raw-dc;
  (void)rt_ais_symbol(&s->locked_bits,level>=0,0,&unused);
  s->prev_level=level;s->track_prev=true;
  f->symbol[j&AGILE_MASK]=raw;f->prior=raw;f->count++;
  f->delta_level=level>=0;
  (void)rt_ais_symbol(&f->level_bits,level>=0,0,&unused);
  (void)rt_ais_symbol(&f->delta_bits,level>=0,0,&unused);
  noise+=abs32(abs32(level)-best_amp);
 }
 f->noise=noise/(int32_t)SEED_SYMBOLS;f->next_q8=c<<8;
 s->next_q8=c<<8;
 s->preambles++;if(assisted)s->assisted_preambles++;
 s->hint_valid=false;
}
/* Use preamble DC and amplitude instead of a moving average through long
 * runs. A transition-directed zero-crossing loop adjusts fractional phase and
 * the sample/symbol period. All gains and corrections are bounded. */
static bool closing(const RtAisBits*b,bool level){
 /* n excludes the incoming bit; a second flag after >8 raw bits ends even
    a CRC-valid but unsupported payload, which returns zero from decode. */
 return b->have_prev&&b->in_frame&&b->n>=8u&&
  (uint8_t)((b->shift<<1)|(b->prev==(unsigned)level))==0x7e;
}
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
 bool end=closing(&s->locked_bits,level);
 int r=rt_ais_symbol(&s->locked_bits,level,now,m);
 if(s->locked_bits.in_frame)s->track_flag=true;
 if(r||end||(!s->track_flag&&s->track_symbols>40)||s->track_symbols>MAX_TRACK_SYMBOLS)release_slow(s);
 return r;
}
/* Short lookahead gives both L/H observations around the current symbol.
 * Independent PLL uses the midpoint of the two consecutive symbol centers,
 * not the possibly stale DC threshold. A second hypothesis detects changes
 * of level directly (NRZI); a constant offset cancels in the difference.
 * Fixed-size ring; bounded integer work; no FFT, allocation or bit repair. */
static int agile_track(RtAisDemod*s,uint32_t k,uint32_t now,RtAisMessage*m){
 RtAisAgile*f=&s->agile;
 if(!f->active)return 0;
 uint32_t q=f->next_q8;
 if((int32_t)((k<<8)-q)<512)return 0;
 int32_t raw=sym_q8(s,q),d=raw-f->prior;
 int32_t amp=(f->upper-f->lower)/2,correction=0;
 if(amp<4*256)amp=4*256;
 if(abs32(d)>amp&&abs32(d)<amp*4){
  uint32_t half=(uint32_t)((f->period_q16+256)>>9);
  int32_t mid=interp(s,q-half)-(raw+f->prior)/2;
  correction=clamp((d>0?-mid:mid)*32/amp,-48,48);
  f->period_q16=clamp(f->period_q16+correction*8,PERIOD_Q16-5*655,PERIOD_Q16+5*655);
 }
 f->next_q8=q+(uint32_t)((f->period_q16+128)>>8)+(uint32_t)correction;
 f->prior=raw;
 unsigned n=f->count++;f->symbol[n&AGILE_MASK]=raw;
 if(n<SEED_SYMBOLS+AGILE_LOOK)return 0;
 unsigned center=n-AGILE_LOOK;
 int32_t lo=raw,hi=raw;
 for(unsigned j=n-2u*AGILE_LOOK;j<n;j++){
  int32_t x=f->symbol[j&AGILE_MASK];if(x<lo)lo=x;if(x>hi)hi=x;
 }
 /* Separate level trackers. Fast updates for sizeable coherent changes,
    slow updates for jitter. Reject an unresolved pair of clusters. */
 int32_t span=hi-lo;bool quiet_update=false;
 if(span>=8*256&&span>=3*f->noise){
  int32_t du=hi-f->upper,dl=lo-f->lower;
  int32_t gate=amp/2;if(2*f->noise>gate)gate=2*f->noise;
  unsigned gain=abs32(du+dl)>gate||abs32(du-dl)>gate?2u:8u;
  quiet_update=gain==8u;
  f->upper+=du/(int32_t)gain;f->lower+=dl/(int32_t)gain;
 }
 int32_t x=f->symbol[center&AGILE_MASK],prev=f->symbol[(center-1u)&AGILE_MASK];
 int32_t dc=(f->upper+f->lower)/2;
 amp=(f->upper-f->lower)/2;if(amp<4*256)amp=4*256;
 /* Refresh the residual estimate only on a stable plateau, never during
    a coherent level/gain jump or a transition. It is an engineering noise
    proxy (includes pulse-shape residual), not calibrated RF SNR. */
 int32_t next=f->symbol[(center+1u)&AGILE_MASK];
 if(quiet_update&&(x>=dc)==(prev>=dc)&&(x>=dc)==(next>=dc)){
  int32_t residual=abs32(x-(x>=dc?f->upper:f->lower));
  if(residual<amp/2)f->noise+=(residual-f->noise)/32;
 }
 int r=0,r2=0;
 if(f->level_live){
  bool level=x>=dc,end=closing(&f->level_bits,level);
  r=rt_ais_symbol(&f->level_bits,level,now,m);
  if(r>0){s->last_path=3;s->agile_frames++;return 1;}
  if(r<0||end||(!f->level_bits.in_frame&&center>SEED_SYMBOLS+40u))f->level_live=false;
 }
 if(f->delta_live){
  if(abs32(x-prev)>amp*3/4)f->delta_level=!f->delta_level;
  bool end=closing(&f->delta_bits,f->delta_level);
  r2=rt_ais_symbol(&f->delta_bits,f->delta_level,now,m);
  if(r2>0){s->last_path=4;s->delta_frames++;return 1;}
  if(r2<0||end||(!f->delta_bits.in_frame&&center>SEED_SYMBOLS+40u))f->delta_live=false;
 }
 f->flag=(f->level_live&&f->level_bits.in_frame)||(f->delta_live&&f->delta_bits.in_frame);
 if((!f->level_live&&!f->delta_live)||center>SEED_SYMBOLS+MAX_TRACK_SYMBOLS)f->active=false;
 return r<0||r2<0?-1:0;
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
 if(!s->locked&&!s->agile.active&&s->corr>=(hint?420u:600u))acquire(s,k,hint&&s->corr<600u);
}
int rt_ais_demod_sample(RtAisDemod*s,int16_t sample,uint32_t now,RtAisMessage*m){
 uint32_t k=s->samples++;
 if(!s->adaptive_disabled)observe(s,sample,k);
 int r=s->adaptive_disabled?0:track(s,k,now,m);
 if(r<0)s->bad++;
 bool adaptive_good=r>0;
 if(adaptive_good){s->last_path=2;s->slow_frames++;}
 else if(!s->adaptive_disabled){
  int f=agile_track(s,k,now,m);if(f<0)s->bad++;
  adaptive_good=f>0;
 }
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
 if(r>0){s->last_path=1;s->baseline_frames++;goto good;}
 return 0;
good:
 s->frames++;memset(s->phase,0,sizeof s->phase);release_slow(s);s->agile.active=false;
 s->hint_valid=false;return 1;
}
bool rt_ais_demod_busy(const RtAisDemod*s){
 if((s->locked&&s->track_flag)||(s->agile.active&&s->agile.flag))return true;
 for(unsigned i=0;i<RT_AIS_PHASES;i++)if(s->phase[i].in_frame)return true;
 return false;
}
