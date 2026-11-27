#ifndef TR_RX_STORE_H
#define TR_RX_STORE_H
#include "triple.h"
#include <string.h>
#define TR_STORE_SIZE 64u
static inline void tr_store_put(uint8_t *b,unsigned n,uint32_t v){for(unsigned i=0;i<n;i++)b[i]=(uint8_t)(v>>(8*i));}
static inline uint32_t tr_store_get(const uint8_t *b,unsigned n){uint32_t v=0;for(unsigned i=0;i<n;i++)v|=(uint32_t)b[i]<<(8*i);return v;}
static inline uint32_t tr_store_crc(const uint8_t *b){uint32_t c=~0u;for(unsigned i=0;i<60;i++){c^=b[i];for(unsigned j=0;j<8;j++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return ~c;}
static inline void tr_store_encode(uint8_t b[64],const TrState *s,uint32_t seq){
 memset(b,0,64);tr_store_put(b,4,0x33585254u);tr_store_put(b+4,4,seq);
 b[8]=s->selected;b[9]=s->sql_level;b[10]=s->syl;b[11]=s->default_power;
 tr_store_put(b+12,4,s->slot[0].step_hz);
 tr_store_put(b+16,2,s->settle_ms);tr_store_put(b+18,2,s->window_ms);
 tr_store_put(b+20,2,s->auto_hang_ms);tr_store_put(b+22,2,s->syl_hang_ms);
 for(unsigned i=0;i<3;i++){const TrSlot *v=&s->slot[i];uint8_t *p=b+24+i*12;p[0]=v->mode;p[1]=v->last_ship;p[2]=v->direct_mod;p[3]=v->rx_enabled;for(unsigned j=0;j<3;j++)p[4+j]=(uint8_t)v->channel[j];tr_store_put(p+8,4,v->profile[TR_DIRECT].rx_hz);}
 b[31]=(uint8_t)s->tot_s;b[43]=s->syl_settle_ms;b[55]=s->syl_window_ms; /* zero timers encoded in unused high bits of channel bytes */
 b[28]|=(s->auto_zero_s&1u)<<7;b[29]|=(s->auto_zero_s&2u)<<6;b[30]|=(s->auto_zero_s&4u)<<5;b[40]|=(s->auto_zero_s&8u)<<4;b[41]|=(s->auto_zero_s&16u)<<3;b[42]|=(s->auto_zero_s&32u)<<2;
 b[52]|=(s->syl_zero_s&1u)<<7;b[53]|=(s->syl_zero_s&2u)<<6;b[54]|=(s->syl_zero_s&4u)<<5;b[24]|=(s->syl_zero_s&56u)<<2;
 tr_store_put(b+60,4,tr_store_crc(b));
}
static inline bool tr_store_decode(const uint8_t b[64],TrState *s){
 bool newest=tr_store_get(b,4)==0x33585254u;
 bool old=tr_store_get(b,4)==0x31585254u;
 if((!newest&&!old&&tr_store_get(b,4)!=0x32585254u)||tr_store_get(b+60,4)!=tr_store_crc(b)||b[8]>=3||b[9]>9||b[10]>1||b[11]>TR_HIGH)return false;
 TrState t=*s;
 t.auto_zero_s=newest?((b[28]>>7)|((b[29]>>6)&2)|((b[30]>>5)&4)|((b[40]>>4)&8)|((b[41]>>3)&16)|((b[42]>>2)&32)):5;
 t.syl_zero_s=newest?((b[52]>>7)|((b[53]>>6)&2)|((b[54]>>5)&4)|((b[24]>>2)&56)):5;
 if(t.auto_zero_s>60||t.syl_zero_s>60)return false;
 if(!tr_set_step(&t,tr_store_get(b+12,4)))return false;
 t.settle_ms=tr_store_get(b+16,2);t.window_ms=tr_store_get(b+18,2);t.auto_hang_ms=tr_store_get(b+20,2);t.syl_hang_ms=tr_store_get(b+22,2);
 if(old){if(t.auto_hang_ms>1500)t.auto_hang_ms=1500;if(t.syl_hang_ms>1500)t.syl_hang_ms=1500;}
 t.syl_settle_ms=old?t.settle_ms:b[43];t.syl_window_ms=old?40:b[55];
 if(t.syl_settle_ms<5||t.syl_settle_ms>20||t.syl_window_ms<10||t.syl_window_ms>100)return false;
 if(t.settle_ms<5||t.settle_ms>20||t.window_ms<5||t.window_ms>100||t.auto_hang_ms<50||t.auto_hang_ms>1500||t.syl_hang_ms<50||t.syl_hang_ms>1500)return false;
 /* Normalize legacy 1 ms AUTO settings without discarding other saved data. */
 t.window_ms=t.window_ms<10?10:((t.window_ms+2)/5)*5;
 t.syl_window_ms=((t.syl_window_ms+2)/5)*5;
 for(unsigned i=0;i<3;i++){const uint8_t *p=b+24+i*12;TrSlot *v=&t.slot[i];uint32_t hz=tr_store_get(p+8,4);
 if((p[0]&3u)>TR_DIRECT||p[1]>TR_AVIA||p[2]>TR_AM||p[3]>1||(hz&&!tr_rx_frequency_valid(hz))||((p[0]&3u)==TR_DIRECT&&!hz))return false;
 for(unsigned j=0;j<3;j++){if((p[4+j]&127u)>=t.plans[j].count)return false;const TrChannel *e=&t.plans[j].entries[(p[4+j]&127u)];v->channel[j]=(p[4+j]&127u);v->profile[j]=(TrProfile){e->rx_hz,e->tx_hz,tr_voice_tx_allowed(j,e->tx_hz)};}
 v->mode=p[0]&3u;v->sql=b[9];v->last_ship=p[1];v->direct_mod=p[2];v->rx_enabled=p[3];v->profile[TR_DIRECT]=(TrProfile){hz,0,false};
 }
 t.tot_s=b[31]?b[31]:60;if(t.tot_s<15||t.tot_s>180||t.tot_s%15)return false;
 t.selected=b[8];t.sql_level=b[9];t.syl=b[10];t.power=t.default_power=b[11];*s=t;return true;
}
#endif
