#include "rx_unified.h"
#include <string.h>
static void inc(uint32_t *p){if(*p!=UINT32_MAX)++*p;}
static bool reached(uint32_t now,uint32_t t){return (int32_t)(now-t)>=0;}
static void stats_clear_bins(RtRxUnified*r){
#ifndef RT_AIS_MONO
 memset(r->scan_count,0,sizeof r->scan_count);
#else
 (void)r;
#endif
}
static void scan_clear(RtRxUnified*r){
 memset(r->scan_map,0,sizeof r->scan_map);r->scan_slots[0]=r->scan_slots[1]=0;r->scan_seen=0;
#ifndef RT_AIS_MONO
 r->scan_bias=0;r->scan_grid_valid=false;r->scan_grid_error_scaled=0;
#endif
}
static void stats_reset(RtRxUnified*r,uint32_t now){
 stats_clear_bins(r);scan_clear(r);r->scan_active=r->scan_qualified=false;
 r->scan_total_ms=r->scan_last_ms=r->scan_max_ms=r->scan_rounds=0;r->scan_clock_error_us=0;
 r->age_run[0]=r->age_run[1]=0;
 memset(r->stat_sum_ms,0,sizeof r->stat_sum_ms);
 memset(r->stat_max_ms,0,sizeof r->stat_max_ms);
 memset(r->stat_count,0,sizeof r->stat_count);
 r->stat_index=0;r->stat_at=now;
}
static void stats_roll(RtRxUnified*r,uint32_t now){
 uint32_t steps=(now-r->stat_at)/RT_RX_STATS_BIN_US;
 if(!steps)return;
 uint32_t at=r->stat_at+steps*RT_RX_STATS_BIN_US;
 if(steps>=RT_RX_STATS_BINS){
  /* Expire history without discarding a still-running full scan. */
  memset(r->stat_sum_ms,0,sizeof r->stat_sum_ms);
  memset(r->stat_max_ms,0,sizeof r->stat_max_ms);
  memset(r->stat_count,0,sizeof r->stat_count);
  stats_clear_bins(r);r->stat_index=0;r->stat_at=at;return;
 }
 while(steps--){
  unsigned i=(r->stat_index+1u)%RT_RX_STATS_BINS;r->stat_index=(uint8_t)i;
  r->stat_sum_ms[i]=r->stat_max_ms[i]=r->stat_count[i]=0;
#ifndef RT_AIS_MONO
  r->scan_count[i]=0;
#endif
 }
 r->stat_at=at;
}
static void stats_sample(RtRxUnified*r,uint32_t age){
 unsigned i=r->stat_index;uint32_t ms=age/1000u+(age%1000u>=500u);
 if(ms>r->stat_max_ms[i])r->stat_max_ms[i]=ms;
 if(r->stat_count[i]!=UINT16_MAX&&UINT32_MAX-r->stat_sum_ms[i]>=ms){
  r->stat_sum_ms[i]+=ms;++r->stat_count[i];
 }
}
static void scan_complete(RtRxUnified*r,uint32_t now){
 if(!r->scan_active||!r->scan_qualified||r->mode==RT_RX_MODE_TMR||(r->mode==RT_RX_MODE_SHARED&&r->exclusive)||
    ((rt_rx_scan_bands(r)&1u)&&r->scan_slots[0]!=RT_RX_SCAN_SLOTS)||
    ((rt_rx_scan_bands(r)&2u)&&r->scan_slots[1]!=RT_RX_SCAN_SLOTS)||
    (r->mode==RT_RX_MODE_SHARED&&(r->scan_seen&r->enabled)!=r->enabled))return;
 stats_roll(r,now);uint32_t ms=r->scan_clock_ms-r->scan_at_ms;
 r->scan_last_ms=ms;if(ms>r->scan_max_ms)r->scan_max_ms=ms;
 if(r->scan_rounds!=UINT32_MAX){r->scan_total_ms+=ms;++r->scan_rounds;}
#ifndef RT_AIS_MONO
 if(r->scan_count[r->stat_index]!=UINT16_MAX)++r->scan_count[r->stat_index];
#endif
 scan_clear(r);r->scan_at_ms=r->scan_clock_ms;
}
void rt_rx_unified_scan_phase(RtRxUnified*r,uint32_t now,uint32_t ms,uint32_t epoch,bool qualified){
 if(r->mode==RT_RX_MODE_TMR)return;
 if(r->mode==RT_RX_MODE_AIS)stats_roll(r,now);
 r->scan_clock_ms=ms;
 if(r->scan_active&&r->scan_epoch!=epoch){scan_clear(r);r->scan_active=false;}
 r->scan_qualified=qualified;
 if(qualified&&!r->scan_active){r->scan_epoch=epoch;r->scan_active=true;r->scan_at_ms=ms;}
 scan_complete(r,now);
}
#ifndef RT_AIS_MONO
static unsigned wrap_scan(int64_t n){
 int64_t k=n%RT_RX_SCAN_SLOTS;return (unsigned)(k<0?k+RT_RX_SCAN_SLOTS:k);
}
static int64_t floor_div(int64_t a,int64_t b){
 int64_t q=a/b;return a<0&&a%b?q-1:q;
}
static bool scan_remap(RtRxUnified*r,int32_t phase3,uint32_t error){
 /* Time units here are thirds of a microsecond; both old and new
    phase envelopes contribute. Integer slot translations are possible
    precisely where the two uncertainty intervals overlap. */
 int64_t delta=(int64_t)r->scan_grid_phase3-phase3;
 int64_t envelope=3*(int64_t)((r->scan_grid_error_scaled+999999u)/1000000u+error);
 int64_t lo=-floor_div(-(delta-envelope),80000),hi=floor_div(delta+envelope,80000);
 if(lo>hi||hi-lo>4)return false;
 if(lo==hi){r->scan_bias=(uint16_t)wrap_scan((int64_t)r->scan_bias-lo);return true;}
 /* Conservative intersection: a new slot is covered only if it was
    covered at every plausible old index. One temporary bank, no heap. */
 uint8_t tmp[RT_RX_SCAN_BYTES];unsigned offsets[5],n=(unsigned)(hi-lo+1);
 for(unsigned j=0;j<n;j++)offsets[j]=wrap_scan((int64_t)r->scan_bias-lo-j);
 for(unsigned q=0;q<2;q++){
  if(!(rt_rx_scan_bands(r)&(1u<<q)))continue;
  memset(tmp,0,sizeof tmp);unsigned count=0;
  for(unsigned k=0;k<RT_RX_SCAN_SLOTS;k++){
   bool known=true;
   for(unsigned j=0;j<n;j++){
    unsigned old=k+offsets[j];if(old>=RT_RX_SCAN_SLOTS)old-=RT_RX_SCAN_SLOTS;
    if(!(r->scan_map[rt_rx_scan_bank(q)][old>>3]&(1u<<(old&7u)))){known=false;break;}
   }
   if(known){tmp[k>>3]|=(uint8_t)(1u<<(k&7u));count++;}
  }
  memcpy(r->scan_map[rt_rx_scan_bank(q)],tmp,sizeof tmp);r->scan_slots[q]=(uint16_t)count;
 }
 r->scan_bias=0;return true;
}
void rt_rx_unified_scan_grid(RtRxUnified*r,uint32_t now,uint32_t ms,uint32_t epoch,bool qualified,
 uint64_t raw,int32_t phase3,int32_t ppm,uint16_t uncertainty,uint32_t error){
 if(r->mode==RT_RX_MODE_TMR)return;
 if(r->scan_grid_valid){
  /* Integrate worst-case rate uncertainty without per-tick rounding.
     Include applied rate changes conservatively; cap once ambiguity
     is too wide to retain useful coverage. */
  uint64_t dt=raw>=r->scan_grid_raw?raw-r->scan_grid_raw:UINT64_MAX;
  int64_t swing=(int64_t)ppm-r->scan_grid_ppm;if(swing<0)swing=-swing;
  uint64_t rate=(uncertainty>r->scan_grid_unc?uncertainty:r->scan_grid_unc)+(uint64_t)swing;
  const uint64_t cap=200000000000ull;
  if(dt>60000000000ull||(rate&&dt>(cap-r->scan_grid_error_scaled)/rate))r->scan_grid_error_scaled=cap;
  else r->scan_grid_error_scaled+=dt*rate;
  r->scan_grid_raw=raw;r->scan_grid_ppm=ppm;r->scan_grid_unc=uncertainty;
  if(r->scan_active&&r->scan_epoch!=epoch){
   if(!qualified){
    if(r->mode==RT_RX_MODE_AIS)stats_roll(r,now);
    r->scan_clock_ms=ms;r->scan_qualified=false;return; /* frozen */
   }
   if(scan_remap(r,phase3,error))r->scan_epoch=epoch; /* old proof retained */
   else r->scan_grid_valid=false; /* old helper clears unprovable data */
  }
 }
 rt_rx_unified_scan_phase(r,now,ms,epoch,qualified);
 if(qualified){
  r->scan_grid_valid=true;r->scan_grid_raw=raw;r->scan_grid_phase3=phase3;r->scan_grid_ppm=ppm;
  r->scan_grid_unc=uncertainty;r->scan_grid_error_scaled=(uint64_t)error*1000000u;
 }
}
#endif
void rt_rx_unified_scan_clock(RtRxUnified*r,uint32_t now,uint64_t mono,uint32_t error_us){
 /* Permanent local grid: only the time service estimates clock error.
    Neither a reference update nor completion of a round changes that
    estimate or the origin of the corrected monotonic timeline. */
 if(r->mode==RT_RX_MODE_TMR)return;
 r->age_tick=(uint8_t)((mono>>RT_RX_AGE_SHIFT)&15u);
 if(!r->age_valid){
  unsigned old=(r->age_tick+8u)&15u;
  memset(r->scan_age,(int)(old|(old<<4)),sizeof r->scan_age);
  r->age_valid=true;
 }
 rt_rx_unified_scan_phase(r,now,(uint32_t)(mono/1000u),0,true);
 r->scan_clock_error_us=error_us;
}
void rt_rx_unified_scan_slots(RtRxUnified*r,uint32_t now,unsigned channel,uint64_t first,unsigned count){
 if(channel>1||!(rt_rx_scan_bands(r)&(1u<<channel))||!r->scan_active||!r->scan_qualified||r->mode==RT_RX_MODE_TMR||(r->mode==RT_RX_MODE_SHARED&&r->exclusive))return;
 unsigned slot=rt_rx_scan_local(first);
#ifndef RT_AIS_MONO
 slot=(slot+r->scan_bias)%RT_RX_SCAN_SLOTS;
#endif
 /* Bound work even on invalid input; continuous AIS may span many slots. */
 if(count>RT_RX_SCAN_SLOTS)count=RT_RX_SCAN_SLOTS;
 unsigned before=r->scan_slots[channel];
 /* A zone is refreshed only by all three consecutive fully delivered
    local cells, not by a predicted lease or by one cell in the zone.
    Carry a partial zone only across adjacent absolute cells (mode 2
    reports incrementally). Repeating the same modulo slot next minute
    cannot complete that partial proof. */
 if(r->age_valid&&r->scan_epoch==0&&count
#ifndef RT_AIS_MONO
    &&!r->scan_bias&&!r->scan_grid_valid
#endif
 ){
  unsigned run=r->age_next[channel]==first?r->age_run[channel]:0u;
  unsigned phase=(unsigned)(first%RT_RX_ZONE_SLOTS);
  unsigned z=(unsigned)((first/RT_RX_ZONE_SLOTS)%RT_RX_ZONES_PER_MIN);
  for(unsigned i=0;i<count;i++){
   if(!phase)run=1u;else if(run==phase)++run;else run=0;
   if(++phase==RT_RX_ZONE_SLOTS){
    if(run==RT_RX_ZONE_SLOTS){
     rt_rx_zone_stamp(r,channel,z,r->age_tick);
    }
    phase=run=0;if(++z==RT_RX_ZONES_PER_MIN)z=0;
   }
  }
  r->age_run[channel]=(uint8_t)run;r->age_next[channel]=first+count;
 }
 for(unsigned i=0;i<count;i++){
  uint8_t b=(uint8_t)(1u<<(slot&7u));uint8_t*cell=&r->scan_map[rt_rx_scan_bank(channel)][slot>>3];
  if(!(*cell&b)){*cell|=b;++r->scan_slots[channel];}
  if(++slot==RT_RX_SCAN_SLOTS)slot=0;
 }
 /* Count a productive RF grant only once, even with incremental proof. */
 if(r->ais&&r->mode==RT_RX_MODE_SHARED&&!r->grant_new&&r->scan_slots[channel]>before){r->grant_new=true;inc(&r->scan_new_grants);}
 scan_complete(r,now);
}
static void scan_mark(RtRxUnified*r,uint32_t now,unsigned bit){
 if(!r->scan_active||r->exclusive||r->mode!=RT_RX_MODE_SHARED)return;
 r->scan_seen|=(uint8_t)(bit&r->enabled);scan_complete(r,now);
}
static void measure(RtRxUnified*r,unsigned i,uint32_t now){
 unsigned b=1u<<i;uint32_t age=now-((r->seen&b)?r->last[i]:r->since);
 if(age>r->max_age_us)r->max_age_us=age;
 if(age>RT_RX_TARGET_US&&!(r->missed&b)){inc(&r->deadline_misses);r->missed|=(uint8_t)b;}
}
void rt_rx_unified_init(RtRxUnified*r,uint32_t now){memset(r,0,sizeof *r);r->since=r->stat_at=now;r->mode=RT_RX_MODE_SHARED;
#ifdef RT_AIS_MONO
 r->scan_band=1u;
#endif
}
void rt_rx_unified_scan_select(RtRxUnified*r,unsigned mode,uint32_t now){
 #ifdef RT_AIS_MONO
 unsigned band=mode==1u?2u:1u;
#else
 unsigned band=mode<2u?1u<<mode:0u;
#endif
 if(r->scan_band==band)return;
 r->scan_band=(uint8_t)band;stats_reset(r,now);r->age_valid=false;
}
bool rt_rx_unified_set_mode(RtRxUnified*r,RtRxMode mode,uint32_t now){
 if(r->ais||mode<RT_RX_MODE_SHARED||mode>RT_RX_MODE_TMR)return false;
 if(r->mode!=mode){r->mode=(uint8_t)mode;r->seen=r->missed=r->served=0;r->since=now;r->exclusive=true;stats_reset(r,now);}
 return true;
}
void rt_rx_unified_observe(RtRxUnified*r,uint32_t now,uint8_t enabled,uint8_t valid,const uint32_t last[3],bool exclusive){
 enabled&=7u;valid&=enabled;exclusive=exclusive||r->mode!=RT_RX_MODE_SHARED;
 /* Record the last searching interval BEFORE entering speech/TX. Do not
    charge the intentionally exclusive interval to other VRS. */
 if(exclusive&&!r->exclusive&&r->mode==RT_RX_MODE_SHARED)for(unsigned i=0;i<3;i++)if(r->enabled&(1u<<i))measure(r,i,now);
 if(r->enabled!=enabled)stats_reset(r,now);else stats_roll(r,now);
 if(r->enabled!=enabled||exclusive||r->exclusive){r->seen=r->missed=r->served=0;r->since=now;r->enabled=enabled;}
 r->exclusive=exclusive;if(exclusive)return;
 r->scan_seen&=valid;
 /* Invalidated voice history (e.g. channel change) must be reacquired. */
 r->seen&=valid;r->served&=valid;
 for(unsigned i=0;i<3;i++){
  unsigned b=1u<<i;if(!(enabled&b))continue;
  if((valid&b)&&reached(now,last[i])&&((r->seen&b)?(int32_t)(last[i]-r->last[i])>0:(uint32_t)(now-last[i])<=(uint32_t)(now-r->since))){
   if(r->seen&b){measure(r,i,last[i]);stats_sample(r,last[i]-r->last[i]);}
   r->last[i]=last[i];r->seen|=(uint8_t)b;r->served|=(uint8_t)b;r->missed&=(uint8_t)~b;
   scan_mark(r,now,b);
  }
  measure(r,i,now);
 }
 /* Rebase the acquisition epoch while all enabled VRS are known; the
    epoch is only needed to admit previously unseen observations. */
 if(r->seen==r->enabled)r->since=now;
}
static uint32_t learn(uint32_t old,uint32_t elapsed){
 if(elapsed>=old)return elapsed;
 return (uint32_t)(((uint64_t)old*7u+elapsed+7u)/8u);
}
void rt_rx_unified_switch_sample(RtRxUnified*r,RtRxSwitchPath path,uint32_t us){
 if((unsigned)path>=RT_RX_SW_COUNT||!us)return;
#ifndef RT_AIS_MONO
 RtRxSwitchStats*s=&r->switch_stats[path];
 if(s->count!=UINT32_MAX){s->total+=us;++s->count;}
 if(us>s->max)s->max=us;
#endif
 if(path==RT_RX_SW_WARM)r->warm_us=learn(r->warm_us,us);
 if(path==RT_RX_SW_AIS_BACK)r->restore_us=learn(r->restore_us,us);
}
uint32_t rt_rx_unified_voice_cost(const RtRxUnified*r,unsigned settle,unsigned window){
 uint32_t nominal=RT_RX_TMR_FRAME_US(settle,window)+r->warm_us;
 return r->voice_visit_us>nominal?r->voice_visit_us:nominal;
}
uint32_t rt_rx_unified_lead(const RtRxUnified*r,unsigned settle){
 uint32_t nominal=1000u*settle+r->warm_us;
 return r->ready_us>nominal?r->ready_us:nominal;
}
uint32_t rt_rx_unified_restore_cost(const RtRxUnified*r){
 /* Startup admission reserve until a completed restore has been measured.
    Hardware ADC fail-closed deadline remains independent. */
 return r->restore_us?r->restore_us:RT_RX_RESTORE_US;
}
uint32_t rt_rx_unified_budget(const RtRxUnified*r,uint32_t now,uint32_t voice_reserve){
 if(r->mode!=RT_RX_MODE_SHARED||r->ais||r->exclusive||r->seen!=r->enabled||(r->enabled&&!r->served))return 0;
 uint32_t free=RT_RX_MAX_AIS_US;
 for(unsigned i=0;i<3;i++)if(r->enabled&(1u<<i)){
  uint32_t age=now-r->last[i];
  uint32_t v=age>=RT_RX_TARGET_US||voice_reserve>=RT_RX_TARGET_US-age?0:RT_RX_TARGET_US-voice_reserve-age;
  if(v<free)free=v;
 }
 /* A target miss does not ban AIS for five seconds. Finish a fresh voice
    sweep if tight, then grant at least one bounded acquisition. */
 if(free<RT_RX_MIN_AIS_US)return r->served==r->enabled?RT_RX_MIN_AIS_US:0;
 return free;
}
/* A zone grant follows a full VRS round. Reserve each subsequent voice
 * visit in cursor order when it is ordinary round-robin; SQL0 and other
 * non-ordinary visits use a conservative full-round reserve. */
static uint32_t zone_budget(const RtRxUnified*r,uint32_t now,uint32_t per,uint32_t back,unsigned cursor,bool ordered,bool priority,bool chase){
 if(r->mode!=RT_RX_MODE_SHARED||r->ais||r->exclusive||r->seen!=r->enabled||
    (chase?(r->enabled&&!r->served):r->served!=r->enabled)||cursor>=3u)return 0;
 uint32_t cap=priority?RT_RX_ZONE_PRIORITY_CAP_US:RT_RX_ZONE_NORMAL_CAP_US;
 uint32_t target=priority?RT_RX_ZONE_PRIORITY_VOICE_US:RT_RX_TARGET_US;
 if(back>=cap||per>target/3u)return 0;
 unsigned n=0,rank=0;for(unsigned i=0;i<3;i++)if(r->enabled&(1u<<i))n++;
 cap-=back;
 for(unsigned j=1;j<=3;j++){
  unsigned k=(cursor+j)%3u;if(!(r->enabled&(1u<<k)))continue;
  rank++;uint32_t age=now-r->last[k],reserve=back+(ordered?rank:n)*per;
  if(age>=target||reserve>=target-age)return 0;
  uint32_t avail=target-age-reserve;if(avail<cap)cap=avail;
 }
 return cap;
}
uint32_t rt_rx_unified_zone_budget(const RtRxUnified*r,uint32_t now,uint32_t per,uint32_t back,unsigned cursor,bool ordered,bool priority){
 return zone_budget(r,now,per,back,cursor,ordered,priority,false);
}
uint32_t rt_rx_unified_chase_budget(const RtRxUnified*r,uint32_t now,uint32_t per,uint32_t back,unsigned cursor,bool ordered){
 return r->scan_active?zone_budget(r,now,per,back,cursor,ordered,false,true):0;
}
static bool start_zone(RtRxUnified*r,uint32_t now,uint32_t budget,unsigned channel,uint32_t back,bool priority,bool chase){
 uint32_t cap=priority?RT_RX_ZONE_PRIORITY_CAP_US:RT_RX_ZONE_NORMAL_CAP_US;
 if(r->mode!=RT_RX_MODE_SHARED||r->ais||r->exclusive||r->seen!=r->enabled||(chase?(r->enabled&&!r->served):r->served!=r->enabled)||
    channel>1||!(rt_rx_scan_bands(r)&(1u<<channel))||back>=cap||budget<RT_RX_MIN_AIS_US||budget>cap-back)return false;
 r->ais=true;r->grant_new=false;r->started=now;r->until=r->finish=now+budget;r->channel=(uint8_t)channel;inc(&r->grants);return true;
}
bool rt_rx_unified_start_zone(RtRxUnified*r,uint32_t now,uint32_t budget,unsigned channel,uint32_t back,bool priority){
 return start_zone(r,now,budget,channel,back,priority,false);
}
bool rt_rx_unified_start_chase(RtRxUnified*r,uint32_t now,uint32_t budget,unsigned channel,uint32_t back){
 if(!r->scan_active||!start_zone(r,now,budget,channel,back,false,true))return false;
 inc(&r->chase_grants);return true;
}
bool rt_rx_unified_start(RtRxUnified*r,uint32_t now,uint32_t budget,unsigned channel){
 if(r->mode!=RT_RX_MODE_SHARED||r->ais||r->exclusive||r->seen!=r->enabled||(r->enabled&&!r->served)||channel>1||budget<RT_RX_MIN_AIS_US||budget>RT_RX_MAX_AIS_US)return false;
 r->ais=true;r->grant_new=false;r->started=now;r->until=r->finish=now+budget;r->channel=(uint8_t)channel;inc(&r->grants);return true;
}
RtRxCaptureGate rt_rx_unified_capture_gate(uint32_t now,uint32_t ready_at,uint32_t started,uint32_t slot_in_us,uint32_t error){
 if(!reached(now,ready_at))return RT_RX_WAIT_RF;
 if(!slot_in_us)return RT_RX_CAPTURE; /* unqualified: immediately after SETTLE */
 uint32_t elapsed=now-started,earliest=slot_in_us>error?slot_in_us-error:0;
 if(elapsed>earliest)return RT_RX_MISSED_SLOT;
 if(earliest-elapsed>RT_RX_ALIGN_MARGIN_US)return RT_RX_WAIT_SLOT;
 return RT_RX_CAPTURE;
}
void rt_rx_unified_captured(RtRxUnified*r,uint32_t now){
 if(!r->ais)return;
 uint32_t elapsed=now-r->started;
 /* Update upward immediately; decay a prior cold/slow handover over
    subsequent successful warm captures. Planner adds an independent guard. */
 rt_rx_unified_switch_sample(r,RT_RX_SW_AIS_READY,elapsed);
 r->ready_us=learn(r->ready_us,elapsed);
}
/* Count exploration only after actual listening, not a failed/aborted tune. */
void rt_rx_unified_visit(RtRxUnified*r,uint32_t now){if(r->ais){r->explored[r->channel]=now;r->explored_mask|=(uint8_t)(1u<<r->channel);}}
void rt_rx_unified_finish(RtRxUnified*r,uint32_t now,uint32_t normal){
 if(r->ais&&normal<=r->until-now)r->finish=now+normal;
}
bool rt_rx_unified_done(const RtRxUnified*r,uint32_t now,bool busy,bool accepted){return r->ais&&!busy&&(accepted||reached(now,r->finish));}
bool rt_rx_unified_stop_due(const RtRxUnified*r,uint32_t now,bool urgent){return r->ais&&(urgent||reached(now,r->until));}
void rt_rx_unified_end(RtRxUnified*r,bool urgent){if(r->ais){r->ais=false;r->served=0;if(urgent)inc(&r->preemptions);}}
unsigned rt_rx_unified_explore(const RtRxUnified*r,uint32_t now){
 unsigned mask=0;for(unsigned i=0;i<2;i++)if(!(r->explored_mask&(1u<<i))||now-r->explored[i]>=RT_RX_EXPLORE_US)mask|=1u<<i;return mask;
}
unsigned rt_rx_unified_oldest(const RtRxUnified*r,uint32_t now){
 if(!(r->explored_mask&1u))return 0;
 if(!(r->explored_mask&2u))return 1;
 return now-r->explored[0]>=now-r->explored[1]?0u:1u;
}


