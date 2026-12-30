#include "controls.h"
#include "menu.h"
#include <string.h>
void tr_controls_init(TrControls *c){memset(c,0,sizeof *c);c->held=KNONE;
#ifdef RT_AIS_UNIFIED
 c->rx_mode=1;
#endif
}
void tr_controls_rx_mode(TrControls *c,unsigned mode){
 c->rx_mode=(uint8_t)mode;c->ais_only=mode==2;
 if(mode==2)c->ais_view=true;else if(mode==3)c->ais_view=false;
 c->f_pending=false;
}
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
 if(slot>=TR_COUNT||s->tx_owner>=0||c->ais_only)return -1;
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
  if(c->submenu&&tr_menu_field(c->menu,c->submenu)!=TR_MENU_STEP){
   if(k==KUP||k==KDOWN){unsigned n=tr_menu_children(c->menu);c->submenu=(c->submenu-1+n+(k==KUP?-1:1))%n+1;}
   else if(k==KEXIT&&!longpress)c->submenu=0;
   else if(k==KM&&!longpress){if(c->submenu==1){if(s->user_count>=TR_USER_MAX)return EV_ERROR;TrSlot *v=&s->slot[s->selected];tr_ce_begin(&c->channel_editor,v->profile[v->mode].rx_hz,tr_mod(v));c->channel_open=true;}else if(s->user_count){c->channel_cursor=1;c->channel_list=true;}}
   return EV_NONE;
  }
  if(!c->submenu&&k==KM&&!longpress){c->submenu=1;return EV_NONE;}
 }
 if(c->menu){
  if(c->menu==TR_MENU_ENGINEERING&&k==KM&&!longpress){c->engineering=true;c->menu=tr_menu_engineering[0];c->menu_top=0;return EV_NONE;}
  if(c->engineering&&k==KEXIT&&!longpress&&!c->submenu&&!c->menu_edit){
#ifdef RT_AIS_UNIFIED
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
   if(c->engineering==2){c->engineering=0;c->menu=TR_MENU_EXPERIMENTAL;c->menu_top=0;return EV_NONE;}
#endif
#endif
   c->engineering=0;c->menu=TR_MENU_ENGINEERING;c->menu_top=0;return EV_NONE;}
#ifdef RT_AIS_UNIFIED
  if(c->menu==TR_MENU_STATUS){
   if(k==KEXIT&&!longpress){c->menu=0;c->submenu=0;c->menu_edit=false;}
   else if(k==KM&&!longpress){if(!c->submenu){c->submenu=1;c->menu_value=0;}else if(c->submenu==1)c->menu_value=!c->menu_value;}
   else if(k==KUP||k==KDOWN){int d=k==KUP?-1:1;
    if(c->submenu)c->submenu=(uint8_t)((c->submenu-1u+TR_STATUS_PAGES+d)%TR_STATUS_PAGES+1u);
    else c->menu=tr_menu_move(c->menu,d,0);}
   return EV_NONE;
  }
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
  if(c->menu==TR_MENU_EXPERIMENTAL&&k==KM&&!longpress){c->engineering=2;c->menu=tr_menu_experimental[0];c->menu_top=0;return EV_NONE;}
#endif

#if TR_FEATURE_TELEMETRY
  if(c->menu==TR_MENU_UART&&c->engineering){
   unsigned j=c->submenu;
   if(k==KEXIT&&!longpress){
    if(c->menu_edit)c->menu_edit=false;
    else c->submenu=0;
   }else if(k==KM&&!longpress){
    if(!j)c->submenu=1;
    else if(!c->menu_edit){
     c->menu_value=j==1?s->baud_index:j==2?s->diag_mode==TR_DIAG_WINDOWS:s->ais_log;
     c->menu_edit=true;
    }else{
     if(j==1)s->baud_index=c->menu_value;
     else if(j==2)s->diag_mode=c->menu_value?TR_DIAG_WINDOWS:TR_DIAG_OFF;
     else s->ais_log=c->menu_value!=0;
     c->menu_edit=false;
    }
   }else if(k==KUP||k==KDOWN){
    int delta=k==KUP?-1:1;
    if(c->menu_edit){int n=j==1?7:2;c->menu_value=(c->menu_value+n-delta)%n;}
    else if(j)c->submenu=(j+2+delta)%3+1;
    else c->menu=tr_menu_move(c->menu,delta,c->engineering);
   }
   return EV_NONE;
  }
#endif
  if(c->menu==TR_MENU_AIR&&c->engineering){
   unsigned j=c->submenu;
   if(k==KEXIT&&!longpress){
    if(c->menu_edit){c->menu_edit=false;c->n=0;}
    else if(j)c->submenu=0;
   }else if(k==KM&&!longpress){
    if(!j)c->submenu=TR_AIR_START;
    else if(j==TR_AIR_START)return EV_AIR_START;
    else if(!c->menu_edit){c->menu_value=tr_air_get(&s->air,j);c->menu_edit=true;c->n=0;c->digits=0;}
    else{
     int32_t v=c->menu_value;
     if(c->n&&j==TR_AIR_FREQ){
      if(c->n<3)return EV_ERROR;
      for(unsigned i=c->n;i<9;i++)v*=10;
     }
     if(!tr_air_set(&s->air,j,v))return EV_ERROR;
     c->menu_edit=false;c->n=0;return EV_NONE;
    }
   }else if(c->menu_edit&&k<=K9&&!longpress){
    unsigned max=j==TR_AIR_FREQ?8u:5u;
    if(c->n<max){c->digits=c->n?c->digits*10u+k:k;c->n++;c->menu_value=(int32_t)c->digits;}
   }else if(k==KUP||k==KDOWN){
    if(c->menu_edit){
     if(c->n){c->menu_value=tr_air_get(&s->air,j);c->n=0;}
     int32_t step=j==TR_AIR_FREQ?1000:1,n=c->menu_value+(k==KUP?step:-step);
     if(n>=tr_air_min(j)&&n<=tr_air_max(j))c->menu_value=n;
    }else if(j)c->submenu=(j-1u+TR_AIR_LAST+(k==KUP?-1:1))%TR_AIR_LAST+1u;
    else c->menu=tr_menu_move(c->menu,k==KUP?-1:1,c->engineering);
   }
   return EV_NONE;
  }
#endif
  static const uint32_t steps[]={2500,5000,6250,10000,12500,25000,50000,100000};
#ifdef RT_AIS_LIVE
  if(c->menu==TR_MENU_AIS){
   unsigned j=tr_menu_setting_id(c->menu,c->submenu,c->engineering);
   if(k==KEXIT&&!longpress){if(c->menu_edit)c->menu_edit=false;else if(j)c->submenu=0;else c->menu=0;}
   else if(k==KM&&!longpress){
    if(!j)c->submenu=1;
    else if(!c->menu_edit){c->menu_value=tr_ais_live_setting(&s->ais,j);c->menu_edit=true;}
    else{if(!tr_ais_live_set(&s->ais,j,c->menu_value))return EV_ERROR;c->menu_edit=false;return EV_SAVE;}
   }else if(k==KUP||k==KDOWN){
    if(c->menu_edit){int hi=j==TR_AIS_LIVE_MENU_RX?TR_AIS_RX_SMART:j==TR_AIS_LIVE_MENU_SQL?9:j==TR_AIS_LIVE_MENU_GAIN?TR_AIS_GAIN_24:TR_AIS_RANGE_AUTO;
     int n=c->menu_value+(k==KUP?1:-1);c->menu_value=n>hi?0:n<0?hi:n;
    }else if(j){unsigned n=tr_menu_children_context(c->menu,c->engineering);c->submenu=(uint8_t)((c->submenu-1u+n+(k==KUP?-1:1))%n+1u);}
    else c->menu=tr_menu_move(c->menu,k==KUP?-1:1,c->engineering);
   }return EV_NONE;
  }
#else
  if(c->menu==TR_MENU_AIS){
   unsigned j=c->submenu;
   if(k==KEXIT&&!longpress){if(c->menu_edit)c->menu_edit=false;else if(j)c->submenu=0;else c->menu=0;}
   else if(k==KM&&!longpress){if(!j)c->submenu=1;else if(!c->menu_edit){c->menu_value=tr_ais_setting(&s->ais,j);c->menu_edit=true;}else{if(!tr_ais_set(&s->ais,j,c->menu_value))return EV_ERROR;c->menu_edit=false;}}
   else if(k==KUP||k==KDOWN){if(c->menu_edit){int lo=0,hi=1;if(j==TR_AIS_MENU_NOISE)hi=127;else if(j>=TR_AIS_MENU_TAP0&&j<=TR_AIS_MENU_TAP4){lo=-1000;hi=1000;}int n=c->menu_value+(k==KUP?1:-1);c->menu_value=n>hi?lo:n<lo?hi:n;}else if(j)c->submenu=(uint8_t)((j-1u+TR_AIS_MENU_RESET+(k==KUP?-1:1))%TR_AIS_MENU_RESET+1u);else c->menu=tr_menu_move(c->menu,k==KUP?-1:1,false);}
   return EV_NONE;
  }
#endif
  if(c->menu==TR_MENU_LED||c->menu==TR_MENU_DISPLAY){
   unsigned j=c->submenu;bool led=c->menu==TR_MENU_LED;unsigned count=3;
   if(k==KEXIT&&!longpress){if(c->menu_edit)c->menu_edit=false;else if(j)c->submenu=0;else c->menu=0;}
   else if(k==KM&&!longpress){
    if(!j)c->submenu=1;
    else if(!c->menu_edit){c->menu_value=led?(j==1?s->led_mode:j==2?s->led_pulse:s->led_cycle):(j==1?s->signal_light:j==2?s->light_time:s->language);c->menu_edit=true;}
    else{if(led){if(j==1)s->led_mode=c->menu_value;else if(j==2)s->led_pulse=c->menu_value;else s->led_cycle=c->menu_value;}
     else if(j==1)s->signal_light=c->menu_value!=0;else if(j==2)s->light_time=(uint16_t)c->menu_value;else s->language=(uint8_t)c->menu_value;
     c->menu_edit=false;return EV_NONE;}
   }
   else if(k==KUP||k==KDOWN){if(c->menu_edit){
    int lo=led?(j==1?0:j==2?40:4):(j==2?(int)TR_LIGHT_MIN_S:0),hi=led?(j==1?2:j==2?120:12):(j==2?(int)TR_LIGHT_MAX_S:1),step=led?(j==2?10:1):(j==2?(int)TR_LIGHT_STEP_S:1);
    int n=c->menu_value+(k==KUP?step:-step);c->menu_value=n>hi?lo:n<lo?hi:n;
   }else if(j)c->submenu=(j-1+count+(k==KUP?-1:1))%count+1;
   else c->menu=tr_menu_move(c->menu,k==KUP?-1:1,false);}
   return EV_NONE;
  }
#if TR_FEATURE_TELEMETRY
  if(c->menu==10){if(k==KEXIT&&!longpress){if(c->menu_edit)c->menu_edit=false;else if(c->submenu)c->submenu=0;else c->menu=0;}else if(k==KM&&!longpress){if(!c->submenu)c->submenu=1;else if(!c->menu_edit){c->menu_value=c->submenu==1?(TR_FEATURE_LEGACY?s->diag_mode:s->diag_mode==TR_DIAG_WINDOWS):s->baud_index;c->menu_edit=true;}else{if(c->submenu==1){s->diag_mode=TR_FEATURE_LEGACY?(uint8_t)c->menu_value:(c->menu_value?TR_DIAG_WINDOWS:TR_DIAG_OFF);}else s->baud_index=c->menu_value;c->menu_edit=false;return EV_NONE;}}else if(k==KUP||k==KDOWN){if(c->menu_edit){int n=c->submenu==1?(TR_FEATURE_LEGACY?4:2):7;c->menu_value=(c->menu_value+n+(k==KUP?1:-1))%n;}else if(c->submenu)c->submenu=3-c->submenu;else c->menu=tr_menu_move(c->menu,k==KUP?-1:1,c->engineering);}return EV_NONE;}
#endif
  unsigned field=tr_menu_field(c->menu,c->submenu);
  bool timing=c->menu==4||c->menu==5, syl=c->menu==5;
  unsigned timing_sub=tr_menu_setting_id(c->menu,c->submenu,c->engineering);
  uint16_t *p=0;
  int32_t value=0,lo=0,hi=0,step=1;
  if(timing && timing_sub==5){p=syl?&s->syl_evidence:&s->evidence;value=*p;lo=4;hi=16;}
  else if(timing && c->submenu){unsigned i=timing_sub;p=i==1?(syl?&s->syl_settle_ms:&s->settle_ms):i==2?(syl?&s->syl_window_ms:&s->window_ms):i==3?(syl?&s->syl_hang_ms:&s->auto_hang_ms):(syl?&s->syl_zero_s:&s->auto_zero_s);value=*p;step=i==3?25:1;lo=i==4?0:i==3?50:5;hi=i==4?60:i==3?1500:i==2?40:15;}
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
  else if(c->menu==8 && c->submenu){
   static const uint8_t lows[]={10,5,0,0,0,100,0,1,1,5,0,2,0},highs[]={80,60,20,20,20,200,20,30,30,60,30,16,1};
   unsigned j=c->submenu-1;if(j<13){value=tr_sql_cal_get(&s->sql_cal,j);lo=lows[j];hi=highs[j];step=j==5?5:1;}else if(j<19){unsigned b=(j-13)/2;bool off=(j-13)%2;value=off?s->rssi_cal[b].anchor:s->rssi_cal[b].slope;lo=off?-125:25;hi=off?-75:100;}else{lo=0;hi=1;}
  }
#endif
  else if(c->menu==TR_MENU_SQL){if(c->submenu==TR_SQL_MENU_MODE){value=s->syl;hi=1;}
   else if(c->submenu==TR_SQL_MENU_DAC){value=s->rx_dac_gain;hi=TR_RX_DAC_MAX;}
   else{value=s->sql_level;hi=9;}}
  else if(c->menu==2){value=s->syl;hi=1;}
  else if(field==TR_MENU_STEP){while(value<7&&steps[value]!=s->slot[0].step_hz)value++;hi=7;}
  else if(field==TR_MENU_TOT){value=s->tot_s;lo=15;hi=180;step=15;}
  else if(field==TR_MENU_POWER){value=s->default_power;hi=2;}
  else if(field==TR_MENU_MIC){value=s->mic_level;hi=s->mic_max;}
#ifdef RT_AIS_UNIFIED
  if(c->menu==TR_MENU_SETTLE){p=&s->settle_ms;value=*p;lo=TR_RX_DEFAULT_SETTLE_MS;hi=15;}
#endif
  if(k==KEXIT&&!longpress){if(c->menu_edit)c->menu_edit=false;else if(c->submenu)c->submenu=0;else c->menu=0;return EV_NONE;}
  if(k==KM&&!longpress){
   if(!c->submenu && (timing||c->menu==TR_MENU_CAL||c->menu==TR_MENU_SQL||c->menu==TR_MENU_TX)){c->submenu=1;c->norm_item=0;return EV_NONE;}
   if(!c->menu_edit){c->menu_value=value;c->menu_edit=true;return EV_NONE;}
   value=c->menu_value;
   if(p){*p=(uint16_t)value;
#ifdef RT_AIS_UNIFIED
    if(c->menu==TR_MENU_SETTLE)s->syl_settle_ms=s->settle_ms;
#endif
   }
#if TR_FEATURE_TELEMETRY || !defined(RT_AIS_UNIFIED)
   else if(c->menu==8){if(c->submenu==13){if(value)s->sql_cal=tr_sql_cal_default();}else if(c->submenu==20){if(value)for(unsigned i=0;i<3;i++)s->rssi_cal[i]=tr_rssi_default();}else if(c->submenu>=14){unsigned b=(c->submenu-14)/2;if(c->submenu%2)s->rssi_cal[b].anchor=(int8_t)value;else s->rssi_cal[b].slope=(uint8_t)value;}else if(!tr_sql_cal_set(&s->sql_cal,c->submenu-1,(unsigned)value))return EV_ERROR;}
#endif
   else if(c->menu==TR_MENU_SQL){if(c->submenu==TR_SQL_MENU_MODE)s->syl=value!=0;
    else if(c->submenu==TR_SQL_MENU_DAC){s->rx_dac_gain=(uint8_t)value;c->menu_edit=false;return EV_SAVE;}
    else s->sql_level=(uint8_t)value;}
   else if(c->menu==2)s->syl=value;
   else if(field==TR_MENU_STEP)tr_set_step(s,steps[value]);
   else if(field==TR_MENU_TOT)s->tot_s=value;
   else if(field==TR_MENU_POWER)s->power=s->default_power=(TrPower)value;
   else if(field==TR_MENU_MIC)s->mic_level=(uint8_t)value;
   c->menu_edit=false;return EV_NONE;
  }
  if(k==KUP||k==KDOWN){int d=k==KUP?-1:1;
   if(c->menu_edit){int32_t n=c->menu_value-d*step;if(n>=lo&&n<=hi)c->menu_value=n;}
   else if(c->submenu){unsigned count=tr_menu_children_context(c->menu,c->engineering);if(count)c->submenu=(uint8_t)((c->submenu-1u+count+d)%count+1u);}
   else c->menu=tr_menu_move(c->menu,d,c->engineering);
  }
  return EV_NONE;
 }
 TrSlot *v=&s->slot[s->selected];
 if(k==KM&&longpress){if(c->station_control||c->edit)return EV_NONE;c->menu=c->ais_view?TR_MENU_AIS:TR_MENU_CHANNELS;
#ifdef RT_AIS_UNIFIED
 c->submenu=c->ais_view?1:0;
#else
 c->submenu=0;
#endif
 c->menu_edit=false;c->engineering=c->engineering_warning=false;return EV_MENU;}
 if(c->station_control&&!c->edit){
  if(k==KM||k==KEXIT){if(!longpress){if(k==KM)finish_edit(c);else tr_controls_cancel(c,s);}return EV_NONE;}
  if(k==KUP||k==KDOWN)return tr_tune(s,k==KUP?1:-1)?EV_NONE:EV_ERROR;
  if(k<=K9&&!longpress){c->edit=v->mode==TR_DIRECT?2:1;c->digits=k;c->n=1;return EV_NONE;}
  return EV_NONE;
 }
 if(c->edit){if(longpress)return EV_NONE; if(k<=K9){if(c->n<(c->edit==2?8:4)){c->digits=c->digits*10+(unsigned)k;c->n++;}return EV_NONE;} if(k==KEXIT){tr_controls_cancel(c,s);return EV_NONE;} if(k==KM){if(c->edit==1){if(!c->n)return EV_ERROR;if(v->mode==TR_MEMORY){if(!c->digits||!tr_user_select(s,s->selected,c->digits-1))return EV_ERROR;}else if(v->mode>=TR_DIRECT||!tr_channel_select(s,c->digits))return EV_ERROR;finish_edit(c);return EV_CHANNEL;} if(!commit_frequency(c,s))return EV_ERROR;}return EV_NONE;}
 if(k>=K1&&k<=K3)return EV_NONE;
#ifdef RT_AIS_UNIFIED
 if(k==K0&&!longpress){if(c->ais_only||c->rx_mode==3)return EV_NONE;c->ais_view=!c->ais_view;return EV_AIS_VIEW;}
 /* Mode 1 keeps the TMR power key on every AIS page. */
 if(c->ais_view&&(k!=K6||c->ais_only)){
  if(longpress&&k==K5)return EV_AIS_MOB;
  if(longpress&&k==KSTAR)return EV_AIS_MOB_CLEAR;
  if(longpress&&k==K4&&!c->ais_only)return EV_SURVIVAL;
  if(k==KUP)return EV_AIS_UP;
  if(k==KDOWN)return EV_AIS_DOWN;
  if(!longpress){
   if(k==K7)return EV_AIS_ZOOM_IN;
   if(k==K9)return EV_AIS_ZOOM_OUT;
   if(k==K8)return EV_AIS_ORIENTATION;
   if(k==KM)return EV_AIS_INFO;
   if(k==KEXIT)return EV_AIS_BACK;
   if(k==K6&&c->ais_only&&!longpress){c->menu=TR_MENU_STATUS;c->submenu=2;c->menu_value=0;return EV_NONE;}
  }
  if(k==K0&&longpress&&!c->ais_only)return EV_MON_ON;
  return EV_NONE;
 }
 if(c->ais_only)return EV_NONE;
#endif
 switch(k){case K4:if(!longpress)tr_cycle_mod(s);break;case K5:if(longpress){c->edit=2;c->digits=0;c->n=0;}else tr_mode_short(s);break;
 case KM:if(!longpress)begin_station(c,s);break;
 case KUP:tr_select(s,(s->selected+TR_COUNT-1)%TR_COUNT);break;case KDOWN:tr_select(s,(s->selected+1)%TR_COUNT);break;
 case K7:if(v->sql)v->sql--;break;case K9:if(v->sql<9)v->sql++;break;
 case K8:if(!longpress
#ifdef RT_AIS_UNIFIED
 &&c->rx_mode!=1
#endif
 ){s->syl=!s->syl;}break;
 case K6:if(!longpress){s->power=(s->power+1)%3;return EV_POWER;}break;
 case KEXIT:if(longpress)return EV_SAVE;break;
 case KSTAR:if(longpress){for(unsigned i=0;i<3;i++)s->slot[i].rx_enabled=true;}else tr_toggle_rx(s);break;
 case K0:if(longpress)return EV_MON_ON;break;case KF:break;default:break;}
 return EV_NONE;
}
static void menu_scroll(TrControls *c){
 if(!c->menu){c->menu_top=c->submenu_top=0;return;}
 unsigned count;const uint8_t *order=tr_menu_order(c->engineering,&count);
 unsigned i=tr_menu_index(c->menu,order,count);
 if(i<c->menu_top)c->menu_top=i;
 else if(i>=c->menu_top+4u)c->menu_top=i-3u;
 unsigned max_top=count>4u?count-4u:0u;
 if(c->menu_top>max_top)c->menu_top=max_top;
 if(!c->submenu){c->submenu_top=0;return;}
 unsigned total=tr_menu_children_context(c->menu,c->engineering);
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
 if(c->f_pending && now-c->f_time>=350u){c->f_pending=false;if(!c->locked&&!c->menu&&!c->edit&&!c->channel_open){
#ifdef RT_AIS_UNIFIED
  if(c->ais_view){if(key==KNONE&&c->held==KNONE)return EV_AIS_PAGE;}
  else if(!c->ais_only)c->diagnostic=!c->diagnostic;
#else
  c->diagnostic=!c->diagnostic;
#endif
 }}
 if(s->tx_owner>=0){c->f_pending=false;tr_controls_cancel(c,s);c->held=key;c->fired=true;return EV_NONE;}
 if(key!=c->held){
  TrKey old=c->held;bool fired=c->fired;TrEvent ev=EV_NONE;
  c->held=key;c->since=now;c->repeat=now;c->fired=false;
  if(old!=KNONE){
   if(old==K0&&fired&&!c->station_control&&!c->ais_only)ev=EV_MON_OFF;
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
