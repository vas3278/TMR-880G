#ifndef RT_AIS_PLAN_EXEC_H
#define RT_AIS_PLAN_EXEC_H
#include "ais_dp.h"
#include "tmr_ais_live.h"
/* The slot source must supply a qualified monotonic slot clock, measured
 * tune->ready worst case including settle, and a completed training epoch.
 * GPS FIX/RMC alone is explicitly NOT a phase qualification. */
typedef struct {
 uint64_t slot;uint32_t epoch,generation,remaining_us,worst_ready_us;
 bool phase_locked,trained,rf_qualified,boundary,rx_ready;
} RtAisSlotEvent;
typedef struct {
 uint64_t slot;uint32_t epoch;
 bool seen,switching,blocked;
#ifdef RT_AIS_UNIFIED
 uint64_t sweep_until;
 uint32_t switch_wait,info_check;
 uint8_t sweep,repair,excursion;
 bool switch_waiting,info_used,info_pending;
#endif
} RtAisPlanExec;
typedef enum {RT_AIS_PLAN_HOLD,RT_AIS_PLAN_SWITCH,RT_AIS_PLAN_BLOCKED} RtAisPlanAction;
/* Call in foreground at the slot deadline, and subsequently to service the
 * real tune/settle/DMA executor. A failed gate latches fixed reception until
 * the caller explicitly resets the executor after re-qualification.
 * ALT remains independent; never use this API while ALT is active. */
RtAisPlanAction rt_tmr_ais_plan_step(RtTmrAis *,const RtTmrAisIO *,
 RtAisPlanExec *,const RtAisPlan *,const RtAisSlotEvent *,uint32_t);
#endif
