#ifndef RT_TIME_SYNC_H
#define RT_TIME_SYNC_H
#include <stdint.h>
#include <stdbool.h>
/* Timer is nominal 1 MHz. UTC labels are coarse NMEA, not PPS.
 * Never set monotonic time from a calendar sentence. */
typedef enum {RT_ACQ_WAIT,RT_ACQ_SPAN,RT_ACQ_FIT,RT_ACQ_AMBIG,RT_ACQ_OK} RtAcqReason;
typedef struct {
 uint64_t raw,mono,phase_last,phase_ref,phase_ref_slot,gps_fit_at,gps_raw,utc_raw;
 uint32_t counter,fraction,gps_utc,utc_ms,epoch;
 int32_t ppm,q24,phase3,ais_ppm,gps_ppm;
 uint32_t gps_rate_raw[6],gps_rate_utc[6]; /* 5-minute rolling raw/UTC series */
 uint32_t acquire[6]; /* raw-us low words, bounded 90 s / calibrated 600 s span */
 /* Independent raw-time rate fits; signed correction is within +/-30000. */
 int16_t rate_samples[3],residual_us;
 uint16_t rate_bounds[3],ref_error_us;
 uint16_t uncertainty_ppm,phase_error_us,phase_uncertainty_ppm,ais_uncertainty_ppm,gps_uncertainty_ppm;
 uint8_t hits,misses,acquire_count,rate_count,rate_next,gps_count,acq_reason;
 bool gps_anchor,gps_rate,utc_valid,phase_rate,locked,residual_valid,gps_trained;
} RtTimeSync;
void rt_time_init(RtTimeSync*,uint32_t);
uint32_t rt_time_update(RtTimeSync*,uint32_t);
void rt_time_rebase(RtTimeSync*,uint32_t,bool);
void rt_time_gps(RtTimeSync*,uint32_t,uint32_t);
bool rt_time_utc_ms(const RtTimeSync*,uint32_t*);
uint64_t rt_time_at(const RtTimeSync*,uint64_t);
uint64_t rt_time_packet_slot(const RtTimeSync*,uint64_t);
uint64_t rt_time_slot(const RtTimeSync*,uint64_t,uint32_t*);
bool rt_time_phase(RtTimeSync*,uint64_t);
bool rt_time_qualified(const RtTimeSync*);
uint32_t rt_time_error(const RtTimeSync*);
/* Current engineering envelope for recurring local timer cells, not UTC/AIS phase. */
uint32_t rt_time_scan_error(const RtTimeSync*);
uint64_t rt_time_sample_raw(uint64_t,uint64_t,int32_t);
#endif


