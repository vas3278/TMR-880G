#ifndef TR_SCHEDULER_H
#define TR_SCHEDULER_H
#include "triple.h"
#include "feature.h"
#include "squelch.h"
#include "detector.h"
#include "squelch_slow7.h"
#include "sql_exp085.h"
#include "window_diag.h"
typedef enum { TR_IDLE, TR_SETTLE, TR_PROBE, TR_ACTIVE, TR_MONITOR, TR_ZERO } TrRxPhase;
typedef struct { bool tone_match; uint8_t received_type[3],received_code[3]; uint32_t received_ms[3],css_poll_us; bool tone_blocked[3]; uint32_t tone_retry[3]; uint8_t tone_type[3],tone_code[3]; uint32_t tone_since; bool tone_wait; TrRxPhase phase; int slot; uint32_t since,next,last_good; uint8_t invalid_run; uint32_t hz[3]; unsigned mode[3],channel[3]; TrMod mod[3]; 
#if TR_FEATURE_LEGACY
TrDetector detector[3];
#endif
 TrWindow window; 
#if TR_FEATURE_TELEMETRY
#if TR_FEATURE_LEGACY
union { struct { TrNormSample model_samples[101]; float model_scratch[101]; }; TrWindowDiag wd; }; TrModelBackground background[3]; TrSlow7 slow[3]; uint32_t model_time[3];
#else
TrWindowDiag wd;
#endif
#endif
 TrProbeSample diag_raw[3]; uint32_t diag_ms[3],diag_seq[3]; 
#if TR_FEATURE_LEGACY
uint32_t trace_seq; uint8_t trace_flags,trace_count,trace_slot; TrFastFeatures trace_features; float trace_bg[3],trace_acc,exp_acc[3];
#endif
 uint8_t af_current,af_lo,af_hi; bool af_available; uint32_t af_total;
#if TR_FEATURE_LEGACY
uint32_t trace_af_total; uint16_t trace_af_samples;
#endif
 
#if TR_FEATURE_LEGACY
uint8_t trace_af_lo,trace_af_hi,trace_af_last;
#endif
 uint16_t af_samples; uint8_t carrier_hits[3]; TrSql082 sql082[3]; bool sample_gap; Tr085Window quality; Tr085AF quality_af[3]; uint32_t evidence_seen[3]; bool evidence_seen_valid[3]; uint16_t evidence_depth,applied_window,applied_settle; uint8_t applied_sql[3]; bool applied_enabled[3]; bool evidence_syl;
#if TR_FEATURE_TELEMETRY
#if TR_FEATURE_LEGACY
bool legacy_diag,legacy_window;
#endif
bool windows_diag; uint8_t wd_window,wd_settle,wd_syl; uint16_t wd_hang; uint32_t wd_now; bool wd_tx; uint8_t wd_tx_phase,wd_tx_owner;
#endif
 uint32_t window_last[3]; bool window_valid[3];
#ifdef RT_AIS_UNIFIED
 bool shared_auto; uint8_t shared_confirm;
#endif
 uint16_t previous; uint8_t scanned, zero_cursor, level; TrSqlCal sql_cal; bool zero_pending, history_dirty, norm_valid;  
#if TR_FEATURE_LEGACY
 uint16_t norm_gain[4]; int16_t norm_offset[4];
#endif
 } TrScheduler;
/* Clock domains: monotonic wrapping us for acquisition, independent ms for UI. */
typedef struct { void (*mute)(void *,bool); bool (*tune)(void *,uint32_t,TrMod); bool (*sample)(void *,TrProbeSample *); void *ctx; bool (*carrier)(void *,const TrProbeSample *,uint8_t *strength); } TrRxIO;
void tr_sched_init(TrScheduler *r);
void tr_sched_tick(TrScheduler *,TrState *,TrSquelch q[3],const TrRxIO *,uint32_t us,uint32_t ms,int monitor,bool tx_request);
#endif
