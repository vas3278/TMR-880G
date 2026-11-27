#include "scheduler.h"
#include <string.h>
#define SETTLE_US 10000u
#define WINDOW_US 10000u
#define SAMPLE_US 1000u
#define WATCHDOG_US 30000u
void tr_sched_init(TrScheduler *r){memset(r,0,sizeof *r);r->slot=-1;}
static void stop(TrScheduler *r,TrSquelch q[3],const TrRxIO *io,uint32_t ms){io->mute(io->ctx,true);if(r->slot>=0)tr_sq_leave(&q[r->slot],ms);r->slot=-1;r->phase=TR_IDLE;}
static void begin(TrScheduler *r,uint32_t us){tr_window_begin(&r->window,r->hz[r->slot],us);r->next=us;r->previous=0;}
void tr_sched_tick(TrScheduler *r,TrState *s,TrSquelch q[3],const TrRxIO *io,uint32_t us,uint32_t ms,int monitor,bool tx_request){
 for(unsigned i=0;i<3;i++){
  TrSlot *v=&s->slot[i];unsigned m=v->mode;TrProfile *p=&v->profile[m];unsigned ch=m<3?v->channel[m]:0;
  if(r->hz[i]!=p->rx_hz||r->mode[i]!=m||r->channel[i]!=ch||r->mod[i]!=tr_mod(v)){if(r->slot==(int)i)stop(r,q,io,ms);tr_sq_reset(&q[i]);tr_detector_reset(&r->detector[i],p->rx_hz);r->hz[i]=p->rx_hz;r->mode[i]=m;r->channel[i]=ch;r->mod[i]=tr_mod(v);}
  if(!v->rx_enabled){if(r->slot==(int)i&&monitor!=(int)i)stop(r,q,io,ms);tr_sq_disable(&q[i],ms);}tr_sq_expire(&q[i],ms);
 }
 if(tx_request||s->tx_owner>=0){if(r->slot>=0)stop(r,q,io,ms);return;}
 if(monitor<0||monitor>=3||!tr_rx_frequency_valid(r->hz[monitor]))monitor=-1;
 /* SQL=0 opens the selected enabled receiver, not an arbitrary scanned slot. */
 if(monitor<0&&s->sql_level==0&&s->selected<3&&s->slot[s->selected].rx_enabled&&tr_rx_frequency_valid(r->hz[s->selected]))monitor=s->selected;
 if(r->slot>=0&&((monitor>=0&&(r->slot!=monitor||r->phase==TR_ACTIVE||r->phase==TR_PROBE))||(monitor<0&&r->phase==TR_MONITOR)))stop(r,q,io,ms);
 if(r->slot<0){int i=monitor;if(i<0){for(unsigned n=0;n<3;n++){i=tr_next_rx(s);if(i<0||tr_rx_frequency_valid(r->hz[i]))break;i=-1;}}if(i<0)return;io->mute(io->ctx,true);if(!io->tune(io->ctx,r->hz[i],r->mod[i]))return;r->slot=i;r->phase=TR_SETTLE;r->since=us;return;}
 if(r->phase==TR_SETTLE){if(us-r->since<(uint32_t)(s->syl?s->syl_settle_ms:s->settle_ms)*1000u)return;if(monitor>=0){r->phase=TR_MONITOR;io->mute(io->ctx,false);return;}r->phase=TR_PROBE;r->last_good=us;begin(r,us);}
 if(r->phase==TR_MONITOR)return;
 int i=r->slot;TrSquelch *a=&q[i];TrDetector *d=&r->detector[i];
 if(us-r->last_good>=WATCHDOG_US){stop(r,q,io,ms);return;}
 if((int32_t)(us-r->next)>=0){TrProbeSample p;r->next=us+SAMPLE_US;if(io->sample(io->ctx,&p)&&tr_window_add(&r->window,p,us,&r->previous)){r->last_good=us;uint8_t strength=0;if(io->carrier&&io->carrier(io->ctx,&p,&strength)){a->signal=true;a->last_signal_ms=ms;a->strength=strength;}}}
 if(us-r->window.start<(uint32_t)(s->syl?s->syl_window_ms:s->window_ms)*1000u)return;
 bool valid=r->window.count>=5&&tr_detector_push(d,&r->window,false);
 unsigned level=s->sql_level;
 /* SQL zero bypasses scoring, but never the sample watchdog. */
 bool pass=valid&&(level==0||tr_detector_open(d,s->syl,level,us));
 if(pass){a->hang=false;if(r->phase!=TR_ACTIVE){a->open=true;r->phase=TR_ACTIVE;io->mute(io->ctx,false);}}
 else if(r->phase==TR_ACTIVE){if(!a->hang){a->hang=true;a->hang_since=ms;}if(ms-a->hang_since>= (s->syl?s->syl_hang_ms:s->auto_hang_ms)){stop(r,q,io,ms);return;}}
 else {stop(r,q,io,ms);return;}
 begin(r,us);
}
