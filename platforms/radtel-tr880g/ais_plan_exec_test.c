#include "ais_plan_exec.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static RtTmrAis a;
static RtAisPlan p;
typedef struct {unsigned tunes,starts,pauses;uint32_t hz;} Radio;
static bool tune(void*c,uint32_t hz){Radio*r=c;r->tunes++;r->hz=hz;return true;}
static bool capture(void*c){((Radio*)c)->starts++;return true;}
static void pause(void*c){((Radio*)c)->pauses++;}
static uint16_t reward(void*c,unsigned q,uint64_t slot){return q==*(unsigned*)c&&slot%2u?1000:0;}
static void plan(RtAisSlotEvent*e,unsigned q){
 unsigned next=q^1u;
 assert(!rt_ais_dp(&p,e->slot,e->epoch,e->generation,q,2,0,reward,&next));
 assert(rt_ais_dp_switch(&p,e->slot,e->epoch,e->generation,q,true,true,false));
}
static void init(Radio*r,const RtTmrAisIO*io){
 memset(r,0,sizeof *r);memset(&a,0,sizeof a);rt_tmr_ais_enter(&a);
 rt_tmr_ais_step(&a,io,0);rt_tmr_ais_step(&a,io,1);rt_tmr_ais_step(&a,io,13);
 assert(a.capture&&r->tunes==1&&r->hz==161975000);
}
int main(void){
 Radio r;RtTmrAisIO io={.ctx=&r,.tune=tune,.capture=capture,.pause=pause};
 RtAisPlanExec x={0};RtAisSlotEvent e={.slot=2248,.epoch=7,.generation=9,
 .remaining_us=26666,.worst_ready_us=22000,.phase_locked=true,.trained=true,
 .rf_qualified=true,.boundary=true,.rx_ready=true};
 init(&r,&io);plan(&e,0);a.pending=true;
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,20)==RT_AIS_PLAN_HOLD&&r.tunes==1);
 a.pending=false;
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,21)==RT_AIS_PLAN_HOLD&&r.tunes==1);
 e.slot=2250;plan(&e,0);e.remaining_us=21999;
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,40)==RT_AIS_PLAN_HOLD&&r.tunes==1);
 e.remaining_us=26666;
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,41)==RT_AIS_PLAN_HOLD&&r.tunes==1);
 e.slot=2252;plan(&e,0);
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,60)==RT_AIS_PLAN_SWITCH);
 assert(r.tunes==2&&r.hz==162025000&&!a.capture);
 e.boundary=false;e.rx_ready=false;
 rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,61);
 rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,73);
 assert(a.capture&&r.starts==2&&!a.gaps);
 e.slot++;e.boundary=true;e.rx_ready=true;
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,87)==RT_AIS_PLAN_HOLD&&r.tunes==2);
 e.phase_locked=false;assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,88)==RT_AIS_PLAN_BLOCKED&&r.tunes==3&&r.hz==161975000);
 e.phase_locked=true;e.slot=2254;plan(&e,1);
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,90)==RT_AIS_PLAN_BLOCKED&&r.tunes==3);
 /* Late RX_READY is a latched failure, not a received slot. */
 init(&r,&io);x=(RtAisPlanExec){0};e.slot=4;plan(&e,0);
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,20)==RT_AIS_PLAN_SWITCH);
 e.slot++;e.rx_ready=false;
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,47)==RT_AIS_PLAN_BLOCKED&&r.tunes==2);
 /* Stale generation consumes the slot without retuning; a new
  * synchronization epoch invalidates the executor until requalified. */
 init(&r,&io);x=(RtAisPlanExec){0};e.slot=6;e.rx_ready=true;plan(&e,0);
 e.generation++;assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,20)==RT_AIS_PLAN_HOLD&&r.tunes==1);
 e.slot=8;e.epoch++;plan(&e,0);
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,40)==RT_AIS_PLAN_BLOCKED&&r.tunes==1);
 /* An ordinary GPS FIX or unmeasured RF path cannot activate the plan. */
 init(&r,&io);x=(RtAisPlanExec){0};e.slot=6;e.rx_ready=true;e.rf_qualified=false;plan(&e,0);
 assert(rt_tmr_ais_plan_step(&a,&io,&x,&p,&e,20)==RT_AIS_PLAN_BLOCKED&&r.tunes==1);
 puts("PASS: actual live RF executor/DP adapter: busy, late, epoch, ready, fixed fallback");
}
