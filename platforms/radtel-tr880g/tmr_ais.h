#ifndef RT_TMR_AIS_H
#define RT_TMR_AIS_H
#include "ais_scheduler.h"
#include "ais_demod.h"
#include "ais_model.h"
typedef enum {RT_AIS_VOICE,RT_AIS_RAW,RT_AIS_DISC} RtAisProfile;
#define RT_AIS_VISIBLE_TARGETS 3u
typedef struct {
 RtAisSchedule schedule;RtAisScheduleConfig config;RtAisDemod demod;RtAisStore store;
 uint32_t frames[2],gaps,samples,last_block_ms;
 uint32_t preambles,assisted_preambles,adaptive_frames,modem_events,modem_poll_gap;
 uint8_t modem_state; /* OFF/STARTING/WATCH/FAILED, see bsp_cmx868.h */
 /* Published one-second AC statistics; independent of accumulated samples. */
 uint16_t min,max,rms,rssi;bool stats_valid,rssi_valid;
 uint32_t stats_since,stat_n;int32_t stat_sum;uint64_t stat_sq;
 uint16_t stat_min,stat_max;RtAisProfile profile;
 bool capture,fault,tune_ok,tune_error;uint8_t fault_code;uint32_t epoch;
} RtTmrAis;
typedef struct {void *ctx;bool (*tune)(void *,uint32_t);bool (*capture)(void *);void (*pause)(void *);} RtTmrAisIO;
void rt_tmr_ais_enter(RtTmrAis *);
void rt_tmr_ais_leave(RtTmrAis *,const RtTmrAisIO *);
void rt_tmr_ais_mode(RtTmrAis *,RtAisMode);
void rt_tmr_ais_profile(RtTmrAis *,const RtTmrAisIO *,RtAisProfile);
void rt_tmr_ais_step(RtTmrAis *,const RtTmrAisIO *,uint32_t);
void rt_tmr_ais_block(RtTmrAis *,const uint16_t *,unsigned,uint32_t);
void rt_tmr_ais_gap(RtTmrAis *);
void rt_tmr_ais_modem_hint(RtTmrAis *,uint32_t epoch,uint32_t sample);
#endif

