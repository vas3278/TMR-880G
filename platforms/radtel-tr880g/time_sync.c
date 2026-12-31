#include "time_sync.h"
#include "ais_rate.h"
#include <string.h>
#define Q24 16777216u
#define SLOT3 80000
#define DAY_MS 86400000u
#define RATE_WINDOW_US 30000000u
#define RATE_LONG_WINDOW_US 120000000u
#define RATE_LONG_MAX_US 210000000u
#define ACQ_COLD_US 90000000u
#define ACQ_TRAINED_US 600000000u
#define PHASE_STAMP_US 500u /* empirical engineering floor, not a PPS bound */
#define PHASE_TRACK_MAX_US 10000u /* strictly below half a slot (13.333 ms) */
/* Assumed oscillator drift allowance between independent observations.
 * This is an engineering margin, not a measured temperature specification. */
#define RATE_DRIFT_MARGIN 10u
#define RATE_TRAINING_FLOOR 100u
#define GPS_RATE_POINTS 6u
#define GPS_MIN_PAIR_US 120000000u
#define GPS_LONG_PAIR_US 240000000u
#define GPS_MAX_PAIR_US 600000000u
#define GPS_JITTER_FLOOR_US 3000u /* engineering allowance, not a PPS bound */
_Static_assert(sizeof(RtTimeSync)<=224,"time service RAM");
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
 memset(s,0,sizeof *s);s->counter=counter;s->uncertainty_ppm=s->ais_uncertainty_ppm=s->gps_uncertainty_ppm=30000;
}
uint32_t rt_time_update(RtTimeSync*s,uint32_t counter){
 uint32_t d=counter-s->counter;s->counter=counter;s->raw+=d;
 uint64_t q=(uint64_t)d*(uint32_t)(Q24+s->q24)+s->fraction;
 s->mono+=q>>24;s->fraction=(uint32_t)q&(Q24-1);
 return (uint32_t)s->mono;
}
static void phase_reset(RtTimeSync*s){
 s->locked=s->phase_rate=false;s->hits=s->misses=s->acquire_count=0;s->acq_reason=RT_ACQ_WAIT;
 s->residual_valid=false;s->phase_uncertainty_ppm=0;
 s->epoch++; /* rate models belong to the oscillator, not the slot epoch */
}
/* Endpoint error propagates into the fitted slope. Round up; preserve
 * the worst disagreement of the last three disjoint intervals with the
 * applied rate. A new measurement may enlarge the envelope immediately.
 * A single fit is not sufficient to claim long-term oscillator stability. */
static uint16_t ppm_bound(uint32_t error_us,uint64_t span){
 uint64_t q=((uint64_t)error_us*1000000u+span-1u)/span;
 return (uint16_t)(q>30000u?30000u:q);
}
static uint16_t clamp_ppm(uint32_t v){return (uint16_t)(v>30000u?30000u:v);}
static uint16_t phase_uncertainty(const RtTimeSync*s){return s->phase_uncertainty_ppm?s->phase_uncertainty_ppm:s->uncertainty_ppm;}
/* A coarse serial estimate only bootstraps the oscillator. A trained
 * independent GPS slope and AIS slope compete by their measured envelopes.
 * If disagreeing, retain AIS and widen rather than invent precision.
 * A learned rate belongs to the oscillator, not to the availability of
 * GPS sentences: no age-based expiry or coarse reinitialization. */
static void choose_frequency(RtTimeSync*s){
 int32_t target=0;uint32_t unc=30000,old_unc=phase_uncertainty(s);
 if(s->rate_count){target=s->ais_ppm;unc=s->ais_uncertainty_ppm;
  if(s->gps_trained){
   uint32_t diff=(uint32_t)abs32(s->gps_ppm-s->ais_ppm);
   if(diff>(uint32_t)s->ais_uncertainty_ppm+s->gps_uncertainty_ppm){
    uint32_t conflict=diff+s->gps_uncertainty_ppm;if(conflict>unc)unc=conflict;
   }else if(s->gps_uncertainty_ppm<unc){target=s->gps_ppm;unc=s->gps_uncertainty_ppm;}
  }
 }else if(s->gps_rate){target=s->gps_ppm;unc=s->gps_trained?s->gps_uncertainty_ppm:2000u;}
 uint32_t swing=(uint32_t)abs32(target-s->ppm);
 /* Never shrink past phase uncertainty retroactively after a rate update. */
 if(s->phase_rate&&s->hits){
  uint32_t held=old_unc+swing;if(held<unc)held=unc;
  s->phase_uncertainty_ppm=clamp_ppm(held);
 }
 rate(s,target);s->uncertainty_ppm=clamp_ppm(unc);
}
static void rate_sample(RtTimeSync*s,int32_t measured,uint16_t bound){
 if(!s->rate_count){s->ais_ppm=measured;s->ais_uncertainty_ppm=0;}
 else s->ais_ppm=(3*s->ais_ppm+measured)/4;
 unsigned i=s->rate_next;s->rate_samples[i]=(int16_t)measured;s->rate_bounds[i]=bound;
 s->rate_next=(uint8_t)((i+1u)%3u);if(s->rate_count<3)s->rate_count++;
 uint32_t envelope=0;
 for(unsigned j=0;j<s->rate_count;j++){
  uint32_t e=(uint32_t)abs32((int32_t)s->rate_samples[j]-s->ais_ppm)+s->rate_bounds[j];
  if(e>envelope)envelope=e;
 }
 if(s->rate_count<3){
  envelope*=2u;if(envelope<RATE_TRAINING_FLOOR)envelope=RATE_TRAINING_FLOOR;
 }
 envelope+=RATE_DRIFT_MARGIN;
 if(s->rate_count<3&&envelope<s->ais_uncertainty_ppm)envelope=s->ais_uncertainty_ppm;
 s->ais_uncertainty_ppm=clamp_ppm(envelope);choose_frequency(s);
}
static void rate_invalidate(RtTimeSync*s,uint32_t minimum){
 /* A questionable phase measurement does not erase the rate history. */
 if(minimum<250u)minimum=250u;
 if(minimum>phase_uncertainty(s))s->phase_uncertainty_ppm=clamp_ppm(minimum);
}
void rt_time_rebase(RtTimeSync*s,uint32_t counter,bool same_source){
 s->counter=counter;s->gps_anchor=false;s->gps_count=0;s->utc_valid=false;phase_reset(s);
 if(!same_source){
  s->gps_rate=s->gps_trained=false;s->rate_count=s->rate_next=0;
  s->ais_ppm=s->gps_ppm=0;s->ais_uncertainty_ppm=s->gps_uncertainty_ppm=30000;
  rate(s,0);s->uncertainty_ppm=30000;
 }
}
static void gps_push(RtTimeSync*s,uint32_t raw,uint32_t utc){
 if(s->gps_count==GPS_RATE_POINTS){
  memmove(s->gps_rate_raw,s->gps_rate_raw+1,(GPS_RATE_POINTS-1u)*sizeof(uint32_t));
  memmove(s->gps_rate_utc,s->gps_rate_utc+1,(GPS_RATE_POINTS-1u)*sizeof(uint32_t));
  s->gps_count--;
 }
 s->gps_rate_raw[s->gps_count]=raw;s->gps_rate_utc[s->gps_count++]=utc;
}
static void gps_fit(RtTimeSync*s){
 if(s->gps_count<GPS_RATE_POINTS)return;
 /* Prefer long baselines when at least three are available. Shorter
    pairs still check consistency beyond their own serial timestamp error. */
 int32_t slopes[15];uint32_t spans[15];unsigned n=0,long_n=0;
 for(unsigned i=0;i<s->gps_count;i++)for(unsigned j=i+1;j<s->gps_count;j++){
  uint32_t dt=s->gps_rate_raw[j]-s->gps_rate_raw[i];
  if(dt<GPS_MIN_PAIR_US)continue;
  uint32_t du=(s->gps_rate_utc[j]+DAY_MS-s->gps_rate_utc[i])%DAY_MS;
  int64_t p=((int64_t)du*1000-dt)*1000000/dt;
  if(p< -30000||p>30000)return; /* bad window, retain the last fit */
  unsigned k=n++;while(k&&slopes[k-1]>p){slopes[k]=slopes[k-1];spans[k]=spans[k-1];k--;}
  slopes[k]=(int32_t)p;spans[k]=dt;if(dt>=GPS_LONG_PAIR_US)long_n++;
 }
 if(n<3)return;
 uint32_t min_span=long_n>=3?GPS_LONG_PAIR_US:GPS_MIN_PAIR_US,shortest=UINT32_MAX;
 unsigned count=0;int32_t selected[15];
 for(unsigned i=0;i<n;i++)if(spans[i]>=min_span){
  selected[count++]=slopes[i];if(spans[i]<shortest)shortest=spans[i];
 }
 int32_t median=selected[count/2];
 uint32_t spread=(uint32_t)abs32(selected[0]-median),high=(uint32_t)abs32(selected[count-1]-median);
 if(high>spread)spread=high;
 uint32_t unc=spread+ppm_bound(2u*GPS_JITTER_FLOOR_US,shortest)+RATE_DRIFT_MARGIN;
 for(unsigned i=0;i<n;i++){
  uint32_t diff=(uint32_t)abs32(slopes[i]-median);
  uint32_t noise=ppm_bound(2u*GPS_JITTER_FLOOR_US,spans[i]);
  if(diff>noise&&diff-noise+RATE_DRIFT_MARGIN>unc)unc=diff-noise+RATE_DRIFT_MARGIN;
 }
 s->gps_ppm=median;s->gps_uncertainty_ppm=clamp_ppm(unc);
 s->gps_trained=true;s->gps_fit_at=s->raw;
}
void rt_time_gps(RtTimeSync*s,uint32_t raw,uint32_t utc){
 if(utc>=DAY_MS)return;
 uint32_t age=(uint32_t)s->raw-raw;
 if(age>10000000u||age>s->raw)return; /* actual 64-bit stamp across timer wrap */
 uint64_t stamp=s->raw-age;
 s->utc_ms=utc;s->utc_raw=stamp;s->utc_valid=true;
 if(!s->gps_anchor){s->gps_raw=stamp;s->gps_utc=utc;s->gps_anchor=true;gps_push(s,raw,utc);return;}
 if(stamp<s->gps_raw)return;
 uint64_t dt=stamp-s->gps_raw;uint32_t du=(utc+DAY_MS-s->gps_utc)%DAY_MS;
 if(dt<60000000u)return;
 s->gps_raw=stamp;s->gps_utc=utc;
 int64_t p=dt<=GPS_MAX_PAIR_US?((int64_t)du*1000-(int64_t)dt)*1000000/(int64_t)dt:INT64_MAX;
 if(dt>GPS_MAX_PAIR_US||du<57000u||du>619000u||p< -30000||p>30000){
  /* Loss of serial observations, UTC jumps and long gaps invalidate only
     the candidate window; not the oscillator's learned correction. */
  s->gps_count=0;gps_push(s,raw,utc);return;
 }
 if(!s->gps_trained){
  s->gps_ppm=s->gps_rate?(3*s->gps_ppm+(int32_t)p)/4:(int32_t)p;
  s->gps_uncertainty_ppm=2000;
 }
 s->gps_rate=true;gps_push(s,raw,utc);gps_fit(s);choose_frequency(s);
}
bool rt_time_utc_ms(const RtTimeSync*s,uint32_t*out){
 if(!out||!s->utc_valid||s->raw<s->utc_raw||s->raw-s->utc_raw>10000000u)return false;
 *out=(s->utc_ms+(uint32_t)(scale(s,s->raw-s->utc_raw)/1000u))%DAY_MS;return true;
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
 uint64_t error=s->phase_error_us+age*phase_uncertainty(s)/1000000u;
 return error>=UINT32_MAX?UINT32_MAX:(uint32_t)error;
}
/* A recurring local minute compares two timestamps one minute apart.
 * Use the current joint oscillator rate envelope over that horizon, plus
 * holdover from a trustworthy reference. AIS anchors phase; a trained GPS
 * rate fit anchors frequency only (serial NMEA is not PPS).
 * Never integrate from the start of a coverage round. The monotonic
 * timeline is not stepped or re-epoch'd by either source.
 * This is a planning allowance, not a proof of absolute air-slot phase. */
static uint32_t scan_envelope(uint64_t age,uint32_t floor,uint16_t ppm){
 const uint32_t cap=200000u; /* report saturation, not a physical bound */
 if(floor>=cap)return cap;
 if(age>UINT64_MAX/UINT16_MAX-60000000u)return cap;
 uint64_t scaled=(age+60000000u)*ppm;
 if(scaled>(uint64_t)(cap-floor)*1000000u)return cap;
 return floor+(uint32_t)((scaled+999999u)/1000000u);
}
uint32_t rt_time_scan_error(const RtTimeSync*s){
 uint32_t best=scan_envelope(0,0,s->uncertainty_ppm);
 bool reference=false;
 if(s->locked&&s->phase_rate&&s->hits&&s->raw>=s->phase_last){
  uint16_t unc=phase_uncertainty(s);
  if(unc<s->uncertainty_ppm)unc=s->uncertainty_ppm;
  best=scan_envelope(s->raw-s->phase_last,s->phase_error_us,unc);
  reference=true;
 }
 if(s->gps_trained&&s->gps_rate&&s->raw>=s->gps_fit_at){
  uint16_t unc=s->uncertainty_ppm;
  /* Retain the joint-source conflict margin even when GPS is fresh. */
  if(unc<s->gps_uncertainty_ppm)unc=s->gps_uncertainty_ppm;
  uint32_t gps=scan_envelope(s->raw-s->gps_fit_at,GPS_JITTER_FLOOR_US,unc);
  if(!reference||gps<best)best=gps;
  reference=true;
 }
 /* Cold or reacquiring without an independent fit: allow discovery but
    do not advertise small timing uncertainty. */
 if(!reference&&best<20001u)best=20001u;
 return best;
}
bool rt_time_qualified(const RtTimeSync*s){return s->locked&&s->phase_rate&&rt_time_error(s)<=1500u;}
/* A sparse AIS stream cannot assume the integer number of elapsed slots
 * while the HICK rate is unknown. Fit all bounded rate hypotheses against
 * independent timestamps, bounded by the calibrated rate when available. Reject
 * ambiguous or incoherent fits; a gap never manufactures a lock. */
static bool acquire_phase(RtTimeSync*s,uint64_t raw){
 bool trained=(s->gps_trained||s->rate_count==3)&&s->uncertainty_ppm<250u;
 uint32_t window=trained?ACQ_TRAINED_US:ACQ_COLD_US;
 if(s->acquire_count&&raw-s->phase_last>window)s->acquire_count=0;
 uint32_t t=(uint32_t)raw;
 while(s->acquire_count&&t-s->acquire[0]>window){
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
 unsigned count=s->acquire_count;
 if(count<(trained?3u:6u)){s->acq_reason=RT_ACQ_WAIT;return false;}
 uint32_t span=t-s->acquire[0];if(span<15000000u){s->acq_reason=RT_ACQ_SPAN;return false;}
 /* Endpoints fix the slope, intermediate timestamps disambiguate it. */
 uint64_t span3=(uint64_t)span*3;
 /* Trained rate plus the endpoint timing error bounds the integer slot
    hypotheses. A coarse untrained oscillator still uses the full +/-3%. */
 int32_t low=-30000,high=30000;
 if(trained){
  int32_t bound=s->uncertainty_ppm+(int32_t)ppm_bound(2u*PHASE_STAMP_US,span);
  if(s->ppm-bound>low)low=s->ppm-bound;
  if(s->ppm+bound<high)high=s->ppm+bound;
 }
 unsigned matches=0;int32_t ppm=0,err=0;
 for(unsigned pass=0;pass<2;pass++){
  unsigned lo=(unsigned)((span3*(1000000+low)+80000000000ull-1u)/80000000000ull),
           hi=(unsigned)(span3*(1000000+high)/80000000000ull);
  matches=0;
  for(unsigned k=lo;k<=hi;k++){
   int32_t p=(int32_t)(((int64_t)k*SLOT3-(int64_t)span3)*1000000/(int64_t)span3);
   if(!trained&&s->gps_rate&&abs32(p-s->gps_ppm)>3000)continue;
   int32_t worst=0;
   for(unsigned j=1;j+1<count;j++){
    int64_t d=(uint32_t)(s->acquire[j]-s->acquire[0]);
    int32_t e=abs32(wrap((int32_t)((d*3+d*3*p/1000000)%SLOT3)));
    if(e>worst)worst=e;
    if(worst>2100)break;
   }
   if(worst>2100)continue;
   if(++matches>1){s->acq_reason=RT_ACQ_AMBIG;return false;}
   ppm=p;err=worst;
  }
  if(matches==1)break;
  /* A stale calibrated prior must not prevent recovery indefinitely.
     Only six observations may retry a wider independent fit; keep the
     maximum work comparable to the old 90-second cold acquisition. */
  if(!trained||count!=6||pass){s->acq_reason=RT_ACQ_FIT;return false;}
  int32_t bound=span<=ACQ_COLD_US?30000:3000;
  low=span<=ACQ_COLD_US?-30000:s->ppm-bound;
  high=span<=ACQ_COLD_US?30000:s->ppm+bound;
  if(low< -30000)low=-30000;
  if(high>30000)high=30000;
 }
 if(matches!=1){s->acq_reason=RT_ACQ_FIT;return false;}
 s->acq_reason=RT_ACQ_OK;s->phase_error_us=(uint16_t)(500+err/3);s->ref_error_us=s->phase_error_us;
 s->residual_valid=false;
 rate_sample(s,ppm,ppm_bound(2u*s->phase_error_us,span));
 s->phase3=(int32_t)((rt_time_at(s,raw)*3u+SLOT3-6000u)%SLOT3);
 s->phase_last=s->phase_ref=raw;s->phase_ref_slot=rt_time_packet_slot(s,rt_time_at(s,raw));
 s->phase_uncertainty_ppm=s->uncertainty_ppm;
 s->hits=(uint8_t)count;s->misses=s->acquire_count=0;s->locked=s->phase_rate=true;s->epoch++;
 return true;
}
bool rt_time_phase(RtTimeSync*s,uint64_t raw){
 if(raw>s->raw||s->raw-raw>1000000u|| (s->hits&&raw<=s->phase_last))return false;
 if(!s->phase_rate)return acquire_phase(s,raw);
 /* The integer slot count becomes ambiguous after a large predicted drift.
    Reacquire from new timestamps, retaining the numerical rate as a seed. */
 if(s->hits&&(s->phase_error_us+(raw-s->phase_last)*phase_uncertainty(s)/1000000u+PHASE_STAMP_US>=PHASE_TRACK_MAX_US)){phase_reset(s);return acquire_phase(s,raw);}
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
 uint64_t predicted=(uint64_t)s->phase_error_us+gap*phase_uncertainty(s)/1000000u;
 /* A residual outside the old envelope invalidates its confidence even
    if it is still within the admission gate. Rejects never yield OK. */
 bool exceeded=residual>predicted;
 /* HOLD is not loss of the slot index. An observation within the propagated
    envelope plus its own timestamp error still has a unique integer slot.
    Do not reject it solely because the narrower scheduling limit expired. */
 if(residual>predicted+PHASE_STAMP_US||residual>=PHASE_TRACK_MAX_US){
  s->phase_error_us=(uint16_t)(500u+residual);rate_invalidate(s,250u);
  if(++s->misses>=3){phase_reset(s);return acquire_phase(s,raw);}
  return false;
 }
 s->misses=0;s->phase_last=raw;
 if(exceeded)rate_invalidate(s,ppm_bound(residual-s->phase_error_us,gap)+RATE_DRIFT_MARGIN);
 else s->phase_uncertainty_ppm=s->uncertainty_ppm;
 /* Reanchor on a coherent HOLD observation, retaining the unwrapped slot
    epoch. In normal tracking slew as before; charge only residual remaining
    AFTER the correction, plus the same timestamp floor. */
 int32_t correction=predicted>1500u?e:e/(s->hits<4?s->hits+1:4);
 s->phase3+=correction;
 s->phase_error_us=(uint16_t)(PHASE_STAMP_US+(abs32(e-correction)+2)/3);
 if(s->hits<255)s->hits++;
 uint64_t span=raw-s->phase_ref,slot=rt_time_packet_slot(s,mono);
 /* Once trained, use longer, continuously unwrapped spans. This reduces
    endpoint quantization without changing the observation-gap limit. Poor
    confidence uses the short training interval again. */
 uint32_t window=s->rate_count==3&&s->uncertainty_ppm<200u&&s->phase_uncertainty_ppm<250u?RATE_LONG_WINDOW_US:RATE_WINDOW_US;
 if(span>=window&&slot>s->phase_ref_slot){
  uint64_t ds=slot-s->phase_ref_slot;
  if(span<=RATE_LONG_MAX_US&&ds<=8200u){
   int64_t expect=(int64_t)(ds*80000u/3u);
   int64_t measured=(expect-(int64_t)span)*1000000/(int64_t)span;
   if(measured>=-30000&&measured<=30000&&abs32((int32_t)measured-s->ppm)<=3000){
    s->phase_rate=true;
    rate_sample(s,(int32_t)measured,ppm_bound(2u*PHASE_STAMP_US,span));
    /* This is a new, accepted phase reference, not a retroactive shrink. */
    if(!exceeded)s->phase_uncertainty_ppm=s->uncertainty_ppm;
   }else rate_invalidate(s,250u);
  }else rate_invalidate(s,250u);
  s->phase_ref=raw;s->phase_ref_slot=slot;s->ref_error_us=s->phase_error_us;
 }
 if(s->hits>=4&&s->phase_rate&&!s->locked){s->locked=true;s->epoch++;}
 return s->locked;
}



