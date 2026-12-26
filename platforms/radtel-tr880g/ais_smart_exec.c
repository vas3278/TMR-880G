#include "rx_unified.h"
#include "ais_smart_exec.h"
#include <string.h>
static void event(RtAisRewardEvent*v,unsigned*n,unsigned at,unsigned q,unsigned reward){
 unsigned i=0;while(i<*n&&v[i].offset<at)i++;
 if(i==*n||v[i].offset!=at){memmove(v+i+1,v+i,(*n-i)*sizeof *v);v[i]=(RtAisRewardEvent){.offset=(uint16_t)at};(*n)++;}
 uint16_t*p=q?&v[i].b:&v[i].a;if(*p<reward)*p=(uint16_t)reward;
}
uint16_t rt_ais_info_reward(const RtAisStore*store,uint32_t mmsi,uint32_t now,uint32_t ahead){
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  const RtAisRecord*r=&store->records[i];
  if(r->mmsi!=mmsi)continue;
  if(r->emergency||!rt_fix_valid(&r->fix)||!r->sog_valid||!r->cog_valid)return 1000;
  uint32_t age=now-r->fix.ms;
  if(age<RT_RX_FRESH_MS&&ahead<RT_RX_FRESH_MS-age)return 10;
  return 1000;
 }
 return 1000;
}
/* Choose the next worthwhile absolute slot, not a long idle capture.
 * A full extra TMR visit fits before tune? Leave RF with voice and replan.
 * Unknown slots are explored; confirmed imminent duplicates are low value. */
#define LEASE_TAIL_US 36000u
#define RESCUE_EXTRA_US 44000u
static bool lease_make(RtAisLease*out,unsigned q,uint32_t normal,uint64_t slot,uint32_t delta,bool predicted,uint32_t budget){
 uint32_t cap=RT_RX_MAX_AIS_US-RT_RX_RESTORE_US;
 if(budget<cap)cap=budget;
 if(normal<RT_RX_MIN_AIS_US)normal=RT_RX_MIN_AIS_US;
 if(normal>cap)return false;
 uint32_t hard=normal+RESCUE_EXTRA_US;if(hard>cap)hard=cap;
 *out=(RtAisLease){.slot=slot,.slot_in_us=delta,.normal_us=normal,.hard_us=hard,.channel=(uint8_t)q,.predicted=predicted};
 return true;
}
/* Use the rational 80/3 ms slot grid, never accumulate rounded slots.
   A qualified discovery visit starts at the first whole slot after readiness. */
static bool discovery(RtAisLease*out,unsigned q,RtAisSmart*s,uint64_t time,uint32_t lead,uint32_t budget){
 uint32_t delta=0;uint64_t slot=0;
 if(s->locked){
  uint32_t elapsed;slot=rt_ais_smart_slot(s,time,&elapsed);
  uint32_t n=1;
  while((n*80000u+2u)/3u<elapsed+lead)n++;
  delta=(n*80000u+2u)/3u-elapsed;slot+=n;
 }
 return lease_make(out,q,(delta?delta:lead)+LEASE_TAIL_US,slot,delta,false,budget);
}
/* Soft recurrence in raw receiver time, independent of global slot phase.
 * Require three mutually consistent intervals, predict only the immediate
 * next occurrence, never extrapolate a missed period or suppress exploration. */
static bool soft_lease(RtAisSmart*s,uint32_t raw_ms,uint32_t lead,uint32_t voice_slot,uint32_t budget,RtAisLease*out){
 uint32_t best=UINT32_MAX,tail=0;unsigned q=0;
 for(unsigned i=0;i<RT_AIS_HISTORY;i++){
  const RtAisHistory*h=&s->history[i];if(!h->mmsi||h->intervals<3||h->type==20)continue;
  uint32_t age=raw_ms-h->last_ms;if(age>=h->period_ms)continue;
  uint32_t delta=(h->period_ms-age)*1000u;
  if(delta<lead+10000u||delta>=lead+voice_slot||delta>=best)continue;
  if(rt_ais_smart_reward(s,h->channel,h->mmsi,h->type,raw_ms+delta/1000u)<100u)continue;
  uint32_t length=(h->type==5||h->type==17||h->type==19)?80000u:46000u;
  if(delta+length>budget||delta+length>RT_RX_MAX_AIS_US-RT_RX_RESTORE_US)continue;
  best=delta;tail=length;q=h->channel;
 }
 if(best==UINT32_MAX)return false;
 if(!lease_make(out,q,best+tail,0,0,false,budget))return false;
 out->soft=true;return true;
}
static unsigned reservation_reward(RtTmrAis*a,unsigned c,const RtAisReservation*r,uint32_t ms,uint32_t raw_ms,uint32_t delta){
 unsigned reward=rt_ais_smart_reward(&a->smart,c,r->mmsi,r->type,raw_ms+delta);
 if(reward<100u||r->type==20)return reward;
 if(!r->type||r->type==1||r->type==2)return rt_ais_info_reward(&a->store,r->mmsi,ms,delta);
 return reward;
}
bool rt_ais_smart_lease(RtTmrAis*a,uint32_t ms,uint32_t us,uint32_t budget,uint32_t lead,uint32_t voice_slot,unsigned explore,unsigned preferred,RtAisLease*out){
 if(out)out->cooldown=false;
 if(!out||preferred>1||budget<RT_RX_MIN_AIS_US||lead>RT_RX_MAX_AIS_US-LEASE_TAIL_US||a->settings.rx_mode>TR_AIS_RX_SMART)return false;
 RtAisSmart*s=&a->smart;uint64_t time=rt_ais_smart_clock(s,us);rt_ais_smart_quality(s);
 /* The combined receiver can prepare BEFORE the slot, so a warm tune
    taking >one slot must not disable its predictive mode. */
 bool fixed=a->settings.rx_mode!=TR_AIS_RX_SMART;
 s->active=!fixed&&s->locked;
 uint32_t raw_ms=s->time?(uint32_t)(s->time->raw/1000u):ms;
 unsigned q=preferred;if(fixed)q=a->settings.rx_mode;
 if(!fixed&&explore)q=(explore&(1u<<preferred))?preferred:preferred^1u;
 if(fixed||explore)return discovery(out,q,s,time,lead,budget);
 if(!s->locked){
  if(soft_lease(s,raw_ms,lead,voice_slot,budget,out)){s->active=true;return true;}
  if(rt_ais_smart_cool(s,preferred,raw_ms)){s->active=true;out->cooldown=true;return false;}
  return discovery(out,preferred,s,time,lead,budget);
 }
 uint32_t elapsed;uint64_t current=rt_ais_smart_slot(s,time,&elapsed);
 uint64_t best=UINT64_MAX,best_slot=0;unsigned value=0;bool known=false;
 for(unsigned c=0;c<2;c++)for(unsigned i=0;i<RT_AIS_SMART_PER_CH;i++){
  RtAisReservation*r=&s->map[c][i];
  while(r->mmsi&&r->slot<current){if(r->repeats>1){r->repeats--;r->slot+=2250u;}else r->mmsi=0;}
  if(!r->mmsi)continue;
  if(r->type!=20)known=true;
  uint64_t delta=((r->slot-current)*80000u+2u)/3u;
  if(delta<elapsed)continue;
  delta-=elapsed;
  if(delta<lead||delta>RT_RX_MAX_AIS_US-RT_RX_RESTORE_US-LEASE_TAIL_US||delta+LEASE_TAIL_US>budget)continue;
  unsigned reward=reservation_reward(a,c,r,ms,raw_ms,(uint32_t)(delta/1000u));
  if(reward<100u)continue;
  if(delta<best||(delta==best&&(reward>value||(reward==value&&c==preferred)))){best=delta;best_slot=r->slot;value=reward;q=c;}
 }
 if(best==UINT64_MAX){
  /* Empty map never proves a quiet channel. Explore in short grants until
     evidence exists. Learned but presently low-value reservations can wait. */
  if(soft_lease(s,raw_ms,lead,voice_slot,budget,out))return true;
  if(!known){if(!rt_ais_smart_cool(s,preferred,raw_ms))return discovery(out,preferred,s,time,lead,budget);out->cooldown=true;}
  return false;
 }
 if(best>=lead+voice_slot)return false;
 /* Rescue may run only within this explicitly granted budget. */
 return lease_make(out,q,(uint32_t)best+LEASE_TAIL_US,best_slot,(uint32_t)best,true,budget);
}
static void fallback(RtTmrAis*a,RtAisPlanExec*x){
 a->smart.active=false;*x=(RtAisPlanExec){0};
 if(!rt_tmr_ais_busy(a))rt_tmr_ais_mode(a,RT_AIS_ALTERNATE);
}
void rt_tmr_ais_smart_step(RtTmrAis*a,const RtTmrAisIO*io,RtAisPlanExec*x,uint32_t ms,uint32_t us){
 RtAisSmart*s=&a->smart;uint64_t time=rt_ais_smart_clock(s,us);
 if(a->settings.rx_mode!=TR_AIS_RX_SMART){
  s->active=false;*x=(RtAisPlanExec){0};rt_tmr_ais_step(a,io,ms);return;
 }
 rt_ais_smart_quality(s);
 if(s->rf_slow&&time>=s->retry_us){s->rf_slow=false;s->ready_mask=0;s->worst_ready_us=0;}
 if(!s->locked||s->ready_mask!=3u||s->rf_slow||time<s->lock_us||time-s->lock_us<60000000u){
  fallback(a,x);rt_tmr_ais_step(a,io,ms);return;
 }
 if(a->config.mode==RT_AIS_ALTERNATE){
  /* End training on the actually tuned channel. Finish any candidate. */
  if(!rt_tmr_ais_busy(a)&&a->capture){
   rt_tmr_ais_mode(a,a->schedule.channel?RT_AIS_CH2:RT_AIS_CH1);*x=(RtAisPlanExec){0};
  }
  rt_tmr_ais_step(a,io,ms);return;
 }
 uint32_t elapsed;uint64_t slot=rt_ais_smart_slot(s,time,&elapsed);
 RtAisSlotEvent e={.slot=slot,.epoch=s->phase_epoch,.generation=s->generation,
  .remaining_us=26666u-elapsed,.worst_ready_us=(uint32_t)s->worst_ready_us+3000u,
  .phase_locked=true,.trained=true,.rf_qualified=true,.boundary=elapsed<=1000u,
  .rx_ready=a->capture};

 RtAisPlan*p=NULL;
 if(e.boundary&&(!x->seen||x->slot!=slot)&&a->capture&&!rt_tmr_ais_busy(a)){
  RtAisRewardEvent rewards[RT_AIS_SMART_PER_CH*2u+1u];unsigned n=0;
  for(unsigned q=0;q<2;q++)for(unsigned i=0;i<RT_AIS_SMART_PER_CH;i++){
   RtAisReservation*r=&s->map[q][i];
   while(r->mmsi&&r->slot<slot){if(r->repeats>1){r->repeats--;r->slot+=2250u;}else r->mmsi=0;}
   if(r->mmsi&&r->slot-slot<RT_AIS_HORIZON)event(rewards,&n,(unsigned)(r->slot-slot),q,reservation_reward(a,q,r,ms,s->time?(uint32_t)(s->time->raw/1000u):ms,(uint32_t)((r->slot-slot)*80u/3u)));
  }
  /* Explore the other channel in low-cost windows, using only existing
   * observations; bonus smaller than a confirmed reservation. */
  if(ms-a->schedule.since>=1000u)event(rewards,&n,1,a->schedule.channel^1u,150);
  p=&a->plan;
  if(!rt_ais_dp_sparse(p,slot,e.epoch,e.generation,a->schedule.channel,RT_AIS_HORIZON,25,rewards,n))p=NULL;
 }
 RtAisPlanAction action=rt_tmr_ais_plan_step(a,io,x,p,&e,ms);
 if(action==RT_AIS_PLAN_BLOCKED){s->rf_slow=true;s->retry_us=time+60000000u;fallback(a,x);}else s->active=true;
}
