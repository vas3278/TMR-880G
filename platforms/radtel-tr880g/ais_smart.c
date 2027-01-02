#include "ais_wire.h"
#include "ais_smart.h"
#include "ais_rate.h"
#include <string.h>
_Static_assert(sizeof(RtAisSmart)<=472,"SMART RAM budget");
#ifdef RT_AIS_UNIFIED
static void clear_reservations(RtAisSmart*s){
 if(s->store)for(unsigned i=0;i<RT_NAV_CAP;i++){
  memset(s->store->records[i].reservations,0,sizeof s->store->records[i].reservations);
  s->store->records[i].reservation_misses&=0xf000u; /* do not erase navigational risk on phase rebase */
 }
 rt_ais_smart_watch_reset(s);
 s->cursor_valid=false;s->hint[0]=s->hint[1]=0;
}
#endif
void rt_ais_smart_reset(RtAisSmart*s){RtTimeSync*t=s->time;
#ifdef RT_AIS_UNIFIED
 RtAisStore*store=s->store;clear_reservations(s);
#endif
 memset(s,0,sizeof *s);s->time=t;
#ifdef RT_AIS_UNIFIED
 s->store=store;
#endif
}
void rt_ais_smart_bind(RtAisSmart*s,RtTimeSync*t){s->time=t;}
uint64_t rt_ais_smart_clock(RtAisSmart*s,uint32_t now){return s->time?s->time->mono:now;}
void rt_ais_smart_tune(RtAisSmart*s,uint32_t now){s->tune_us=rt_ais_smart_clock(s,now);s->tune_pending=true;s->capture_valid=false;}
void rt_ais_smart_ready(RtAisSmart*s,unsigned channel,uint32_t now){
 uint64_t mono=rt_ais_smart_clock(s,now);
 if(s->tune_pending&&channel<2){
  uint64_t dt=mono-s->tune_us;s->tune_pending=false;
  if(dt>23000u){s->rf_slow=true;s->retry_us=mono+60000000u;}
  else{s->ready_mask|=(uint8_t)(1u<<channel);if(dt>s->worst_ready_us)s->worst_ready_us=(uint16_t)dt;}
 }
}
void rt_ais_smart_capture(RtAisSmart*s,unsigned channel,uint32_t now){
 rt_ais_smart_ready(s,channel,now);s->capture_us=s->time?s->time->raw:now;s->capture_valid=true;
 if(channel<2)s->probe_ms[channel]=(uint32_t)(s->capture_us/1000u);
#ifdef RT_AIS_UNIFIED
 rt_ais_smart_watch_reset(s);
#endif
}
uint64_t rt_ais_smart_slot(const RtAisSmart*s,uint64_t us,uint32_t*elapsed){
 if(!s->time){if(elapsed)*elapsed=0;return 0;}
 return rt_time_slot(s->time,us,elapsed);
}
void rt_ais_smart_quality(RtAisSmart*s){
 if(!s->time)return;
 bool good=rt_time_qualified(s->time);
 if(s->phase_epoch!=s->time->epoch){
#ifdef RT_AIS_UNIFIED
  clear_reservations(s);
#else
  memset(s->map,0,sizeof s->map);
#endif
  s->generation++;s->phase_epoch=s->time->epoch;s->lock_us=0;s->locked=false;s->active=false;
 }
 if(!good){s->locked=s->active=false;
#ifdef RT_AIS_UNIFIED
  if(s->watch_valid)rt_ais_smart_watch_reset(s);
#endif
 }
 if(good&&!s->locked){s->locked=true;if(!s->lock_us)s->lock_us=s->time->mono;}
}
static bool distress(uint32_t m){unsigned prefix=m/1000000u;return prefix==970u||prefix==972u||prefix==974u;}
/* Compare information, not CRC / repeat indicator / SOTDMA radio status.
 * UTC and variable binary payloads are kept (a changed payload is news).
 * Safety, addressed and unknown messages never earn a duplicate cooldown. */
static void unthrottle(RtAisSmart*s,unsigned q){for(unsigned i=0;i<RT_AIS_HISTORY;i++)if(s->history[i].channel==q)s->history[i].duplicate=false;}
static __attribute__((noinline,noclone)) void learn_period(uint32_t*period,uint8_t*count,uint32_t gap,uint32_t max,unsigned tolerance){
 if(gap<100u||gap>max){*period=0;*count=0;return;}
 uint32_t e=*period>gap?*period-gap:gap-*period;
 if(*count&&e<=tolerance){
  *period=(3u*(*period)+gap+2u)/4u;if(*count<255u)(*count)++;
 }else{*period=gap;*count=1;}
}
static void observe(RtAisSmart*s,unsigned q,const uint8_t*p,unsigned n,uint32_t ms,unsigned type,uint32_t m){
 unsigned end=(n-2u)*8u;
 if(!m||m>999999999u||distress(m)){unthrottle(s,q);return;}
 if(type>=1&&type<=3&&n==23)end=137;
 else if((type==4||type==11)&&n==23)end=149;
 else if(type==24&&end>=40)type+=rt_ais_wire_bits(p,38,2)==1?32u:0u;
 else if(type!=5&&type!=17&&type!=18&&type!=19&&type!=20){unthrottle(s,q);return;}
 uint32_t hash=2166136261u;for(unsigned i=38;i<end;i+=8){unsigned k=end-i<8?end-i:8;hash=(hash^rt_ais_wire_bits(p,i,k))*16777619u;}
 hash=(hash^end)*16777619u;
 RtAisHistory*h=NULL,*old=&s->history[0];
 for(unsigned i=0;i<RT_AIS_HISTORY;i++){
  RtAisHistory*r=&s->history[i];
  if(r->mmsi==m&&r->channel==q&&r->type==type){h=r;break;}
  if(old->mmsi&&(!r->mmsi||ms-r->last_ms>ms-old->last_ms))old=r;
 }
 if(!h){*old=(RtAisHistory){.mmsi=m,.hash=hash,.last_ms=ms,.type=(uint8_t)type,.channel=(uint8_t)q};return;}
 uint32_t gap=ms-h->last_ms;
 if(!gap||(int32_t)gap<0)return; /* late decoder rescue does not rewind history */
 h->duplicate=gap<=900000u&&hash==h->hash;
 learn_period(&h->period_ms,&h->intervals,gap,120000u,8u);
 h->last_ms=ms;h->hash=hash;
}
uint16_t rt_ais_smart_reward(const RtAisSmart*s,unsigned q,uint32_t m,unsigned type,uint32_t after_ms){
 if(distress(m))return 1000;
 if(type==20)return 150; /* DLM allocation is a weak occupancy hint, not a promised packet. */
 for(unsigned i=0;i<RT_AIS_HISTORY;i++){
  const RtAisHistory*h=&s->history[i];
  if(h->mmsi==m&&h->channel==q&&h->type==type&&h->duplicate&&after_ms-h->last_ms<RT_AIS_DUP_MS)return 10;
 }
 return 1000;
}
bool rt_ais_smart_cool(const RtAisSmart*s,unsigned q,uint32_t ms){
 /* Latest observation must be redundant; a changed packet immediately
    restores normal discovery. Extra visits are throttled, not forbidden. */
 const RtAisHistory*latest=NULL;
 for(unsigned i=0;i<RT_AIS_HISTORY;i++){
  const RtAisHistory*h=&s->history[i];if(!h->mmsi||h->channel!=q)continue;
  if(!latest||ms-h->last_ms<ms-latest->last_ms)latest=h;
 }
 return latest&&latest->duplicate&&ms-latest->last_ms<RT_AIS_DUP_MS&&ms-s->probe_ms[q]<RT_AIS_PROBE_MS;
}
#ifdef RT_AIS_UNIFIED
/* 11 bits slot index, channel, 3 bits occurrences remaining, one deferred
 * occurrence (offset can cross beyond the next occurrence of its index).
 * Cursor is the first unconsumed slot. Expire by actual slot passage, not
 * by an assumed UTC minute boundary. Zero is empty. */
#define RF_SLOT 0x7ffu
#define RF_CHANNEL 0x800u
#define RF_COUNT 0x7000u
#define RF_DEFER 0x8000u
static unsigned distance(uint16_t r,unsigned origin){
 unsigned n=(r&RF_SLOT)+2250u-origin;if(n>=2250u)n-=2250u;
 return n+((r&RF_DEFER)?2250u:0u);
}
static unsigned misses(const RtAisRecord*a,unsigned i){return (a->reservation_misses>>(2u*i))&3u;}
static void set_misses(RtAisRecord*a,unsigned i,unsigned n){
 unsigned shift=2u*i;a->reservation_misses=(uint16_t)((a->reservation_misses&~(3u<<shift))|((n&3u)<<shift));
}
static void erase(RtAisRecord*a,unsigned i){a->reservations[i]=0;set_misses(a,i,0);}
unsigned rt_ais_smart_misses(const RtAisRecord*a,unsigned q,uint32_t slot){
 unsigned key=slot%2250u|(q?RF_CHANNEL:0u);
 for(unsigned i=0;i<RT_AIS_TARGET_RES;i++)if(a->reservations[i]&&(a->reservations[i]&(RF_SLOT|RF_CHANNEL))==key)return misses(a,i);
 return 0;
}
static void advance(RtAisSmart*s,uint32_t slot){
 if(!s->cursor_valid){s->cursor=slot;s->cursor_valid=true;return;}
 if((int32_t)(slot-s->cursor)<=0)return;
 unsigned len=slot-s->cursor,origin=s->cursor%2250u;
 if(s->store)for(unsigned i=0;i<RT_NAV_CAP;i++){
  RtAisRecord*a=&s->store->records[i];uint16_t*r=a->reservations;
  for(unsigned j=0;j<RT_AIS_TARGET_RES;j++)if(r[j]){
   unsigned d=distance(r[j],origin);
   if(d<len){
    unsigned used=1u+(len-1u-d)/2250u,n=(r[j]&RF_COUNT)>>12;
    if(used>=n)erase(a,j);else r[j]=(uint16_t)((r[j]&(RF_SLOT|RF_CHANNEL))|((n-used)<<12));
   }else if(d-len<2250u)r[j]&=~RF_DEFER;
  }
 }
 s->cursor=slot;
}
static RtAisRecord* watch_record(RtAisSmart*s,uint32_t mmsi);
static void reserve_record(RtAisSmart*s,RtAisRecord*a,unsigned q,uint32_t slot,unsigned timeout,unsigned offset){
 if(!s->store||q>1||timeout>7)return;
 advance(s,slot+1u);
 if(!a)return;
 uint16_t*r=a->reservations;
 unsigned key=(slot%2250u)|(q?RF_CHANNEL:0u);
 /* A report revises only its own occurrence, not the other slots of MMSI. */
 for(unsigned i=0;i<RT_AIS_TARGET_RES;i++)if(r[i]&&(r[i]&(RF_SLOT|RF_CHANNEL))==key&&!(r[i]&RF_DEFER))erase(a,i);
 uint32_t next=slot+(timeout?2250u:offset);unsigned n=timeout?timeout:1u;
 if(next==slot||(!timeout&&offset>=4500u)){s->generation++;return;}
 while((int32_t)(next-s->cursor)<0){if(--n==0)return;next+=2250u;}
 unsigned d=next-s->cursor;
 if(d>=4500u)return;
 uint16_t val=(uint16_t)((next%2250u)|(q?RF_CHANNEL:0u)|(n<<12)|(d>=2250u?RF_DEFER:0u));
 unsigned origin=s->cursor%2250u,idx=0,empty=RT_AIS_TARGET_RES;
 for(unsigned i=0;i<RT_AIS_TARGET_RES;i++){
  if(!r[i]){if(empty==RT_AIS_TARGET_RES)empty=i;continue;}
  if((r[i]&(RF_SLOT|RF_CHANNEL))==(val&(RF_SLOT|RF_CHANNEL))){idx=i;goto save;}
  if(distance(r[i],origin)>distance(r[idx],origin))idx=i;
 }
 if(empty<RT_AIS_TARGET_RES){idx=empty;goto save;}
 /* Fast ships may have >6 reservations: preserve the nearer appointments. */
 if(distance(r[idx],origin)<=d)return;
save:r[idx]=val;set_misses(a,idx,0);s->generation++;
}
void rt_ais_smart_reserve(RtAisSmart*s,uint32_t m,unsigned q,uint32_t slot,unsigned timeout,unsigned offset){
 reserve_record(s,watch_record(s,m),q,slot,timeout,offset);
}
__attribute__((noinline,noclone)) unsigned rt_ais_smart_info_value(const RtAisRecord*a,unsigned type){
 if(!a->mmsi||a->emergency||a->base)return 0;
 bool name=!a->name[0]&&!(a->static_seen&1u);
 bool fields=!(a->static_seen&2u)&&(!a->ship_type||(!a->virtual_aid&&a->mmsi/10000000u!=98u&&(!a->length_m||!a->beam_m)));
 if(type==5u||type==19u||type==21u)return name?3u:fields?2u:0u;
 if(type==24u)return name?3u:0u;
 if(type==56u)return fields?2u:0u;
 /* A dynamic appointment proves activity, not a future name packet. */
 if(type==1u||type==2u||type==3u||type==18u||type==27u)return name||fields?1u:0u;
 return 0;
}
void rt_ais_smart_info_observe(RtAisRecord*a,unsigned q,unsigned type,uint32_t ms){
 unsigned useful=rt_ais_smart_info_value(a,type);
 unsigned value=useful;
 if(!a->mmsi||a->emergency||a->base||q>1u)return;
 if(!value&&(type==5u||type==19u||type==21u||type==24u||type==56u))value=1u;
 if(!value)return;
 unsigned tag=type|(q<<7),old_value=rt_ais_smart_info_value(a,a->info_tag&127u);
 if(!old_value&&a->info_tag)old_value=1u;
 /* A completed stream may be measured but cannot displace one that can
    still fill a missing field. */
 if(!useful&&old_value>1u)return;
 uint32_t gap=ms-a->info_at;
 /* A delayed rescue can be of another type/band. Reject before changing
    the tag, not only before updating the matching stream. */
 if(a->info_tag&&(!gap||(int32_t)gap<0))return;
 /* A type that supplies missing fields is not evicted by position traffic. */
 if(a->info_tag!=tag){
  if(old_value>value&&gap<=900000u)return;
  /* Retain a trained, equally valuable stream rather than churn by band/type. */
  if(old_value==value&&gap<=(a->info_intervals?2u*a->info_period:(value>=2u?900000u:120000u)))return;
  a->info_tag=(uint8_t)tag;a->info_at=ms;a->info_period=0;a->info_intervals=0;return;
 }
 /* Once trained, one missing period is not evidence that the sender
    doubled its period. Update from the normalized gap without increasing
    confidence. Larger gaps still require new training. */
 uint8_t count=a->info_intervals;
 uint32_t twice=2u*a->info_period;
 bool skipped=count>=3u&&a->info_period>=100u&&gap>=twice-52u&&gap<=twice+52u;
 if(skipped)gap=(gap+1u)/2u;
 learn_period(&a->info_period,&a->info_intervals,gap,value>=2u?900000u:120000u,26u);
 if(skipped&&a->info_intervals>=3u)a->info_intervals=count;
 a->info_at=ms;
}
unsigned rt_ais_smart_info_next(const RtAisRecord*a,uint32_t ms,uint32_t*delta,unsigned*q){
 if(a->info_intervals<3u||!a->info_period)return 0;
 unsigned value=rt_ais_smart_info_value(a,a->info_tag&127u);
 uint32_t age=ms-a->info_at;
 uint32_t period=a->info_period;
 if(!value||age>=2u*period)return 0;
 /* At most one unconfirmed repetition: expiry is strict at the second.
    Do not reset the learned phase merely because RF was unavailable. */
 *delta=(age<period?period:2u*period)-age;*q=a->info_tag>>7;
 return value;
}
__attribute__((noinline,noclone)) void rt_ais_smart_zone_ranks_mask(RtAisSmart*s,uint32_t slot,uint32_t first_zone,uint8_t ranks[2][RT_AIS_ZONE_LOOK],bool include_info,unsigned bands){
 memset(ranks,0,2u*RT_AIS_ZONE_LOOK);
 advance(s,slot);
 if(!s->store)return;
 unsigned origin=s->cursor%2250u;
 uint32_t raw_ms=s->time?(uint32_t)(s->time->raw/1000u):0u;
 uint32_t mono_ms=s->time?(uint32_t)(s->time->mono/1000u):0u;
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  const RtAisRecord*a=&s->store->records[i];if(!a->mmsi)continue;
  unsigned rank=rt_ais_monitor_class(a)*2u;
  unsigned value=rank;
  if(!value&&include_info&&rt_ais_smart_info_value(a,1u)&&rt_fix_valid(&a->fix)&&
     (!s->time||mono_ms-a->fix.ms<=RT_TARGET_AGE_MS))value=1u;
  if(!value)continue;
  for(unsigned j=0;j<RT_AIS_TARGET_RES;j++)if(a->reservations[j]){
   uint16_t r=a->reservations[j];
   unsigned q=(r&RF_CHANNEL)!=0;
   if(!(bands&(1u<<q)))continue;
   uint32_t z=(s->cursor+distance(r,origin))/3u-first_zone;
   if(z<RT_AIS_ZONE_LOOK&&value>ranks[q][z])ranks[q][z]=(uint8_t)value;
  }
  /* Repeatable non-SOTDMA packets: only the immediate next occurrence,
     based on three consistent intervals, never extrapolate a missed one. */
  if(rank&&s->time){
   for(unsigned j=0;j<RT_AIS_HISTORY;j++){
    const RtAisHistory*h=&s->history[j];if(h->mmsi!=a->mmsi||h->intervals<3||h->type==20||h->channel>1u||!(bands&(1u<<h->channel)))continue;
    uint32_t age=raw_ms-h->last_ms;if(age>=h->period_ms)continue;
    uint64_t raw=s->time->raw+(uint64_t)(h->period_ms-age)*1000u;
    uint32_t z=(uint32_t)(rt_time_packet_slot(s->time,rt_time_at(s->time,raw))/3u)-first_zone;
    if(z<RT_AIS_ZONE_LOOK&&rank>ranks[h->channel][z])ranks[h->channel][z]=(uint8_t)rank;
   }
  }
 }
}
void rt_ais_smart_project(RtAisSmart*s,uint32_t slot,uint8_t owners[2][RT_AIS_WINDOW_SLOTS]){
 memset(owners,0,2u*RT_AIS_WINDOW_SLOTS);
 advance(s,slot);
 if(s->store){unsigned origin=s->cursor%2250u;
  for(unsigned i=0;i<RT_NAV_CAP;i++){
   RtAisRecord*a=&s->store->records[i];if(!a->mmsi)continue;
   for(unsigned j=0;j<RT_AIS_TARGET_RES;j++)if(a->reservations[j]){
    uint16_t r=a->reservations[j];unsigned d=distance(r,origin),q=(r&RF_CHANNEL)!=0;
    d+=s->cursor-slot;
    if(d>=RT_AIS_WINDOW_SLOTS)continue;
    unsigned old=owners[q][d];
    unsigned rank=rt_ais_monitor_class(a),previous=old?rt_ais_monitor_class(&s->store->records[old-1u]):0;
    if(!old||rank>previous||(rank==previous&&(int32_t)(a->fix.ms-s->store->records[old-1u].fix.ms)<0))owners[q][d]=(uint8_t)(i+1u);
   }
  }
 }
 for(unsigned q=0;q<2;q++){unsigned d=s->hint[q]-slot;if(s->hint[q]&&d<RT_AIS_WINDOW_SLOTS&&!owners[q][d])owners[q][d]=RT_AIS_HINT;}
}
/* Snapshot only reachable upcoming reservations on the actually tuned band.
 * Bounded journal: overflow loses evidence, never invents a missed contact. */
void rt_ais_smart_watch_reset(RtAisSmart*s){
 memset(s->watch,0,sizeof s->watch);s->watch_valid=false;
}
void rt_ais_smart_watch(RtAisSmart*s,unsigned q,uint32_t slot){
 if(!s->store||q>1)return;
 if(s->watch_valid&&s->watch_channel==q&&s->watch_slot==slot)return;
 if(!s->watch_valid||s->watch_channel!=q){rt_ais_smart_watch_reset(s);s->watch_channel=(uint8_t)q;s->watch_valid=true;}
 s->watch_slot=slot;
#ifdef RT_AIS_MONO
 uint8_t owner[5]={0};advance(s,slot);
 unsigned origin=s->cursor%2250u;
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  const RtAisRecord*a=&s->store->records[i];if(!a->mmsi)continue;
  for(unsigned j=0;j<RT_AIS_TARGET_RES;j++){
   uint16_t r=a->reservations[j];if(!r||((r&RF_CHANNEL)!=0)!=q)continue;
   unsigned d=distance(r,origin)+(s->cursor-slot);
   if(d<1u||d>5u)continue;
   unsigned old=owner[d-1u],rank=rt_ais_monitor_class(a);
   unsigned previous=old?rt_ais_monitor_class(&s->store->records[old-1u]):0u;
   if(!old||rank>previous||(rank==previous&&(int32_t)(a->fix.ms-s->store->records[old-1u].fix.ms)<0))owner[d-1u]=(uint8_t)(i+1u);
  }
 }
#else
 uint8_t owner[2][RT_AIS_WINDOW_SLOTS];rt_ais_smart_project(s,slot,owner);
#endif
 for(unsigned k=1;k<=5;k++){
#ifdef RT_AIS_MONO
  unsigned id=owner[k-1u];
#else
  unsigned id=owner[q][k];
#endif
  if(!id||id==RT_AIS_HINT)continue;
  RtAisRecord*a=&s->store->records[id-1u];unsigned free=RT_AIS_WATCH;
  for(unsigned j=0;j<RT_AIS_WATCH;j++){
   if(s->watch[j].mmsi&&s->watch[j].slot==slot+k){free=RT_AIS_WATCH;break;}
   if(!s->watch[j].mmsi&&free==RT_AIS_WATCH)free=j;
  }
  if(free<RT_AIS_WATCH)s->watch[free]=(RtAisWatch){slot+k,a->mmsi,a->last_rx_ms};
 }
}
static RtAisRecord* watch_record(RtAisSmart*s,uint32_t mmsi){
 if(s->store)for(unsigned i=0;i<RT_NAV_CAP;i++)if(s->store->records[i].mmsi==mmsi)return &s->store->records[i];
 return NULL;
}
static unsigned watch_key(const RtAisRecord*a,unsigned q,uint32_t slot){
 unsigned key=slot%2250u|(q?RF_CHANNEL:0u);
 for(unsigned i=0;i<RT_AIS_TARGET_RES;i++)if(a->reservations[i]&&(a->reservations[i]&(RF_SLOT|RF_CHANNEL))==key)return i;
 return RT_AIS_TARGET_RES;
}
static void watch_packet_record(RtAisSmart*s,unsigned q,uint32_t slot,uint32_t mmsi,RtAisRecord*a){
 if(!s->watch_valid||q!=s->watch_channel)return;
 for(unsigned j=0;j<RT_AIS_WATCH;j++)if(s->watch[j].mmsi==mmsi&&s->watch[j].slot==slot){
  if(a){unsigned i=watch_key(a,q,slot);if(i<RT_AIS_TARGET_RES&&misses(a,i)){set_misses(a,i,0);s->generation++;}}
  /* Retain an occupied journal entry until finish so a later projection
     cannot reopen the same appointment. */
  s->watch[j].mmsi=UINT32_MAX;
 }
}
void rt_ais_smart_watch_packet(RtAisSmart*s,unsigned q,uint32_t slot,uint32_t mmsi){
 if(s->watch_valid&&q==s->watch_channel)watch_packet_record(s,q,slot,mmsi,watch_record(s,mmsi));
}
/* 2/10 NM and 0.5 m/s are conservative engineering thresholds, NOT the
 * display range. Close/closing and emergency contacts keep their announced
 * reservations. Without a recent reliable solution use the ordinary limit. */
static unsigned miss_limit(const RtAisStore*s,const RtAisRecord*a,uint32_t now){
 if(rt_ais_monitor_class(a)>=RT_MONITOR_NEAR)return 0;
 RtSolution z;
 if(rt_nav_fix_solution(&s->own,&a->fix,false,now,&z)){
  if(z.distance_m<=3704u||(z.radial_valid&&z.closing_cms>=50))return 0;
  if(z.distance_m>=18520u&&z.radial_valid&&z.closing_cms<=-50)return 2;
 }
 return 3;
}
void rt_ais_smart_watch_finish(RtAisSmart*s,unsigned q,uint32_t first,uint32_t end,uint32_t now){
 if(!s->watch_valid||q!=s->watch_channel||(int32_t)(end-first)<=0)return;
 for(unsigned j=0;j<RT_AIS_WATCH;j++){
  RtAisWatch w=s->watch[j];if(!w.mmsi||(int32_t)(w.slot-end)>=0)continue;
  s->watch[j].mmsi=0;
  if(w.mmsi==UINT32_MAX||(int32_t)(w.slot-first)<0)continue;
  RtAisRecord*a=watch_record(s,w.mmsi);
  /* A newer independently accepted report may have revised the reservation.
     Do not punish it using a stale snapshot. */
  if(!a||a->last_rx_ms!=w.last_rx_ms)continue;
  unsigned i=watch_key(a,q,w.slot);if(i==RT_AIS_TARGET_RES)continue;
  unsigned limit=miss_limit(s->store,a,now),n=misses(a,i)+1u;
  if(!limit){set_misses(a,i,0);continue;}
  if(n>=limit)erase(a,i);else set_misses(a,i,n);
  s->generation++;
 }
}

#endif
#ifdef RT_AIS_UNIFIED
void rt_ais_smart_packet_index(RtAisSmart*s,unsigned q,const uint8_t*p,unsigned n,uint32_t base,int32_t start,unsigned index){
#else
void rt_ais_smart_packet(RtAisSmart*s,unsigned q,const uint8_t*p,unsigned n,uint32_t base,int32_t start){
#endif
 if(!s->time||!s->capture_valid||q>1||n<7)return;
 if(s->time->raw<s->capture_us)return;
 /* Fixed-channel capture can run past the 32-bit sample counter. Recover
    its high word from the independent nominal timer (same HICK). */
 uint64_t expected=(s->time->raw-s->capture_us)*75u/RT_ML_TIMER_DIV;
 uint64_t ext=(expected&~UINT64_C(0xffffffff))|base;
 if(ext>expected&&ext-expected>UINT64_C(0x80000000)&&ext>=UINT64_C(0x100000000))ext-=UINT64_C(0x100000000);
 else if(expected>ext&&expected-ext>UINT64_C(0x80000000))ext+=UINT64_C(0x100000000);
 if((int64_t)ext*65536+start<0)return;
 uint64_t raw=rt_time_sample_raw(s->capture_us,ext,start);
 if(raw>s->time->raw||s->time->raw-raw>1000000u)return;
 unsigned type=rt_ais_wire_bits(p,0,6);uint32_t m=rt_ais_wire_bits(p,8,30),ms=(uint32_t)(raw/1000u);
 observe(s,q,p,n,ms,type,m);
 bool observed=rt_time_phase(s->time,raw);
 rt_ais_smart_quality(s);
 if(!m||m>999999999u)return;
 uint64_t at=rt_time_at(s->time,raw);
#ifdef RT_AIS_UNIFIED
 /* Reuse the synchronous ingestion result; validate identity because raw
    packet timing and navigation decoding are independently qualified. */
 RtAisRecord*a=s->store&&index<RT_NAV_CAP&&s->store->records[index].mmsi==m?
  &s->store->records[index]:watch_record(s,m);
 if(a){
  a->last_zone=(uint16_t)(1u+q*750u+at/80000u%750u);
  unsigned itype=type;
  if(type==24u&&(n-2u)*8u>=40u&&rt_ais_wire_bits(p,38,2)==1u)itype=56u;
  rt_ais_smart_info_observe(a,q,itype,ms);
 }
#endif
 if(!observed||!s->locked)return;
 uint32_t slot=(uint32_t)rt_time_packet_slot(s->time,at);
#ifdef RT_AIS_UNIFIED
 watch_packet_record(s,q,slot,m,a);
 if(type==20){
  unsigned best=2250u,end=(n-2u)*8u;
  for(unsigned i=40;i+30u<=end&&i<160;i+=30){unsigned off=rt_ais_wire_bits(p,i,12);if(off&&off<best&&rt_ais_wire_bits(p,i+12,4))best=off;}
  if(best<2250u){s->hint[q]=slot+best;s->generation++;}
  return;
 }
 if(n==23&&(type==1||type==2||type==4||type==11))
  reserve_record(s,a,q,slot,rt_ais_wire_bits(p,151,3),rt_ais_wire_bits(p,154,14));
#else
 RtAisReservation*map=s->map[q];int index=-1,empty=-1;unsigned oldest=0;
 /* Type 20 allocates access to slots, not a known source/payload. Keep
    at most one nearest weak first-slot hint; never infer repeats or silence. */
 if(type==20){
  unsigned best=2250u,end=(n-2u)*8u;
  for(unsigned i=40;i+30u<=end&&i<160;i+=30){unsigned off=rt_ais_wire_bits(p,i,12);if(off&&off<best&&rt_ais_wire_bits(p,i+12,4))best=off;}
  if(best==2250u)return;
  for(unsigned i=0;i<RT_AIS_SMART_PER_CH;i++){
   if(map[i].type==20){index=(int)i;break;}
   if(!map[i].mmsi||map[i].slot<slot)empty=(int)i;
  }
  if(index<0)index=empty;
  if(index>=0){map[index]=(RtAisReservation){slot+best,m,1,20};s->generation++;}
  return;
 }
 /* Class A SOTDMA and base-station UTC report. ITDMA and CSTDMA
    cannot be interpreted as the SOTDMA communication state. */
 if(n!=23||(type!=1&&type!=2&&type!=4&&type!=11))return;
 unsigned timeout=rt_ais_wire_bits(p,151,3),offset=rt_ais_wire_bits(p,154,14);
 uint32_t next=timeout?slot+2250u:offset&&offset<2250u?slot+offset:0;
 for(unsigned i=0;i<RT_AIS_SMART_PER_CH;i++){
  if(map[i].mmsi==m&&map[i].type!=20){index=(int)i;break;}
  if(!map[i].mmsi&&empty<0)empty=(int)i;
  if(map[i].slot<map[oldest].slot)oldest=i;
 }
 if(index<0){if(!next)return;index=empty>=0?empty:(int)oldest;}
 map[index]=next?(RtAisReservation){next,m,(uint8_t)(timeout?timeout:1u),(uint8_t)type}:(RtAisReservation){0};
 s->generation++;
#endif
}


#ifdef RT_AIS_UNIFIED
void rt_ais_smart_packet(RtAisSmart*s,unsigned q,const uint8_t*p,unsigned n,uint32_t base,int32_t start){
 rt_ais_smart_packet_index(s,q,p,n,base,start,RT_AIS_NONE);
}
#endif
