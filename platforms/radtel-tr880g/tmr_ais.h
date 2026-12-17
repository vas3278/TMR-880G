#ifndef RT_TMR_AIS_H
#define RT_TMR_AIS_H
#include "ais_scheduler.h"
#include "ais_demod.h"
#include "ais_model.h"
typedef struct {
 RtAisSchedule schedule;RtAisScheduleConfig config;RtAisDemod demod;RtAisStore store;
 uint32_t frames[2],gaps,samples,last_block_ms;uint16_t min,max;
 bool capture,fault,tune_ok,tune_error;uint8_t fault_code;uint32_t epoch;
} RtTmrAis;
typedef struct {void *ctx;bool (*tune)(void *,uint32_t);bool (*capture)(void *);void (*pause)(void *);} RtTmrAisIO;
void rt_tmr_ais_enter(RtTmrAis *);
void rt_tmr_ais_leave(RtTmrAis *,const RtTmrAisIO *);
void rt_tmr_ais_mode(RtTmrAis *,RtAisMode);
void rt_tmr_ais_step(RtTmrAis *,const RtTmrAisIO *,uint32_t);
void rt_tmr_ais_block(RtTmrAis *,const uint16_t *,unsigned,uint32_t);
void rt_tmr_ais_gap(RtTmrAis *);
#endif
