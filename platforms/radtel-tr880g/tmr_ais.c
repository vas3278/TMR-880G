#include "tmr_ais.h"
#include <string.h>
#include <math.h>
static void stats_reset(RtTmrAis *a){
 a->stat_n=0;a->stat_sum=0;a->stat_sq=0;a->stat_min=4095;a->stat_max=0;
}
static void stats_invalidate(RtTmrAis *a){
 stats_reset(a);a->stats_valid=a->rssi_valid=false;
 a->min=a->max=a->rms=a->rssi=0;
}
static void stats_publish(RtTmrAis *a){
 if(!a->stat_n)return;
 double dc=(double)a->stat_sum/a->stat_n;
 double var=(double)a->stat_sq/a->stat_n-dc*dc;
 a->min=a->stat_min;a->max=a->stat_max;
 a->rms=(uint16_t)(sqrt(var>0?var:0)+0.5);
 a->stats_valid=true;stats_reset(a);
}
void rt_tmr_ais_enter(RtTmrAis *a){
 /* Keep the target store across explicit mode changes. UNSYNC => fixed A.
    Alternation is a manual bench baseline, not the predictive planner. */
 a->schedule=(RtAisSchedule){0};a->config=(RtAisScheduleConfig){.dwell_ms=1000,.settle_ms=12,.timeout_ms=100,.max_frame_ms=180,.mode=RT_AIS_CH1};
 rt_ais_demod_reset(&a->demod);a->fault=a->capture=a->tune_ok=a->tune_error=false;
 a->profile=RT_AIS_DISC;stats_invalidate(a);
 a->fault_code=0;a->samples=0;a->gaps=0;
 a->preambles=a->assisted_preambles=a->adaptive_frames=a->modem_events=a->modem_poll_gap=0;a->modem_state=0;
}
void rt_tmr_ais_leave(RtTmrAis *a,const RtTmrAisIO *io){
 io->pause(io->ctx);a->capture=false;a->schedule.phase=RT_AIS_STOP;rt_ais_demod_reset(&a->demod);
}
void rt_tmr_ais_mode(RtTmrAis *a,RtAisMode m){if(m<=RT_AIS_ALTERNATE)a->config.mode=m;}
void rt_tmr_ais_profile(RtTmrAis *a,const RtTmrAisIO *io,RtAisProfile profile){
 if(profile>RT_AIS_DISC||a->profile==profile||a->fault)return;
 io->pause(io->ctx);a->capture=false;a->profile=profile;
 a->schedule.phase=RT_AIS_STOP;a->tune_ok=a->tune_error=false;
 stats_invalidate(a);rt_ais_demod_reset(&a->demod);
}
void rt_tmr_ais_gap(RtTmrAis *a){a->gaps++;stats_invalidate(a);rt_ais_demod_reset(&a->demod);}
void rt_tmr_ais_modem_hint(RtTmrAis *a,uint32_t epoch,uint32_t sample){
 if(!a->capture||a->fault||a->schedule.phase!=RT_AIS_LISTEN||a->profile==RT_AIS_VOICE||epoch!=a->epoch)return;
 uint32_t prior=a->demod.modem_hints;
 rt_ais_demod_hint(&a->demod,sample);
 a->modem_events+=a->demod.modem_hints-prior;
}
void rt_tmr_ais_step(RtTmrAis *a,const RtTmrAisIO *io,uint32_t now){
 if(a->fault)return;
 RtAisScheduleOutput o=rt_ais_schedule(&a->schedule,a->config,(RtAisScheduleInput){
  .enabled=true,.tune_ok=a->tune_ok,.tune_error=a->tune_error,.tune_epoch=a->epoch,
  .frame_busy=rt_ais_demod_busy(&a->demod)},now);
 if(o.reset_decoder){
  /* Fixed-channel frame timeout also resets DSP. Restart its DMA epoch
     so an E6 event cannot refer to a different producer/consumer origin. */
  if(a->capture&&!o.tune&&o.listen){io->pause(io->ctx);a->capture=false;rt_tmr_ais_gap(a);}
  else rt_ais_demod_reset(&a->demod);
 }
 if(o.tune){
  io->pause(io->ctx);a->capture=false;a->epoch=o.epoch;
  /* Do not mix channels or stale data in the diagnostic window. */
  stats_invalidate(a);
  a->tune_ok=io->tune(io->ctx,o.hz);a->tune_error=!a->tune_ok;
 }
 if(o.phase==RT_AIS_FAULT){io->pause(io->ctx);a->capture=false;a->fault=true;a->fault_code=3;return;}
 if(o.listen&&!a->capture){
  a->capture=io->capture(io->ctx);a->last_block_ms=now;a->stats_since=now;
  if(!a->capture){a->fault=true;a->fault_code=4;}
 }
 if(a->capture&&now-a->last_block_ms>100u){io->pause(io->ctx);a->capture=false;a->fault=true;a->fault_code=5;}
}
void rt_tmr_ais_block(RtTmrAis *a,const uint16_t *p,unsigned n,uint32_t now){
 if(!a->capture||a->fault||a->schedule.phase!=RT_AIS_LISTEN)return;
 for(unsigned i=0;i<n;i++)if(p[i]>4095u){rt_tmr_ais_gap(a);return;}
 a->last_block_ms=now;a->samples+=n;
 uint32_t pre=a->demod.preambles,assist=a->demod.assisted_preambles,adaptive=a->demod.adaptive_frames;
 for(unsigned i=0;i<n;i++){
  unsigned x=p[i];
  if(!a->stat_n)a->stats_since=now;
  int32_t centered=(int32_t)x-2048;
  a->stat_n++;a->stat_sum+=centered;a->stat_sq+=(uint32_t)(centered*centered);
  if(x<a->stat_min)a->stat_min=(uint16_t)x;
  if(x>a->stat_max)a->stat_max=(uint16_t)x;
  RtAisMessage m;
  if(a->profile!=RT_AIS_VOICE&&rt_ais_demod_sample(&a->demod,(int16_t)(((int)x-2048)*16),now,&m)>0){
   a->frames[a->schedule.channel]++;(void)rt_ais_ingest(&a->store,&m,now);
  }
 }
 a->preambles+=a->demod.preambles-pre;a->assisted_preambles+=a->demod.assisted_preambles-assist;
 a->adaptive_frames+=a->demod.adaptive_frames-adaptive;
 /* Fixed-channel: last ~1 s. Alternation: 0.5 s within each dwell. */
 if(now-a->stats_since>=(a->config.mode==RT_AIS_ALTERNATE?500u:1000u))stats_publish(a);
}

