#include "triple.h"
#include <string.h>
void tr_init(TrState *s) { memset(s,0,sizeof *s); s->ais=tr_ais_defaults();
#ifdef RT_AIS_UNIFIED
 s->air=tr_air_defaults();
#endif
 s->sql_cal=tr_sql_cal_default(); for(unsigned j=0;j<3;j++)s->rssi_cal[j]=tr_rssi_default();
#if TR_FEATURE_LEGACY
 for(unsigned j=0;j<4;j++)s->norm_gain[j]=100;
#endif
 s->mic_level=4;s->mic_max=4;s->baud_index=4;s->led_mode=2;s->light_time=TR_LIGHT_DEFAULT_S;s->led_pulse=60;s->led_cycle=4;s->signal_light=true; s->tx_owner=-1; s->cursor=2; s->sql_level=3;s->rx_dac_gain=TR_RX_DAC_DEFAULT; s->evidence=s->syl_evidence=10;s->settle_ms=s->syl_settle_ms=TR_RX_DEFAULT_SETTLE_MS;s->window_ms=s->syl_window_ms=TR_RX_DEFAULT_WINDOW_MS;s->auto_hang_ms=250;s->syl_hang_ms=250;s->tot_s=60;s->auto_zero_s=s->syl_zero_s=5; for(unsigned i=0;i<3;i++) {s->slot[i].sql=s->sql_level;s->slot[i].rx_enabled=true;s->slot[i].step_hz=12500;} }
bool tr_select(TrState *s,unsigned i) { if(i>=3 || s->tx_owner>=0)return false; s->selected=i; return true; }
bool tr_user_select(TrState *s,unsigned slot,unsigned index){
 if(slot>=TR_COUNT||index>=s->user_count||s->tx_owner>=0)return false;
 TrSlot *v=&s->slot[slot];v->user=s->users[index];v->user_index=index;v->mode=TR_MEMORY;
 v->profile[TR_MEMORY]=(TrProfile){v->user.rx_hz,v->user.tx_hz,v->user.mod!=TR_AM&&v->user.tx_hz!=0};v->sql=s->sql_level;v->rx_enabled=true;return true;
}
bool tr_user_save(TrState *s,unsigned index,const TrUserChannel *ch){
 if(!ch||index>=TR_USER_MAX||index>s->user_count||s->tx_owner>=0||ch->mod>TR_AM)return false;
 s->users[index]=*ch;tr_user_name_limit(s->users[index].name);if(index==s->user_count)s->user_count++;
 for(unsigned i=0;i<TR_COUNT;i++)if(s->slot[i].mode==TR_MEMORY&&s->slot[i].user_index==index){bool enabled=s->slot[i].rx_enabled;uint8_t sql=s->slot[i].sql;tr_user_select(s,i,index);s->slot[i].rx_enabled=enabled;s->slot[i].sql=sql;}
 if(s->slot[s->selected].mode==TR_MEMORY&&s->slot[s->selected].user_index==index)return true;
 return tr_user_select(s,s->selected,index);
}
void tr_user_sort(TrState *s){
 for(unsigned i=1;i<s->user_count;i++)for(unsigned j=i;j&&strcmp(s->users[j-1].name,s->users[j].name)>0;j--){
  TrUserChannel tmp=s->users[j-1];s->users[j-1]=s->users[j];s->users[j]=tmp;
  for(unsigned k=0;k<TR_COUNT;k++){TrSlot *v=&s->slot[k];if(v->mode==TR_MEMORY){if(v->user_index==j)v->user_index=j-1;else if(v->user_index==j-1)v->user_index=j;}}
 }
}
bool tr_user_delete(TrState *s,unsigned index){
 if(index>=s->user_count||s->tx_owner>=0)return false;
 for(unsigned k=0;k<TR_COUNT;k++){TrSlot *v=&s->slot[k];if(v->mode!=TR_MEMORY)continue;
  if(v->user_index==index){v->profile[TR_DIRECT]=(TrProfile){v->user.rx_hz,v->user.rx_hz,false};v->direct_mod=(TrMod)v->user.mod;v->mode=TR_DIRECT;}
  else if(v->user_index>index)v->user_index--;
 }
 for(unsigned i=index;i+1<s->user_count;i++)s->users[i]=s->users[i+1];
 memset(&s->users[--s->user_count],0,sizeof s->users[0]);return true;
}
bool tr_mode_short(TrState *s) { if(s->tx_owner>=0)return false; TrSlot *v=&s->slot[s->selected]; if(v->mode==TR_AVIA&&s->user_count)return tr_user_select(s,s->selected,v->user_index<s->user_count?v->user_index:0); v->mode=v->mode==TR_DIRECT?v->last_ship:v->mode==TR_MARINE?TR_RIVER:v->mode==TR_RIVER?TR_AVIA:TR_MARINE; v->last_ship=v->mode; v->sql=s->sql_level; v->rx_enabled=true; return true; }
bool tr_rx_frequency_valid(uint32_t hz){return hz%10==0 && hz>=50000000u && hz<=600000000u;}
bool tr_direct_commit(TrState *s,uint32_t hz) { if(s->tx_owner>=0 || !tr_rx_frequency_valid(hz))return false; TrSlot *v=&s->slot[s->selected]; if(v->mode!=TR_DIRECT){if(v->mode<TR_DIRECT)v->last_ship=v->mode;v->direct_mod=TR_FMN;} if(v->mode!=TR_DIRECT||v->profile[TR_DIRECT].rx_hz!=hz)v->sql=s->sql_level; v->mode=TR_DIRECT; v->profile[TR_DIRECT].rx_hz=hz; v->profile[TR_DIRECT].tx_hz=hz; v->profile[TR_DIRECT].tx_allowed=v->direct_mod!=TR_AM; v->rx_enabled=true; return true; }
bool tr_toggle_rx(TrState *s) { if(s->tx_owner>=0)return false; TrSlot *v=&s->slot[s->selected]; v->rx_enabled=!v->rx_enabled; return true; }
int tr_next_rx(TrState *s) { if(s->tx_owner>=0)return -1; for(unsigned n=0;n<3;n++){s->cursor=(s->cursor+1)%3; if(s->slot[s->cursor].rx_enabled)return s->cursor;} return -1; }
int tr_ptt_down(TrState *s,unsigned i) { if(i>=3 || s->tx_owner>=0)return -1; TrProfile *p=&s->slot[i].profile[s->slot[i].mode]; if(!p->tx_allowed || !p->tx_hz)return -1; s->tx_owner=(int8_t)i; return (int)i; }
void tr_ptt_up(TrState *s,unsigned i) { if(s->tx_owner==(int)i)s->tx_owner=-1; }

static void load_channel(TrState *s, unsigned slot, unsigned mode, unsigned index){
 TrSlot *v=&s->slot[slot]; const TrChannel *e=&s->plans[mode].entries[index];
 v->channel[mode]=index; v->profile[mode]=(TrProfile){e->rx_hz,e->tx_hz,tr_voice_tx_allowed(mode,e->tx_hz)};
}
bool tr_set_plan(TrState *s, TrMode mode,const TrChannel *entries,unsigned count){
 if((unsigned)mode>=3||!entries||!count||count>TR_PLAN_MAX||s->tx_owner>=0||s->plans[mode].count)return false;
 for(unsigned i=0;i<count;i++)if(!tr_rx_frequency_valid(entries[i].rx_hz)||(entries[i].tx_hz&&!tr_rx_frequency_valid(entries[i].tx_hz))||(i&&entries[i].number<=entries[i-1].number))return false;
 s->plans[mode]=(TrPlan){entries,count}; for(unsigned i=0;i<TR_COUNT;i++)load_channel(s,i,mode,0);return true;
}
bool tr_channel_select(TrState *s,unsigned number){TrSlot *v=&s->slot[s->selected];unsigned m=v->mode;if(m>=3||s->tx_owner>=0)return false;for(unsigned i=0;i<s->plans[m].count;i++)if(s->plans[m].entries[i].number==number){if(i!=v->channel[m]){load_channel(s,s->selected,m,i);v->sql=s->sql_level;v->rx_enabled=true;}return true;}return false;}
bool tr_set_step(TrState *s,uint32_t hz){if(s->tx_owner>=0)return false;switch(hz){case 2500:case 5000:case 6250:case 10000:case 12500:case 25000:case 50000:case 100000:for(unsigned i=0;i<TR_COUNT;i++)s->slot[i].step_hz=hz;return true;default:return false;}}
bool tr_tune(TrState *s,int direction){if(s->tx_owner>=0||(direction!=1&&direction!=-1))return false;TrSlot *v=&s->slot[s->selected];unsigned m=v->mode;if(m==TR_MEMORY)return s->user_count&&tr_user_select(s,s->selected,(v->user_index+s->user_count+direction)%s->user_count);if(m==TR_DIRECT){int64_t hz=(int64_t)v->profile[m].rx_hz+(int64_t)direction*v->step_hz;if(hz<0||hz>UINT32_MAX)return false;return tr_direct_commit(s,(uint32_t)hz);}unsigned n=s->plans[m].count;if(!n)return false;unsigned j=(v->channel[m]+n+direction)%n;return tr_channel_select(s,s->plans[m].entries[j].number);}

TrMod tr_mod(const TrSlot *v){return v->mode==TR_MEMORY?(TrMod)v->user.mod:v->mode==TR_DIRECT?v->direct_mod:v->mode==TR_AVIA?TR_AM:TR_FMW;}
bool tr_cycle_mod(TrState *s){TrSlot *v=&s->slot[s->selected];if(s->tx_owner>=0||v->mode!=TR_DIRECT)return false;v->direct_mod=(v->direct_mod+1)%3;v->profile[TR_DIRECT].tx_allowed=v->direct_mod!=TR_AM;v->sql=s->sql_level;v->rx_enabled=true;return true;}

void tr_mic_configure(TrState *s,uint8_t max,uint8_t initial){s->mic_max=max<=8?max:8;s->mic_level=initial<=s->mic_max?initial:s->mic_max;}
uint16_t tr_mic_register(uint8_t level,bool v3){
 static const uint8_t v1[]={3,8,16,24,31},v3_gain[]={3,8,16,24,32,40,48,56,63};
 return (uint16_t)(0xE940u|(v3?v3_gain[level<=8?level:4]:v1[level<=4?level:4]));
}

