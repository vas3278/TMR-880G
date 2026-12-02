#ifndef TR_WINDOW_DIAG_H
#define TR_WINDOW_DIAG_H
#include "probe.h"
#include <string.h>
/* W83: magic(2), type(1), payload length(1), seq(2), drops(2), payload, CRC16(2).
 * Ring stores whole records or drops whole records, never blocks acquisition. */
#define TR_WD_RING 512u
enum { WD_COPY=1, WD_EXPIRE, WD_RESET, WD_CONFIG, WD_DISABLE, WD_TX_REQUEST,
 WD_TX_RELEASE, WD_TUNE, WD_TUNE_FAIL, WD_MONITOR, WD_ZERO, WD_OPEN,
 WD_CLOSE, WD_MUTE, WD_UNMUTE, WD_WATCHDOG, WD_TONE_WAIT, WD_TONE_LOST,
 WD_TONE_TIMEOUT, WD_HANG, WD_HANG_CANCEL, WD_INVALID_LIMIT, WD_TX_PHASE_BASE=32 };
typedef struct {uint8_t ring[TR_WD_RING],samples[96];uint16_t head,tail,seq,drops;uint8_t len,count;uint32_t prev;bool capture;} TrWindowDiag;
static inline void tr_wd_put(uint8_t *p,uint32_t v,unsigned n){for(unsigned i=0;i<n;i++)p[i]=(uint8_t)(v>>(i*8));}
static inline uint16_t tr_wd_crc(uint16_t c,uint8_t b){c^=(uint16_t)b<<8;for(unsigned i=0;i<8;i++)c=(uint16_t)((c<<1)^((c&0x8000u)?0x1021u:0));return c;}
static inline void tr_wd_byte(TrWindowDiag *d,uint8_t b){d->ring[d->head]=b;d->head=(d->head+1u)&(TR_WD_RING-1u);}
static inline bool tr_wd_packet(TrWindowDiag *d,uint8_t type,const uint8_t *p,unsigned n){
 uint8_t h[8]={0x57,0x83,type,(uint8_t)n};uint16_t seq=++d->seq;
 if(n>255u||((d->tail-d->head-1u)&(TR_WD_RING-1u))<n+10u){d->drops++;return false;}
 tr_wd_put(h+4,seq,2);tr_wd_put(h+6,d->drops,2);uint16_t c=0xffff;
 for(unsigned i=0;i<8;i++){c=tr_wd_crc(c,h[i]);tr_wd_byte(d,h[i]);}
 for(unsigned i=0;i<n;i++){c=tr_wd_crc(c,p[i]);tr_wd_byte(d,p[i]);}
 tr_wd_byte(d,(uint8_t)c);tr_wd_byte(d,c>>8);return true;
}
static inline void tr_wd_flush(TrWindowDiag *d){if(d->len){tr_wd_packet(d,2,d->samples,d->len);d->len=d->count=0;}}
/* 48 bits: RSSI9, VOICE16, NOISE7, GLITCH8, AF7, AF-valid1.
 * Timing byte 0..254 encodes delta 873..1127 us; 255 + uint32 exact delta otherwise.
 * One extra status byte records accepted/read/mute flags, including rejected attempts. */
static inline void tr_wd_sample(TrWindowDiag *d,TrProbeSample p,unsigned af,bool af_valid,uint32_t us,uint8_t flags){
 if(!d->capture)return;
 uint32_t dt=us-d->prev;d->prev=us;
 if(d->len+12u>sizeof d->samples)tr_wd_flush(d);
 uint8_t *b=d->samples+d->len;
 tr_wd_put(b,((uint32_t)p.rssi&511u)|((uint32_t)p.voice<<9)|((uint32_t)(p.noise&127u)<<25),4);
 b[4]=p.glitch;b[5]=(af&127u)|(af_valid?128u:0u);
 unsigned n=6;b[n++]=flags;
 if(dt>=873u&&dt<=1127u)b[n++]=(uint8_t)(dt-873u);else{b[n++]=255;tr_wd_put(b+n,dt,4);n+=4;}
 d->len+=n;d->count++;
}
static inline void tr_wd_start(TrWindowDiag *d,uint32_t us,uint32_t hz,uint8_t slot,uint8_t phase,uint8_t sql,uint8_t syl,uint8_t depth,uint8_t window,uint8_t settle,uint8_t mod,uint16_t hang){
 uint8_t b[18];tr_wd_put(b,us,4);tr_wd_put(b+4,hz,4);b[8]=slot;b[9]=phase;b[10]=sql;b[11]=syl;b[12]=depth;b[13]=window;b[14]=settle;b[15]=mod;tr_wd_put(b+16,hang,2);
 d->len=d->count=0;d->prev=us;d->capture=true;tr_wd_packet(d,1,b,sizeof b);
}
static inline void tr_wd_end(TrWindowDiag *d,uint32_t us,uint8_t reason,const uint8_t *p,unsigned n){
 if(!d->capture)return;
 tr_wd_flush(d);uint8_t b[40];tr_wd_put(b,us,4);b[4]=reason;if(n>35)n=35;if(n)memcpy(b+5,p,n);tr_wd_packet(d,3,b,n+5);d->capture=false;
}
static inline void tr_wd_event(TrWindowDiag *d,uint32_t us,uint8_t slot,uint8_t kind){uint8_t b[6];tr_wd_put(b,us,4);b[4]=slot;b[5]=kind;tr_wd_packet(d,4,b,6);}
#endif
