#include "runtime.h"
#include <string.h>
void tr_runtime_init(TrRuntime *r){memset(r,0,sizeof *r);tr_sched_init(&r->rx);tr_controls_init(&r->keys);r->monitor=-1;tr_ptt_init(&r->ptt);tr_ptt_input_init(&r->input);tr_tx_init(&r->tx);}
void tr_runtime_view(TrRuntime *r,const TrState *s,uint32_t ms,unsigned battery,TrDisplayView *v){tr_display_view(v,s,r->q,ms,(r->rx.phase==TR_ACTIVE||r->rx.phase==TR_MONITOR||r->rx.phase==TR_ZERO)?r->rx.slot:-1,r->tx.phase==TX_ACTIVE?r->tx.owner:-1,battery);v->diagnostic=r->keys.diagnostic;unsigned j=s->selected;v->diag_raw=r->rx.diag_raw[j];v->diag_count=r->rx.detector[j].history.count;tr_window_cum(&r->rx.detector[j].history,s->norm_gain,s->norm_offset,v->diag_cum);v->diag_seq=r->rx.diag_seq[j];v->diag_age=ms-r->rx.diag_ms[j];v->diag_valid=v->diag_seq!=0&&v->diag_age<1000&&s->slot[j].rx_enabled&&r->tx.phase==TX_RX;v->diag_phase=r->rx.slot==(int)j?r->rx.phase:TR_IDLE;v->norm_item=r->keys.norm_item;memcpy(v->norm_gain,s->norm_gain,sizeof v->norm_gain);memcpy(v->norm_offset,s->norm_offset,sizeof v->norm_offset);v->edit=r->keys.edit;v->n=r->keys.n;v->digits=r->keys.digits;v->locked=r->keys.locked;v->notice=ms-r->notice_since<1500u?r->notice:0;v->menu=r->keys.menu;v->submenu=r->keys.submenu;v->default_power=s->default_power;v->syl_settle_ms=s->syl_settle_ms;v->syl_window_ms=s->syl_window_ms;v->step_hz=s->slot[0].step_hz;v->settle_ms=s->settle_ms;v->window_ms=s->window_ms;v->auto_hang_ms=s->auto_hang_ms;v->syl_hang_ms=s->syl_hang_ms;v->tot_s=s->tot_s;}

TrEvent tr_runtime_tick_tx(TrRuntime *r,TrState *s,const TrRxIO *rx,const TrTxIO *tx,uint32_t us,uint32_t ms,TrKey key,uint8_t raw,bool inhibit){
 uint8_t mask=tr_ptt_input_tick(&r->input,raw,ms);
 /* Do not rearm after an RF fault or release until all physical PTT
  * inputs have been released. A fault never authorizes a new key-down. */
 bool blocked=inhibit||raw>7||(mask==0 && raw!=0 && r->ptt.owner>=0)||(r->tx.phase==TX_FAULT && raw!=0);
 /* A zero filtered mask is not a release if a physical key is down.
  * Preserve initial debounce when already armed, but never rearm here. */
 int request;
 if(mask==0 && raw!=0 && !blocked)request=-1;
 else request=tr_ptt_tick(&r->ptt,&r->keys,s,mask,blocked);
 bool busy=raw!=0||mask!=0||request>=0||r->tx.phase!=TX_RX;
 if(busy){r->monitor=-1;r->keys.held=KNONE;r->keys.fired=true;r->key_release_required=true;}
 tr_sched_tick(&r->rx,s,r->q,rx,us,ms,r->monitor,busy);
 r->tx.tot_s=s->tot_s;
 tr_tx_tick(&r->tx,tx,request,s->power,inhibit||raw>7,ms);
 if(r->tx.phase==TX_FAULT){tr_ptt_tick(&r->ptt,&r->keys,s,0xff,true);}
 if(busy)return EV_NONE;
 if(r->key_release_required){
  if(key==KNONE)r->key_release_required=false;
  return EV_NONE;
 }
 unsigned selected=s->selected;
 bool adjust=!r->keys.menu&&!r->keys.edit&&(r->keys.held==K7||r->keys.held==K9)&&(r->rx.phase==TR_ACTIVE||r->rx.phase==TR_ZERO);
 if(adjust)s->selected=r->rx.slot;
 TrEvent ev=tr_controls_tick(&r->keys,s,key,ms);
 if(adjust)s->selected=selected;
 if(ev==EV_ERROR){r->notice=2;r->notice_since=ms;}
 if(ev==EV_MON_ON)r->monitor=s->selected;
 if(ev==EV_MON_OFF||key!=K0)r->monitor=-1;
 return ev;
}
