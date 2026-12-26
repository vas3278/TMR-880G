#ifndef RT_TMR_AIS_H
#define RT_TMR_AIS_H
#ifdef RT_AIS_LIVE
#include "tmr_ais_live.h"
#else
#include "ais_scheduler.h"
#include "ais_demod.h"
#include "ais_model.h"
#include "ais_modem.h"
#include "ais_trace.h"
#include "ais_cal.h"
#include "ais_record.h"
/* Preserve RF/trace profile IDs; legacy profile 0 is no longer selectable. */
typedef enum {RT_AIS_RAW=1,RT_AIS_DISC=2} RtAisProfile;
#define RT_AIS_VISIBLE_TARGETS 3u
#define RT_AIS_NOISE_HISTORY 16u
/* Noise observations are indexed by the ADC DMA producer cursor, not the
 * delayed consumer clock. B/C/P = idle block / candidate / confirmed sync. */
typedef struct {uint32_t sample;uint8_t value;} RtAisNoisePoint;
typedef struct {uint32_t sum,count;uint8_t mean;} RtAisNoiseStat;
typedef struct {RtAisNoisePoint point[RT_AIS_NOISE_HISTORY];RtAisNoiseStat stat[3];uint8_t write,have;} RtAisNoise;
typedef struct {RtAisMessage last;uint32_t ok[2],last_ms;uint8_t channel,path;bool valid;} RtAisBenchResult;
typedef struct {
 TrAisSettings settings;
 /* Mutually exclusive acquisition scratch; the recorder owns it only
  * with normal demodulation, CAL, trace and modem stopped. */
 union {
  struct {RtAisTrace trace;RtAisNoise noise;RtAisCal cal;RtAisDemod demod;RtAisModem modem;};
  uint8_t record_mem[sizeof(RtAisTrace)+sizeof(RtAisNoise)+sizeof(RtAisCal)+sizeof(RtAisDemod)+sizeof(RtAisModem)];
 };
 RtPa5Record record;
 RtAisSchedule schedule;RtAisScheduleConfig config;RtAisStore store;
 uint32_t frames[2],gaps,samples,last_block_ms;
 /* Completed acquisition outcomes, not per-demodulator error counters. */
 uint32_t sql_ok,sql_bad,sql_skip,sql_unknown,sql_anchor;
 uint16_t sql_corr;bool sql_pending,sql_checked,sql_menu;
 uint32_t candidates,preambles,assisted_preambles,adaptive_frames,modem_events,modem_poll_gap;
 RtAisBitStats bit_stats;
 uint32_t path_ok[4]; /* winning PA5 hypothesis, B/S/F/D */
 RtAisBenchResult corr_result,modem_result;
 uint32_t modem_reads,modem_gaps,modem_run_us,modem_run_max_us,modem_gpio_edges;
 uint8_t modem_mode; /* 0 disabled, 1 tone, 2 Bell202, 3 V.23, 4 GPIO RX */
 uint8_t modem_state; /* OFF/STARTING/WATCH/FAILED, see bsp_cmx868.h */
 uint8_t modem_error,modem_step,modem_word,modem_pb4_config;uint16_t modem_status;bool modem_status_valid;
 /* Published one-second AC statistics; independent of accumulated samples. */
 uint16_t min,max,rms,rssi;bool stats_valid,rssi_valid;
 uint32_t stats_since,stat_n;int32_t stat_sum;uint64_t stat_sq;
 uint16_t stat_min,stat_max;RtAisProfile profile;
 bool capture,fault,tune_ok,tune_error,compare,baseline_enabled,wide_rf;uint8_t fault_code;uint32_t epoch;
} RtTmrAis;
typedef struct {void *ctx;bool (*tune)(void *,uint32_t);bool (*capture)(void *);void (*pause)(void *);} RtTmrAisIO;
void rt_tmr_ais_enter(RtTmrAis *);
void rt_tmr_ais_leave(RtTmrAis *,const RtTmrAisIO *);
void rt_tmr_ais_settings(RtTmrAis *,const TrAisSettings *);
void rt_tmr_ais_sql(RtTmrAis *,unsigned);
static inline unsigned rt_tmr_ais_sql_noise(unsigned level){
 static const uint8_t v[10]={127,78,76,74,70,66,61,56,50,42};
 return v[level<=9u?level:9u];
}
static inline unsigned rt_tmr_ais_sql_delta(unsigned level){
 static const uint8_t v[10]={0,2,3,4,7,12,18,24,30,128};
 return v[level<=9u?level:9u];
}
bool rt_tmr_ais_sql_accept(unsigned,unsigned,unsigned,bool,unsigned);
void rt_tmr_ais_mode(RtTmrAis *,RtAisMode);
void rt_tmr_ais_baseline(RtTmrAis *,const RtTmrAisIO *,bool);
void rt_tmr_ais_profile(RtTmrAis *,const RtTmrAisIO *,RtAisProfile);
void rt_tmr_ais_cycle_profile(RtTmrAis *,const RtTmrAisIO *);
void rt_tmr_ais_bandwidth(RtTmrAis *,const RtTmrAisIO *,bool wide);
void rt_tmr_ais_step(RtTmrAis *,const RtTmrAisIO *,uint32_t);
void rt_tmr_ais_block(RtTmrAis *,const uint16_t *,unsigned,uint32_t);
void rt_tmr_ais_gap(RtTmrAis *);
void rt_tmr_ais_noise_read(RtTmrAis *,uint32_t sample,uint8_t value);
void rt_tmr_ais_modem_sample(RtTmrAis *,uint32_t epoch,uint32_t us,bool level,uint32_t now);
void rt_tmr_ais_modem_reset(RtTmrAis *);
void rt_tmr_ais_compare_clear(RtTmrAis *);
void rt_tmr_ais_calibration(RtTmrAis *,const RtTmrAisIO *,bool);
void rt_tmr_ais_cal_level(RtTmrAis *,unsigned);
void rt_tmr_ais_cal_clear(RtTmrAis *);
void rt_tmr_ais_modem_hint(RtTmrAis *,uint32_t epoch,uint32_t sample);
#endif /* legacy recorder */
#endif


