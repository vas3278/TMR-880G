#ifndef TR_TELEMETRY_H
#define TR_TELEMETRY_H
#include "runtime.h"
#include "timing.h"
#define TR_TDR4_WORDS 65u
typedef struct {
 uint32_t visit_period[3],visit_dwell[3],visit_max[3],visit_count[3];
 uint32_t loop_last,loop_max,tune_us,read_us,lcd_us,tick_us,uart_us,render_us,adc_us,key_us,uart_skipped;
 uint32_t tr_diag_missed,tr_diag_late;
 TrTiming tr_diag_gap,tr_diag_read,tr_diag_tune,tr_diag_tick,tr_diag_lcd,tr_diag_cycle;
} TrTelemetryMetrics;
/* TDR4 wire format: little endian uint32 and IEEE754 binary32. */
void tr_tdr4_encode(uint32_t frame[TR_TDR4_WORDS],uint32_t seq,uint32_t ms,const TrRuntime *runtime,const TrState *s,const TrTelemetryMetrics *d,uint32_t (*clock_us)(void *),void *ctx);
#endif
