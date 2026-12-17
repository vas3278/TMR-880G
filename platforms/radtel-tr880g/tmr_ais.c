#include "tmr_ais.h"
#include <string.h>
void rt_tmr_ais_enter(RtTmrAis *a){
 /* Keep the target store across explicit mode changes. UNSYNC => fixed A.
    Alternation is a manual bench baseline, not the predictive planner. */
 a->schedule=(RtAisSchedule){0};a->config=(RtAisScheduleConfig){.dwell_ms=1000,.settle_ms=12,.timeout_ms=100,.max_frame_ms=180,.mode=RT_AIS_CH1};
 rt_ais_demod_reset(&a->demod);a->fault=a->capture=a->tune_ok=a->tune_error=false;
 a->min=4095;a->max=0;a->fault_code=0;a->samples=0;a->gaps=0;
}
void rt_tmr_ais_leave(RtTmrAis *a,const RtTmrAisIO *io){
 io->pause(io->ctx);a->capture=false;a->schedule.phase=RT_AIS_STOP;rt_ais_demod_reset(&a->demod);
}
void rt_tmr_ais_mode(RtTmrAis *a,RtAisMode m){if(m<=RT_AIS_ALTERNATE)a->config.mode=m;}
void rt_tmr_ais_gap(RtTmrAis *a){a->gaps++;rt_ais_demod_reset(&a->demod);}
void rt_tmr_ais_step(RtTmrAis *a,const RtTmrAisIO *io,uint32_t now){
 if(a->fault)return;
 RtAisScheduleOutput o=rt_ais_schedule(&a->schedule,a->config,(RtAisScheduleInput){
  .enabled=true,.tune_ok=a->tune_ok,.tune_error=a->tune_error,.tune_epoch=a->epoch,
  .frame_busy=rt_ais_demod_busy(&a->demod)},now);
 if(o.reset_decoder)rt_ais_demod_reset(&a->demod);
 if(o.tune){
  io->pause(io->ctx);a->capture=false;a->epoch=o.epoch;
  a->tune_ok=io->tune(io->ctx,o.hz);a->tune_error=!a->tune_ok;
 }
 if(o.phase==RT_AIS_FAULT){io->pause(io->ctx);a->capture=false;a->fault=true;a->fault_code=3;return;}
 if(o.listen&&!a->capture){
  a->capture=io->capture(io->ctx);a->last_block_ms=now;
  if(!a->capture){a->fault=true;a->fault_code=4;}
 }
 if(a->capture&&now-a->last_block_ms>100u){io->pause(io->ctx);a->capture=false;a->fault=true;a->fault_code=5;}
}
void rt_tmr_ais_block(RtTmrAis *a,const uint16_t *p,unsigned n,uint32_t now){
 if(!a->capture||a->fault||a->schedule.phase!=RT_AIS_LISTEN)return;
 a->last_block_ms=now;a->samples+=n;
 for(unsigned i=0;i<n;i++){
  unsigned x=p[i];if(x>4095u){rt_tmr_ais_gap(a);return;}
  if(x<a->min)a->min=(uint16_t)x;
  if(x>a->max)a->max=(uint16_t)x;
  RtAisMessage m;
  if(rt_ais_demod_sample(&a->demod,(int16_t)(((int)x-2048)*16),now,&m)>0){
   a->frames[a->schedule.channel]++;(void)rt_ais_ingest(&a->store,&m,now);
  }
 }
}
