#include "rx_unified.h"
#include "ais_smart_exec.h"
#include <string.h>
#ifndef RT_AIS_MONO
static void event(RtAisRewardEvent*v,unsigned*n,unsigned at,unsigned q,unsigned reward){
 unsigned i=0;while(i<*n&&v[i].offset<at)i++;
 if(i==*n||v[i].offset!=at){memmove(v+i+1,v+i,(*n-i)*sizeof *v);v[i]=(RtAisRewardEvent){.offset=(uint16_t)at};(*n)++;}
 uint16_t*p=q?&v[i].b:&v[i].a;if(*p<reward)*p=(uint16_t)reward;
}
#endif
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
#ifndef RT_AIS_MONO
/* Choose the next worthwhile absolute slot, not a long idle capture.
 * A full extra TMR visit fits before tune? Leave RF with voice and replan.
 * Unknown slots are explored; confirmed imminent duplicates are low value. */
#define LEASE_TAIL_US 36000u
#define RESCUE_EXTRA_US 44000u
static bool lease_make(RtAisLease*out,unsigned q,uint32_t normal,uint64_t slot,uint32_t delta,bool predicted,uint32_t budget,uint32_t restore){
 uint32_t cap=RT_RX_MAX_AIS_US-restore;
 if(budget<cap)cap=budget;
 if(normal<RT_RX_MIN_AIS_US)normal=RT_RX_MIN_AIS_US;
 if(normal>cap)return false;
 uint32_t hard=normal+RESCUE_EXTRA_US;if(hard>cap)hard=cap;
 *out=(RtAisLease){.slot=slot,.slot_in_us=delta,.normal_us=normal,.hard_us=hard,.channel=(uint8_t)q,.predicted=predicted};
 return true;
}
/* Use the rational 80/3 ms slot grid, never accumulate rounded slots.
   A qualified discovery visit starts at the first whole slot after readiness. */
static bool discovery(RtAisLease*out,unsigned q,RtAisSmart*s,uint64_t time,uint32_t lead,uint32_t budget,uint32_t restore){
 uint32_t delta=0;uint64_t slot=0;
 if(s->locked){
  uint32_t elapsed;slot=rt_ais_smart_slot(s,time,&elapsed);
  uint32_t n=1;
  while((n*80000u+2u)/3u<elapsed+lead)n++;
  delta=(n*80000u+2u)/3u-elapsed;slot+=n;
 }
 uint32_t normal=(delta?delta:lead)+LEASE_TAIL_US;
#ifdef RT_AIS_UNIFIED
 /* Explore up to five consecutive slots without paying another RF/ADC
    handover. Never extend beyond the actual grant or restoration cap. */
 uint32_t cap=budget<RT_RX_MAX_AIS_US-restore?budget:RT_RX_MAX_AIS_US-restore;
 uint32_t base=normal;if(base<RT_RX_MIN_AIS_US)base=RT_RX_MIN_AIS_US;
 for(unsigned k=1;k<5;k++){
  uint32_t end=normal+(k*80000u+2u)/3u;if(end>cap)break;
  if(end>base)base=end;
 }
 if(!lease_make(out,q,base,slot,delta,false,budget,restore))return false;
 out->continuous=base>=normal+RT_RX_AIS_SLOT_US-1u;
 return true;
#else
 return lease_make(out,q,normal,slot,delta,false,budget,restore);
#endif
}
/* Soft recurrence in raw receiver time, independent of global slot phase.
 * Require three mutually consistent intervals, predict only the immediate
 * next occurrence, never extrapolate a missed period or suppress exploration. */
static bool soft_lease(RtAisSmart*s,uint32_t raw_ms,uint32_t lead,uint32_t voice_slot,uint32_t budget,uint32_t restore,RtAisLease*out){
 uint32_t best=UINT32_MAX,tail=0;unsigned q=0,best_class=0;
 for(unsigned i=0;i<RT_AIS_HISTORY;i++){
  const RtAisHistory*h=&s->history[i];if(!h->mmsi||h->intervals<3||h->type==20)continue;
  uint32_t age=raw_ms-h->last_ms;if(age>=h->period_ms)continue;
  uint32_t delta=(h->period_ms-age)*1000u;
  if(delta<lead+10000u||delta>=lead+voice_slot)continue;
  unsigned level=0;
#ifdef RT_AIS_UNIFIED
  if(s->store)for(unsigned j=0;j<RT_NAV_CAP;j++)if(s->store->records[j].mmsi==h->mmsi){level=rt_ais_monitor_class(&s->store->records[j]);break;}
#endif
  if(level<best_class||(level==best_class&&delta>=best))continue;
  if(!level&&rt_ais_smart_reward(s,h->channel,h->mmsi,h->type,raw_ms+delta/1000u)<100u)continue;
  uint32_t length=(h->type==5||h->type==17||h->type==19)?80000u:46000u;
  if(delta+length>budget||delta+length>RT_RX_MAX_AIS_US-restore)continue;
  best=delta;tail=length;q=h->channel;best_class=level;
 }
 if(best==UINT32_MAX)return false;
 if(!lease_make(out,q,best+tail,0,0,false,budget,restore))return false;
 out->soft=true;return true;
}
#ifdef RT_AIS_UNIFIED
static bool scan_ready(const RtRxUnified*r,const RtAisSmart*s){
 return r&&r->scan_active&&r->scan_qualified&&r->scan_epoch==s->phase_epoch&&
  (r->mode==RT_RX_MODE_AIS||r->mode==RT_RX_MODE_SHARED);
}
/* Score reachable contiguous blocks by NEW complete slots, then earlier
   finish and channel coverage. Never stretch the grant or credit a plan. */
static unsigned owner_class(const RtTmrAis*,unsigned);
static bool scan_lease(RtAisLease*out,const RtRxUnified*r,const RtTmrAis*a,const uint8_t owner[2][RT_AIS_WINDOW_SLOTS],uint64_t current,uint32_t elapsed,
 unsigned first,uint32_t budget,uint32_t restore,unsigned preferred){
 uint32_t cap=budget<RT_RX_MAX_AIS_US-restore?budget:RT_RX_MAX_AIS_US-restore;
 unsigned best=0,bq=preferred,bk=0,brisk=0;uint32_t bend=0,bdelta=0;
 for(unsigned k=first;k<RT_AIS_WINDOW_SLOTS;k++){
  uint32_t delta=(k*80000u+2u)/3u-elapsed;
  if(delta+LEASE_TAIL_US>cap)break;
  for(unsigned q=0;q<2;q++){
   unsigned gain=0,risk=0;
   for(unsigned len=1;len<=5&&k+len<=RT_AIS_WINDOW_SLOTS;len++){
    uint32_t end=delta+LEASE_TAIL_US+((len-1u)*80000u+2u)/3u;
    if(end>cap)break;
    gain+=!rt_rx_scan_known(r,q,current+k+len-1u);
    unsigned cls=owner_class(a,owner[q][k+len-1u]);
    if(cls)risk+=1u<<(3u*(cls-1u));
    if(!gain)continue;
    if(gain>best||(gain==best&&(risk>brisk||(risk==brisk&&(end<bend||(end==bend&&
      (r->scan_slots[q]<r->scan_slots[bq]||
       (r->scan_slots[q]==r->scan_slots[bq]&&q==preferred&&bq!=preferred)))))))){
     best=gain;brisk=risk;bq=q;bk=k;bend=end;bdelta=delta;
    }
   }
  }
 }
 if(!best||!lease_make(out,bq,bend,current+bk,bdelta,false,budget,restore))return false;
 out->continuous=true; /* do not leave on an early CRC before the full slot */
 return true;
}
static unsigned owner_class(const RtTmrAis*a,unsigned id){
 return id&&id!=RT_AIS_HINT?rt_ais_monitor_class(&a->store.records[id-1u]):RT_MONITOR_NORMAL;
}
static unsigned window_reward(RtTmrAis*a,unsigned owner,uint32_t ms,uint32_t ahead,unsigned q,uint32_t slot){
 if(!owner)return 0;
 if(owner==RT_AIS_HINT)return 150;
 const RtAisRecord*r=&a->store.records[owner-1u];
 if(r->emergency)return 2000;
 unsigned age=ms-r->fix.ms+ahead;
 unsigned value=!rt_fix_valid(&r->fix)?2000u:age<RT_RX_FRESH_MS?10u:1000u+(age<30000u?age/30u:1000u);
 unsigned missed=rt_ais_smart_misses(r,q,slot);
 return value>>missed;
}
/* One of every three candidate slots is reserved for exploration. Rotate
   the residue each minute (2250 is divisible by 3). Emergency outranks it. */
static unsigned priority_event(const RtTmrAis*a,unsigned id,unsigned value,bool unknown,uint64_t slot){
 unsigned cls=owner_class(a,id),tier=0;
 if(cls==RT_MONITOR_EMERGENCY)tier=6;
 else if(unknown&&(slot+slot/RT_RX_SCAN_SLOTS)%3u==2u)tier=5;
 else if(cls==RT_MONITOR_DANGER)tier=4;
 else if(cls==RT_MONITOR_NEAR)tier=3;
 else if(unknown)tier=2;
 else if(value>=100u)tier=1;
 unsigned detail=value>=100u?value/32u:value?1u:0u;
 if(detail>63u)detail=63u;
 if(tier==5u)detail=16u*cls+detail/4u; /* prefer important target within equal exploration */
 return (tier<<6)|detail;
}
#else
static unsigned reservation_reward(RtTmrAis*a,unsigned c,const RtAisReservation*r,uint32_t ms,uint32_t raw_ms,uint32_t delta){
 unsigned reward=rt_ais_smart_reward(&a->smart,c,r->mmsi,r->type,raw_ms+delta);
 if(reward<100u||r->type==20)return reward;
 if(!r->type||r->type==1||r->type==2)return rt_ais_info_reward(&a->store,r->mmsi,ms,delta);
 return reward;
}
#endif
 #endif /* legacy slot/dual-band planning helpers */
/* Legacy grid oracle (not used by the production scheduler).
 * Four passes, two adjacent zones in each four-zone cell. Switch band
 * every cell; after two minutes swap the band assignment. The trailing
 * two zones (750 is not divisible by four) are part of lane zero.
 * No coverage, packet count, or forecast update restarts the time sweep. */
bool rt_ais_zone_scan(uint64_t zone,unsigned*channel,unsigned*count){
 unsigned minute=(unsigned)(zone/RT_RX_ZONES_PER_MIN%4u),physical=(unsigned)(zone%RT_RX_ZONES_PER_MIN);
 /* Rotate the pair boundaries next superframe: if only the first zone
    fit repeatedly, its neighbour becomes the first without a bitmap. */
 unsigned shift=(unsigned)(zone/(4u*RT_RX_ZONES_PER_MIN)%4u);
 unsigned local=(physical+shift)%RT_RX_ZONES_PER_MIN;
 unsigned lane=(minute&1u)*2u,cell=local%4u;
 if(cell!=lane&&cell!=lane+1u)return false;
 *channel=((local/4u)^(minute/2u))&1u;
 *count=lane+2u-cell;
 if(*count>RT_RX_ZONES_PER_MIN-local)*count=RT_RX_ZONES_PER_MIN-local;
 if(*count>RT_RX_ZONES_PER_MIN-physical)*count=RT_RX_ZONES_PER_MIN-physical;
 return true;
}
#ifdef RT_AIS_UNIFIED
static uint32_t zone_delta(uint64_t zone,uint64_t slot,uint32_t elapsed){
 uint64_t k=zone*RT_RX_ZONE_SLOTS-slot;
 return (uint32_t)((k*80000u+2u)/3u)-elapsed;
}
static bool zone_make(RtAisLease*out,unsigned q,uint64_t z,unsigned n,unsigned rank,uint32_t delta,
 uint32_t guard,uint32_t cap){
 uint32_t end=delta+n*RT_RX_ZONE_US+guard;
 if(n<1u||n>4u||end>cap||end<RT_RX_MIN_AIS_US)return false;
 *out=(RtAisLease){.slot=z*RT_RX_ZONE_SLOTS,.normal_us=end,.hard_us=end,
  .channel=(uint8_t)q,.continuous=true,.zones=(uint8_t)n,.priority=(uint8_t)rank,.due_us=delta,.appointment=rank!=0u};
 /* Capture immediately after RF settle, not at the nominal zone boundary. */
 return true;
}
/* A learned recurrence uses the same raw receiver clock even in HOLD.
 * The one-slot allowance covers the accepted interval variation; it is
 * capture time, never an extra sleep/SETTLE. One bounded retry only. */
static __attribute__((noinline,noclone)) unsigned information_lease(RtAisSmart*s,const RtRxUnified*r,RtAisLease*out,const RtAisLease*base,
 uint32_t normal,uint32_t lead,uint32_t voice_slot,bool protect,unsigned prefer_info,unsigned bands){
 if(!s->time||!s->store||normal<RT_RX_MIN_AIS_US)return false;
 bool have=base&&base->normal_us!=0;
 bool chasing=r&&rt_rx_scan_chasing(r);
 bool restricted=chasing||(have&&(protect||(r&&r->grants%3u!=0u)));
#ifdef RT_AIS_MONO
 /* On the selected band an announced useful packet outranks a coverage
    hole; no extra band switch is required. */
 restricted=false;
 (void)prefer_info;
#endif
 if(restricted&&(chasing||!r||!have||!base->has_hole))return false;
 unsigned best=0;uint32_t best_due=UINT32_MAX;
 uint32_t now=(uint32_t)(s->time->raw/1000u);
 uint64_t raw_floor=s->time->raw-s->time->raw%1000u;
 const uint32_t guard=RT_RX_AIS_SLOT_US;
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  const RtAisRecord*a=&s->store->records[i];uint32_t delta;unsigned q;
  if(!(bands&(1u<<(a->info_tag>>7)))||a->info_intervals<3u)continue;
  unsigned v=rt_ais_smart_info_next(a,now,&delta,&q);
  if(!v||delta>1000u||(v==1u&&have&&base->has_hole))continue;
#ifdef RT_AIS_MONO
  if(v<2u)continue; /* ordinary activity is discovered by normal listening */
#endif
  uint64_t at=rt_time_at(s->time,raw_floor+(uint64_t)delta*1000u);
  if(at<s->time->mono)continue;
  uint32_t d=(uint32_t)(at-s->time->mono);
  if(d<lead+guard||d>=lead+guard+voice_slot)continue;
  uint32_t end=d+RT_RX_ZONE_US+guard;
  if(end>normal)continue;
  bool same=have&&base->channel==q;
  #ifndef RT_AIS_MONO
  if(same&&end<=base->hard_us)continue; /* already listening */
#endif
  if(restricted){
   /* Preserve the productive base visit. Only extend when the additional
      interval is productive and the deferred turnover skips no holes. */
   if(!same)continue;
   uint64_t first=base->scan_end_slot;
   uint64_t finish=rt_rx_clock_slot(s->time->mono+end-RT_SCAN_EDGE_US,0);
   bool fresh=false,safe=true;
   if(!first||finish<=first||finish-first>12u)continue;
   for(uint64_t k=first;k<finish;k++)if(!rt_rx_scan_known(r,q,k))fresh=true;
   uint64_t old_return=rt_rx_clock_slot(s->time->mono+base->hard_us+3u*voice_slot+lead,0);
   uint64_t new_return=rt_rx_clock_slot(s->time->mono+end+3u*voice_slot+lead,0)+1u;
   if(new_return-old_return>12u)continue;
   for(uint64_t k=old_return;k<new_return;k++)if(((bands&(1u<<(q^1u)))&&!rt_rx_scan_known(r,q^1u,k))||!rt_rx_scan_known(r,q,k)){safe=false;break;}
   if(!fresh||!safe)continue;
  }
  if(v<best)continue;
  if(v==best){
#ifdef RT_AIS_MONO
   if(d>=best_due)continue;
#else
   /* AIS-only: a tie favours the opposite band, which otherwise gets no
      samples in this sweep. Higher informational value still wins. The
      shared dispatcher passes 2, retaining the original time ordering. */
   bool alt=q==prefer_info,previous_alt=out->channel==prefer_info;
   if(alt==previous_alt?d>=best_due:!alt)continue;
#endif
  }
  if(have&&base->channel==q&&end<base->hard_us)end=base->hard_us;
  best=v;best_due=d;
  *out=(RtAisLease){.normal_us=end,.hard_us=end,.channel=(uint8_t)q,.continuous=true,
   .zones=(uint8_t)((end-lead+RT_RX_ZONE_US-1u)/RT_RX_ZONE_US),.due_us=d-guard,
   .has_hole=same&&base->has_hole,.appointment=true};
 }
 return best;
}
bool rt_ais_zone_lease(RtTmrAis*a,uint32_t ms,uint32_t us,uint32_t normal,uint32_t priority,
 uint32_t lead,uint32_t voice_slot,uint32_t restore,unsigned preferred,const RtRxUnified*r,RtAisLease*out){
 (void)ms; /* local discovery is independent of packet recurrence */
 if(!out||preferred>1u||restore>=RT_RX_ZONE_NORMAL_CAP_US||a->settings.rx_mode>TR_AIS_RX_SMART)return false;
 *out=(RtAisLease){0};
 if(normal>RT_RX_ZONE_NORMAL_CAP_US-restore)normal=RT_RX_ZONE_NORMAL_CAP_US-restore;
 if(priority>RT_RX_ZONE_PRIORITY_CAP_US-restore)priority=RT_RX_ZONE_PRIORITY_CAP_US-restore;
 RtAisSmart*s=&a->smart;uint64_t time=rt_ais_smart_clock(s,us);rt_ais_smart_quality(s);
 #ifdef RT_AIS_MONO
 preferred=tr_ais_rx_normalize(a->settings.rx_mode);
 unsigned bands=1u<<preferred;
#else
 bool fixed=a->settings.rx_mode!=TR_AIS_RX_SMART;
 if(fixed)preferred=a->settings.rx_mode;
 unsigned bands=fixed?1u<<preferred:3u;
#endif
 /* Work-conserving local discovery. Do not stop refreshing the map
    at 80/90% or after a completed round. Rank by age at all times,
    favour uncovered cells at equal age, then extend the useful block. */
 s->active=s->locked;
 uint32_t pad=rt_rx_scan_plan_padding(r),base_guard=RT_RX_ALIGN_MARGIN_US+5000u;
 bool chase=rt_rx_scan_chasing(r); /* admission/appointment protection only */
 uint64_t scan_first=rt_rx_clock_slot(time+lead+RT_RX_ALIGN_MARGIN_US+pad,0)+1u;
 unsigned scan_local=rt_rx_scan_local(scan_first);
 /* One absolute division; nearby slot offsets use exact rational 80/3
    with the initial phase retained, never accumulate rounded durations. */
 unsigned scan_phase=scan_local%RT_RX_ZONE_SLOTS;
 uint32_t scan_origin=(uint32_t)((scan_first/RT_RX_ZONE_SLOTS)*RT_RX_ZONE_US-time);
 /* A refresh must not consume the next reachable occurrence of an
    existing hole on either band. Look only one RF/VRS turnover ahead,
    not through the whole bitmap. This also breaks phase-locked repeat
    grants when a nearly complete round has a few stubborn cells. */
 uint64_t next_hole=UINT64_MAX;
 if(r&&chase){
  uint64_t limit=rt_rx_clock_slot(time+normal+restore+3u*voice_slot+lead+pad+RT_RX_ALIGN_MARGIN_US,0)+1u;
  if(limit>scan_first+24u)limit=scan_first+24u;
  unsigned local=scan_local;
  for(uint64_t k=scan_first;k<limit;k++,local=rt_rx_scan_next(local))
   #ifdef RT_AIS_MONO
   if(!rt_rx_scan_known_local(r,preferred,local)){next_hole=k;break;}
#else
   if(((bands&1u)&&!rt_rx_scan_known_local(r,0,local))||((bands&2u)&&!rt_rx_scan_known_local(r,1,local))){next_hole=k;break;}
#endif
 }
 uint32_t bd=0,be=0;
 RtAisLease base={0};unsigned bn=0,bq=0,best_new=0,best_age=0,best_refresh=0,best_full=0,best_n=0,best_hole=UINT32_MAX;
 #ifdef RT_AIS_MONO
 {unsigned q=preferred;
#else
 for(unsigned q=0;q<2;q++){
  if(!(bands&(1u<<q)))continue;
#endif
  unsigned fresh=0,refresh=0,full_zones=0,age=0,age_first=0,first_new=UINT32_MAX;
  bool age_full=false;
  unsigned local=scan_local;
  for(unsigned n=1;n<=2u*RT_RX_ZONE_SLOTS;n++,local=rt_rx_scan_next(local)){
   uint64_t end_slot=scan_first+n;
   uint32_t end=scan_origin+((scan_phase+n)*RT_RX_ZONE_US+2u)/3u,tail=end+base_guard+pad;
   if(tail>normal)break;
   bool new_cell=!r||!rt_rx_scan_known_local(r,q,local);
   bool full=n>=RT_RX_ZONE_SLOTS&&(scan_phase+n)%RT_RX_ZONE_SLOTS==0u;
   unsigned zone_age=rt_rx_zone_age_local(r,q,local);
   unsigned rank=rt_rx_zone_rank_local(r,q,local,zone_age);
   unsigned urgency=rank>=4u?8u:zone_age;
   if(new_cell){fresh++;if(first_new==UINT32_MAX)first_new=n-1u;}
   if(full){full_zones++;if(urgency>=2u)refresh++;}
   /* A complete zone receives historical credit; an incomplete one is
      useful only when it actually contributes to current coverage. */
   if(new_cell||(full&&urgency>=2u)){
    unsigned at=full?n-RT_RX_ZONE_SLOTS:n-1u;
    if(urgency>age){age=urgency;age_first=at;age_full=full;}
    else if(urgency==age&&full){if(!age_full||at<age_first)age_first=at;age_full=true;}
   }
   if(tail<RT_RX_MIN_AIS_US)tail=RT_RX_MIN_AIS_US;
   if(tail>normal)break;
   if(!fresh&&!refresh)continue;
   if(!fresh&&next_hole!=UINT64_MAX){
    uint64_t next=rt_rx_clock_slot(time+tail+restore+3u*voice_slot+lead+pad+RT_RX_ALIGN_MARGIN_US,0)+1u;
    if(next_hole<next)continue;
   }
   /* On equal urgency prefer new evidence and then more complete zones,
      then the longest affordable block. Never idle on an explored map. */
   bool better=!bn;
   if(bn){
    if(chase&&(fresh!=0u)!=(best_new!=0u))better=fresh!=0u;
    else if(chase&&fresh&&best_new&&first_new!=best_hole)better=first_new<best_hole;
    else if(age!=best_age)better=age>best_age;
    else if((fresh!=0u)!=(best_new!=0u))better=fresh!=0u;
    else if(fresh!=best_new)better=fresh>best_new;
    else if(refresh!=best_refresh)better=refresh>best_refresh;
    else if(full_zones!=best_full)better=full_zones>best_full;
    else if(n!=best_n)better=chase?n<best_n:n>best_n;
    else if(r&&r->scan_slots[q]!=r->scan_slots[bq])better=r->scan_slots[q]<r->scan_slots[bq];
    else better=q==preferred;
   }
   if(!better)continue;
   bn=(n+RT_RX_ZONE_SLOTS-1u)/RT_RX_ZONE_SLOTS;
   bq=q;be=end;best_new=fresh;best_age=age;best_refresh=refresh;best_full=full_zones;best_n=n;best_hole=first_new;
   bd=scan_origin+(scan_phase*RT_RX_ZONE_US+2u)/3u;
   unsigned due=scan_phase+((chase&&fresh)?first_new:age_first);
   uint32_t at_us=scan_origin+(due*RT_RX_ZONE_US+2u)/3u;
   base=(RtAisLease){.slot=scan_first,.due_us=at_us,.normal_us=tail,.hard_us=tail,
    .channel=(uint8_t)q,.continuous=true,.zones=(uint8_t)bn,.age_rank=(uint8_t)rt_rx_age_rank(age),
    .age_full=age_full,.has_hole=fresh!=0u,.scan_end_slot=end_slot};
  }
 }
 bool protect=r&&(chase||best_age>=4u||r->grants%3u==2u);
 if(!s->locked||!s->time||!rt_time_qualified(s->time)){
  if(information_lease(s,r,out,&base,normal,lead,voice_slot,protect,2u,bands))return true;
  if(bn){*out=base;return true;}return false;
 }
 /* Phase appointments keep their own origin; compare candidate time
    intervals (not slot indices) with the independent discovery block. */
 uint32_t elapsed;uint64_t slot=rt_ais_smart_slot(s,time,&elapsed),first=(slot+2u)/3u;
 if(first*3u==slot&&elapsed)first++;
 uint32_t phase_lead=lead+rt_time_error(s->time)+RT_RX_ALIGN_MARGIN_US;
 while(zone_delta(first,slot,elapsed)<phase_lead)first++;
 uint32_t guard=rt_time_error(s->time)+RT_RX_ALIGN_MARGIN_US+5000u;
 if(guard>8000u){
  if(information_lease(s,r,out,&base,normal,lead,voice_slot,protect,2u,bands))return true;
  if(bn){*out=base;return true;}return false;
 }
  #ifdef RT_AIS_MONO
 bool weak=false; /* unconfirmed activity is not a protected appointment */
#else
 bool weak=(!bn&&!chase)||(!protect&&(!r||r->grants%3u==0u));
#endif
 uint8_t ranks[2][RT_AIS_ZONE_LOOK];rt_ais_smart_zone_ranks_mask(s,(uint32_t)slot,(uint32_t)first,ranks,weak,bands);
 RtAisLease best={0};unsigned best_score=0;
 #ifdef RT_AIS_MONO
 unsigned q=preferred;
#else
 for(unsigned q=0;q<2;q++)if(bands&(1u<<q))
#endif
 for(unsigned i=0;i<RT_AIS_ZONE_LOOK;i++){
  uint32_t d=zone_delta(first+i,slot,elapsed);
  if(d>phase_lead+voice_slot&&(!bn||d>base.hard_us+restore+voice_slot+phase_lead))break;
  unsigned rank=0,hits=0;
  for(unsigned n=1;n<=4u&&i+n<=RT_AIS_ZONE_LOOK;n++){
   unsigned x=ranks[q][i+n-1u]/2u;if(x>rank)rank=x;if(x)hits++;
   if(!rank){
    /* Weak activity is not navigation priority. Keep the candidate only
       as a fallback to an observed recurrence or a risk appointment. */
    if(n==1u&&ranks[q][i]==1u&&d<=phase_lead+voice_slot&&best_score<2u){
     RtAisLease candidate;if(zone_make(&candidate,q,first+i,1u,0,d,guard,normal)){
      if(bn&&q==bq&&candidate.hard_us<=base.hard_us)candidate=base;
      best_score=1u+(q==preferred);best=candidate;
     }
    }
    continue;
   }
   if(d>phase_lead+voice_slot&&rank<RT_MONITOR_DANGER)continue;
   unsigned extra=n>2u?n-2u:0u;if(extra>hits)continue;
   uint32_t e=d+n*RT_RX_ZONE_US;
   bool adjacent=bn&&q==bq&&d<=be&&e>=bd;
   if(adjacent&&n>bn){
    bool all_important=true;
    for(unsigned j=0;j<n;j++){
     uint32_t a0=d+j*RT_RX_ZONE_US,a1=a0+RT_RX_ZONE_US;
     if((a1<=bd||a0>=be)&&ranks[q][i+j]<2u)all_important=false;
    }
    if(!all_important)continue;
   }
   #ifndef RT_AIS_MONO
   if(protect&&bn&&!adjacent&&rank<RT_MONITOR_DANGER)continue;
#endif
   RtAisLease candidate;
   uint32_t cap=priority>normal?priority:normal;
   if(!zone_make(&candidate,q,first+i,n,rank,d,guard,cap))continue;
   if(adjacent){
    uint32_t begin=d<bd?d:bd,end=e>be?e:be;
    uint32_t tail=candidate.hard_us>base.hard_us?candidate.hard_us:base.hard_us;
    if(end-begin>4u*RT_RX_ZONE_US+2u||tail>cap)continue;
    candidate.normal_us=candidate.hard_us=tail;
    /* Two independently rounded rational grids can differ by 1 us. */
    candidate.zones=(uint8_t)((end-begin+RT_RX_ZONE_US-3u)/RT_RX_ZONE_US);
   }
   unsigned score=rank*1000u+hits*100u+(adjacent?40u:0u)+n*5u+(q==preferred);
   if(score>best_score){best_score=score;best=candidate;}
  }
 }
 if(best_score>=1000u){*out=best;return true;}
 if(information_lease(s,r,out,&base,normal,lead,voice_slot,protect,2u,bands))return true;
 if(best_score){*out=best;return true;}
 if(bn){*out=base;return true;}
 return false;
}
/* Use remaining measured voice visits as a forecast, never a delay.
 * The next loop still checks physical VRS/ADC/PTT admission anew. */
static uint32_t chase_guard(const RtRxUnified*r,const RtAisLease*l,uint32_t lead){
 return lead+(l->priority?0u:rt_rx_scan_plan_padding(r)+RT_RX_ALIGN_MARGIN_US);
}
bool rt_ais_zone_wait_voice(const RtRxUnified*r,const RtAisLease*l,uint32_t lead,uint32_t per){
 #ifdef RT_AIS_MONO
 if(l->appointment){
  /* Do another measured voice visit only if RF can return before the
     actual appointment; no deferred appointment is counted as received. */
  return l->due_us&&r->enabled&&l->due_us>chase_guard(r,l,lead)+per+RT_RX_ALIGN_MARGIN_US;
 }
#endif
 if((!(rt_rx_scan_chasing(r)&&l->has_hole)&&!(l->age_rank>=2u&&l->age_full))||l->priority||!l->due_us||!r->enabled)return false;
 return l->due_us>chase_guard(r,l,lead)+per+RT_RX_ALIGN_MARGIN_US;
}
bool rt_ais_zone_chase_due(const RtRxUnified*r,const RtAisLease*l,uint32_t lead,uint32_t per){
 if((!(rt_rx_scan_chasing(r)&&l->has_hole)&&!(l->age_rank>=2u&&l->age_full)&&l->priority<RT_MONITOR_DANGER
#ifdef RT_AIS_MONO
     &&!l->appointment
#endif
     )||!l->due_us||l->priority==RT_MONITOR_NEAR||!r->served||r->served==r->enabled)return false;
 unsigned left=0;for(unsigned i=0;i<3;i++)if((r->enabled&~r->served)&(1u<<i))left++;
 return l->due_us<=left*per+chase_guard(r,l,lead)+RT_RX_ALIGN_MARGIN_US;
}
#endif
bool rt_ais_smart_lease_coverage(RtTmrAis*a,uint32_t ms,uint32_t us,uint32_t budget,uint32_t lead,uint32_t voice_slot,uint32_t restore,unsigned explore,unsigned preferred,const RtRxUnified*coverage,RtAisLease*out){
#ifdef RT_AIS_MONO
 (void)explore;return rt_ais_zone_lease(a,ms,us,budget,budget,lead,voice_slot,restore,preferred,coverage,out);
#else
 if(out)out->cooldown=false;
 if(!out||restore>=RT_RX_MAX_AIS_US||preferred>1||budget<RT_RX_MIN_AIS_US||lead>RT_RX_MAX_AIS_US-LEASE_TAIL_US||a->settings.rx_mode>TR_AIS_RX_SMART)return false;
 RtAisSmart*s=&a->smart;uint64_t time=rt_ais_smart_clock(s,us);rt_ais_smart_quality(s);
 /* The combined receiver can prepare BEFORE the slot, so a warm tune
    taking >one slot must not disable its predictive mode. */
 bool fixed=a->settings.rx_mode!=TR_AIS_RX_SMART;
 s->active=!fixed&&s->locked;
 uint32_t raw_ms=s->time?(uint32_t)(s->time->raw/1000u):ms;
 unsigned q=preferred;if(fixed)q=a->settings.rx_mode;
 if(!fixed&&explore)q=(explore&(1u<<preferred))?preferred:preferred^1u;
 #ifdef RT_AIS_UNIFIED
 bool directed=s->locked&&!fixed&&scan_ready(coverage,s);
#else
 (void)coverage;bool directed=false;
#endif
 if(fixed||(explore&&!directed))return discovery(out,q,s,time,lead,budget,restore);
 if(!s->locked){
  if(soft_lease(s,raw_ms,lead,voice_slot,budget,restore,out)){s->active=true;return true;}
  if(rt_ais_smart_cool(s,preferred,raw_ms)){s->active=true;out->cooldown=true;return false;}
  return discovery(out,preferred,s,time,lead,budget,restore);
 }
#ifdef RT_AIS_UNIFIED
 uint32_t elapsed;uint64_t current=rt_ais_smart_slot(s,time,&elapsed);
 uint8_t owner[2][RT_AIS_WINDOW_SLOTS];rt_ais_smart_project(s,(uint32_t)current,owner);
 unsigned first=1;
 while((first*80000u+2u)/3u<elapsed+lead)first++;
 if(first>=RT_AIS_WINDOW_SLOTS)return false;
 uint32_t delta=(first*80000u+2u)/3u-elapsed;
 unsigned selected=preferred,best=0,best_value=0,best_class=0;uint32_t appointment=UINT32_MAX;
 uint32_t cap=budget<RT_RX_MAX_AIS_US-restore?budget:RT_RX_MAX_AIS_US-restore;
 /* Ordinary predictions can wait for the next voice quantum. An important
    target anywhere in the currently reachable grant is considered now. */
 for(unsigned k=first;k<RT_AIS_WINDOW_SLOTS;k++){
  uint32_t d=(k*80000u+2u)/3u-elapsed;
  unsigned a0=window_reward(a,owner[0][k],ms,d/1000u,0,(uint32_t)current+k),a1=window_reward(a,owner[1][k],ms,d/1000u,1,(uint32_t)current+k);
  unsigned c0=owner_class(a,owner[0][k]),c1=owner_class(a,owner[1][k]);
  unsigned q0=c0!=c1?(c0>c1?0u:1u):a0==a1?preferred:a0>a1?0u:1u;
  unsigned cls=q0?c1:c0,value=q0?a1:a0;
  if(!cls&&value<100u)continue;
  if(d+LEASE_TAIL_US>cap){if(!best){appointment=d;selected=q0;best=k;best_value=value;}break;}
  if(d>=lead+voice_slot&&!cls){
   if(!best){appointment=d;selected=q0;best=k;best_value=value;}
   continue;
  }
  if(!best||cls>best_class||(cls==best_class&&value>best_value)){
   appointment=d;selected=q0;best=k;best_value=value;best_class=cls;
  }
 }
 bool imminent=best&&appointment+LEASE_TAIL_US<=cap&&(appointment<lead+voice_slot||best_class>=RT_MONITOR_NEAR);
 if(directed){
  bool emergency=imminent&&best_class==RT_MONITOR_EMERGENCY;
  /* Known danger/near: two grants of three favour monitoring; ordinary
     traffic: two of three favour reconnaissance. Emergency overrides. */
  bool reserve_scan=best_class>=RT_MONITOR_NEAR?coverage->grants%3u==2u:coverage->grants%3u!=2u;
  if(!emergency&&(!imminent||reserve_scan)){
   if(scan_lease(out,coverage,a,owner,current,elapsed,first,budget,restore,preferred))return true;
  }
  if(imminent){
   if(!lease_make(out,selected,appointment+LEASE_TAIL_US,current+best,appointment,true,budget,restore))return false;
   unsigned id=owner[selected][best];if(id&&id!=RT_AIS_HINT)out->mmsi=a->store.records[id-1u].mmsi;
   return true;
  }
  if(scan_lease(out,coverage,a,owner,current,elapsed,first,budget,restore,preferred))return true;
  /* A once-per-second channel refresh still protects weak phase training
     and known traffic even if the remaining holes are temporarily out of reach. */
  if(explore)return discovery(out,q,s,time,lead,budget,restore);
  return false;
 }
 if(imminent){
  if(!lease_make(out,selected,appointment+LEASE_TAIL_US,current+best,appointment,true,budget,restore))return false;
  unsigned id=owner[selected][best];if(id&&id!=RT_AIS_HINT)out->mmsi=a->store.records[id-1u].mmsi;
  return true;
 }
 /* Scan unknown areas only when the next appointment can still be reached
    after return, one voice visit and preparation. Never infer silence. */
 uint32_t normal=delta+LEASE_TAIL_US;
 if(normal<RT_RX_MIN_AIS_US)normal=RT_RX_MIN_AIS_US;
 if(appointment!=UINT32_MAX){
  uint32_t guard=restore+voice_slot+lead;
  if(appointment<guard||appointment-guard<normal)return false;
  if(cap>appointment-guard)cap=appointment-guard;
 }
 if(normal>cap)return false;
 q=preferred;
 if(owner[q][first]&&!owner[q^1u][first])q^=1u;
 /* Use spare time to examine up to five complete unknown slots. */
 for(unsigned k=1;k<5;k++){
  uint32_t end=delta+LEASE_TAIL_US+(k*80000u+2u)/3u;
  if(end>cap)break;
  normal=end;
 }
 if(!lease_make(out,q,normal,current+first,delta,false,budget,restore))return false;
 out->continuous=normal>=delta+LEASE_TAIL_US+26666u;
 return true;
#else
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
  if(delta<lead||delta>RT_RX_MAX_AIS_US-restore-LEASE_TAIL_US||delta+LEASE_TAIL_US>budget)continue;
  unsigned reward=reservation_reward(a,c,r,ms,raw_ms,(uint32_t)(delta/1000u));
  if(reward<100u)continue;
  if(delta<best||(delta==best&&(reward>value||(reward==value&&c==preferred)))){best=delta;best_slot=r->slot;value=reward;q=c;}
 }
 if(best==UINT64_MAX){
  /* Empty map never proves a quiet channel. Explore in short grants until
     evidence exists. Learned but presently low-value reservations can wait. */
  if(soft_lease(s,raw_ms,lead,voice_slot,budget,restore,out))return true;
  if(!known){if(!rt_ais_smart_cool(s,preferred,raw_ms))return discovery(out,preferred,s,time,lead,budget,restore);out->cooldown=true;}
  return false;
 }
 if(best>=lead+voice_slot)return false;
 /* Rescue may run only within this explicitly granted budget. */
 return lease_make(out,q,(uint32_t)best+LEASE_TAIL_US,best_slot,(uint32_t)best,true,budget,restore);
#endif
#endif /* legacy slot lease */
}
bool rt_ais_smart_lease_with_restore(RtTmrAis*a,uint32_t ms,uint32_t us,uint32_t budget,uint32_t lead,uint32_t voice_slot,uint32_t restore,unsigned explore,unsigned preferred,RtAisLease*out){
 return rt_ais_smart_lease_coverage(a,ms,us,budget,lead,voice_slot,restore,explore,preferred,NULL,out);
}
bool rt_ais_smart_lease(RtTmrAis*a,uint32_t ms,uint32_t us,uint32_t budget,uint32_t lead,uint32_t voice_slot,unsigned explore,unsigned preferred,RtAisLease*out){
 return rt_ais_smart_lease_with_restore(a,ms,us,budget,lead,voice_slot,RT_RX_RESTORE_US,explore,preferred,out);
}
#ifndef RT_AIS_MONO
static void fallback(RtTmrAis*a,RtAisPlanExec*x){
 a->smart.active=false;*x=(RtAisPlanExec){0};
 if(!rt_tmr_ais_busy(a))rt_tmr_ais_mode(a,RT_AIS_ALTERNATE);
}
void rt_tmr_ais_smart_step_coverage(RtTmrAis*a,const RtTmrAisIO*io,RtAisPlanExec*x,uint32_t ms,uint32_t us,const RtRxUnified*coverage){
 RtAisSmart*s=&a->smart;uint64_t time=rt_ais_smart_clock(s,us);
#ifndef RT_AIS_UNIFIED
 (void)coverage;
#endif
 if(a->settings.rx_mode!=TR_AIS_RX_SMART){
#ifdef RT_AIS_UNIFIED
  /* On one band every reachable appointment is already being heard.
     Keep phase/watch learning but never schedule a redundant RF visit. */
  rt_ais_smart_quality(s);s->active=s->locked;
  rt_tmr_ais_mode(a,a->settings.rx_mode==TR_AIS_RX_A?RT_AIS_CH1:RT_AIS_CH2);
#else
  s->active=false;
#endif
  *x=(RtAisPlanExec){0};rt_tmr_ais_step(a,io,ms);return;
 }
 rt_ais_smart_quality(s);
#ifdef RT_AIS_UNIFIED
 if(coverage&&coverage->mode==RT_RX_MODE_AIS){
  /* A/B primary quotas are independent of bitmap completion. A lost
     block or a continuously busy decoder cannot pin the opposite band. */
  s->active=s->locked;
  if(x->epoch!=coverage->scan_rounds){*x=(RtAisPlanExec){0};x->epoch=coverage->scan_rounds;}
  if(!a->protected&&(a->capture||a->schedule.phase==RT_AIS_STOP)){
   uint32_t pad=rt_rx_scan_plan_padding(coverage);
   uint64_t quota=60000000ull+RT_RX_AIS_SLOT_US+2u*(pad+500u);
   if(x->sweep<2u){
    unsigned band=x->sweep^(x->epoch&1u);
    if(!x->sweep_until){
     /* Even repeated excursions before the first capture cannot defer a
        band indefinitely. Include the bounded transition allowance. */
     x->sweep_until=time+quota+(a->capture&&a->schedule.channel==band?0u:
       1000u*a->config.max_frame_ms+30000u);
    }
    if(coverage->scan_slots[band]==RT_RX_SCAN_SLOTS||(x->sweep_until&&time>=x->sweep_until)){
     x->sweep++;x->sweep_until=0;x->seen=x->info_pending=x->info_used=false;
    }
   }
   unsigned base=x->sweep<2u?(x->sweep^(x->epoch&1u)):2u;
   if(base>=2u){
    /* Both bands have had a turn. Repair either band symmetrically;
       if both remain incomplete, alternate bounded continuous quotas. */
    if(!x->sweep_until){x->repair=a->schedule.channel;x->sweep_until=time+quota;}
    if(time>=x->sweep_until){x->repair^=1u;x->sweep_until=time+quota;}
    base=x->repair;
    if(coverage->scan_slots[base]==RT_RX_SCAN_SLOTS)base^=1u;
   }
   unsigned q=base;
   if(x->seen&&time<x->slot)q=x->excursion;else x->seen=x->info_pending=false;
   /* In this branch seen/slot describe a bounded priority excursion in
      corrected monotonic microseconds, not a timer-grid appointment. */
   bool nav_due=false;
   if(s->locked&&s->time&&rt_time_qualified(s->time)){
    uint32_t elapsed;uint64_t slot=rt_ais_smart_slot(s,time,&elapsed);
    uint64_t z=(slot+2u)/3u;if(z*3u==slot&&elapsed)z++;
    uint32_t lead=(s->worst_ready_us>23000u?s->worst_ready_us:23000u)+3000u;
    uint32_t error=rt_time_error(s->time),pl=lead+error;
    while(zone_delta(z,slot,elapsed)<pl)z++;
    uint32_t d=zone_delta(z,slot,elapsed);
    if(d<=pl+12000u){
     uint8_t ranks[2][RT_AIS_ZONE_LOOK];rt_ais_smart_zone_ranks(s,(uint32_t)slot,(uint32_t)z,ranks,false);
     unsigned other=base^1u;
     nav_due=ranks[base][0]||ranks[other][0];
     uint32_t tail=d+RT_RX_ZONE_US+error+RT_RX_ALIGN_MARGIN_US;
     /* After the first nominal pass, do not repeatedly leave the same
        unobserved timer cells for ordinary priority traffic. Emergency
        appointments remain unconditional; no fabricated coverage. */
     bool protect=false;
     if(x->sweep>=2u){
      uint32_t pad=rt_rx_scan_plan_padding(coverage);
      uint64_t first=rt_rx_clock_slot(time>pad?time-pad:0,0);
      uint64_t end=rt_rx_clock_slot(time+tail+lead+pad,0)+1u;
      for(uint64_t k=first;k<end;k++)if(!rt_rx_scan_known(coverage,base,k)){protect=true;break;}
     }
     if(ranks[other][0]>ranks[base][0]&&
        (!protect||ranks[other][0]>=2u*RT_MONITOR_DANGER)){
      q=other;
      if(!x->seen||time+tail>x->slot)x->slot=time+tail;
      x->seen=true;x->info_pending=false;x->excursion=(uint8_t)other;
     }else if(ranks[base][0]>=2u*RT_MONITOR_DANGER&&ranks[base][0]>=ranks[other][0]){
      q=base;x->seen=x->info_pending=false;
     }
    }
   }
   bool busy=rt_tmr_ais_busy(a);
#if RT_ML_SPS==4
   for(unsigned lane=0;lane<RT_AS_LANES;lane++)if(a->stream.lane[lane].status==RT_PS_ACTIVE)busy=true;
#endif
   /* Only launch an ordinary information visit while the decoder is idle.
      Do not queue a stale switch behind the busy-frame timeout. A blocked
      opportunity can be reconsidered while it is still reachable. */
   if(!nav_due&&!busy&&!x->seen&&s->time&&s->store&&ms-x->info_check>=8u){
    x->info_check=ms;
    uint32_t lead=(s->worst_ready_us>23000u?s->worst_ready_us:23000u)+3000u;
    RtAisLease candidate;
    if(information_lease(s,NULL,&candidate,NULL,lead+2u*RT_RX_AIS_SLOT_US+RT_RX_ZONE_US+12000u,
                         lead,12000u,false,base^1u,3u)>=2u&&candidate.channel!=base){
     bool affordable=!x->info_used&&x->sweep<2u;
     if(!affordable){
      /* Further information or repair excursions may not sacrifice new
         cells on the primary band. Include conservative return time. */
      uint64_t first=rt_rx_clock_slot(time,0);
      uint64_t last=rt_rx_clock_slot(time+candidate.hard_us+lead+1000u*a->config.max_frame_ms+RT_RX_AIS_SLOT_US,0)+1u;
      affordable=last-first<=32u;
      for(uint64_t k=first;affordable&&k<last;k++)if(!rt_rx_scan_known(coverage,base,k))affordable=false;
     }
     if(affordable){
      q=candidate.channel;x->seen=x->info_pending=true;x->excursion=(uint8_t)q;
      x->slot=time+candidate.hard_us;
     }
    }
   }
   if(a->capture&&q!=a->schedule.channel&&busy){
    if(!x->switch_waiting){x->switch_waiting=true;x->switch_wait=ms;}
    if(ms-x->switch_wait<a->config.max_frame_ms)q=a->schedule.channel;
    else {x->switch_waiting=false;if(a->gaps!=UINT32_MAX)a->gaps++;}
   }else x->switch_waiting=false;
   rt_tmr_ais_mode(a,q?RT_AIS_CH2:RT_AIS_CH1);
  }
  rt_tmr_ais_step(a,io,ms);
  if(x->info_pending){
   /* The end is forecast+zone+guard. Confirm only a real ADC start
      before the earliest expected boundary (forecast-guard). The target
      capture callback updates the clock, so include physical tune work. */
   uint64_t latest=x->slot-RT_RX_ZONE_US-2u*RT_RX_AIS_SLOT_US;
   uint64_t after=rt_ais_smart_clock(s,us);
   if(a->capture&&a->schedule.channel==x->excursion&&after<=latest){
    x->info_used=true;x->info_pending=false;
   }else if(a->fault||after>latest){
    x->info_pending=x->seen=false;
    /* Cancel an expired information-only switch; no busy-frame forced
       jump and no claim that the expected packet was actually received. */
    if(!a->fault&&x->sweep<2u)
     rt_tmr_ais_mode(a,(x->sweep^(x->epoch&1u))?RT_AIS_CH2:RT_AIS_CH1);
   }
  }
  return;
 }
#endif
 if(s->rf_slow&&time>=s->retry_us){s->rf_slow=false;s->ready_mask=0;s->worst_ready_us=0;}
 if(!s->locked||s->ready_mask!=3u||s->rf_slow||time<s->lock_us||time-s->lock_us<60000000u){
  if(coverage&&coverage->mode==RT_RX_MODE_AIS)a->config.dwell_ms=1000u+((a->schedule.epoch%7u)*80u)/3u;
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
#ifdef RT_AIS_UNIFIED
  RtAisRewardEvent rewards[RT_AIS_WINDOW_SLOTS];unsigned n=0;
  uint8_t owner[2][RT_AIS_WINDOW_SLOTS];rt_ais_smart_project(s,(uint32_t)slot,owner);
  bool directed=scan_ready(coverage,s);
  for(unsigned k=0;k<RT_AIS_WINDOW_SLOTS;k++)for(unsigned q=0;q<2;q++){
   unsigned id=owner[q][k],value=window_reward(a,id,ms,k*80u/3u,q,(uint32_t)slot+k);
   value=priority_event(a,id,value,directed&&!rt_rx_scan_known(coverage,q,slot+k),slot+k);
   if(value)event(rewards,&n,k,q,value);
  }
#else
  RtAisRewardEvent rewards[RT_AIS_SMART_PER_CH*2u+1u];unsigned n=0;
  for(unsigned q=0;q<2;q++)for(unsigned i=0;i<RT_AIS_SMART_PER_CH;i++){
   RtAisReservation*r=&s->map[q][i];
   while(r->mmsi&&r->slot<slot){if(r->repeats>1){r->repeats--;r->slot+=2250u;}else r->mmsi=0;}
   if(r->mmsi&&r->slot-slot<RT_AIS_HORIZON)event(rewards,&n,(unsigned)(r->slot-slot),q,reservation_reward(a,q,r,ms,s->time?(uint32_t)(s->time->raw/1000u):ms,(uint32_t)((r->slot-slot)*80u/3u)));
  }
#endif
  /* Explore the other channel in low-cost windows, using only existing
   * observations; bonus smaller than a confirmed reservation. */
  #ifdef RT_AIS_UNIFIED
  if(ms-a->schedule.since>=1000u)event(rewards,&n,1,a->schedule.channel^1u,3u);
  p=&a->plan;
  if(!rt_ais_dp_priority(p,slot,e.epoch,e.generation,a->schedule.channel,RT_AIS_WINDOW_SLOTS,rewards,n))p=NULL;
#else
  if(ms-a->schedule.since>=1000u)event(rewards,&n,1,a->schedule.channel^1u,150);
  p=&a->plan;
  if(!rt_ais_dp_sparse(p,slot,e.epoch,e.generation,a->schedule.channel,RT_AIS_HORIZON,25,rewards,n))p=NULL;
#endif
 }
 RtAisPlanAction action=rt_tmr_ais_plan_step(a,io,x,p,&e,ms);
 if(action==RT_AIS_PLAN_BLOCKED){s->rf_slow=true;s->retry_us=time+60000000u;fallback(a,x);}else s->active=true;
}

#else
/* Exclusive AIS: no RF planning, no secondary channel or scan quota. */
void rt_tmr_ais_smart_step_coverage(RtTmrAis*a,const RtTmrAisIO*io,RtAisPlanExec*x,uint32_t ms,uint32_t us,const RtRxUnified*coverage){
 (void)x;(void)us;(void)coverage;
 rt_ais_smart_quality(&a->smart);a->smart.active=a->smart.locked;
 rt_tmr_ais_mode(a,a->settings.rx_mode==TR_AIS_RX_B?RT_AIS_CH2:RT_AIS_CH1);
 rt_tmr_ais_step(a,io,ms);
}
#endif
void rt_tmr_ais_smart_step(RtTmrAis*a,const RtTmrAisIO*io,RtAisPlanExec*x,uint32_t ms,uint32_t us){rt_tmr_ais_smart_step_coverage(a,io,x,ms,us,NULL);}


