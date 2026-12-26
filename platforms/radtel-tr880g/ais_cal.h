#ifndef RT_AIS_CAL_H
#define RT_AIS_CAL_H
#include <stdbool.h>
#include <stdint.h>
#include "ais_trace.h"
#include "../../triple/ais_settings.h"
#define RT_AIS_CAL_LEVELS 30u
#define RT_AIS_CAL_ANCHOR_N 56u
#define RT_AIS_CRC_SLICERS 4u
#define RT_AIS_CRC_THRESHOLDS 3u
#define RT_AIS_CRC_OLD_GROUPS (2u*RT_AIS_CRC_SLICERS)
#define RT_AIS_CRC_OLD_TRIALS (RT_AIS_CRC_OLD_GROUPS*RT_AIS_CRC_THRESHOLDS)
#define RT_AIS_CRC_NEW_GROUPS 9u
#define RT_AIS_CRC_GROUPS (RT_AIS_CRC_OLD_GROUPS+RT_AIS_CRC_NEW_GROUPS)
#define RT_AIS_CRC_TRIALS (RT_AIS_CRC_OLD_TRIALS+RT_AIS_CRC_NEW_GROUPS*4u)
#define RT_AIS_CRC_BUDGET 3u
#define RT_AIS_CRC_BITS 223u
#define RT_AIS_CRC_MAX_SCANS 250u
/* fixed known packet, raw storage borrowed exclusively from inactive UART trace */
typedef struct {
 uint32_t samples,count,rejected,score_sum,bit_errors,bits,hold_errors,hold_symbols;
 uint32_t noise_sum,noise_n,bg_sum,bg_n,dc_sum,amp_sum;
 int32_t phase_sum,ppm_sum,tap_sum[5];
 uint16_t anchor_max;
} RtAisCalRow;
typedef struct {
 uint32_t samples,completed,raw_ok,fir_ok,either_ok,other_crc,max_block_us;
 uint32_t rejected,score_sum,blind_ok,blind_score_sum;
 int32_t phase_sum,period_sum,blind_phase_sum,blind_period_sum;
 uint16_t wins[RT_AIS_CRC_TRIALS],errors[RT_AIS_CRC_TRIALS],best[2],anchor_max;
 int32_t dc_sum[RT_AIS_CRC_TRIALS],pending_dc[RT_AIS_CRC_TRIALS];
 uint32_t shift_sum[RT_AIS_CRC_GROUPS],amp_sum[RT_AIS_CRC_GROUPS];
 uint32_t pending_shift[RT_AIS_CRC_GROUPS],pending_amp[RT_AIS_CRC_GROUPS];
 uint8_t pending_errors[RT_AIS_CRC_TRIALS];
} RtAisCrcScan;
_Static_assert(sizeof(RtAisCrcScan)<=sizeof(RtAisCalRow)*RT_AIS_CAL_LEVELS,"reuse CAL result RAM");
typedef struct {
 union {RtAisCalRow row[RT_AIS_CAL_LEVELS];RtAisCrcScan crc;};
 TrAisBandSettings crc_filter;
 uint8_t crc_hits[(RT_AIS_CRC_TRIALS+7u)/8u];
 bool crc_mode,crc_other;uint8_t crc_budget;

 uint16_t hist[5][RT_AIS_CAL_ANCHOR_N];
 uint32_t sum[5],sq[5],first,peak,deadline,finish;
 uint8_t pos[5],fill[5],level,state;uint16_t trial;
 uint16_t peak_score,best_score;
 int16_t best_phase,best_period,refine_phase,refine_period,blind_phase,blind_period;
 uint16_t blind_score;
 uint8_t noise_value;bool enabled,table,started,anchor_ready,noise_valid,exporting;
} RtAisCal;
void rt_ais_cal_crc_mode(RtAisCal *,bool,const TrAisBandSettings *);
/* timing: 0=fixed (+64 Q8,1284 Q8), 1=known-packet fit.
 * slicer: 0=CAL integer, 1=center Q4, 2=3-point mean, 3=5-tap FIR.
 * timing 2=blind cluster separation; slicers 4/5=less/more sharpening.
 * thresholds 3=global clusters, 4=48-symbol local, 5=96-symbol local,
 * 6=96-symbol local + soft transition trellis. */
static inline void rt_ais_crc_param(unsigned t,unsigned *timing,unsigned *slicer,unsigned *threshold){
 if(t<RT_AIS_CRC_OLD_TRIALS){
  *threshold=t%3u;t/=3u;*slicer=t%4u;*timing=t/4u;
 }else{
  t-=RT_AIS_CRC_OLD_TRIALS;*threshold=3u+t%4u;t/=4u;*slicer=3u+t%3u;*timing=t/3u;
 }
}
static inline unsigned rt_ais_crc_group(unsigned t){
 return t<RT_AIS_CRC_OLD_TRIALS?t/3u:RT_AIS_CRC_OLD_GROUPS+(t-RT_AIS_CRC_OLD_TRIALS)/4u;
}
void rt_ais_cal_reset(RtAisCal *,bool clear);
void rt_ais_cal_sample(RtAisCal *,uint16_t raw[RT_AIS_TRACE_N],uint32_t sample,uint16_t value);
void rt_ais_cal_work(RtAisCal *,uint16_t raw[RT_AIS_TRACE_N]);
bool rt_ais_cal_searching(const RtAisCal *);
#endif
