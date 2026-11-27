#ifndef TR_SCHEDULER_H
#define TR_SCHEDULER_H
#include "triple.h"
#include "squelch.h"
#include "detector.h"
#include "squelch_slow7.h"
typedef enum { TR_IDLE, TR_SETTLE, TR_PROBE, TR_ACTIVE, TR_MONITOR, TR_ZERO } TrRxPhase;
typedef struct { TrRxPhase phase; int slot; uint32_t since,next,last_good; uint32_t hz[3]; unsigned mode[3],channel[3]; TrMod mod[3]; TrDetector detector[3]; TrWindow window; TrNormSample model_samples[101]; float model_scratch[101]; TrModelBackground background[3]; TrSlow7 slow[3]; uint32_t model_time[3]; TrProbeSample diag_raw[3]; uint32_t diag_ms[3],diag_seq[3]; uint16_t previous; uint8_t scanned, zero_cursor, level; bool zero_pending, history_dirty, norm_valid; uint16_t norm_gain[4]; int16_t norm_offset[4]; } TrScheduler;
/* Clock domains: monotonic wrapping us for acquisition, independent ms for UI. */
typedef struct { void (*mute)(void *,bool); bool (*tune)(void *,uint32_t,TrMod); bool (*sample)(void *,TrProbeSample *); void *ctx; bool (*carrier)(void *,const TrProbeSample *,uint8_t *strength); } TrRxIO;
void tr_sched_init(TrScheduler *r);
void tr_sched_tick(TrScheduler *,TrState *,TrSquelch q[3],const TrRxIO *,uint32_t us,uint32_t ms,int monitor,bool tx_request);
#endif
