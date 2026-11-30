#include "scheduler.h"
#include <string.h>
#define SETTLE_US 10000u
#define WINDOW_US 10000u
#define SAMPLE_US 1000u
#define WATCHDOG_US 30000u
static bool model_open(TrScheduler *r,unsigned i,unsigned level,bool syl,uint32_t us){
 unsigned n=r->window.count;
 TrModelBackground *bg=&r->background[i];
 r->trace_bg[0]=bg->r;r->trace_bg[1]=bg->n;r->trace_bg[2]=bg->k;
 float raw_n=(float)r->window.noise_sum/n,raw_g=(float)r->window.glitch_sum/n;
 static const uint8_t nl[10]={60,65,62,60,55,50,45,40,35,30},gl[10]={30,45,35,30,20,15,10,7,4,2};
 bool fm=r->mod[i]!=TR_AM;
 unsigned l=level>9?9:level;
 bool quality=raw_n<=nl[l]+(r->phase==TR_ACTIVE?5:0) && raw_g<=gl[l]+(r->phase==TR_ACTIVE?10:0);
 bool absolute=fm && quality;
 if(!bg->valid){
  if(absolute){bg->r=80.f;bg->n=75.f;bg->k=0.f;bg->valid=true;}
  else {
  if(fm && (raw_n<65.f || raw_g<50.f)){r->carrier_hits[i]=0;return false;}
  r->trace_flags|=2;
  float rr=0,nn=0,vv=0;
  for(unsigned j=0;j<n;j++){rr+=r->model_samples[j].r;nn+=r->model_samples[j].n;vv+=r->model_samples[j].v;}
  bg->r=rr/n;bg->n=fmaxf(nn/n,1);float ratio=vv/n/bg->n;bg->k=ratio*ratio;bg->valid=true;return false;
  }
 }
 TrFastFeatures f;
 if(!tr_model_features(r->model_samples,n,bg,r->model_scratch,&f))return false;
 r->trace_flags|=4;r->trace_features=f;
 /* Raw-unit carrier score: RSSI dominates, noise/glitch only support it. */
 float noise=(float)r->window.noise_sum/n;
 float rr=(float)r->window.rssi_sum/n;
 float dt=r->model_time[i]?(us-r->model_time[i])*1e-6f:.075f;
 r->model_time[i]=us;
 float score=f.r/8.f+fmaxf(0.f,f.n)*.25f+fmaxf(0.f,70.f-f.g)/100.f;
 float decay=fmaxf(0.f,1.f-dt/.35f);
 float e=fmaxf(0.f,r->exp_acc[i]*decay+fminf(score,8.f)-1.5f);
 r->exp_acc[i]=fminf(e,12.f);
 bool candidate=absolute || ((!fm || quality) && (f.r>= (r->phase==TR_ACTIVE?5.f:8.f+2.f*level) && e>= (r->phase==TR_ACTIVE?1.f:1.5f+.5f*level)));
 if(!candidate)r->carrier_hits[i]=0;
 else if(r->carrier_hits[i]<2)r->carrier_hits[i]++;
 bool carrier=candidate && (!fm || r->carrier_hits[i]>=2);
 if(!candidate && (!fm || (raw_n>=65.f && raw_g>=50.f)) && e<.5f && fabsf(f.r)<8.f){bg->r+=.025f*f.r;bg->n+=.025f*(noise-bg->n);}
 bool speech=false;
 if(r->af_available && r->af_samples && carrier){
  unsigned af=r->af_total/r->af_samples, rs=(unsigned)rr;
  unsigned delta=af>r->speech_prev[i]?af-r->speech_prev[i]:r->speech_prev[i]-af;
  unsigned dr=rs>r->speech_rssi[i]?rs-r->speech_rssi[i]:r->speech_rssi[i]-rs;
  unsigned threshold=level+1u;
  if(!r->speech_valid[i] || us-r->speech_time[i]>700000u || dr>4u)r->speech_hits[i]=0;
  else if(delta>=threshold || (unsigned)(r->af_hi-r->af_lo)>=threshold){
   if(r->speech_hits[i]>=2 && (int32_t)(r->speech_until[i]-us)<=0)r->speech_hits[i]=0;
   if(r->speech_hits[i]<2)r->speech_hits[i]++;
   if(r->speech_hits[i]>=2)r->speech_until[i]=us+800000u;
  }
  r->speech_valid[i]=true;r->speech_prev[i]=af;r->speech_rssi[i]=rs;r->speech_time[i]=us;
  speech=r->speech_hits[i]>=2 && (int32_t)(r->speech_until[i]-us)>0;
 }else {r->speech_valid[i]=false;r->speech_hits[i]=0;r->speech_until[i]=0;}
 r->trace_flags|=(carrier?8:0)|(speech?16:0);r->trace_acc=r->exp_acc[i];
 return carrier && (!syl || speech || !r->af_available);
}
void tr_sched_init(TrScheduler *r){memset(r,0,sizeof *r);r->slot=-1;}
static void clear_history(TrScheduler *r,TrSquelch q[3],bool keep_env){
 for(unsigned i=0;i<3;i++){
  TrEnvironment env=r->detector[i].env;
  tr_detector_reset(&r->detector[i],r->hz[i]);
  if(keep_env)r->detector[i].env=env;
  else r->background[i].valid=false;
  tr_slow7_reset(&r->slow[i]);r->carrier_hits[i]=0;r->exp_acc[i]=0;r->model_time[i]=0;r->speech_valid[i]=false;r->speech_hits[i]=0;r->speech_until[i]=0;
  q[i].signal=false;q[i].strength=0;q[i].pending=false;
  if(!keep_env)q[i].floor_valid=false;
  r->diag_seq[i]=0;
 }
 r->scanned=0;r->zero_pending=false;r->history_dirty=false;
}
static void stop(TrScheduler *r,TrSquelch q[3],const TrRxIO *io,uint32_t ms){if(r->phase==TR_ACTIVE||r->phase==TR_MONITOR||r->phase==TR_ZERO)r->history_dirty=true;io->mute(io->ctx,true);if(r->slot>=0){r->carrier_hits[r->slot]=0;tr_sq_leave(&q[r->slot],ms);}r->slot=-1;r->phase=TR_IDLE;r->zero_pending=false;r->tone_wait=false;}
static void begin(TrScheduler *r,uint32_t us){tr_window_begin(&r->window,r->hz[r->slot],us);r->next=us;r->previous=0;r->af_total=0;r->af_samples=0;r->af_lo=127;r->af_hi=0;}
void tr_sched_tick(TrScheduler *r,TrState *s,TrSquelch q[3],const TrRxIO *io,uint32_t us,uint32_t ms,int monitor,bool tx_request){
 if(!r->norm_valid||memcmp(r->norm_gain,s->norm_gain,sizeof r->norm_gain)||memcmp(r->norm_offset,s->norm_offset,sizeof r->norm_offset)){
  if(r->slot>=0)stop(r,q,io,ms);
  clear_history(r,q,false);
  memcpy(r->norm_gain,s->norm_gain,sizeof r->norm_gain);
  memcpy(r->norm_offset,s->norm_offset,sizeof r->norm_offset);
  r->norm_valid=true;
 }
 for(unsigned i=0;i<3;i++){
  TrSlot *v=&s->slot[i];unsigned m=v->mode;TrProfile *p=&v->profile[m];unsigned ch=m<3?v->channel[m]:m==TR_MEMORY?v->user_index:0;unsigned type=m==TR_MEMORY?v->user.rx_type:0,code=m==TR_MEMORY?v->user.rx_code:0;
  if(r->tone_type[i]!=type||r->tone_code[i]!=code||r->hz[i]!=p->rx_hz||r->mode[i]!=m||r->channel[i]!=ch||r->mod[i]!=tr_mod(v)){if(r->slot==(int)i)stop(r,q,io,ms);tr_sq_reset(&q[i]);tr_detector_reset(&r->detector[i],p->rx_hz);r->background[i].valid=false;tr_slow7_reset(&r->slow[i]);r->carrier_hits[i]=0;r->exp_acc[i]=0;r->model_time[i]=0;r->speech_valid[i]=false;r->speech_hits[i]=0;r->speech_until[i]=0;r->diag_seq[i]=0;r->tone_blocked[i]=false;r->tone_retry[i]=0;r->received_type[i]=0;r->received_code[i]=0;r->received_ms[i]=0;r->tone_type[i]=type;r->tone_code[i]=code;r->hz[i]=p->rx_hz;r->mode[i]=m;r->channel[i]=ch;r->mod[i]=tr_mod(v);}
  if(!v->rx_enabled){if(r->slot==(int)i&&monitor!=(int)i)stop(r,q,io,ms);tr_sq_disable(&q[i],ms);}tr_sq_expire(&q[i],ms);
 }
 if(tx_request||s->tx_owner>=0){r->history_dirty=true;if(r->slot>=0)stop(r,q,io,ms);return;}
 if(monitor<0||monitor>=3||!tr_rx_frequency_valid(r->hz[monitor]))monitor=-1;
 if(r->slot>=0&&r->level!=s->slot[r->slot].sql){stop(r,q,io,ms);r->scanned=0;r->zero_pending=false;}
 if(r->phase==TR_ZERO&&monitor<0){unsigned z=s->syl?s->syl_zero_s:s->auto_zero_s;if(z&&us-r->since>=z*1000000u){stop(r,q,io,ms);r->scanned=0;r->zero_pending=false;}}
 if(r->slot>=0&&((monitor>=0&&(r->slot!=monitor||r->phase==TR_ACTIVE||r->phase==TR_PROBE||r->phase==TR_ZERO))||(monitor<0&&r->phase==TR_MONITOR)))stop(r,q,io,ms);
 if(r->slot<0&&monitor<0&&r->history_dirty)clear_history(r,q,true);
 if(r->slot<0){int i=monitor;if(i<0){unsigned enabled=0;for(unsigned j=0;j<3;j++)if(s->slot[j].rx_enabled&&tr_rx_frequency_valid(r->hz[j]))enabled|=1u<<j;if(enabled&&(r->scanned&enabled)==enabled){r->scanned=0;for(unsigned j=0;j<3;j++){unsigned k=(r->zero_cursor+j)%3;if((enabled&(1u<<k))&&!s->slot[k].sql){i=k;r->zero_cursor=(k+1)%3;r->zero_pending=true;break;}}}}if(i<0){for(unsigned n=0;n<3;n++){i=tr_next_rx(s);if(i<0||tr_rx_frequency_valid(r->hz[i]))break;i=-1;}}if(i<0)return;io->mute(io->ctx,true);r->slot=i;r->tone_match=false;r->tone_wait=false;if(!io->tune(io->ctx,r->hz[i],r->mod[i])){r->slot=-1;return;}r->level=s->slot[i].sql;r->phase=TR_SETTLE;r->since=us;return;}
 if(r->phase==TR_SETTLE){if(us-r->since<(uint32_t)(s->syl?s->syl_settle_ms:s->settle_ms)*1000u)return;if(monitor>=0){r->phase=TR_MONITOR;io->mute(io->ctx,false);return;}if(r->zero_pending&&!r->tone_type[r->slot]){r->zero_pending=false;r->phase=TR_ZERO;r->since=us;io->mute(io->ctx,false);return;}r->phase=TR_PROBE;r->last_good=us;begin(r,us);}
 if(r->phase==TR_MONITOR||r->phase==TR_ZERO){if((int32_t)(us-r->next)>=0){TrProbeSample p;r->next=us+SAMPLE_US;if(io->sample(io->ctx,&p)){r->diag_raw[r->slot]=p;r->diag_ms[r->slot]=ms;r->diag_seq[r->slot]++;}}return;}
 int i=r->slot;TrSquelch *a=&q[i];TrDetector *d=&r->detector[i];
 if(us-r->last_good>=WATCHDOG_US){stop(r,q,io,ms);return;}
 if((int32_t)(us-r->next)>=0){TrProbeSample p;r->next=us+SAMPLE_US;if(io->sample(io->ctx,&p)&&tr_window_add(&r->window,p,us,&r->previous)){if(r->af_available){unsigned af=r->af_current;r->af_total+=af;r->af_samples++;if(af<r->af_lo)r->af_lo=af;if(af>r->af_hi)r->af_hi=af;}r->model_samples[r->window.count-1]=tr_normalize(p,r->norm_gain,r->norm_offset);r->last_good=us;r->diag_raw[i]=p;r->diag_ms[i]=ms;r->diag_seq[i]++;uint8_t strength=0;if(io->carrier&&io->carrier(io->ctx,&p,&strength)){a->signal=true;a->last_signal_ms=ms;a->strength=strength;}}}
 if(r->tone_type[i]&&r->phase==TR_ACTIVE&&!r->tone_match){stop(r,q,io,ms);return;}
 if(r->tone_wait&&!r->tone_match&&us-r->tone_since>=150000u){r->tone_blocked[i]=true;r->tone_retry[i]=us+500000u;r->scanned|=1u<<i;stop(r,q,io,ms);return;}
 if(us-r->window.start<(uint32_t)(s->syl?s->syl_window_ms:s->window_ms)*1000u)return;
 bool valid=r->window.count>=5&&tr_detector_push(d,&r->window,false);
 unsigned level=s->slot[i].sql;
 /* SQL zero bypasses scoring, but never the sample watchdog. */
 r->trace_af_total=r->af_total;r->trace_af_samples=r->af_samples;r->trace_af_lo=r->af_samples?r->af_lo:0;r->trace_af_hi=r->af_hi;r->trace_af_last=r->af_current;
 r->trace_seq++;r->trace_slot=i;r->trace_count=r->window.count;r->trace_flags=valid?1:0;r->trace_features=(TrFastFeatures){0};r->trace_acc=0;
 bool pass=valid&&model_open(r,(unsigned)i,level?level:3,s->syl,us);
 if(!valid)r->carrier_hits[i]=0;
 /* Confirm a candidate on the same tuned channel, not a full scan later. */
 if(valid&&r->phase==TR_PROBE&&r->carrier_hits[i]==1){begin(r,us);return;}
 if(r->tone_type[i]){
  bool carrier=(r->trace_flags&8u)!=0;
  if(!r->tone_match){
   if(r->phase==TR_ACTIVE){stop(r,q,io,ms);return;}
   if(!carrier&&r->tone_blocked[i]&&(int32_t)(us-r->tone_retry[i])>=0){r->tone_blocked[i]=false;r->tone_retry[i]=0;}
   if(pass&&!r->tone_wait&&(!r->tone_blocked[i]||(int32_t)(us-r->tone_retry[i])>=0)){r->tone_wait=true;r->tone_since=us;}
   if(r->tone_wait&&carrier&&us-r->tone_since<150000u){begin(r,us);return;}
   if(r->tone_wait){r->tone_blocked[i]=true;r->tone_retry[i]=us+500000u;}
   pass=false;
  }else {r->tone_blocked[i]=false;r->tone_wait=false;}
 }
 if(pass)r->trace_flags|=32;
 if(pass){a->hang=false;if(r->phase!=TR_ACTIVE){a->open=true;r->phase=TR_ACTIVE;io->mute(io->ctx,false);}}
 else if(r->phase==TR_ACTIVE){if(!a->hang){a->hang=true;a->hang_since=ms;}if(ms-a->hang_since>= (s->syl?s->syl_hang_ms:s->auto_hang_ms)){stop(r,q,io,ms);return;}}
 else {r->scanned|=1u<<i;stop(r,q,io,ms);return;}
 begin(r,us);
}
