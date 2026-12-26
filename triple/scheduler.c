#include "scheduler.h"
#include <string.h>
#define SETTLE_US 10000u
#define WINDOW_US 10000u
#define SAMPLE_US 1000u
#define WATCHDOG_US 30000u
static bool model_open(TrScheduler *r,unsigned i,unsigned level,bool syl,uint32_t us,bool *confirm){
 *confirm=false;
 unsigned n=r->window.count;
 TrSql082 *m=&r->sql082[i];
 float rr=(float)r->window.rssi_sum/n,noise=(float)r->window.noise_sum/n,g=(float)r->window.glitch_sum/n;
 int af=r->af_samples?r->af_total/r->af_samples:0;
 int da=r->af_samples?r->af_hi-r->af_lo:0;
 int dv=r->window.voice_max-r->window.voice_min;
 bool activity=false,pass;
 int acc=0;

#if TR_FEATURE_LEGACY
 if(r->legacy_window){
 TrModelBackground *bg=&r->background[i];
 if(!bg->valid){bg->r=80;bg->n=75;bg->k=0;bg->valid=true;}
 r->trace_bg[0]=bg->r;r->trace_bg[1]=bg->n;r->trace_bg[2]=bg->k;
 if(tr_model_features(r->model_samples,n,bg,r->model_scratch,&r->trace_features))r->trace_flags|=4;
 }

#endif
 if(r->mod[i]==TR_AM){
  pass=tr082_open(m,level,r->evidence_depth,syl&&r->af_available,rr,noise,g,af,da,dv,us,&acc,&activity);
  *confirm=!pass&&rr>=105.f&&tr082_margin(level,rr,noise,g)>=0.f;
  if(r->phase==TR_ACTIVE){
   /* AUTO's activity hold by itself is always true. Do not discard the
    * slot's own SQL quality after opening: stationary AM noise with enough
    * RSSI and low glitch otherwise latches this VRS indefinitely.
    * Keep fast loss/mute and SYL scoring; sustained failure enters the
    * existing configurable hang, short fades can recover normally. */
   bool activity_hold=tr082_hold_window(m,syl&&r->af_available,da,dv);
   pass=activity_hold&&tr082_margin(level,rr,noise,g)>=0.f&&!m->muted;
  }
 }else{
  unsigned cost=tr085_cost_cal(&r->quality,&r->sql_cal);
  unsigned limit=tr085_limit_cal(level,&r->sql_cal),bonus=0;
  if(syl&&cost<=limit+10u*r->sql_cal.af_bonus&&noise<=38.f&&g<=35.f){
   tr085_af_add(&r->quality_af[i],&r->quality,us);
   bonus=tr085_bonus_cal(&r->quality_af[i],us,&r->sql_cal);
  }
  activity=bonus!=0;
  bool good=cost<=limit+bonus;
  bool fast=cost<=tr085_fast_cal(level,&r->sql_cal);
  unsigned depth=r->evidence_depth;if(depth<4)depth=4;if(depth>16)depth=16;
  bool previous=m->used&&!m->copied&&m->evidence[m->used-1]>0;
  if(m->used>=depth){memmove(m->evidence,m->evidence+m->used-depth+1,depth-1);m->used=depth-1;}
  m->evidence[m->used++]=good?4:-4;m->copied=false;
  for(unsigned j=0;j<m->used;j++){acc+=m->evidence[j];if(acc<0)acc=0;}
  pass=r->phase==TR_ACTIVE?cost<=tr085_hold_cal(level,&r->sql_cal)&&!m->muted:fast||(good&&previous);
  *confirm=good&&!pass;
 }
 r->evidence_seen[i]=us;r->evidence_seen_valid[i]=true;

#if TR_FEATURE_TELEMETRY
 if(r->windows_diag&&r->wd.capture){
  uint8_t b[24]={0};b[0]=r->window.count;b[1]=(uint8_t)acc;b[2]=(uint8_t)m->score;b[3]=(pass?1u:0u)|(activity?2u:0u)|(m->muted?4u:0u)|(m->active?8u:0u);b[4]=m->used;b[5]=m->hits;b[6]=r->af_samples;b[7]=(uint8_t)da;memcpy(b+8,m->evidence,16);
  tr_wd_end(&r->wd,us,0,b,sizeof b);
 }

#endif
#if TR_FEATURE_LEGACY
 if(r->legacy_diag){r->trace_acc=(float)acc;
 r->trace_flags|=(pass?8:0)|(activity?16:0);}

#endif
#if !TR_FEATURE_TELEMETRY
 (void)activity;(void)acc;
#endif
 return pass;
}
void tr_sched_init(TrScheduler *r){memset(r,0,sizeof *r);r->slot=-1;}
static void wd_event(TrScheduler *r,unsigned slot,unsigned kind){
#if TR_FEATURE_TELEMETRY
if(r->windows_diag)tr_wd_event(&r->wd,r->wd_now,slot,kind);
#else
(void)r;(void)slot;(void)kind;
#endif
}
static void clear_slot(TrScheduler *r,TrSquelch q[3],unsigned i,uint32_t hz,bool keep_env){

#if TR_FEATURE_LEGACY
  TrEnvironment env=r->detector[i].env;
  tr_detector_reset(&r->detector[i],hz);
  if(keep_env)r->detector[i].env=env;
  else r->background[i].valid=false;

#endif
  r->carrier_hits[i]=0;r->sql082[i]=(TrSql082){0};r->evidence_seen_valid[i]=false;r->quality_af[i]=(Tr085AF){0};
#if !TR_FEATURE_LEGACY
 (void)hz;
#endif
  q[i].signal=false;q[i].strength=0;q[i].pending=false;
  if(!keep_env)q[i].floor_valid=false;
  r->diag_seq[i]=0;r->window_valid[i]=false;
}
static void clear_history(TrScheduler *r,TrSquelch q[3],bool keep_env){
 wd_event(r,255,WD_RESET);
 for(unsigned i=0;i<3;i++)clear_slot(r,q,i,r->hz[i],keep_env);
 r->scanned=0;r->zero_pending=false;r->history_dirty=false;
}
static void stop(TrScheduler *r,TrSquelch q[3],const TrRxIO *io,uint32_t ms){
#if TR_FEATURE_TELEMETRY
if(r->windows_diag&&r->wd.capture)tr_wd_end(&r->wd,r->wd_now,2,0,0);
#endif
if(r->slot>=0){wd_event(r,r->slot,WD_CLOSE);}
 if(r->phase==TR_MONITOR||r->phase==TR_ZERO){r->history_dirty=true;}
 io->mute(io->ctx,true);if(r->slot>=0){r->carrier_hits[r->slot]=0;r->sql082[r->slot].active=false;tr_sq_leave(&q[r->slot],ms);}r->slot=-1;r->phase=TR_IDLE;r->invalid_run=0;r->zero_pending=false;r->tone_wait=false;}
static void begin(TrScheduler *r,uint32_t us){tr_window_begin(&r->window,r->hz[r->slot],us);r->next=us;r->previous=0;r->sample_gap=false;r->quality=(Tr085Window){0};r->af_total=0;r->af_samples=0;r->af_lo=127;r->af_hi=0;
#if TR_FEATURE_TELEMETRY
#if TR_FEATURE_LEGACY
r->legacy_window=r->legacy_diag;
#endif
if(r->windows_diag)tr_wd_start(&r->wd,us,r->hz[r->slot],r->slot,r->phase,r->level,r->wd_syl,r->evidence_depth,r->wd_window,r->wd_settle,r->mod[r->slot],r->wd_hang);
#endif
}
void tr_sched_tick(TrScheduler *r,TrState *s,TrSquelch q[3],const TrRxIO *io,uint32_t us,uint32_t ms,int monitor,bool tx_request){
 bool syl=s->syl;
#ifdef RT_AIS_UNIFIED
 if(r->shared_auto)syl=false;
#endif

#if TR_FEATURE_TELEMETRY
 if(TR_FEATURE_TELEMETRY&&r->windows_diag!=(s->diag_mode==TR_DIAG_WINDOWS)){r->windows_diag=s->diag_mode==TR_DIAG_WINDOWS;
#if TR_FEATURE_LEGACY
r->legacy_window=false;
#endif
if(r->windows_diag)memset(&r->wd,0,sizeof r->wd);}
 if(r->windows_diag){r->wd_now=us;r->wd_window=syl?s->syl_window_ms:s->window_ms;r->wd_settle=syl?s->syl_settle_ms:s->settle_ms;r->wd_syl=syl;r->wd_hang=syl?s->syl_hang_ms:s->auto_hang_ms;}
#endif
#if TR_FEATURE_LEGACY
 if(r->legacy_diag!=(s->diag_mode==TR_DIAG_LEGACY)){
  r->legacy_diag=(s->diag_mode==TR_DIAG_LEGACY);r->legacy_window=false;
  if(r->legacy_diag){for(unsigned j=0;j<3;j++){tr_detector_reset(&r->detector[j],r->hz[j]);r->background[j].valid=false;}r->trace_seq=0;r->trace_flags=0;}
 }

#endif
 unsigned depth=syl?s->syl_evidence:s->evidence;
 unsigned window=syl?s->syl_window_ms:s->window_ms,settle=syl?s->syl_settle_ms:s->settle_ms;
 if(r->evidence_depth!=depth||r->evidence_syl!=syl||r->applied_window!=window||r->applied_settle!=settle){if(r->slot>=0)stop(r,q,io,ms);clear_history(r,q,true);r->evidence_depth=depth;r->evidence_syl=syl;r->applied_window=window;r->applied_settle=settle;}
 if(!r->norm_valid||memcmp(&r->sql_cal,&s->sql_cal,sizeof r->sql_cal)
#if TR_FEATURE_LEGACY
 ||memcmp(r->norm_gain,s->norm_gain,sizeof r->norm_gain)||memcmp(r->norm_offset,s->norm_offset,sizeof r->norm_offset)
#endif
 ){
  if(r->slot>=0)stop(r,q,io,ms);
  clear_history(r,q,false);
#if TR_FEATURE_LEGACY
  memcpy(r->norm_gain,s->norm_gain,sizeof r->norm_gain);
  memcpy(r->norm_offset,s->norm_offset,sizeof r->norm_offset);
#endif
  r->sql_cal=s->sql_cal;
  r->norm_valid=true;
 }
 for(unsigned i=0;i<3;i++){
  TrSlot *v=&s->slot[i];unsigned m=v->mode;TrProfile *p=&v->profile[m];unsigned ch=m<3?v->channel[m]:m==TR_MEMORY?v->user_index:0;unsigned type=m==TR_MEMORY?v->user.rx_type:0,code=m==TR_MEMORY?v->user.rx_code:0;
  if(r->tone_type[i]!=type||r->tone_code[i]!=code||r->hz[i]!=p->rx_hz||r->mode[i]!=m||r->channel[i]!=ch||r->mod[i]!=tr_mod(v)){wd_event(r,i,WD_CONFIG);if(r->slot==(int)i)stop(r,q,io,ms);tr_sq_reset(&q[i]);clear_slot(r,q,i,p->rx_hz,false);r->tone_blocked[i]=false;r->tone_retry[i]=0;r->received_type[i]=0;r->received_code[i]=0;r->received_ms[i]=0;r->tone_type[i]=type;r->tone_code[i]=code;r->hz[i]=p->rx_hz;r->mode[i]=m;r->channel[i]=ch;r->mod[i]=tr_mod(v);}
  if(r->applied_sql[i]!=v->sql||r->applied_enabled[i]!=v->rx_enabled){
   if(r->slot==(int)i&&(r->applied_sql[i]!=v->sql||(!v->rx_enabled&&monitor!=(int)i)))stop(r,q,io,ms);
   wd_event(r,i,v->rx_enabled?WD_CONFIG:WD_DISABLE);
   clear_slot(r,q,i,p->rx_hz,true);r->applied_sql[i]=v->sql;r->applied_enabled[i]=v->rx_enabled;
   r->scanned=0;r->zero_pending=false;
  }
  if(!v->rx_enabled){if(r->slot==(int)i&&monitor!=(int)i)stop(r,q,io,ms);tr_sq_disable(&q[i],ms);}tr_sq_expire(&q[i],ms);
 }
 /* Expire inactive histories after two nominal per-slot revisit periods. */
 unsigned enabled_count=0;for(unsigned j=0;j<3;j++)if(s->slot[j].rx_enabled&&tr_rx_frequency_valid(r->hz[j]))enabled_count++;
 uint32_t revisit=(uint32_t)(syl?s->syl_window_ms+s->syl_settle_ms:s->window_ms+s->settle_ms)*1000u*enabled_count;
 if(revisit)for(unsigned j=0;j<3;j++)if((int)j!=r->slot&&r->evidence_seen_valid[j]){
  uint32_t age=us-r->evidence_seen[j];
  if(age>=2u*revisit){wd_event(r,j,WD_EXPIRE);r->sql082[j]=(TrSql082){0};r->quality_af[j]=(Tr085AF){0};r->evidence_seen_valid[j]=false;}
  else if(age>=revisit&&r->phase==TR_ACTIVE&&!tx_request&&s->tx_owner<0)
   {if(r->sql082[j].used&&!r->sql082[j].copied)wd_event(r,j,WD_COPY);tr082_copy_window(&r->sql082[j],r->evidence_depth);}
 }

#if TR_FEATURE_TELEMETRY
 if(r->windows_diag){bool tx=tx_request||s->tx_owner>=0;if(tx!=r->wd_tx){wd_event(r,255,tx?WD_TX_REQUEST:WD_TX_RELEASE);r->wd_tx=tx;}}

#endif
 if(tx_request||s->tx_owner>=0){r->history_dirty=true;if(r->slot>=0)stop(r,q,io,ms);return;}
 if(monitor<0||monitor>=3||!tr_rx_frequency_valid(r->hz[monitor]))monitor=-1;
 if(r->slot>=0&&r->level!=s->slot[r->slot].sql){stop(r,q,io,ms);r->scanned=0;r->zero_pending=false;}
 if(r->phase==TR_ZERO&&monitor<0){unsigned z=syl?s->syl_zero_s:s->auto_zero_s;if(z&&us-r->since>=z*1000000u){stop(r,q,io,ms);r->scanned=0;r->zero_pending=false;}}
 if(r->slot>=0&&((monitor>=0&&(r->slot!=monitor||r->phase==TR_ACTIVE||r->phase==TR_PROBE||r->phase==TR_ZERO))||(monitor<0&&r->phase==TR_MONITOR)))stop(r,q,io,ms);
 if(r->slot<0&&monitor<0&&r->history_dirty)clear_history(r,q,true);
 if(r->slot<0){int i=monitor;if(i<0){unsigned enabled=0;for(unsigned j=0;j<3;j++)if(s->slot[j].rx_enabled&&tr_rx_frequency_valid(r->hz[j]))enabled|=1u<<j;if(enabled&&(r->scanned&enabled)==enabled){r->scanned=0;for(unsigned j=0;j<3;j++){unsigned k=(r->zero_cursor+j)%3;if((enabled&(1u<<k))&&!s->slot[k].sql){i=k;r->zero_cursor=(k+1)%3;r->zero_pending=true;break;}}}}if(i<0){for(unsigned n=0;n<3;n++){i=tr_next_rx(s);if(i<0||tr_rx_frequency_valid(r->hz[i]))break;i=-1;}}if(i<0)return;io->mute(io->ctx,true);r->slot=i;
#ifdef RT_AIS_UNIFIED
 r->shared_confirm=0;
#endif
 r->tone_match=false;r->tone_wait=false;if(!io->tune(io->ctx,r->hz[i],r->mod[i])){wd_event(r,i,WD_TUNE_FAIL);r->slot=-1;return;}wd_event(r,i,WD_TUNE);r->level=s->slot[i].sql;r->phase=TR_SETTLE;r->since=us;return;}
 if(r->phase==TR_SETTLE){if(us-r->since<(uint32_t)(syl?s->syl_settle_ms:s->settle_ms)*1000u)return;if(monitor>=0){r->phase=TR_MONITOR;io->mute(io->ctx,false);wd_event(r,r->slot,WD_MONITOR);return;}if(r->zero_pending&&!r->tone_type[r->slot]){r->zero_pending=false;r->phase=TR_ZERO;r->since=us;io->mute(io->ctx,false);wd_event(r,r->slot,WD_ZERO);return;}r->phase=TR_PROBE;r->last_good=us;begin(r,us);}
 if(r->phase==TR_MONITOR||r->phase==TR_ZERO){if((int32_t)(us-r->next)>=0){TrProbeSample p;r->next=us+SAMPLE_US;if(io->sample(io->ctx,&p)){r->diag_raw[r->slot]=p;r->diag_ms[r->slot]=ms;r->diag_seq[r->slot]++;}}return;}
 int i=r->slot;TrSquelch *a=&q[i];
 if(us-r->last_good>=WATCHDOG_US){wd_event(r,i,WD_WATCHDOG);stop(r,q,io,ms);return;}
 if((int32_t)(us-r->next)>=0){TrProbeSample p;r->next=us+SAMPLE_US;bool read=io->sample(io->ctx,&p);bool accepted=read&&tr_window_add(&r->window,p,us,&r->previous);
#if TR_FEATURE_TELEMETRY
if(r->windows_diag&&r->wd.capture)tr_wd_sample(&r->wd,read?p:(TrProbeSample){0},r->af_current,read&&r->af_available,us,(read?1u:0u)|(accepted?2u:0u)|(r->sql082[i].muted?4u:0u));
#endif
if(accepted){if(r->window.count>1?us-r->last_good>3000u:us-r->window.start>3000u){r->sample_gap=true;r->quality=(Tr085Window){0};}tr085_add(&r->quality,p.noise,p.glitch,r->af_available,r->af_current);if(r->af_available){unsigned af=r->af_current;r->af_total+=af;r->af_samples++;if(af<r->af_lo)r->af_lo=af;if(af>r->af_hi)r->af_hi=af;}
#if TR_FEATURE_LEGACY
if(r->legacy_window)r->model_samples[r->window.count-1]=tr_normalize(p,r->norm_gain,r->norm_offset);
#endif
r->last_good=us;if(r->phase==TR_ACTIVE){TrSql082 *m=&r->sql082[i];bool was=m->muted;if(r->mod[i]==TR_AM){if(!tr082_sample(m,r->level,p.rssi,p.noise,p.glitch,us)){stop(r,q,io,ms);return;}}else (void)tr085_sample_cal(m,r->level,p.noise,p.glitch,us,&r->sql_cal);if(was!=m->muted){io->mute(io->ctx,m->muted);wd_event(r,i,m->muted?WD_MUTE:WD_UNMUTE);}}r->diag_raw[i]=p;r->diag_ms[i]=ms;r->diag_seq[i]++;uint8_t strength=0;if(io->carrier&&io->carrier(io->ctx,&p,&strength)){a->signal=true;a->last_signal_ms=ms;a->strength=strength;}
 if(r->phase==TR_PROBE&&r->mod[i]!=TR_AM&&r->level&&!r->tone_type[i]){
  unsigned c=tr085_cost_cal(&r->quality,&r->sql_cal),fast=tr085_fast_cal(r->level,&r->sql_cal);
  if((r->quality.count==1&&c<=fast/2u)||(r->quality.count>=2&&c<=fast)){
   a->open=true;a->hang=false;r->phase=TR_ACTIVE;
   tr082_start(&r->sql082[i],p.rssi,us);io->mute(io->ctx,false);wd_event(r,i,WD_OPEN);
  }
 }
 }}
 if(r->tone_type[i]&&r->phase==TR_ACTIVE&&!r->tone_match){wd_event(r,i,WD_TONE_LOST);stop(r,q,io,ms);return;}
 if(r->tone_wait&&!r->tone_match&&us-r->tone_since>=150000u){wd_event(r,i,WD_TONE_TIMEOUT);r->tone_blocked[i]=true;r->tone_retry[i]=us+500000u;r->scanned|=1u<<i;stop(r,q,io,ms);return;}
 if(us-r->window.start<(uint32_t)(syl?s->syl_window_ms:s->window_ms)*1000u)return;
 bool valid=!r->sample_gap&&r->window.hz&&r->window.count>=(r->mod[i]==TR_AM?5u:1u)&&us-r->window.end<=3000u&&r->window.count<=TR_WINDOW_MAX&&(!r->window_valid[i]||(r->window.end-r->window_last[i]>0u&&r->window.end-r->window_last[i]<=UINT32_MAX/2u));
 if(valid){r->invalid_run=0;r->window_valid[i]=true;r->window_last[i]=r->window.end;
#if TR_FEATURE_LEGACY
if(r->legacy_window)(void)tr_detector_push(&r->detector[i],&r->window,false);
#endif
}
 unsigned level=s->slot[i].sql;
 /* SQL zero bypasses scoring, but never the sample watchdog. */

#if TR_FEATURE_LEGACY
 if(r->legacy_diag){r->trace_af_total=r->af_total;r->trace_af_samples=r->af_samples;r->trace_af_lo=r->af_samples?r->af_lo:0;r->trace_af_hi=r->af_hi;r->trace_af_last=r->af_current;
 r->trace_seq++;r->trace_slot=i;r->trace_count=r->window.count;r->trace_flags=valid?1:0;r->trace_features=(TrFastFeatures){0};r->trace_acc=0;}

#endif
 bool confirm=false;
 bool pass=valid&&model_open(r,(unsigned)i,level?level:3,syl,us,&confirm);
 if(!valid){
  
#if TR_FEATURE_TELEMETRY
if(r->windows_diag)tr_wd_end(&r->wd,us,1,0,0);
#endif

  r->carrier_hits[i]=0;r->evidence_seen_valid[i]=false;
  if(r->phase==TR_ACTIVE){
   /* Invalid window is not negative speech evidence. Preserve live hold/mute state;
    * the sample watchdog still terminates prolonged loss of acquisition. */
   TrSql082 *m=&r->sql082[i];m->used=0;m->copied=false;m->valid=false;m->hits=0;m->until=0;
   if(++r->invalid_run>=2u){wd_event(r,i,WD_INVALID_LIMIT);stop(r,q,io,ms);return;}
   begin(r,us);return;
  }
  r->sql082[i]=(TrSql082){0};r->quality_af[i]=(Tr085AF){0};
 }
 if(r->tone_type[i]){
  bool carrier=pass;
  if(!r->tone_match){
   if(r->phase==TR_ACTIVE){stop(r,q,io,ms);return;}
   if(!carrier&&r->tone_blocked[i]&&(int32_t)(us-r->tone_retry[i])>=0){r->tone_blocked[i]=false;r->tone_retry[i]=0;}
   if(pass&&!r->tone_wait&&(!r->tone_blocked[i]||(int32_t)(us-r->tone_retry[i])>=0)){r->tone_wait=true;r->tone_since=us;wd_event(r,i,WD_TONE_WAIT);}
   if(r->tone_wait&&us-r->tone_since<150000u){begin(r,us);return;}
   if(r->tone_wait){r->tone_blocked[i]=true;r->tone_retry[i]=us+500000u;}
   pass=false;
  }else {r->tone_blocked[i]=false;r->tone_wait=false;}
 }
 
#if TR_FEATURE_LEGACY
if(pass&&r->legacy_diag)r->trace_flags|=32;
#endif

 if(pass){if(a->hang)wd_event(r,i,WD_HANG_CANCEL);a->hang=false;if(r->phase!=TR_ACTIVE){a->open=true;r->phase=TR_ACTIVE;tr082_start(&r->sql082[i],(float)r->window.rssi_sum/r->window.count,us);io->mute(io->ctx,false);wd_event(r,i,WD_OPEN);}}
 else if(r->phase==TR_ACTIVE){if(!a->hang){wd_event(r,i,WD_HANG);a->hang=true;a->hang_since=ms;}if(ms-a->hang_since>= (syl?s->syl_hang_ms:s->auto_hang_ms)){stop(r,q,io,ms);return;}}
 else {
#ifdef RT_AIS_UNIFIED
  /* A promising AUTO window gets immediate confirmation. Never retune
     or lend RF to AIS while its evidence is incomplete. AM may require
     up to five positive windows; FM requires only two. */
  if(r->shared_auto&&valid&&confirm&&r->phase==TR_PROBE&&!r->tone_type[i]&&r->shared_confirm<(r->mod[i]==TR_AM?4u:1u)){r->shared_confirm++;begin(r,us);return;}
#endif
  r->scanned|=1u<<i;stop(r,q,io,ms);return;}

 begin(r,us);
}

