#include "time_sync.h"
#include "ais_rate.h"
#include <string.h>
#define Q24 16777216u
#define SLOT3 80000
#define DAY_MS 86400000u
#define RATE_WINDOW_US 30000000u
#define RATE_MAX_US 90000000u
/* Assumed oscillator drift allowance between independent observations.
 * This is an engineering margin, not a measured temperature specification. */
#define RATE_DRIFT_MARGIN 10u
#define RATE_TRAINING_FLOOR 100u
_Static_assert(sizeof(RtTimeSync)<=136,"time service RAM");
static int32_t abs32(int32_t x){return x<0?-x:x;}
static void rate(RtTimeSync*s,int32_t ppm){
 if(ppm>30000)ppm=30000;
 if(ppm< -30000)ppm=-30000;
 s->ppm=ppm;s->q24=(int32_t)((int64_t)ppm*Q24/1000000);
}
static uint64_t scale(const RtTimeSync*s,uint64_t delta){
 return (delta*(uint32_t)(Q24+s->q24))>>24;
}
void rt_time_init(RtTimeSync*s,uint32_t counter){
 memset(s,0,sizeof *s);s->counter=counter;s->uncertainty_ppm=30000;
}
uint32_t rt_time_update(RtTimeSync*s,uint32_t counter){
 uint32_t d=counter-s->counter;s->counter=counter;s->raw+=d;
 uint64_t q=(uint64_t)d*(uint32_t)(Q24+s->q24)+s->fraction;
 s->mono+=q>>24;s->fraction=(uint32_t)q&(Q24-1);
 return (uint32_t)s->mono;
}
static void phase_reset(RtTimeSync*s){
 s->locked=s->phase_rate=false;s->hits=s->misses=s->acquire_count=0;
 s->rate_count=s->rate_next=0;s->residual_valid=false;
 s->epoch++;s->uncertainty_ppm=s->gps_rate?2000:30000;
}
/* Endpoint error propagates into the fitted slope. Round up; preserve
 * the worst disagreement of the last three disjoint intervals with the
 * applied rate. A new measurement may enlarge the envelope immediately.
 * A single fit is not sufficient to claim long-term oscillator stability. */
static uint16_t ppm_bound(uint32_t error_us,uint64_t span){
 uint64_t q=((uint64_t)error_us*1000000u+span-1u)/span;
 return (uint16_t)(q>30000u?30000u:q);
}
static void rate_sample(RtTimeSync*s,int32_t measured,uint16_t bound){
 unsigned i=s->rate_next;s->rate_samples[i]=(int16_t)measured;s->rate_bounds[i]=bound;
 s->rate_next=(uint8_t)((i+1u)%3u);if(s->rate_count<3)s->rate_count++;
 uint32_t envelope=0;
 for(unsigned j=0;j<s->rate_count;j++){
  uint32_t e=(uint32_t)abs32((int32_t)s->rate_samples[j]-s->ppm)+s->rate_bounds[j];
  if(e>envelope)envelope=e;
 }
 if(s->rate_count<3){
  envelope*=2u;if(envelope<RATE_TRAINING_FLOOR)envelope=RATE_TRAINING_FLOOR;
 }
 envelope+=RATE_DRIFT_MARGIN;
 if(s->rate_count<3&&envelope<s->uncertainty_ppm)envelope=s->uncertainty_ppm;
 if(envelope>30000u)envelope=30000u;
 s->uncertainty_ppm=(uint16_t)envelope;
}
static void rate_invalidate(RtTimeSync*s,uint32_t minimum){
 s->rate_count=s->rate_next=0;
 if(minimum<250u)minimum=250u;
 if(minimum>30000u)minimum=30000u;
 if(minimum>s->uncertainty_ppm)s->uncertainty_ppm=(uint16_t)minimum;
}
void rt_time_rebase(RtTimeSync*s,uint32_t counter,bool same_source){
 s->counter=counter;s->gps_anchor=false;s->utc_valid=false;phase_reset(s);
 if(!same_source){s->gps_rate=false;rate(s,0);s->uncertainty_ppm=30000;}
}
void rt_time_gps(RtTimeSync*s,uint32_t raw,uint32_t utc){
 if(utc>=DAY_MS)return;
 s->utc_ms=utc;s->utc_raw=raw;s->utc_valid=true;
 if(!s->gps_anchor){s->gps_raw=raw;s->gps_utc=utc;s->gps_anchor=true;return;}
 uint32_t dt=raw-s->gps_raw,du=(utc+DAY_MS-s->gps_utc)%DAY_MS;
 if(dt<60000000u)return;
 s->gps_raw=raw;s->gps_utc=utc;
 if(dt>180000000u||du<57000u||du>185000u)return;
 int64_t p=((int64_t)du*1000-dt)*1000000/dt;
 if(p< -30000||p>30000)return;
 /* Coarse serial GPS must not replace a fitted AIS rate merely in HOLD. */
 if(!s->phase_rate){
  int32_t proposed=s->gps_rate?(3*s->ppm+(int32_t)p)/4:(int32_t)p;
  if(abs32(proposed-s->ppm)>100){phase_reset(s);rate(s,proposed);}
  s->gps_rate=true;s->uncertainty_ppm=2000;
 }
}
bool rt_time_utc_ms(const RtTimeSync*s,uint32_t*out){
 uint32_t age=(uint32_t)s->raw-s->utc_raw;
 if(!out||!s->utc_valid||age>10000000u)return false;
 *out=(s->utc_ms+(uint32_t)(scale(s,age)/1000u))%DAY_MS;return true;
}
uint64_t rt_time_at(const RtTimeSync*s,uint64_t raw){
 if(raw>=s->raw)return s->mono+scale(s,raw-s->raw);
 uint64_t ago=scale(s,s->raw-raw);return ago>s->mono?0:s->mono-ago;
}
uint64_t rt_time_sample_raw(uint64_t capture,uint64_t base,int32_t start){
 /* 75 MHz / RT_ML_TIMER_DIV; conversion uses the actual ADC timer divisor.
  * sample zero is first trigger, one period after timer starts. */
 int64_t sample=(int64_t)base*65536+start;
 if(sample<0)return capture;
 return capture+(((uint64_t)sample+65536u)*(RT_ML_TIMER_DIV/3u)+819200u)/1638400u;
}
static int32_t wrap(int32_t x){x%=SLOT3;if(x>SLOT3/2)x-=SLOT3;if(x< -SLOT3/2)x+=SLOT3;return x;}
uint64_t rt_time_slot(const RtTimeSync*s,uint64_t mono,uint32_t*elapsed){
 int64_t t=(int64_t)(mono*3u)-s->phase3;
 if(t<0)t=0;
 if(elapsed)*elapsed=(uint32_t)(t%SLOT3)/3u;
 return (uint64_t)t/SLOT3;
}
uint64_t rt_time_packet_slot(const RtTimeSync*s,uint64_t mono){
 int64_t t=(int64_t)(mono*3u)-s->phase3-6000+SLOT3/2;
 return t<0?0:(uint64_t)t/SLOT3;
}
uint32_t rt_time_error(const RtTimeSync*s){
 if(!s->hits||s->raw<s->phase_last)return UINT32_MAX;
 uint64_t age=s->raw-s->phase_last;
 if(age>90000000u)return UINT32_MAX;
 return s->phase_error_us+(uint32_t)(age*s->uncertainty_ppm/1000000u);
}
bool rt_time_qualified(const RtTimeSync*s){return s->locked&&s->phase_rate&&rt_time_error(s)<=1500u;}
/* A sparse AIS stream cannot assume the integer number of elapsed slots
 * while the HICK rate is unknown. Fit all bounded rate hypotheses against
 * six timestamps, independently of instantaneous phase uncertainty. Reject
 * ambiguous or incoherent fits; a gap never manufactures a lock. */
static bool acquire_phase(RtTimeSync*s,uint64_t raw){
 uint32_t t=(uint32_t)raw;
 while(s->acquire_count&&t-s->acquire[0]>90000000u){
  --s->acquire_count;memmove(s->acquire,s->acquire+1,s->acquire_count*sizeof(uint32_t));
 }
 if(s->acquire_count&&t-s->acquire[s->acquire_count-1]<1000000u){s->phase_last=raw;return false;}
 if(s->acquire_count==6){
  if(s->acquire[5]-s->acquire[0]<15000000u){memmove(s->acquire+1,s->acquire+2,4*sizeof(uint32_t));}
  else{memmove(s->acquire,s->acquire+1,5*sizeof(uint32_t));}
  s->acquire_count=5;
 }
 s->acquire[s->acquire_count++]=t;
 s->hits=s->acquire_count;s->phase_last=raw;
 if(s->acquire_count<6)return false;
 uint32_t span=t-s->acquire[0];if(span<15000000u)return false;
 /* Candidate range ±3%; at most 204 integer slot counts over 90 s.
    Endpoints fix the slope, intermediate timestamps disambiguate it. */
 uint64_t span3=(uint64_t)span*3;
 unsigned lo=(unsigned)((span3*97+7999999u)/8000000u),hi=(unsigned)(span3*103/8000000u);
 unsigned matches=0;int32_t ppm=0,err=0;
 for(unsigned k=lo;k<=hi;k++){
  int32_t p=(int32_t)(((int64_t)k*SLOT3-(int64_t)span3)*1000000/(int64_t)span3);
  if(s->gps_rate&&abs32(p-s->ppm)>3000)continue;
  int32_t worst=0;
  for(unsigned j=1;j<5;j++){
   int64_t d=(uint32_t)(s->acquire[j]-s->acquire[0]);
   int32_t e=abs32(wrap((int32_t)((d*3+d*3*p/1000000)%SLOT3)));
   if(e>worst)worst=e;
   if(worst>2100)break;
  }
  if(worst>2100)continue;
  if(++matches>1)return false;
  ppm=p;err=worst;
 }
 if(matches!=1)return false;
 rate(s,ppm);s->phase3=(int32_t)((rt_time_at(s,raw)*3u+SLOT3-6000u)%SLOT3);
 s->phase_last=s->phase_ref=raw;s->phase_ref_slot=rt_time_packet_slot(s,rt_time_at(s,raw));
 s->phase_error_us=(uint16_t)(500+err/3);s->ref_error_us=s->phase_error_us;
 s->rate_count=s->rate_next=0;s->residual_valid=false;s->uncertainty_ppm=0;
 rate_sample(s,ppm,ppm_bound(2u*s->phase_error_us,span));
 s->hits=6;s->misses=s->acquire_count=0;s->locked=s->phase_rate=true;s->epoch++;
 return true;
}
bool rt_time_phase(RtTimeSync*s,uint64_t raw){
 if(raw>s->raw||s->raw-raw>1000000u|| (s->hits&&raw<=s->phase_last))return false;
 if(!s->phase_rate)return acquire_phase(s,raw);
 /* The integer slot count becomes ambiguous after a large predicted drift.
    Reacquire from new timestamps, retaining the numerical rate as a seed. */
 if(s->hits&&(raw-s->phase_last>RATE_MAX_US||(raw-s->phase_last)*s->uncertainty_ppm/1000000u>10000u)){phase_reset(s);return acquire_phase(s,raw);}
 uint64_t mono=rt_time_at(s,raw);
 uint64_t t3=mono*3u;
 int32_t observed=(int32_t)((t3+SLOT3-6000u)%SLOT3);
 if(!s->hits){
  s->phase3=observed;s->phase_last=s->phase_ref=raw;
  s->phase_ref_slot=rt_time_packet_slot(s,mono);s->hits=1;s->phase_error_us=s->ref_error_us=750;return false;
 }
 int32_t e=wrap(observed-s->phase3);uint32_t residual=(uint32_t)abs32(e)/3u;
 s->residual_us=(int16_t)(e/3);s->residual_valid=true;
 uint64_t gap=raw-s->phase_last;
 uint64_t predicted=(uint64_t)s->phase_error_us+gap*s->uncertainty_ppm/1000000u;
 /* A residual outside the old envelope invalidates its confidence even
    if it is still within the admission gate. Rejects never yield OK. */
 if(residual>predicted)rate_invalidate(s,ppm_bound(residual-s->phase_error_us,gap)+RATE_DRIFT_MARGIN);
 if(abs32(e)>(s->locked?4500:24000)){
  s->phase_error_us=(uint16_t)(500u+residual);rate_invalidate(s,250u);
  if(++s->misses>=3){phase_reset(s);return acquire_phase(s,raw);}
  return false;
 }
 s->misses=0;s->phase_last=raw;
 /* Slew phase continuously; do not jump the slot number by wrapping phase3. */
 s->phase3+=e/(s->hits<4?s->hits+1:4);
 s->phase_error_us=(uint16_t)(500+abs32(e)/3);
 if(s->hits<255)s->hits++;
 uint64_t span=raw-s->phase_ref,slot=rt_time_packet_slot(s,mono);
 if(span>=RATE_WINDOW_US&&slot>s->phase_ref_slot){
  uint64_t ds=slot-s->phase_ref_slot;
  if(span<=RATE_MAX_US&&ds<=3500u){
   int64_t expect=(int64_t)(ds*80000u/3u);
   int64_t measured=(expect-(int64_t)span)*1000000/(int64_t)span;
   if(measured>=-30000&&measured<=30000&&abs32((int32_t)measured-s->ppm)<=3000){
    rate(s,s->phase_rate?(3*s->ppm+(int32_t)measured)/4:(int32_t)measured);
    s->phase_rate=true;
    rate_sample(s,(int32_t)measured,ppm_bound((uint32_t)s->ref_error_us+s->phase_error_us,span));
   }else rate_invalidate(s,250u);
  }else rate_invalidate(s,250u);
  s->phase_ref=raw;s->phase_ref_slot=slot;s->ref_error_us=s->phase_error_us;
 }
 if(s->hits>=4&&s->phase_rate&&!s->locked){s->locked=true;s->epoch++;}
 return s->locked;
}

