#ifndef RT_RX_UNIFIED_H
#define RT_RX_UNIFIED_H
#include <stdbool.h>
#include <stdint.h>
/* RF owner is independent of the displayed page. All times are wrapping us. */
#define RT_RX_TARGET_US 300000u /* design target / telemetry, not a shutdown */
#define RT_RX_AIS_SLOT_US 26667u /* nominal AIS slot */
#define RT_RX_TMR_FRAME_US(settle_ms,window_ms) (1000u*((settle_ms)+(window_ms)))
#define RT_RX_FRESH_MS 5000u
#define RT_RX_MIN_AIS_US 60000u /* streamed single-slot candidate; rescue best effort */
#define RT_RX_MAX_AIS_US 180000u /* side PTT must get another ADC visit */
#define RT_RX_ZONE_NORMAL_CAP_US 222000u /* total with ADC return */
#define RT_RX_ZONE_PRIORITY_CAP_US 360000u /* explicitly approved, only important target */
#define RT_RX_ZONE_PRIORITY_VOICE_US 500000u
#define RT_RX_EXPLORE_US 1000000u
#define RT_RX_RESTORE_US 8000u /* reserve inside 180 ms total RF/ADC cap; verify on hardware */
#define RT_RX_ZONE_SLOTS 3u
#define RT_RX_ZONE_US 80000u
#define RT_RX_ZONES_PER_MIN 750u
#define RT_RX_SCAN_SLOTS 2250u
#define RT_RX_SCAN_BYTES ((RT_RX_SCAN_SLOTS+7u)/8u)
#define RT_RX_STATS_BINS 12u
#define RT_RX_STATS_BIN_US 5000000u
#define RT_RX_SCAN_PAD_CAP_US 20000u /* never block discovery on an untrained clock */
#define RT_RX_AGE_SHIFT 25u /* 33.554432 s, 4-bit cycle 536.870912 s */
#define RT_RX_ALIGN_MARGIN_US 500u /* cooperative launch allowance */

typedef enum {RT_RX_MODE_SHARED=1,RT_RX_MODE_AIS=2,RT_RX_MODE_TMR=3} RtRxMode;
typedef enum {RT_RX_SW_WARM,RT_RX_SW_COLD,RT_RX_SW_AIS_READY,RT_RX_SW_AIS_BACK,RT_RX_SW_COUNT} RtRxSwitchPath;
typedef struct {uint64_t total;uint32_t count,max;} RtRxSwitchStats;
typedef struct {
 uint32_t last[3],since,until,finish,explored[2],started,voice_visit_us,ready_us;
 uint32_t warm_us,restore_us; /* learned planning envelopes, not delays */
#ifndef RT_AIS_MONO
 RtRxSwitchStats switch_stats[RT_RX_SW_COUNT];
#endif
 uint32_t grants,deadline_misses,preemptions,max_age_us,scan_new_grants,chase_grants;
 uint32_t pred_ok,pred_empty,pred_abort,soft_grants,cool_decisions;
 /* Completed inter-visit gaps: rolling 55–60 s; reset on mode/VRS change. */
 uint32_t stat_at,stat_sum_ms[RT_RX_STATS_BINS],stat_max_ms[RT_RX_STATS_BINS];
 uint16_t stat_count[RT_RX_STATS_BINS];
 /* Coverage of local recurring 60-second timer cells, independent of AIS phase. */
 uint64_t scan_total_ms;
#ifndef RT_AIS_MONO
 uint64_t scan_grid_raw,scan_grid_error_scaled;
 int32_t scan_grid_phase3,scan_grid_ppm;
 uint16_t scan_grid_unc,scan_bias;
 bool scan_grid_valid;
#endif
 uint32_t scan_at_ms,scan_clock_ms,scan_epoch,scan_last_ms,scan_max_ms,scan_rounds;
 uint32_t scan_clock_error_us; /* current time-service envelope; independent of coverage */
 #ifndef RT_AIS_MONO
 uint16_t scan_count[RT_RX_STATS_BINS];
#endif
 uint16_t scan_slots[2];
#ifdef RT_AIS_MONO
 uint8_t scan_map[1][RT_RX_SCAN_BYTES];
 uint8_t scan_age[(RT_RX_ZONES_PER_MIN+1u)/2u]; /* two local zones per byte */
#else
 uint8_t scan_map[2][RT_RX_SCAN_BYTES];
 uint8_t scan_age[RT_RX_ZONES_PER_MIN]; /* low A, high B */
#endif
 uint8_t scan_seen,stat_index,age_run[2];
 uint64_t age_next[2];
 uint8_t age_tick;bool age_valid;
 bool scan_active,scan_qualified;
 uint8_t enabled,seen,missed,served,explored_mask,mode,channel,scan_band; /* 0 both, 1 A, 2 B */
 bool ais,exclusive,grant_new;
} RtRxUnified;
static inline bool rt_rx_unified_stats(const RtRxUnified*r,uint32_t*avg,uint32_t*max){
 uint64_t sum=0;uint32_t count=0;*avg=*max=0;
 for(unsigned i=0;i<RT_RX_STATS_BINS;i++){
  sum+=r->stat_sum_ms[i];count+=r->stat_count[i];
  if(r->stat_max_ms[i]>*max)*max=r->stat_max_ms[i];
 }
 if(!count)return false;
 *avg=(uint32_t)((sum+count/2u)/count);return true;
}
static inline uint32_t rt_rx_unified_scan_stats(const RtRxUnified*r,uint32_t*avg,uint32_t*max){
#ifdef RT_AIS_MONO
 uint32_t count=r->scan_rounds;
#else
 uint32_t count=0;for(unsigned i=0;i<RT_RX_STATS_BINS;i++)count+=r->scan_count[i];
#endif
 *avg=r->scan_rounds?(uint32_t)((r->scan_total_ms+r->scan_rounds/2u)/r->scan_rounds):0;
 *max=r->scan_max_ms;return count;
}
/* Read-only coverage priority; never create a bit based on a plan. */
/* Local slot is in [0,2249]; absolute time remains 64 bit. */
static inline unsigned rt_rx_scan_local(uint64_t slot){return (unsigned)(slot%RT_RX_SCAN_SLOTS);}
static inline unsigned rt_rx_scan_next(unsigned slot){return slot+1u==RT_RX_SCAN_SLOTS?0u:slot+1u;}
static inline unsigned rt_rx_scan_bank(unsigned channel){
#ifdef RT_AIS_MONO
 (void)channel;return 0;
#else
 return channel;
#endif
}
static inline unsigned rt_rx_scan_selected(const RtRxUnified*r){return r&&r->scan_band==2u?1u:0u;}
static inline bool rt_rx_scan_known_local(const RtRxUnified*r,unsigned channel,unsigned slot){
#ifdef RT_AIS_MONO
 unsigned k=slot;
#else
 unsigned k=(slot+r->scan_bias)%RT_RX_SCAN_SLOTS;
#endif
 #ifdef RT_AIS_MONO
 if(channel!=rt_rx_scan_selected(r))return false;
#endif
 return channel<2&&(r->scan_map[rt_rx_scan_bank(channel)][k>>3]&(1u<<(k&7u)))!=0;
}
static inline bool rt_rx_scan_known(const RtRxUnified*r,unsigned channel,uint64_t slot){
 return rt_rx_scan_known_local(r,channel,rt_rx_scan_local(slot));
}
static inline void rt_rx_zone_stamp(RtRxUnified*r,unsigned channel,unsigned zone,unsigned stamp){
#ifdef RT_AIS_MONO
 if(channel!=rt_rx_scan_selected(r))return;
 unsigned index=zone>>1,shift=4u*(zone&1u);
#else
 unsigned index=zone,shift=4u*channel;
#endif
 r->scan_age[index]=(uint8_t)((r->scan_age[index]&~(15u<<shift))|((stamp&15u)<<shift));
}
static inline unsigned rt_rx_zone_age_local(const RtRxUnified*r,unsigned channel,unsigned slot){
 if(!r||!r->age_valid||channel>1u)return 0;
 unsigned zone=slot/RT_RX_ZONE_SLOTS;
#ifdef RT_AIS_MONO
 if(channel!=rt_rx_scan_selected(r))return 8u;
 unsigned stamp=(r->scan_age[zone>>1]>>(4u*(zone&1u)))&15u;
#else
 unsigned stamp=(r->scan_age[zone]>>(4u*channel))&15u;
#endif
 return (r->age_tick-stamp)&15u;
}
static inline unsigned rt_rx_zone_age(const RtRxUnified*r,unsigned channel,uint64_t slot){
 return rt_rx_zone_age_local(r,channel,rt_rx_scan_local(slot));
}
static inline unsigned rt_rx_age_rank(unsigned age){
 return age>=8u?4u:age>=6u?3u:age>=4u?2u:age>=2u?1u:0u;
}
/* Current-round evidence protects genuinely missing cells even when a
 * 4-bit timestamp wraps; no background walk or extra epoch bitmap. */
static inline unsigned rt_rx_zone_rank_local(const RtRxUnified*r,unsigned channel,unsigned slot,unsigned age){
 if(!r||!r->age_valid)return 0;
 unsigned rank=rt_rx_age_rank(age);
 if(r->scan_active&&(!r->scan_rounds||r->scan_clock_ms-r->scan_at_ms>=268435u)){
  unsigned first=slot-slot%RT_RX_ZONE_SLOTS;
  for(unsigned k=0;k<RT_RX_ZONE_SLOTS;k++)if(!rt_rx_scan_known_local(r,channel,first+k))return 4u;
 }
 return rank;
}
static inline unsigned rt_rx_zone_rank(const RtRxUnified*r,unsigned channel,uint64_t slot){
 unsigned local=rt_rx_scan_local(slot);
 return rt_rx_zone_rank_local(r,channel,local,rt_rx_zone_age_local(r,channel,local));
}
static inline unsigned rt_rx_scan_bands(const RtRxUnified*r){
#ifdef RT_AIS_MONO
 return 1u<<rt_rx_scan_selected(r);
#else
 return r&&r->scan_band?r->scan_band:3u;
#endif
}
static inline unsigned rt_rx_scan_permille(const RtRxUnified*r,unsigned channel){
 if(channel<2)return 1000u*(unsigned)r->scan_slots[channel]/RT_RX_SCAN_SLOTS;
 unsigned bands=rt_rx_scan_bands(r),n=0,v=0;
 for(unsigned q=0;q<2;q++)if(bands&(1u<<q)){n+=RT_RX_SCAN_SLOTS;v+=r->scan_slots[q];}
 if(r->mode==RT_RX_MODE_SHARED)for(unsigned i=0;i<3;i++)if(r->enabled&(1u<<i)){
  n++;if(r->scan_seen&(1u<<i))v++;
 }
 return 1000u*v/n;
}
static inline void rt_rx_count(uint32_t*p){if(*p!=UINT32_MAX)++*p;}
/* Only measured appointments; an unobserved slot is not a failed prediction. */
static inline void rt_rx_prediction(RtRxUnified*r,bool hit,bool observed){
 rt_rx_count(hit?&r->pred_ok:observed?&r->pred_empty:&r->pred_abort);
}
void rt_rx_unified_init(RtRxUnified*,uint32_t);
void rt_rx_unified_scan_select(RtRxUnified*,unsigned mode,uint32_t now); /* 0=A, 1=B, 2=both */
bool rt_rx_unified_set_mode(RtRxUnified*,RtRxMode,uint32_t);
void rt_rx_unified_observe(RtRxUnified*,uint32_t,uint8_t,uint8_t,const uint32_t[3],bool);
void rt_rx_unified_switch_sample(RtRxUnified*,RtRxSwitchPath,uint32_t);
uint32_t rt_rx_unified_voice_cost(const RtRxUnified*,unsigned settle_ms,unsigned window_ms);
uint32_t rt_rx_unified_lead(const RtRxUnified*,unsigned settle_ms);
uint32_t rt_rx_unified_restore_cost(const RtRxUnified*);
uint32_t rt_rx_unified_budget(const RtRxUnified*,uint32_t,uint32_t);
bool rt_rx_unified_start(RtRxUnified*,uint32_t,uint32_t,unsigned);
uint32_t rt_rx_unified_zone_budget(const RtRxUnified*,uint32_t now,uint32_t per,uint32_t back,unsigned cursor,bool ordered,bool priority);
bool rt_rx_unified_start_zone(RtRxUnified*,uint32_t now,uint32_t budget,unsigned channel,uint32_t back,bool priority);
/* Sparse-hole chase may yield after a fresh partial voice round, never
 * extend the normal RF cap or waive per-channel return deadlines. */
uint32_t rt_rx_unified_chase_budget(const RtRxUnified*,uint32_t now,uint32_t per,uint32_t back,unsigned cursor,bool ordered);
bool rt_rx_unified_start_chase(RtRxUnified*,uint32_t now,uint32_t budget,unsigned channel,uint32_t back);
static inline bool rt_rx_scan_chasing(const RtRxUnified*r){
 if(!r||!r->scan_active)return false;
 unsigned bands=rt_rx_scan_bands(r),covered=0,total=0;
 for(unsigned q=0;q<2;q++)if(bands&(1u<<q)){covered+=r->scan_slots[q];total+=RT_RX_SCAN_SLOTS;}
 /* After a full minute all remaining cells have had a chance to recur;
    increasingly prioritize them as the round becomes sparse/old. */
 uint32_t age=r->scan_clock_ms-r->scan_at_ms;
 return age>=60000u&&(covered*10u>=total*9u||(age>=180000u&&covered*5u>=total*4u));
}
typedef enum {RT_RX_WAIT_RF,RT_RX_WAIT_SLOT,RT_RX_CAPTURE,RT_RX_MISSED_SLOT} RtRxCaptureGate;
RtRxCaptureGate rt_rx_unified_capture_gate(uint32_t now,uint32_t ready_at,uint32_t started,uint32_t slot_in_us,uint32_t phase_error_us);
void rt_rx_unified_captured(RtRxUnified*,uint32_t);
void rt_rx_unified_visit(RtRxUnified*,uint32_t);
void rt_rx_unified_scan_phase(RtRxUnified*,uint32_t now,uint32_t ms,uint32_t epoch,bool qualified);
/* Preserve proven coverage across a new phase epoch only when a bounded
 * old/new grid correspondence can be established. */
#ifndef RT_AIS_MONO
void rt_rx_unified_scan_grid(RtRxUnified*,uint32_t now,uint32_t ms,uint32_t epoch,bool qualified,
 uint64_t raw,int32_t phase3,int32_t ppm,uint16_t uncertainty,uint32_t error);
#endif
/* Timer cells have the nominal AIS slot duration but no AIS phase origin. */
static inline uint64_t rt_rx_clock_slot(uint64_t mono,uint32_t*elapsed){
 uint64_t cell=mono/RT_RX_ZONE_US;uint32_t t=(uint32_t)(mono%RT_RX_ZONE_US)*3u;
 if(elapsed)*elapsed=(t%80000u)/3u;
 return cell*3u+t/80000u;
}
void rt_rx_unified_scan_clock(RtRxUnified*,uint32_t now,uint64_t mono,uint32_t error_us);
static inline uint32_t rt_rx_scan_error_us(const RtRxUnified*r){
#ifdef RT_AIS_MONO
 return r?r->scan_clock_error_us:0u;
#else
 return r?(r->scan_grid_valid?(uint32_t)((r->scan_grid_error_scaled+999999u)/1000000u):r->scan_clock_error_us):0u;
#endif
}
static inline uint32_t rt_rx_scan_padding(const RtRxUnified*r){
 uint32_t e=rt_rx_scan_error_us(r);return e>RT_RX_SCAN_PAD_CAP_US?RT_RX_SCAN_PAD_CAP_US:e;
}
/* PAD is an estimated one-sided envelope for phase appointments. Local
 * discovery uses half that estimate on each edge; actual ADC delivery,
 * not the shortened guard, remains the coverage proof. */
static inline uint32_t rt_rx_scan_plan_padding(const RtRxUnified*r){
 return (rt_rx_scan_padding(r)+1u)/2u;
}
static inline bool rt_rx_scan_tail_ready(uint64_t planned_end,uint64_t packet_slot,uint64_t delivered_end){
 return planned_end&&packet_slot==planned_end-1u&&delivered_end>=planned_end;
}
/* Local evidence uses physical sample edges, not predictive phase PAD.
 * Same rule for shared and AIS-only grants. */
#define RT_SCAN_EDGE_US 500u
static inline uint64_t rt_rx_scan_capture_first(const RtRxUnified*r,uint64_t start){
 (void)r;return rt_rx_clock_slot(start+RT_SCAN_EDGE_US,0)+1u;
}
static inline uint64_t rt_rx_scan_capture_end(const RtRxUnified*r,uint64_t end){
 (void)r;return rt_rx_clock_slot(end>RT_SCAN_EDGE_US?end-RT_SCAN_EDGE_US:0,0);
}
void rt_rx_unified_scan_slots(RtRxUnified*,uint32_t now,unsigned channel,uint64_t first,unsigned count);
void rt_rx_unified_finish(RtRxUnified*,uint32_t,uint32_t);
bool rt_rx_unified_done(const RtRxUnified*,uint32_t,bool busy,bool accepted);
bool rt_rx_unified_stop_due(const RtRxUnified*,uint32_t,bool);
void rt_rx_unified_end(RtRxUnified*,bool);
unsigned rt_rx_unified_explore(const RtRxUnified*,uint32_t);
unsigned rt_rx_unified_oldest(const RtRxUnified*,uint32_t);
#endif


