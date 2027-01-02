#ifndef RT_AIS_SMART_EXEC_H
#define RT_AIS_SMART_EXEC_H
#include "ais_plan_exec.h"
#include "rx_unified.h"
/* Real live receiver path: SMART scans conventionally until relative phase,
 * both measured tunes and training qualify. No slot action when busy/late. */
void rt_tmr_ais_smart_step(RtTmrAis*,const RtTmrAisIO*,RtAisPlanExec*,uint32_t,uint32_t);
void rt_tmr_ais_smart_step_coverage(RtTmrAis*,const RtTmrAisIO*,RtAisPlanExec*,uint32_t,uint32_t,const RtRxUnified*);
/* Position freshness is independent of clock qualification. */
uint16_t rt_ais_info_reward(const RtAisStore*,uint32_t mmsi,uint32_t now_ms,uint32_t ahead_ms);
/* A causal, one-slot appointment; no heap or decoder scratch. The
 * hard RF/ADC cap is independent of the soft voice target. */
typedef struct {uint64_t slot;uint32_t slot_in_us,normal_us,hard_us,mmsi;uint8_t channel;bool predicted,soft,cooldown,continuous;uint8_t zones,priority,age_rank;bool chase,age_full,has_hole,appointment;uint32_t due_us;uint64_t scan_end_slot;} RtAisLease;
bool rt_ais_smart_lease(RtTmrAis*,uint32_t now_ms,uint32_t now_us,uint32_t budget_us,
                        uint32_t lead_us,uint32_t voice_slot_us,unsigned explore,unsigned preferred,RtAisLease*);
bool rt_ais_smart_lease_with_restore(RtTmrAis*,uint32_t now_ms,uint32_t now_us,uint32_t budget_us,
 uint32_t lead_us,uint32_t voice_slot_us,uint32_t restore_us,unsigned explore,unsigned preferred,RtAisLease*);
/* Legacy four-pass grid helper for regression. Production lease selection
 * uses the measured coverage map and independent timer cells. */
bool rt_ais_zone_scan(uint64_t zone,unsigned*channel,unsigned*count);
bool rt_ais_zone_lease(RtTmrAis*,uint32_t ms,uint32_t us,uint32_t normal_budget,uint32_t priority_budget,
 uint32_t lead,uint32_t voice_slot,uint32_t restore,unsigned preferred,const RtRxUnified*,RtAisLease*);
/* A partial voice round may be yielded only if the chosen uncovered cell
 * would miss its padded start before the remaining voice visits return. */
bool rt_ais_zone_chase_due(const RtRxUnified*,const RtAisLease*,uint32_t lead,uint32_t per);
bool rt_ais_zone_wait_voice(const RtRxUnified*,const RtAisLease*,uint32_t lead,uint32_t per);
bool rt_ais_smart_lease_coverage(RtTmrAis*,uint32_t now_ms,uint32_t now_us,uint32_t budget_us,
 uint32_t lead_us,uint32_t voice_slot_us,uint32_t restore_us,unsigned explore,unsigned preferred,const RtRxUnified*,RtAisLease*);
#endif


