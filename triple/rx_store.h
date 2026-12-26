#ifndef TR_RX_STORE_H
#define TR_RX_STORE_H
#include "feature.h"
#include "triple.h"
#include <string.h>
#define TR_STORE_SIZE 64u
/* Existing six-bit duration in 5-second units; no record layout change. */
_Static_assert(TR_LIGHT_MAX_S/TR_LIGHT_STEP_S<=63u,"light duration fits packed storage");
static inline void tr_store_put(uint8_t *b,unsigned n,uint32_t v){for(unsigned i=0;i<n;i++)b[i]=(uint8_t)(v>>(8*i));}
static inline uint32_t tr_store_get(const uint8_t *b,unsigned n){uint32_t v=0;for(unsigned i=0;i<n;i++)v|=(uint32_t)b[i]<<(8*i);return v;}
static inline uint32_t tr_store_crc(const uint8_t *b){uint32_t c=~0u;for(unsigned i=0;i<60;i++){c^=b[i];for(unsigned j=0;j<8;j++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return ~c;}
static inline void tr_store_payload(uint8_t b[64],const TrState *s,uint32_t seq){
 memset(b,0,64);tr_store_put(b,4,0x34585254u);tr_store_put(b+4,4,seq);
 b[8]=s->selected;b[9]=s->sql_level;b[10]=s->syl;b[11]=s->default_power;
 tr_store_put(b+12,4,s->slot[0].step_hz);
 tr_store_put(b+16,2,s->settle_ms);tr_store_put(b+18,2,s->window_ms);
 tr_store_put(b+20,2,s->auto_hang_ms);tr_store_put(b+22,2,s->syl_hang_ms);
 for(unsigned i=0;i<3;i++){const TrSlot *v=&s->slot[i];uint8_t *p=b+24+i*12;p[0]=v->mode==TR_MEMORY?v->last_ship:v->mode;p[1]=v->last_ship;p[2]=v->direct_mod;p[3]=v->rx_enabled;for(unsigned j=0;j<3;j++)p[4+j]=(uint8_t)v->channel[j];tr_store_put(p+8,4,v->profile[TR_DIRECT].rx_hz);}
 for(unsigned i=0;i<3;i++){uint8_t *p=b+24+i*12;p[1]|=(uint8_t)((s->slot[i].sql&15u)<<2)|64u;p[3]|=(uint8_t)((s->slot[i].mode==TR_MEMORY?s->slot[i].user_index+1u:0u)<<1);}
 b[31]=(uint8_t)s->tot_s;b[43]=s->syl_settle_ms;b[55]=s->syl_window_ms; /* zero timers encoded in unused high bits of channel bytes */
 b[28]|=(s->auto_zero_s&1u)<<7;b[29]|=(s->auto_zero_s&2u)<<6;b[30]|=(s->auto_zero_s&4u)<<5;b[40]|=(s->auto_zero_s&8u)<<4;b[41]|=(s->auto_zero_s&16u)<<3;b[42]|=(s->auto_zero_s&32u)<<2;
 b[52]|=(s->syl_zero_s&1u)<<7;b[53]|=(s->syl_zero_s&2u)<<6;b[54]|=(s->syl_zero_s&4u)<<5;b[24]|=(s->syl_zero_s&56u)<<2;
 b[10]|=(uint8_t)((s->baud_index+1u)<<2)|((s->diag_mode&1u)<<1)|((s->led_mode+1u)<<5)|(s->signal_light?128u:0u);
 /* Second diagnostic bit uses unused bit 2 of VRS C direct modulation. */
 b[50]|=(s->diag_mode&2u)<<1;
 /* Free bit 7 of slot A last_ship/SQL: 0=RU (legacy), 1=EN. */
 b[25]|=(s->language==1?128u:0u);
 /* VRS C modulation high nibble: 0 = legacy/default, 1..9 = microphone level + 1. */
 b[50]|=(uint8_t)((s->mic_level+1u)<<4);
 b[8]|=(s->light_time/TR_LIGHT_STEP_S)<<2;b[9]|=((s->led_pulse-40u)/10u+1u)<<4;b[11]|=(s->led_cycle-3u)<<2;
 /* Evidence depth encoded in unused high nibble of modulation bytes. */
 b[26]|=(uint8_t)((s->evidence>=4&&s->evidence<=16?s->evidence-3:7)<<4);
 b[38]|=(uint8_t)((s->syl_evidence>=4&&s->syl_evidence<=16?s->syl_evidence-3:7)<<4);
}
static inline void tr_store_encode(uint8_t b[64],const TrState *s,uint32_t seq){
 tr_store_payload(b,s,seq);
 tr_store_put(b+60,4,tr_store_crc(b));
}
static inline bool tr_store_decode(const uint8_t b[64],TrState *s){
 bool newest=tr_store_get(b,4)==0x33585254u||tr_store_get(b,4)==0x34585254u;
 bool old=tr_store_get(b,4)==0x31585254u;
 if((!newest&&!old&&tr_store_get(b,4)!=0x32585254u)||tr_store_get(b+60,4)!=tr_store_crc(b)||(b[8]&3u)>=3||(b[9]&15u)>9||(b[8]>>2)>TR_LIGHT_MAX_S/TR_LIGHT_STEP_S||(b[9]>>4)>9||(b[11]>>2)>9||(b[11]&3u)>TR_HIGH)return false;
 struct {unsigned auto_zero_s,syl_zero_s,settle_ms,window_ms,auto_hang_ms,syl_hang_ms,syl_settle_ms,syl_window_ms,tot_s;} t;
 t.auto_zero_s=newest?((b[28]>>7)|((b[29]>>6)&2)|((b[30]>>5)&4)|((b[40]>>4)&8)|((b[41]>>3)&16)|((b[42]>>2)&32)):5;
 t.syl_zero_s=newest?((b[52]>>7)|((b[53]>>6)&2)|((b[54]>>5)&4)|((b[24]>>2)&56)):5;
 if(t.auto_zero_s>60||t.syl_zero_s>60)return false;
 switch(tr_store_get(b+12,4)){case 2500:case 5000:case 6250:case 10000:case 12500:case 25000:case 50000:case 100000:break;default:return false;}
 t.settle_ms=tr_store_get(b+16,2);t.window_ms=tr_store_get(b+18,2);t.auto_hang_ms=tr_store_get(b+20,2);t.syl_hang_ms=tr_store_get(b+22,2);
 if(old){if(t.auto_hang_ms>1500)t.auto_hang_ms=1500;if(t.syl_hang_ms>1500)t.syl_hang_ms=1500;}
 t.syl_settle_ms=old?t.settle_ms:b[43];t.syl_window_ms=old?15:b[55];
 if(t.syl_settle_ms<1||t.syl_settle_ms>20||t.syl_window_ms<5||t.syl_window_ms>100)return false;
 if(t.settle_ms<1||t.settle_ms>20||t.window_ms<5||t.window_ms>100||t.auto_hang_ms<50||t.auto_hang_ms>1500||t.syl_hang_ms<50||t.syl_hang_ms>1500)return false;
 /* Normalize legacy 1 ms AUTO settings without discarding other saved data. */
 if(t.settle_ms<5)t.settle_ms=5;
 if(t.settle_ms>15)t.settle_ms=15;
 if(t.syl_settle_ms<5)t.syl_settle_ms=5;
 if(t.syl_settle_ms>15)t.syl_settle_ms=15;
#ifdef RT_AIS_UNIFIED
 /* Conservatively migrate both old detector settings to one shared RF
    settle time, never shortening either saved interval or the proven 10 ms. */
 if(t.syl_settle_ms>t.settle_ms)t.settle_ms=t.syl_settle_ms;
 if(t.settle_ms<TR_RX_DEFAULT_SETTLE_MS)t.settle_ms=TR_RX_DEFAULT_SETTLE_MS;
 t.syl_settle_ms=t.settle_ms;
#endif
 if(t.window_ms>40)t.window_ms=40;
 if(t.syl_window_ms>40)t.syl_window_ms=40;
 for(unsigned i=0;i<3;i++){const uint8_t *p=b+24+i*12;uint32_t hz=tr_store_get(p+8,4);
 if((p[0]&3u)>TR_DIRECT||(p[1]&3u)>TR_AVIA||(p[2]&3u)>TR_AM||((p[1]&64u)&&((p[1]>>2)&15u)>9)||(p[3]>>1)>64||(hz&&!tr_rx_frequency_valid(hz))||((p[0]&3u)==TR_DIRECT&&!hz))return false;
 for(unsigned j=0;j<3;j++){if((p[4+j]&127u)>=s->plans[j].count)return false;}
 }
 t.tot_s=b[31]?b[31]:60;if(t.tot_s<15||t.tot_s>180||t.tot_s%15)return false;
 tr_set_step(s,tr_store_get(b+12,4));
 s->evidence=(b[26]>>4)>=1&&(b[26]>>4)<=13?(b[26]>>4)+3:10;
 s->syl_evidence=(b[38]>>4)>=1&&(b[38]>>4)<=13?(b[38]>>4)+3:10;
 s->auto_zero_s=t.auto_zero_s;s->syl_zero_s=t.syl_zero_s;s->settle_ms=t.settle_ms;s->window_ms=t.window_ms;s->auto_hang_ms=t.auto_hang_ms;s->syl_hang_ms=t.syl_hang_ms;s->syl_settle_ms=t.syl_settle_ms;s->syl_window_ms=t.syl_window_ms;s->tot_s=t.tot_s;
 for(unsigned i=0;i<3;i++){const uint8_t *p=b+24+i*12;TrSlot *v=&s->slot[i];uint32_t hz=tr_store_get(p+8,4);
 for(unsigned j=0;j<3;j++){unsigned k=p[4+j]&127u;const TrChannel *e=&s->plans[j].entries[k];v->channel[j]=k;v->profile[j]=(TrProfile){e->rx_hz,e->tx_hz,tr_voice_tx_allowed(j,e->tx_hz)};}
 v->mode=p[0]&3u;v->sql=(p[1]&64u)?((p[1]>>2)&15u):b[9]&15u;v->last_ship=p[1]&3u;v->direct_mod=p[2]&3u;v->rx_enabled=p[3]&1u;v->user_index=(p[3]>>1)?(p[3]>>1)-1u:255u;v->profile[TR_DIRECT]=(TrProfile){hz,hz,hz!=0&&v->direct_mod!=TR_AM};
 }
 unsigned mic=b[50]>>4;s->mic_level=mic&&mic<=9&&mic-1<=s->mic_max?(uint8_t)(mic-1):4u;
 s->language=(b[25]>>7)&1u;s->selected=b[8]&3u;s->sql_level=b[9]&15u;s->light_time=(b[8]>>2)?(b[8]>>2)*TR_LIGHT_STEP_S:TR_LIGHT_DEFAULT_S;s->led_pulse=(b[9]>>4)?30u+(b[9]>>4)*10u:60u;s->led_cycle=(b[11]>>2)?3u+(b[11]>>2):4u;s->syl=b[10]&1u;s->diag_mode=TR_FEATURE_TELEMETRY?(((b[10]>>1)&1u)|((b[50]>>1)&2u)):0;if(!TR_FEATURE_LEGACY&&s->diag_mode!=TR_DIAG_WINDOWS)s->diag_mode=TR_DIAG_OFF;s->baud_index=((b[10]>>2)&7u)?((b[10]>>2)&7u)-1u:4u;s->led_mode=((b[10]>>5)&3u)?((b[10]>>5)&3u)-1u:2u;s->signal_light=((b[10]>>5)&3u)?(b[10]&128u)!=0:true;s->power=s->default_power=b[11]&3u;return true;
}
#endif

