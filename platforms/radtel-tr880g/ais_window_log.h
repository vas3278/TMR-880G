#ifndef RT_AIS_WINDOW_LOG_H
#define RT_AIS_WINDOW_LOG_H
#include "tmr_ais_live.h"
#include "../../triple/window_diag.h"
/* W83 type 5 v1. Keep the channel captured at DMA start, since the
 * scheduler may already have selected another one by pause time. */
typedef struct {
 uint32_t us,samples,sync,bad,ok,rescued;
 uint8_t channel,gain,sql;
 bool active;
} RtWindowLog;
static inline void rt_log_start(RtWindowLog*l,const RtTmrAis*a,uint32_t us){
 *l=(RtWindowLog){us,0,a->fast_sync,a->fast_bad,a->fast_ok,a->fast_rescued,
                  a->schedule.channel,6u*a->settings.gain,a->settings.sql,true};
}
static inline void rt_log_finish(RtWindowLog*l,const RtTmrAis*a,TrWindowDiag*w,uint32_t us,unsigned flags){
 if(!l->active)return;
 uint8_t p[24];
 tr_wd_put(p,l->us,4);tr_wd_put(p+4,us-l->us,4);tr_wd_put(p+8,l->samples,4);
 tr_wd_put(p+12,a->fast_sync-l->sync,2);tr_wd_put(p+14,a->fast_bad-l->bad,2);
 tr_wd_put(p+16,a->fast_ok-l->ok,2);tr_wd_put(p+18,a->fast_rescued-l->rescued,2);
 p[20]=l->channel;p[21]=l->gain;p[22]=l->sql;p[23]=(uint8_t)flags;
 tr_wd_packet(w,5,p,sizeof p);l->active=false;
}
#endif
