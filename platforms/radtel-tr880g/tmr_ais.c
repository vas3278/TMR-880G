#include "tmr_ais.h"
#include <string.h>
#include <math.h>
static void reset_decoder(RtTmrAis*a){
 a->sql_pending=a->sql_checked=false;
 rt_ais_demod_reset(&a->demod);a->demod.settings=a->settings.band[a->settings.wide];rt_ais_trace_gap(&a->trace);
 a->noise.have=a->noise.write=0;rt_ais_cal_reset(&a->cal,false);
 /* Compare correlation, not an earlier win by the legacy slicer. */
 a->demod.baseline_disabled=!a->baseline_enabled;rt_ais_modem_reset(&a->modem);a->modem_run_us=0;
}
/* A missing/slow BK observation must not gate PA5.
 * Only associate an observation within 96 samples (~2 ms) of the event. */
void rt_tmr_ais_noise_read(RtTmrAis*a,uint32_t sample,uint8_t value){
 if(!a->capture||a->fault||a->schedule.phase!=RT_AIS_LISTEN||value>127u||
    sample-a->demod.samples>511u)return;
 RtAisNoise*n=&a->noise;
 if(n->have){uint32_t last=n->point[(n->write+RT_AIS_NOISE_HISTORY-1u)%RT_AIS_NOISE_HISTORY].sample;
  if((int32_t)(sample-last)<=0)return;}
 n->point[n->write]=(RtAisNoisePoint){sample,value};
 n->write=(uint8_t)((n->write+1u)%RT_AIS_NOISE_HISTORY);
 if(n->have<RT_AIS_NOISE_HISTORY)n->have++;
}
static bool noise_nearest(const RtTmrAis*a,uint32_t sample,uint8_t*value){
 const RtAisNoise*n=&a->noise;int32_t best=97;
 for(unsigned i=0;i<n->have;i++){
  const RtAisNoisePoint*p=&n->point[(n->write+RT_AIS_NOISE_HISTORY-1u-i)%RT_AIS_NOISE_HISTORY];
  int32_t d=(int32_t)(p->sample-sample);
  if(d<-96||d>96)continue;
  if(d<0)d=-d;
  if(d<best){best=d;*value=p->value;}
 }
 return best<=96;
}
static void noise_match(RtTmrAis*a,unsigned kind,uint32_t sample){
 uint8_t value;if(!noise_nearest(a,sample,&value))return;
 RtAisNoiseStat*s=&a->noise.stat[kind];
 if(s->count>=1000000u){s->sum/=2u;s->count/=2u;}
 s->sum+=value;s->count++;s->mean=(uint8_t)((s->sum+s->count/2u)/s->count);
}
/* NOISE is the best observed predictor, and is already sampled at ~2 ms.
 * Level 3 uses the early +3..11 ms gate from the corpus. Higher levels
 * are intentionally experimental. No hardware observation => fail open.
 * A strong PA5 preamble rescues levels 1..3, not the strict levels. */
bool rt_tmr_ais_sql_accept(unsigned level,unsigned noise,unsigned bg,bool bg_valid,unsigned corr){
 if(!level||noise>127u)return true;
 return noise<=rt_tmr_ais_sql_noise(level)||
  (bg_valid&&bg>=noise&&bg-noise>=rt_tmr_ais_sql_delta(level))||
  (level<=3u&&corr>=900u);
}
/* Median of timestamped observations, ignoring future/absent samples.
 * Windows are relative to the estimated first PA5 training sample. */
static bool sql_median(const RtAisNoise*n,uint32_t anchor,int lo,int hi,unsigned minimum,unsigned*value){
 uint8_t v[RT_AIS_NOISE_HISTORY];unsigned count=0;
 for(unsigned i=0;i<n->have;i++){
  const RtAisNoisePoint*p=&n->point[(n->write+RT_AIS_NOISE_HISTORY-1u-i)%RT_AIS_NOISE_HISTORY];
  int32_t d=(int32_t)(p->sample-anchor);
  if(d<lo||d>=hi)continue;
  unsigned j=count++;while(j&&v[j-1u]>p->value){v[j]=v[j-1u];j--;}v[j]=p->value;
 }
 if(count<minimum)return false;
 *value=(v[(count-1u)/2u]+v[count/2u])/2u;return true;
}
static void sql_clear(RtTmrAis*a){
 a->sql_ok=a->sql_bad=a->sql_skip=a->sql_unknown=0;
 a->sql_pending=a->sql_checked=false;
}
void rt_tmr_ais_sql(RtTmrAis*a,unsigned level){
 if(level>9u||level==a->settings.sql)return;
 a->settings.sql=(uint8_t)level;
 /* Do not stop reception/retune; finish already active acquisition
  * without applying a new level retroactively or counting it as a failure. */
 sql_clear(a);
}
static void sql_check(RtTmrAis*a){
 if(!a->sql_pending||a->sql_checked||!a->settings.sql)return;
 if((int32_t)(a->demod.samples-a->sql_anchor)<11*48)return;
 a->sql_checked=true;unsigned n=128,bg=0;
 if(!sql_median(&a->noise,a->sql_anchor,3*48,11*48,3,&n)){a->sql_unknown++;return;}
 bool valid=sql_median(&a->noise,a->sql_anchor,-10*48,-2*48,2,&bg);
 if(!rt_tmr_ais_sql_accept(a->settings.sql,n,bg,valid,a->sql_corr)){
  rt_ais_demod_reject(&a->demod);a->sql_skip++;a->sql_pending=false;
 }
}
static bool sync_active(const RtAisDemod*d){return d->locked||d->agile.active||rt_ais_demod_busy(d);}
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
 a->record=(RtPa5Record){0};a->sql_menu=false;
 a->settings=tr_ais_defaults();
 a->schedule=(RtAisSchedule){0};a->config=(RtAisScheduleConfig){.dwell_ms=1000,.settle_ms=12,.timeout_ms=100,.max_frame_ms=180,.mode=RT_AIS_CH1};
 rt_ais_trace_arm(&a->trace,false);a->cal.enabled=false;a->cal.crc_mode=false;rt_ais_cal_reset(&a->cal,true);a->baseline_enabled=false;reset_decoder(a);a->fault=a->capture=a->tune_ok=a->tune_error=false;
 a->profile=RT_AIS_DISC;a->wide_rf=true;a->compare=true;stats_invalidate(a);
 a->fault_code=0;a->samples=0;a->gaps=0;
 rt_tmr_ais_compare_clear(a);a->modem_mode=a->modem_state=0;
}
void rt_tmr_ais_compare_clear(RtTmrAis*a){
 memset(&a->corr_result,0,sizeof a->corr_result);memset(&a->modem_result,0,sizeof a->modem_result);
 sql_clear(a);a->frames[0]=a->frames[1]=0;a->modem_reads=a->modem_gaps=a->modem_run_us=a->modem_run_max_us=a->modem_gpio_edges=0;
 a->candidates=a->preambles=a->assisted_preambles=a->adaptive_frames=a->modem_events=a->modem_poll_gap=0;
 memset(&a->bit_stats,0,sizeof a->bit_stats);
 memset(a->path_ok,0,sizeof a->path_ok);memset(&a->noise,0,sizeof a->noise);
}
void rt_tmr_ais_leave(RtTmrAis *a,const RtTmrAisIO *io){
 io->pause(io->ctx);a->capture=false;a->schedule.phase=RT_AIS_STOP;rt_ais_trace_arm(&a->trace,false);reset_decoder(a);
}
/* Apply before starting a capture, not in the middle of a packet. */
void rt_tmr_ais_settings(RtTmrAis*a,const TrAisSettings*s){
 if(a->capture)return;
 a->settings=*s;if(a->settings.sql>9u)a->settings.sql=TR_AIS_SQL_DEFAULT;a->wide_rf=s->wide;a->demod.settings=s->band[s->wide];
}
void rt_tmr_ais_mode(RtTmrAis *a,RtAisMode m){
 if(m>RT_AIS_ALTERNATE||(a->cal.enabled&&m==RT_AIS_ALTERNATE))return;
 if(m!=a->config.mode)rt_ais_cal_reset(&a->cal,true);
 a->config.mode=m;
}
void rt_tmr_ais_calibration(RtTmrAis*a,const RtTmrAisIO*io,bool enabled){
 if(a->fault||a->cal.enabled==enabled)return;
 io->pause(io->ctx);a->capture=false;rt_ais_trace_arm(&a->trace,false);
 if(!enabled&&a->cal.crc_mode)rt_ais_cal_crc_mode(&a->cal,false,&a->settings.band[1]);
 a->cal.enabled=enabled;
 if(enabled&&a->config.mode==RT_AIS_ALTERNATE)a->config.mode=RT_AIS_CH1;
 a->schedule.phase=RT_AIS_STOP;a->tune_ok=a->tune_error=false;
 reset_decoder(a);stats_invalidate(a);
}
void rt_tmr_ais_cal_level(RtTmrAis*a,unsigned level){
 if(!a->cal.enabled||a->cal.crc_mode||level>=RT_AIS_CAL_LEVELS||level==a->cal.level)return;
 rt_ais_cal_reset(&a->cal,false);a->cal.level=(uint8_t)level;
}
void rt_tmr_ais_cal_clear(RtTmrAis*a){
 if(!a->cal.enabled)return;
 if(a->cal.crc_mode){memset(&a->cal.crc,0,sizeof a->cal.crc);a->cal.crc_budget=RT_AIS_CRC_BUDGET;}
 else memset(&a->cal.row[a->cal.level],0,sizeof a->cal.row[0]);
 rt_ais_cal_reset(&a->cal,false);
}

void rt_tmr_ais_profile(RtTmrAis *a,const RtTmrAisIO *io,RtAisProfile profile){
 if((profile!=RT_AIS_RAW&&profile!=RT_AIS_DISC)||a->profile==profile||a->fault)return;
 io->pause(io->ctx);a->capture=false;a->profile=profile;rt_ais_cal_reset(&a->cal,true);
 a->schedule.phase=RT_AIS_STOP;a->tune_ok=a->tune_error=false;
 stats_invalidate(a);reset_decoder(a);memset(&a->noise,0,sizeof a->noise);
}
void rt_tmr_ais_cycle_profile(RtTmrAis *a,const RtTmrAisIO *io){
 rt_tmr_ais_profile(a,io,a->profile==RT_AIS_DISC?RT_AIS_RAW:RT_AIS_DISC);
}
void rt_tmr_ais_bandwidth(RtTmrAis *a,const RtTmrAisIO *io,bool wide){
 if(a->fault||a->wide_rf==wide)return;
 io->pause(io->ctx);a->capture=false;a->wide_rf=wide;a->settings.wide=wide;rt_ais_cal_reset(&a->cal,true);
 a->schedule.phase=RT_AIS_STOP;a->tune_ok=a->tune_error=false;
 stats_invalidate(a);reset_decoder(a);rt_tmr_ais_compare_clear(a);
}
/* Keep a clean capture epoch and counters when enabling the legacy safety net. */
void rt_tmr_ais_baseline(RtTmrAis*a,const RtTmrAisIO*io,bool enabled){
 if(a->fault||enabled==a->baseline_enabled)return;
 io->pause(io->ctx);a->capture=false;a->baseline_enabled=enabled;
 a->schedule.phase=RT_AIS_STOP;a->tune_ok=a->tune_error=false;
 stats_invalidate(a);reset_decoder(a);rt_tmr_ais_compare_clear(a);
}
void rt_tmr_ais_gap(RtTmrAis *a){a->gaps++;stats_invalidate(a);reset_decoder(a);}
static void result(RtTmrAis*a,RtAisBenchResult*r,const RtAisMessage*m,uint32_t now){
 unsigned ch=a->schedule.channel;r->ok[ch]++;r->last=*m;r->last_ms=now;r->channel=(uint8_t)ch;r->valid=true;
 (void)rt_ais_ingest(&a->store,m,now);
}
void rt_tmr_ais_modem_reset(RtTmrAis*a){rt_ais_modem_reset(&a->modem);a->modem_run_us=0;a->demod.hint_valid=false;}
void rt_tmr_ais_modem_sample(RtTmrAis*a,uint32_t epoch,uint32_t us,bool level,uint32_t now){
 if(!a->capture||a->fault||a->schedule.phase!=RT_AIS_LISTEN||epoch!=a->epoch)return;
 a->modem_reads++;uint32_t dt=a->modem.valid?us-a->modem.last_us:0;
 RtAisMessage m;int r=rt_ais_modem_poll(&a->modem,us,level,now,&m);
 if(r<0){a->modem_gaps++;a->modem_run_us=0;}
 else {if(a->modem_run_us<1000000000u)a->modem_run_us+=dt;
  if(a->modem_run_us>a->modem_run_max_us)a->modem_run_max_us=a->modem_run_us;
  if(r>0)result(a,&a->modem_result,&m,now);
 }
}
void rt_tmr_ais_modem_hint(RtTmrAis *a,uint32_t epoch,uint32_t sample){
 if(!a->capture||a->fault||a->schedule.phase!=RT_AIS_LISTEN||epoch!=a->epoch)return;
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
  else reset_decoder(a);
 }
 if(o.tune){
  io->pause(io->ctx);a->capture=false;a->epoch=o.epoch;
  /* Do not mix channels or stale data in the diagnostic window. */
  stats_invalidate(a);memset(&a->noise,0,sizeof a->noise);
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
 if(a->cal.enabled){
  if(a->cal.exporting){a->demod.samples+=n;return;}
  bool idle=rt_ais_cal_searching(&a->cal);uint32_t first=a->demod.samples;
  for(unsigned i=0;i<n;i++){
   rt_ais_cal_sample(&a->cal,a->trace.raw,a->demod.samples++,p[i]);
   if(a->cal.anchor_ready){
    a->cal.anchor_ready=false;
    a->cal.noise_valid=noise_nearest(a,a->cal.peak,&a->cal.noise_value);
    idle=false;
   }
  }
  if(a->cal.crc_mode){if(a->cal.crc.samples<48000000u)a->cal.crc.samples+=n;rt_ais_cal_work(&a->cal,a->trace.raw);return;}
  RtAisCalRow*r=&a->cal.row[a->cal.level];uint8_t value;
  if(r->samples<48000000u)r->samples+=n;
  if(n&&idle&&rt_ais_cal_searching(&a->cal)&&noise_nearest(a,first+n/2u,&value)){
   if(r->bg_n>=1000000u){r->bg_n/=2u;r->bg_sum/=2u;}
   r->bg_n++;r->bg_sum+=value;
  }
  rt_ais_cal_work(&a->cal,a->trace.raw);return;
 }
 bool idle_before=!sync_active(&a->demod);uint32_t block_first=a->demod.samples;
 RtAisBitStats prior=a->demod.bit_stats;
 uint32_t cand=a->demod.candidates,pre=a->demod.preambles,assist=a->demod.assisted_preambles,adaptive=a->demod.adaptive_frames;
 for(unsigned i=0;i<n;i++){
  unsigned x=p[i];
  if(!a->stat_n)a->stats_since=now;
  int32_t centered=(int32_t)x-2048;
  a->stat_n++;a->stat_sum+=centered;a->stat_sq+=(uint32_t)(centered*centered);
  if(x<a->stat_min)a->stat_min=(uint16_t)x;
  if(x>a->stat_max)a->stat_max=(uint16_t)x;
  uint32_t previous=a->demod.candidates,previous_p=a->demod.preambles;
  if(!(i%16u))a->demod.noise_valid=noise_nearest(a,a->demod.samples-8u,&a->demod.noise_value);
  RtAisMessage m;
  int decoded=rt_ais_demod_sample(&a->demod,(int16_t)(((int)x-2048)*16),now,&m);
  if(previous!=a->demod.candidates){
   if(a->sql_pending)a->sql_bad++;
   a->sql_pending=true;a->sql_checked=false;
   a->sql_anchor=a->demod.lock_sample-(a->demod.candidate_short?59u:99u);
   a->sql_corr=a->demod.corr;
  }
  if(decoded>0){
   a->sql_ok++;a->sql_pending=false;
   a->frames[a->schedule.channel]++;result(a,&a->corr_result,&m,now);
   unsigned path=a->demod.last_path;a->corr_result.path=(uint8_t)path;
   if(path>=1u&&path<=4u)a->path_ok[path-1u]++;
  }
  else if(a->sql_pending){
   if(!a->demod.locked&&!a->demod.agile.active){a->sql_bad++;a->sql_pending=false;}
   else sql_check(a);
  }
  if(previous!=a->demod.candidates)noise_match(a,1,a->demod.samples-1u);
  if(previous_p!=a->demod.preambles)noise_match(a,2,a->demod.samples-1u);
  if(a->trace.armed)rt_ais_trace_sample(&a->trace,(uint16_t)x,a->samples-n+i,now,a->schedule.channel,(uint8_t)a->profile,previous!=a->demod.candidates);
 }
 a->bit_stats.flags+=a->demod.bit_stats.flags-prior.flags;
 a->bit_stats.closed+=a->demod.bit_stats.closed-prior.closed;
 a->bit_stats.format_bad+=a->demod.bit_stats.format_bad-prior.format_bad;
 a->bit_stats.fcs_bad+=a->demod.bit_stats.fcs_bad-prior.fcs_bad;
 a->bit_stats.fcs_ok+=a->demod.bit_stats.fcs_ok-prior.fcs_ok;
 a->bit_stats.payload_bad+=a->demod.bit_stats.payload_bad-prior.payload_bad;
 a->bit_stats.overflow+=a->demod.bit_stats.overflow-prior.overflow;
 a->bit_stats.no_flag+=a->demod.bit_stats.no_flag-prior.no_flag;
 a->bit_stats.timeout+=a->demod.bit_stats.timeout-prior.timeout;
 a->candidates+=a->demod.candidates-cand;a->preambles+=a->demod.preambles-pre;a->assisted_preambles+=a->demod.assisted_preambles-assist;
 a->adaptive_frames+=a->demod.adaptive_frames-adaptive;
 if(n&&idle_before&&!sync_active(&a->demod)&&cand==a->demod.candidates)noise_match(a,0,block_first+n/2u);
 /* Fixed-channel: last ~1 s. Alternation: 0.5 s within each dwell. */
 if(now-a->stats_since>=(a->config.mode==RT_AIS_ALTERNATE?500u:1000u))stats_publish(a);
}


