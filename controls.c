#include "controls.h"
#include "menu.h"
#include <string.h>
void tr_controls_init(TrControls *c){memset(c,0,sizeof *c);c->held=KNONE;}
static void begin_station(TrControls *c,TrState *s){
 c->original_slot=s->slot[s->selected];c->original_index=s->selected;c->original_valid=true;c->station_control=true;
}
static void finish_edit(TrControls *c){
 c->original_valid=false;c->station_control=false;c->edit=0;c->n=0;c->digits=0;c->refresh_requested=true;
}
void tr_controls_cancel(TrControls *c,TrState *s){
 if(!c->station_control&&!c->edit&&!c->original_valid)return;
 if(c->original_valid){
  TrSlot *v=&s->slot[c->original_index];
  uint32_t step=v->step_hz;*v=c->original_slot;v->step_hz=step;
 }
 finish_edit(c);
}
static bool commit_frequency(TrControls *c,TrState *s){
 if(c->n<3||c->n>8)return false;
 uint32_t hz=c->digits; for(unsigned i=c->n;i<9;i++)hz*=10;
 if(!tr_direct_commit(s,hz))return false;
 finish_edit(c);return true;
}
int tr_controls_ptt_down(TrControls *c,TrState *s,unsigned slot){
 if(slot>=TR_COUNT||s->tx_owner>=0)return -1;
 c->channel_open=false;c->channel_list=false;c->channel_delete=false;c->menu=0;c->menu_edit=false;c->submenu=0;c->engineering=c->engineering_warning=false;
 tr_controls_cancel(c,s);
 c->fired=true; /* suppress pending key release action */
 return tr_ptt_down(s,slot);
}
static TrEvent action(TrControls *c,TrState *s,TrKey k,bool longpress){
 if(s->tx_owner>=0){tr_controls_cancel(c,s);return EV_NONE;}
 if(k==KF&&longpress){c->f_pending=false;c->locked=!c->locked;return EV_NONE;}
 if(c->locked)return EV_NONE;
 if(c->channel_open){
  TrChannelEditor *e=&c->channel_editor;
  if(k==KUP||k==KDOWN)tr_ce_arrow(e,k==KUP?1:-1);
  else if(!longpress){
   if(k<=K9)tr_ce_digit(e,k);
   else if(k==KM){
    if(e->item==7&&e->stage&&e->value){unsigned index=e->creating?s->user_count:c->channel_cursor-1;if(!tr_user_save(s,index,&e->draft))return EV_ERROR;c->channel_open=false;c->channel_list=false;c->channel_cursor=0;return EV_SAVE;}
    tr_ce_m(e);
   }else if(k==KEXIT){if(e->stage)tr_ce_exit(e);else c->channel_open=false;}
  }else if(k==KM&&e->item==0&&e->stage)tr_ce_commit(e);
  return EV_NONE;
 }
 if(c->menu==9){
  if(c->channel_delete){if(k==KEXIT&&!longpress)c->channel_delete=false;else if(k==KM&&!longpress){tr_user_delete(s,c->channel_cursor-1);c->channel_delete=false;c->channel_list=false;c->channel_cursor=0;return EV_SAVE;}return EV_NONE;}
  if(c->channel_list){
   if((k==KUP||k==KDOWN)&&s->user_count)c->channel_cursor=(c->channel_cursor-1+s->user_count+(k==KUP?-1:1))%s->user_count+1;
   else if(k==KEXIT&&!longpress)c->channel_list=false;
   else if(k==KM&&!longpress&&c->channel_cursor&&c->channel_cursor<=s->user_count){
    if(c->submenu==3)c->channel_delete=true;
    else{TrUserChannel *u=&s->users[c->channel_cursor-1];tr_ce_begin(&c->channel_editor,u->rx_hz,u->mod);c->channel_editor.draft=*u;c->channel_editor.creating=false;c->channel_open=true;}
   }return EV_NONE;
  }
  if(c->submenu){
   if(k==KUP||k==KDOWN)c->submenu=(c->submenu-1+3+(k==KUP?-1:1))%3+1;
   else if(k==KEXIT&&!longpress)c->submenu=0;
   else if(k==KM&&!longpress){if(c->submenu==1){if(s->user_count>=TR_USER_MAX)return EV_ERROR;TrSlot *v=&s->slot[s->selected];tr_ce_begin(&c->channel_editor,v->profile[v->mode].rx_hz,tr_mod(v));c->channel_open=true;}else if(s->user_count){c->channel_cursor=1;c->channel_list=true;}}
   return EV_NONE;
  }
  if(k==KM&&!longpress){c->submenu=1;return EV_NONE;}
 }
 if(c->menu){
  if(c->menu==TR_MENU_ENGINEERING&&k==KM&&!longpress){c->engineering=true;c->menu=TR_MENU_TYPE;c->menu_top=0;return EV_NONE;}
  if(c->engineering&&k==KEXIT&&!longpress&&!c->submenu&&!c->menu_edit){c->engineering=false;c->menu=TR_MENU_ENGINEERING;c->menu_top=0;return EV_NONE;}
  static const uint32_t steps[]={2500,5000,6250,10000,12500,25000,50000,100000};
  if(c->menu==TR_MENU_LED||c->menu==TR_MENU_DISPLAY){
   unsigned j=c->submenu;bool led=c->menu==TR_MENU_LED;unsigned count=3;
   if(k==KEXIT&&!longpress){if(c->menu_edit)c->menu_edit=false;else if(j)c->submenu=0;else c->menu=0;}
   else if(k==KM&&!longpress){
    if(!j)c->submenu=1;
    else if(!c->menu_edit){c->menu_value=led?(j==1?s->led_mode:j==2?s->led_pulse:s->led_cycle):(j==1?s->signal_light:j==2?s->light_time:s->language);c->menu_edit=true;}
    else{if(led){if(j==1)s->led_mode=c->menu_value;else if(j==2)s->led_pulse=c->menu_value;else s->led_cycle=c->menu_value;}
     else if(j==1)s->signal_light=c->menu_value!=0;else if(j==2)s->light_time=c->menu_value;else s->language=(uint8_t)c->menu_value;
     c->menu_edit=false;return EV_NONE;}
   }
   else if(k==KUP||k==KDOWN){if(c->menu_edit){
    int lo=led?(j==1?0:j==2?40:4):(j==2?5:0),hi=led?(j==1?2:j==2?120:12):(j==2?120:1),step=led?(j==2?10:1):(j==2?5:1);
    int n=c->menu_value+(k==KUP?step:-step);c->menu_value=n>hi?lo:n<lo?hi:n;
   }else if(j)c->submenu=(j-1+count+(k==KUP?-1:1))%count+1;
   else c->menu=tr_menu_move(c->menu,k==KUP?-1:1,false);}
   return EV_NONE;
  }
#if TR_FEATURE_TELEMETRY
  if(c->menu==10){if(k==KEXIT&&!longpress){if(c->menu_edit)c->menu_edit=false;else if(c->submenu)c->submenu=0;else c->menu=0;}else if(k==KM&&!longpress){if(!c->submenu)c->submenu=1;else if(!c->menu_edit){c->menu_value=c->submenu==1?(TR_FEATURE_LEGACY?s->diag_mode:s->diag_mode==TR_DIAG_WINDOWS):s->baud_index;c->menu_edit=true;}else{if(c->submenu==1){s->diag_mode=TR_FEATURE_LEGACY?(uint8_t)c->menu_value:(c->menu_value?TR_DIAG_WINDOWS:TR_DIAG_OFF);}else s->baud_index=c->menu_value;c->menu_edit=false;return EV_NONE;}}else if(k==KUP||k==KDOWN){if(c->menu_edit){int n=c->submenu==1?(TR_FEATURE_LEGACY?4:2):7;c->menu_value=(c->menu_value+n+(k==KUP?1:-1))%n;}else if(c->submenu)c->submenu=3-c->submenu;else c->menu=tr_menu_move(c->menu,k==KUP?-1:1,false);}return EV_NONE;}
#endif
  bool timing=c->menu==4||c->menu==5, syl=c->menu==5;
  uint16_t *p=0;
  int32_t value=0,lo=0,hi=0,step=1;
  if(timing && c->submenu==5){p=syl?&s->syl_evidence:&s->evidence;value=*p;lo=4;hi=16;}
  else if(timing && c->submenu){unsigned i=c->submenu;p=i==1?(syl?&s->syl_settle_ms:&s->settle_ms):i==2?(syl?&s->syl_window_ms:&s->window_ms):i==3?(syl?&s->syl_hang_ms:&s->auto_hang_ms):(syl?&s->syl_zero_s:&s->auto_zero_s);value=*p;step=i==3?25:1;lo=i==4?0:i==3?50:5;hi=i==4?60:i==3?1500:i==2?40:15;}
  else if(c->menu==8 && c->submenu){
   static const uint8_t lows[]={10,5,0,0,0,100,0,1,1,5,0,2,0},highs[]={80,60,20,20,20,200,20,30,30,60,30,16,1};
   unsigned j=c->submenu-1;if(j<13){value=tr_sql_cal_get(&s->sql_cal,j);lo=lows[j];hi=highs[j];step=j==5?5:1;}else if(j<19){unsigned b=(j-13)/2;bool off=(j-13)%2;value=off?s->rssi_cal[b].anchor:s->rssi_cal[b].slope;lo=off?-125:25;hi=off?-75:100;}else{lo=0;hi=1;}
  }
  else if(c->menu==1){value=s->sql_level;hi=9;}
  else if(c->menu==2){value=s->syl;hi=1;}
  else if(c->menu==3){while(value<7&&steps[value]!=s->slot[0].step_hz)value++;hi=7;}
  else if(c->menu==6){value=s->tot_s;lo=15;hi=180;step=15;}
  else if(c->menu==7){value=s->default_power;hi=2;}
  else if(c->menu==12){value=s->mic_level;hi=s->mic_max;}
  if(k==KEXIT&&!longpress){if(c->menu_edit)c->menu_edit=false;else if(c->submenu)c->submenu=0;else c->menu=0;return EV_NONE;}
  if(k==KM&&!longpress){
   if(!c->submenu && (timing||c->menu==8)){c->submenu=1;c->norm_item=0;return EV_NONE;}
   if(!c->menu_edit){c->menu_value=value;c->menu_edit=true;return EV_NONE;}
   value=c->menu_value;
   if(p)*p=(uint16_t)value;
   else if(c->menu==8){if(c->submenu==13){if(value)s->sql_cal=tr_sql_cal_default();}else if(c->submenu==20){if(value)for(unsigned i=0;i<3;i++)s->rssi_cal[i]=tr_rssi_default();}else if(c->submenu>=14){unsigned b=(c->submenu-14)/2;if(c->submenu%2)s->rssi_cal[b].anchor=(int8_t)value;else s->rssi_cal[b].slope=(uint8_t)value;}else if(!tr_sql_cal_set(&s->sql_cal,c->submenu-1,(unsigned)value))return EV_ERROR;}
   else if(c->menu==1)s->sql_level=value;
   else if(c->menu==2)s->syl=value;
   else if(c->menu==3)tr_set_step(s,steps[value]);
   else if(c->menu==6)s->tot_s=value;
   else if(c->menu==7)s->power=s->default_power=(TrPower)value;
   else if(c->menu==12)s->mic_level=(uint8_t)value;
   c->menu_edit=false;return EV_NONE;
  }
  if(k==KUP||k==KDOWN){int d=k==KUP?-1:1;
   if(c->menu_edit){int32_t n=c->menu_value-d*step;if(n>=lo&&n<=hi)c->menu_value=n;}
   else if(c->submenu){if(c->menu==8){c->submenu=(c->submenu+19+d)%20+1;}else c->submenu=(c->submenu+4+d)%5+1;}
   else c->menu=tr_menu_move(c->menu,d,c->engineering);
  }
  return EV_NONE;
 }
 TrSlot *v=&s->slot[s->selected];
 if(k==KM&&longpress){if(c->station_control||c->edit)return EV_NONE;c->menu=TR_MENU_CHANNELS;c->submenu=0;c->menu_edit=false;c->engineering=c->engineering_warning=false;return EV_MENU;}
 if(c->station_control&&!c->edit){
  if(k==KM||k==KEXIT){if(!longpress){if(k==KM)finish_edit(c);else tr_controls_cancel(c,s);}return EV_NONE;}
  if(k==KUP||k==KDOWN)return tr_tune(s,k==KUP?1:-1)?EV_NONE:EV_ERROR;
  if(k<=K9&&!longpress){c->edit=v->mode==TR_DIRECT?2:1;c->digits=k;c->n=1;return EV_NONE;}
  return EV_NONE;
 }
 if(c->edit){if(longpress)return EV_NONE; if(k<=K9){if(c->n<(c->edit==2?8:4)){c->digits=c->digits*10+(unsigned)k;c->n++;}return EV_NONE;} if(k==KEXIT){tr_controls_cancel(c,s);return EV_NONE;} if(k==KM){if(c->edit==1){if(!c->n)return EV_ERROR;if(v->mode==TR_MEMORY){if(!c->digits||!tr_user_select(s,s->selected,c->digits-1))return EV_ERROR;}else if(v->mode>=TR_DIRECT||!tr_channel_select(s,c->digits))return EV_ERROR;finish_edit(c);return EV_CHANNEL;} if(!commit_frequency(c,s))return EV_ERROR;}return EV_NONE;}
 if(k>=K1&&k<=K3)return EV_NONE;
 switch(k){case K4:if(!longpress)tr_cycle_mod(s);break;case K5:if(longpress){c->edit=2;c->digits=0;c->n=0;}else tr_mode_short(s);break;
 case KM:if(!longpress)begin_station(c,s);break;
 case KUP:tr_select(s,(s->selected+TR_COUNT-1)%TR_COUNT);break;case KDOWN:tr_select(s,(s->selected+1)%TR_COUNT);break;
 case K7:if(v->sql)v->sql--;break;case K9:if(v->sql<9)v->sql++;break;
 case K8:if(!longpress)s->syl=!s->syl;break;
 case K6:if(!longpress){s->power=(s->power+1)%3;return EV_POWER;}break;
 case KEXIT:if(longpress)return EV_SAVE;break;
 case KSTAR:if(longpress){for(unsigned i=0;i<3;i++)s->slot[i].rx_enabled=true;}else tr_toggle_rx(s);break;
 case K0:if(longpress)return EV_MON_ON;break;case KF:break;default:break;}
 return EV_NONE;
}
static void menu_scroll(TrControls *c){
 if(!c->menu){c->menu_top=c->submenu_top=0;return;}
 unsigned count=c->engineering?6:TR_MENU_ROOT_COUNT;
 unsigned i=tr_menu_index(c->menu,c->engineering?tr_menu_engineering:tr_menu_root,count);
 if(i<c->menu_top)c->menu_top=i;
 else if(i>=c->menu_top+4u)c->menu_top=i-3u;
 if(c->menu_top>count-4u)c->menu_top=count-4u;
 if(!c->submenu){c->submenu_top=0;return;}
 unsigned total=tr_menu_children(c->menu);
 i=c->submenu-1u;
 unsigned max=total>3?total-3:0;
 if(!i)c->submenu_top=0;
 else if(i==total-1)c->submenu_top=max;
 else if(i>c->submenu_top+1u)c->submenu_top=i-1u;
 else if(i<c->submenu_top+1u)c->submenu_top=i-1u;
 if(c->submenu_top>max)c->submenu_top=max;
}
static bool repeats(TrKey k){return k==KUP||k==KDOWN||k==K7||k==K9;}
TrEvent tr_controls_tick(TrControls *c,TrState *s,TrKey key,uint32_t now){
 if(c->station_control||c->edit){if(key!=KNONE)c->station_since=now;else if(now-c->station_since>=10000u)tr_controls_cancel(c,s);}
 if(c->f_pending && now-c->f_time>=350u){c->f_pending=false;if(!c->locked&&!c->menu&&!c->edit&&!c->channel_open)c->diagnostic=!c->diagnostic;}
 if(s->tx_owner>=0){c->f_pending=false;tr_controls_cancel(c,s);c->held=key;c->fired=true;return EV_NONE;}
 if(key!=c->held){
  TrKey old=c->held;bool fired=c->fired;TrEvent ev=EV_NONE;
  c->held=key;c->since=now;c->repeat=now;c->fired=false;
  if(old!=KNONE){
   if(old==K0&&fired&&!c->station_control)ev=EV_MON_OFF;
   else if(!fired){
    if(old==KF){if(c->f_pending){c->f_pending=false;ev=EV_LIGHT;}else{c->f_pending=true;c->f_time=now;}}
    else{c->f_pending=false;ev=action(c,s,old,false);menu_scroll(c);if(c->station_control||c->edit)c->station_since=now;}
   }
  }
  if(key==KM&&(c->station_control||c->edit)&&!c->locked&&!c->menu&&!c->channel_open&&!c->channel_list&&!c->channel_delete){
   c->fired=true;c->f_pending=false;TrEvent confirm=action(c,s,KM,false);menu_scroll(c);
   if(confirm==EV_ERROR||ev==EV_NONE)ev=confirm;
  }
  return ev;
 }
 if(key==KNONE)return EV_NONE;
 if(!c->fired && now-c->since>=600 && (!c->edit||key==KM) && !(c->station_control&&key<=K9)){c->fired=true;c->repeat=now;TrEvent ev=action(c,s,key,true);menu_scroll(c);if(c->station_control||c->edit)c->station_since=now;return ev;}
 if(c->fired&&repeats(key)&&now-c->repeat>=120){c->repeat=now;TrEvent ev=action(c,s,key,true);menu_scroll(c);return ev;}return EV_NONE;
}
