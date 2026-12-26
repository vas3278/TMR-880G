#include "runtime.h"
#include <string.h>
void tr_runtime_init(TrRuntime *r){memset(r,0,sizeof *r);tr_sched_init(&r->rx);tr_controls_init(&r->keys);r->monitor=-1;tr_ptt_init(&r->ptt);tr_ptt_input_init(&r->input);tr_tx_init(&r->tx);}
void tr_runtime_pause_reset(TrRuntime *r,uint32_t ms){
 TrSquelch history[TR_COUNT];
 struct {uint32_t hz;unsigned mode,channel;TrMod mod;uint8_t type,code;} id[TR_COUNT];
 for(unsigned i=0;i<TR_COUNT;i++){
  tr_sq_leave(&r->q[i],ms);history[i]=r->q[i];
  id[i].hz=r->rx.hz[i];id[i].mode=r->rx.mode[i];id[i].channel=r->rx.channel[i];id[i].mod=r->rx.mod[i];
  id[i].type=r->rx.tone_type[i];id[i].code=r->rx.tone_code[i];
 }
 tr_runtime_init(r);
 for(unsigned i=0;i<TR_COUNT;i++){
  r->q[i].history=history[i].history;r->q[i].last_rx_end_ms=history[i].last_rx_end_ms;
  r->q[i].last_signal_ms=history[i].last_signal_ms;
  /* Only identity is carried over: the first scheduler tick discards
     history if the channel has actually changed while paused. */
  r->rx.hz[i]=id[i].hz;r->rx.mode[i]=id[i].mode;r->rx.channel[i]=id[i].channel;r->rx.mod[i]=id[i].mod;
  r->rx.tone_type[i]=id[i].type;r->rx.tone_code[i]=id[i].code;
 }
}
void tr_runtime_view(TrRuntime *r,const TrState *s,uint32_t ms,unsigned battery,TrDisplayView *v){tr_display_view(v,s,r->q,ms,(r->rx.phase==TR_ACTIVE||r->rx.phase==TR_MONITOR||r->rx.phase==TR_ZERO)?r->rx.slot:-1,(r->tx.phase==TX_ACTIVE||r->tx.phase==TX_ROGER)?r->tx.owner:-1,battery);for(unsigned i=0;i<3;i++){/* RSSI display follows the latest RF sample independently of squelch. */
if(r->rx.diag_seq[i]&&ms-r->rx.diag_ms[i]<3000u&&v->row[i].enabled){unsigned raw=r->rx.diag_raw[i].rssi;v->row[i].strength=raw>300u?100u:raw<=100u?0u:(raw-100u)/2u;
 if(r->tx.phase==TX_RX&&r->rx.hz[i]==v->row[i].hz){v->row[i].rssi_raw=(uint16_t)raw;v->row[i].rssi_valid=true;}
 /* Provisional BK4819 conversion; independent of squelch scoring. */
 if(r->tx.phase==TX_RX&&raw>=95u&&raw<=214u&&r->rx.hz[i]==v->row[i].hz){v->row[i].dbm=(int16_t)tr_rssi_dbm(s->rssi_cal[tr_rssi_band(v->row[i].hz)],raw);v->row[i].dbm_valid=true;}}
else v->row[i].strength=0;
v->row[i].received_type=r->rx.received_type[i];v->row[i].received_code=r->rx.received_code[i];v->row[i].tone_pending=r->rx.tone_blocked[i]||(r->rx.slot==(int)i&&r->rx.tone_wait&&!r->rx.tone_match);}v->channel_open=r->keys.channel_open;v->channel_list=r->keys.channel_list;v->channel_delete=r->keys.channel_delete;v->channel_cursor=r->keys.channel_cursor;v->user_count=s->user_count;if(v->channel_cursor&&v->channel_cursor<=s->user_count)memcpy(v->list_name,s->users[v->channel_cursor-1].name,9);if(r->keys.menu==9){unsigned cur=v->channel_cursor?v->channel_cursor-1:0;unsigned top=cur>2?cur-2:0;v->list_top=top;for(unsigned i=0;i<3&&top+i<s->user_count;i++){memcpy(v->list_names[i],s->users[top+i].name,9);v->list_hz[i]=s->users[top+i].rx_hz;v->list_count++;}}v->channel_editor=r->keys.channel_editor;v->diagnostic=r->keys.diagnostic;v->station_control=r->keys.station_control;
#if TR_FEATURE_LEGACY
unsigned j=s->selected;v->diag_raw=r->rx.diag_raw[j];v->diag_count=r->rx.detector[j].history.count;if(s->diag_mode==TR_DIAG_LEGACY&&r->keys.diagnostic)tr_window_cum(&r->rx.detector[j].history,s->norm_gain,s->norm_offset,v->diag_cum);v->diag_seq=r->rx.diag_seq[j];v->diag_age=ms-r->rx.diag_ms[j];v->diag_valid=v->diag_seq!=0&&v->diag_age<1000&&s->slot[j].rx_enabled&&r->tx.phase==TX_RX;v->diag_phase=r->rx.slot==(int)j?r->rx.phase:TR_IDLE;
#endif
v->norm_item=r->keys.norm_item;v->sql_cal=s->sql_cal;v->edit=r->keys.edit;v->n=r->keys.n;v->digits=r->keys.digits;v->locked=r->keys.locked;v->notice=ms-r->notice_since<1500u?r->notice:0;v->menu=r->keys.menu;v->engineering=r->keys.engineering;v->engineering_warning=r->keys.engineering_warning;v->menu_top=r->keys.menu_top;v->submenu_top=r->keys.submenu_top;v->submenu=r->keys.submenu;v->menu_edit=r->keys.menu_edit;v->menu_value=r->keys.menu_value;v->menu_blink=(ms/350u)%2u;v->ants_phase=(ms/180u)%8u;v->default_power=s->default_power;v->syl_settle_ms=s->syl_settle_ms;v->syl_window_ms=s->syl_window_ms;v->step_hz=s->slot[0].step_hz;v->evidence=s->evidence;v->syl_evidence=s->syl_evidence;v->settle_ms=s->settle_ms;v->window_ms=s->window_ms;v->auto_hang_ms=s->auto_hang_ms;v->syl_hang_ms=s->syl_hang_ms;v->tot_s=s->tot_s;}

TrEvent tr_runtime_tick_tx(TrRuntime *r,TrState *s,const TrRxIO *rx,const TrTxIO *tx,uint32_t us,uint32_t ms,TrKey key,uint8_t raw,bool inhibit){
 if(raw!=0)tr_controls_cancel(&r->keys,s);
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
 if(r->tx.phase==TX_RX&&request>=0&&request<TR_COUNT)r->tx.roger_mode=s->slot[request].mode==TR_MEMORY?s->slot[request].user.roger:0;
 tr_tx_tick(&r->tx,tx,request,s->power,inhibit||raw>7||((r->tx.phase==TX_ACTIVE||r->tx.phase==TX_ROGER)&&request<0&&raw!=0),ms);

#if TR_FEATURE_TELEMETRY
 if(r->rx.windows_diag){uint8_t phase=r->tx.phase,owner=(uint8_t)(r->tx.owner+1);if(phase!=r->rx.wd_tx_phase||owner!=r->rx.wd_tx_owner){tr_wd_event(&r->rx.wd,us,owner?owner-1:255,WD_TX_PHASE_BASE+phase);r->rx.wd_tx_phase=phase;r->rx.wd_tx_owner=owner;}}
#endif
#if TR_FEATURE_LEGACY
 if(s->diag_mode==TR_DIAG_LEGACY && r->keys.diagnostic && r->tx.phase==TX_ACTIVE && r->tx.owner>=0 && r->tx.owner<TR_COUNT)s->selected=(uint8_t)r->tx.owner;

#endif
 if(r->tx.phase==TX_FAULT){tr_ptt_tick(&r->ptt,&r->keys,s,0xff,true);}
 if(busy)return EV_NONE;
 if(r->key_release_required){
  if(key==KNONE)r->key_release_required=false;
  return EV_NONE;
 }
 unsigned selected=s->selected;
 bool adjust=!r->keys.station_control&&!r->keys.channel_open&&!r->keys.menu&&!r->keys.edit&&(r->keys.held==K7||r->keys.held==K9)&&(r->rx.phase==TR_ACTIVE||r->rx.phase==TR_ZERO);
 if(adjust)s->selected=r->rx.slot;
 TrEvent ev=tr_controls_tick(&r->keys,s,key,ms);
 if(adjust)s->selected=selected;
 if(ev==EV_ERROR){r->notice=2;r->notice_since=ms;}
 if(ev==EV_MON_ON)r->monitor=s->selected;
 if(ev==EV_MON_OFF||key!=K0)r->monitor=-1;
 return ev;
}
