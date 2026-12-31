#include "rx_unified.h"
#include <string.h>
static void inc(uint32_t *p){if(*p!=UINT32_MAX)++*p;}
static bool reached(uint32_t now,uint32_t t){return (int32_t)(now-t)>=0;}
static void stats_clear_bins(RtRxUnified*r){
 memset(r->scan_count,0,sizeof r->scan_count);
}
static void scan_clear(RtRxUnified*r){
 memset(r->scan_map,0,sizeof r->scan_map);r->scan_slots[0]=r->scan_slots[1]=0;r->scan_seen=0;
}
static void stats_reset(RtRxUnified*r,uint32_t now){
 stats_clear_bins(r);scan_clear(r);r->scan_active=r->scan_qualified=false;
 r->scan_total_ms=r->scan_last_ms=r->scan_max_ms=r->scan_rounds=0;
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
  r->scan_count[i]=0;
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
    r->scan_slots[0]!=RT_RX_SCAN_SLOTS||r->scan_slots[1]!=RT_RX_SCAN_SLOTS||
    (r->mode==RT_RX_MODE_SHARED&&(r->scan_seen&r->enabled)!=r->enabled))return;
 stats_roll(r,now);uint32_t ms=r->scan_clock_ms-r->scan_at_ms;
 r->scan_last_ms=ms;if(ms>r->scan_max_ms)r->scan_max_ms=ms;
 if(r->scan_rounds!=UINT32_MAX){r->scan_total_ms+=ms;++r->scan_rounds;}
 if(r->scan_count[r->stat_index]!=UINT16_MAX)++r->scan_count[r->stat_index];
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
void rt_rx_unified_scan_slots(RtRxUnified*r,uint32_t now,unsigned channel,uint64_t first,unsigned count){
 if(channel>1||!r->scan_active||!r->scan_qualified||r->mode==RT_RX_MODE_TMR||(r->mode==RT_RX_MODE_SHARED&&r->exclusive))return;
 unsigned slot=(unsigned)(first%RT_RX_SCAN_SLOTS);
 /* A real RF lease is at most 180 ms; bound work even on invalid input. */
 if(count>RT_RX_SCAN_SLOTS)count=RT_RX_SCAN_SLOTS;
 for(unsigned i=0;i<count;i++){
  uint8_t b=(uint8_t)(1u<<(slot&7u));uint8_t*cell=&r->scan_map[channel][slot>>3];
  if(!(*cell&b)){*cell|=b;++r->scan_slots[channel];}
  if(++slot==RT_RX_SCAN_SLOTS)slot=0;
 }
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
void rt_rx_unified_init(RtRxUnified*r,uint32_t now){memset(r,0,sizeof *r);r->since=r->stat_at=now;r->mode=RT_RX_MODE_SHARED;}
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
 RtRxSwitchStats*s=&r->switch_stats[path];
 if(s->count!=UINT32_MAX){s->total+=us;++s->count;}
 if(us>s->max)s->max=us;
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
bool rt_rx_unified_start(RtRxUnified*r,uint32_t now,uint32_t budget,unsigned channel){
 if(r->mode!=RT_RX_MODE_SHARED||r->ais||r->exclusive||r->seen!=r->enabled||(r->enabled&&!r->served)||channel>1||budget<RT_RX_MIN_AIS_US||budget>RT_RX_MAX_AIS_US)return false;
 r->ais=true;r->started=now;r->until=r->finish=now+budget;r->channel=(uint8_t)channel;inc(&r->grants);return true;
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
