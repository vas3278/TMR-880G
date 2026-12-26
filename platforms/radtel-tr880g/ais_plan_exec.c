#include "ais_plan_exec.h"
RtAisPlanAction rt_tmr_ais_plan_step(RtTmrAis*a,const RtTmrAisIO*io,
 RtAisPlanExec*x,const RtAisPlan*p,const RtAisSlotEvent*e,uint32_t now){
 if(a->config.mode==RT_AIS_ALTERNATE){x->blocked=true;return RT_AIS_PLAN_BLOCKED;}
 if(!e||!e->phase_locked||!e->trained||!e->rf_qualified||
    !e->worst_ready_us||e->worst_ready_us>26666u||
    (x->seen&&e->epoch!=x->epoch))x->blocked=true;
 if(x->switching&&e&&e->slot!=x->slot){
  /* A complete slot was budgeted for the tune. A late or unconfirmed
   * receiver stops adaptive switching; never pretend the missed slot
   * was observed. The existing physical executor still handles faults. */
  if(e->slot-x->slot!=1u||!e->boundary||!a->capture||a->schedule.phase!=RT_AIS_LISTEN||!e->rx_ready)x->blocked=true;
  x->switching=false;
 }
 if(x->blocked||a->fault){
  x->blocked=true;
  if(a->capture&&!rt_tmr_ais_busy(a)&&a->config.mode==RT_AIS_CH2)
   rt_tmr_ais_mode(a,RT_AIS_CH1);
  rt_tmr_ais_step(a,io,now);return RT_AIS_PLAN_BLOCKED;
 }
 bool new_slot=!x->seen||e->slot>x->slot;
 if(x->seen&&e->slot<x->slot){x->blocked=true;rt_tmr_ais_step(a,io,now);return RT_AIS_PLAN_BLOCKED;}
 if(new_slot){
  x->seen=true;x->slot=e->slot;x->epoch=e->epoch;
  /* Consume this decision even when busy or late; do not make a delayed
   * switch during the same slot. Plan metadata must match exactly. */
  if(e->boundary&&e->remaining_us<=26667u&&e->remaining_us>=e->worst_ready_us&&
     a->capture&&a->schedule.phase==RT_AIS_LISTEN&&a->schedule.mode==a->config.mode&&
     rt_ais_dp_switch(p,e->slot,e->epoch,e->generation,a->schedule.channel,
       e->phase_locked,e->rx_ready,rt_tmr_ais_busy(a))){
   rt_tmr_ais_mode(a,a->schedule.channel?RT_AIS_CH1:RT_AIS_CH2);
   x->switching=true;rt_tmr_ais_step(a,io,now);return RT_AIS_PLAN_SWITCH;
  }
 }
 rt_tmr_ais_step(a,io,now);return RT_AIS_PLAN_HOLD;
}
