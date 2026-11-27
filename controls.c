#include "controls.h"
#include <string.h>
void tr_controls_init(TrControls *c){memset(c,0,sizeof *c);c->held=KNONE;}
static bool commit_frequency(TrControls *c,TrState *s){
 if(c->n<3||c->n>8)return false;
 uint32_t hz=c->digits; for(unsigned i=c->n;i<9;i++)hz*=10;
 if(!tr_direct_commit(s,hz))return false;
 c->edit=0;c->n=0;c->digits=0;return true;
}
int tr_controls_ptt_down(TrControls *c,TrState *s,unsigned slot){
 if(slot>=TR_COUNT||s->tx_owner>=0)return -1;
 if(c->edit==2 && slot==s->selected){
  /* Include a digit still held when PTT arrives before its release. */
  if(c->held<=K9&&!c->fired&&c->n<8){c->digits=c->digits*10+(unsigned)c->held;c->n++;c->fired=true;}
  if(!commit_frequency(c,s))return -1;
 }else if(c->edit){c->edit=0;c->n=0;c->digits=0;}
 c->fired=true; /* suppress pending key release action */
 return tr_ptt_down(s,slot);
}
static TrEvent action(TrControls *c,TrState *s,TrKey k,bool longpress){
 if(s->tx_owner>=0){c->edit=0;return EV_NONE;}
 if(c->locked){if(k==KF&&longpress)c->locked=false;return EV_NONE;}
 if(c->menu==8){if(k==KEXIT||k==KM){if(!longpress)c->menu=0;}else if(k>=K1&&k<=K8&&!longpress)c->norm_item=k-K1;else if(k==KUP||k==KDOWN){unsigned j=c->norm_item/2;int d=k==KUP?1:-1;if(c->norm_item%2){int n=s->norm_offset[j]+d;if(n>=-9999&&n<=9999)s->norm_offset[j]=n;}else{int n=s->norm_gain[j]+d;if(n>=1&&n<=9999)s->norm_gain[j]=n;}}return EV_NONE;}
 if(c->menu){if(k==K8&&!longpress){c->menu=8;c->submenu=0;return EV_NONE;}
  static const uint32_t steps[]={2500,5000,6250,10000,12500,25000,50000,100000};
  if(k==KEXIT||k==KM){if(!longpress){if(c->submenu)c->submenu=0;else if(k==KM&&(c->menu==4||c->menu==5))c->submenu=1;else c->menu=0;}return EV_NONE;}
  if(k>=K1&&k<=K7){if(!longpress){if(c->submenu){if(k<=K4)c->submenu=k-K1+1;}else c->menu=k-K1+1;}return EV_NONE;}
  if(k==KUP||k==KDOWN){int d=k==KUP?1:-1;
   if(c->submenu){bool syl=c->menu==5;unsigned i=c->submenu;uint16_t *p=i==1?(syl?&s->syl_settle_ms:&s->settle_ms):i==2?(syl?&s->syl_window_ms:&s->window_ms):i==3?(syl?&s->syl_hang_ms:&s->auto_hang_ms):(syl?&s->syl_zero_s:&s->auto_zero_s);int step=i==3?25:i==2?5:1;int lo=i==4?0:i==3?50:i==2?10:5,hi=i==4?60:i==3?1500:i==2?100:20;int n=*p+d*step;if(n>=lo&&n<=hi)*p=n;}
   else if(c->menu==1){int n=(int)s->sql_level+d;if(n>=0&&n<=9)s->sql_level=(uint8_t)n;}
   else if(c->menu==2)s->syl=!s->syl;
   else if(c->menu==3){unsigned i=0;while(i<7&&steps[i]!=s->slot[0].step_hz)i++;tr_set_step(s,steps[(i+8+d)%8]);}
   else if(c->menu==6){int n=(int)s->tot_s+d*15;if(n>=15&&n<=180)s->tot_s=(uint16_t)n;}
   else if(c->menu==7){int n=(int)s->default_power+d;if(n>=TR_LOW&&n<=TR_HIGH)s->power=s->default_power=(TrPower)n;}
  }return EV_NONE;
 }
 TrSlot *v=&s->slot[s->selected];
 if(c->edit){if(longpress)return EV_NONE; if(k<=K9){if(c->n<(c->edit==2?8:4)){c->digits=c->digits*10+(unsigned)k;c->n++;}return EV_NONE;} if(k==KEXIT){c->edit=0;return EV_NONE;} if(k==KM){if(c->edit==1){if(!c->n)return EV_ERROR;if(s->plans[v->mode].count&&!tr_channel_select(s,c->digits))return EV_ERROR;c->edit=0;return EV_CHANNEL;} if(!commit_frequency(c,s))return EV_ERROR;}return EV_NONE;}
 if(k>=K1&&k<=K3){tr_select(s,k-K1);return EV_NONE;}
 switch(k){case K4:if(!longpress)tr_cycle_mod(s);break;case K5:if(longpress){c->edit=2;c->digits=0;c->n=0;}else tr_mode_short(s);break;
 case KM:if(longpress){c->menu=1;return EV_MENU;}c->edit=v->mode==TR_DIRECT?2:1;c->digits=0;c->n=0;break;
 case KUP:if(v->mode==TR_DIRECT||s->plans[v->mode].count)return tr_tune(s,1)?EV_NONE:EV_ERROR;return EV_TUNE_UP;case KDOWN:if(v->mode==TR_DIRECT||s->plans[v->mode].count)return tr_tune(s,-1)?EV_NONE:EV_ERROR;return EV_TUNE_DOWN;
 case K7:if(v->sql)v->sql--;break;case K9:if(v->sql<9)v->sql++;break;
 case K8:if(!longpress)s->syl=!s->syl;break;
 case K6:if(!longpress){s->power=(s->power+1)%3;return EV_POWER;}break;
 case KEXIT:if(longpress)return EV_SAVE;break;
 case KSTAR:if(longpress){for(unsigned i=0;i<3;i++)s->slot[i].rx_enabled=true;}else tr_toggle_rx(s);break;
 case K0:if(longpress)return EV_MON_ON;break;case KF:if(longpress)c->locked=true;else c->diagnostic=!c->diagnostic;break;default:break;}
 return EV_NONE;
}
static bool repeats(TrKey k){return k==KUP||k==KDOWN||k==K7||k==K9;}
TrEvent tr_controls_tick(TrControls *c,TrState *s,TrKey key,uint32_t now){
 if(s->tx_owner>=0){c->edit=0;c->held=key;c->fired=true;return EV_NONE;}
 if(key!=c->held){TrKey old=c->held;bool fired=c->fired;c->held=key;c->since=now;c->repeat=now;c->fired=false; if(old!=KNONE){if(old==K0&&fired)return EV_MON_OFF;if(!fired)return action(c,s,old,false);}return EV_NONE;}
 if(key==KNONE)return EV_NONE;
 if(!c->fired && now-c->since>=600 && !c->edit){c->fired=true;c->repeat=now;return action(c,s,key,true);}
 if(c->fired&&repeats(key)&&now-c->repeat>=120){c->repeat=now;return action(c,s,key,true);}return EV_NONE;
}
