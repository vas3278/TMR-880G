#include "scheduler.h"
#include <string.h>
#define SETTLE_US 10000u
#define WINDOW_US 10000u
#define SAMPLE_US 1000u
#define WATCHDOG_US 30000u
/* RU-trained reference model, provisional for bench calibration. */
static const TrSlowModel model={
 {5.692622f,3.149204f,.054361f,2.668770f,.683113f,.579516f,1.480813f,.726580f,.525453f,1.020953f,1.090697f,.238424f,.330507f,.305052f,.274451f},
 {6.745597f,3.813711f,.049493f,.982098f,.334175f,.462634f,1.912794f,1.184620f,.406007f,.611362f,1.297440f,.221377f,.248036f,.265843f,.216503f},
 {.758314f,-2.636795f,-2.556375f,-.803295f,2.182193f,.750575f,-2.043757f,-.528761f,.184288f,.668361f,-1.776527f,-.278960f,.391728f,.010804f,-.471065f},-.364167f};
static bool model_open(TrScheduler *r,unsigned i,unsigned level,bool syl,uint32_t us){
 unsigned n=r->window.count;
 TrModelBackground *bg=&r->background[i];
 if(!bg->valid){
  float rr=0,nn=0,vv=0;
  for(unsigned j=0;j<n;j++){rr+=r->model_samples[j].r;nn+=r->model_samples[j].n;vv+=r->model_samples[j].v;}
  bg->r=rr/n;bg->n=fmaxf(nn/n,1);float ratio=vv/n/bg->n;bg->k=ratio*ratio;bg->valid=true;return false;
 }
 TrFastFeatures f;
 if(!tr_model_features(r->model_samples,n,bg,r->model_scratch,&f))return false;
 float noise=bg->n*powf(10.f,-f.n/10.f);
 float dt=r->slow[i].valid?(us-r->model_time[i])*1e-6f:.075f;
 r->model_time[i]=us;
 float features[15];tr_slow7_features(&r->slow[i],f,noise,bg->k,dt,features);
 bool fast=tr_fast_model(f,level);
 bool slow=tr_slow_model(&r->slow[i].decision,&model,features,f,level,fast,expf(-dt/.15f));
 return fast||(syl&&slow);
}
void tr_sched_init(TrScheduler *r){memset(r,0,sizeof *r);r->slot=-1;}
static void clear_history(TrScheduler *r,TrSquelch q[3],bool keep_env){
 for(unsigned i=0;i<3;i++){
  TrEnvironment env=r->detector[i].env;
  tr_detector_reset(&r->detector[i],r->hz[i]);
  if(keep_env)r->detector[i].env=env;
  else r->background[i].valid=false;
  tr_slow7_reset(&r->slow[i]);
  q[i].signal=false;q[i].strength=0;q[i].pending=false;
  if(!keep_env)q[i].floor_valid=false;
  r->diag_seq[i]=0;
 }
 r->scanned=0;r->zero_pending=false;r->history_dirty=false;
}
static void stop(TrScheduler *r,TrSquelch q[3],const TrRxIO *io,uint32_t ms){if(r->phase==TR_ACTIVE||r->phase==TR_MONITOR||r->phase==TR_ZERO)r->history_dirty=true;io->mute(io->ctx,true);if(r->slot>=0)tr_sq_leave(&q[r->slot],ms);r->slot=-1;r->phase=TR_IDLE;r->zero_pending=false;}
static void begin(TrScheduler *r,uint32_t us){tr_window_begin(&r->window,r->hz[r->slot],us);r->next=us;r->previous=0;}
void tr_sched_tick(TrScheduler *r,TrState *s,TrSquelch q[3],const TrRxIO *io,uint32_t us,uint32_t ms,int monitor,bool tx_request){
 if(!r->norm_valid||memcmp(r->norm_gain,s->norm_gain,sizeof r->norm_gain)||memcmp(r->norm_offset,s->norm_offset,sizeof r->norm_offset)){
  if(r->slot>=0)stop(r,q,io,ms);
  clear_history(r,q,false);
  memcpy(r->norm_gain,s->norm_gain,sizeof r->norm_gain);
  memcpy(r->norm_offset,s->norm_offset,sizeof r->norm_offset);
  r->norm_valid=true;
 }
 for(unsigned i=0;i<3;i++){
  TrSlot *v=&s->slot[i];unsigned m=v->mode;TrProfile *p=&v->profile[m];unsigned ch=m<3?v->channel[m]:0;
  if(r->hz[i]!=p->rx_hz||r->mode[i]!=m||r->channel[i]!=ch||r->mod[i]!=tr_mod(v)){if(r->slot==(int)i)stop(r,q,io,ms);tr_sq_reset(&q[i]);tr_detector_reset(&r->detector[i],p->rx_hz);r->background[i].valid=false;tr_slow7_reset(&r->slow[i]);r->diag_seq[i]=0;r->hz[i]=p->rx_hz;r->mode[i]=m;r->channel[i]=ch;r->mod[i]=tr_mod(v);}
  if(!v->rx_enabled){if(r->slot==(int)i&&monitor!=(int)i)stop(r,q,io,ms);tr_sq_disable(&q[i],ms);}tr_sq_expire(&q[i],ms);
 }
 if(tx_request||s->tx_owner>=0){r->history_dirty=true;if(r->slot>=0)stop(r,q,io,ms);return;}
 if(monitor<0||monitor>=3||!tr_rx_frequency_valid(r->hz[monitor]))monitor=-1;
 if(r->slot>=0&&r->level!=s->slot[r->slot].sql){stop(r,q,io,ms);r->scanned=0;r->zero_pending=false;}
 if(r->phase==TR_ZERO&&monitor<0){unsigned z=s->syl?s->syl_zero_s:s->auto_zero_s;if(z&&us-r->since>=z*1000000u){stop(r,q,io,ms);r->scanned=0;r->zero_pending=false;}}
 if(r->slot>=0&&((monitor>=0&&(r->slot!=monitor||r->phase==TR_ACTIVE||r->phase==TR_PROBE||r->phase==TR_ZERO))||(monitor<0&&r->phase==TR_MONITOR)))stop(r,q,io,ms);
 if(r->slot<0&&monitor<0&&r->history_dirty)clear_history(r,q,true);
 if(r->slot<0){int i=monitor;if(i<0){unsigned enabled=0;for(unsigned j=0;j<3;j++)if(s->slot[j].rx_enabled&&tr_rx_frequency_valid(r->hz[j]))enabled|=1u<<j;if(enabled&&(r->scanned&enabled)==enabled){r->scanned=0;for(unsigned j=0;j<3;j++){unsigned k=(r->zero_cursor+j)%3;if((enabled&(1u<<k))&&!s->slot[k].sql){i=k;r->zero_cursor=(k+1)%3;r->zero_pending=true;break;}}}}if(i<0){for(unsigned n=0;n<3;n++){i=tr_next_rx(s);if(i<0||tr_rx_frequency_valid(r->hz[i]))break;i=-1;}}if(i<0)return;io->mute(io->ctx,true);if(!io->tune(io->ctx,r->hz[i],r->mod[i]))return;r->slot=i;r->level=s->slot[i].sql;r->phase=TR_SETTLE;r->since=us;return;}
 if(r->phase==TR_SETTLE){if(us-r->since<(uint32_t)(s->syl?s->syl_settle_ms:s->settle_ms)*1000u)return;if(monitor>=0){r->phase=TR_MONITOR;io->mute(io->ctx,false);return;}if(r->zero_pending){r->zero_pending=false;r->phase=TR_ZERO;r->since=us;io->mute(io->ctx,false);return;}r->phase=TR_PROBE;r->last_good=us;begin(r,us);}
 if(r->phase==TR_MONITOR||r->phase==TR_ZERO){if((int32_t)(us-r->next)>=0){TrProbeSample p;r->next=us+SAMPLE_US;if(io->sample(io->ctx,&p)){r->diag_raw[r->slot]=p;r->diag_ms[r->slot]=ms;r->diag_seq[r->slot]++;}}return;}
 int i=r->slot;TrSquelch *a=&q[i];TrDetector *d=&r->detector[i];
 if(us-r->last_good>=WATCHDOG_US){stop(r,q,io,ms);return;}
 if((int32_t)(us-r->next)>=0){TrProbeSample p;r->next=us+SAMPLE_US;if(io->sample(io->ctx,&p)&&tr_window_add(&r->window,p,us,&r->previous)){r->model_samples[r->window.count-1]=tr_normalize(p,r->norm_gain,r->norm_offset);r->last_good=us;r->diag_raw[i]=p;r->diag_ms[i]=ms;r->diag_seq[i]++;uint8_t strength=0;if(io->carrier&&io->carrier(io->ctx,&p,&strength)){a->signal=true;a->last_signal_ms=ms;a->strength=strength;}}}
 if(us-r->window.start<(uint32_t)(s->syl?s->syl_window_ms:s->window_ms)*1000u)return;
 bool valid=r->window.count>=5&&tr_detector_push(d,&r->window,false);
 unsigned level=s->slot[i].sql;
 /* SQL zero bypasses scoring, but never the sample watchdog. */
 bool pass=valid&&(model_open(r,(unsigned)i,level?level:3,s->syl,us));
 if(pass){a->hang=false;if(r->phase!=TR_ACTIVE){a->open=true;r->phase=TR_ACTIVE;io->mute(io->ctx,false);}}
 else if(r->phase==TR_ACTIVE){if(!a->hang){a->hang=true;a->hang_since=ms;}if(ms-a->hang_since>= (s->syl?s->syl_hang_ms:s->auto_hang_ms)){stop(r,q,io,ms);return;}}
 else {r->scanned|=1u<<i;stop(r,q,io,ms);return;}
 begin(r,us);
}
