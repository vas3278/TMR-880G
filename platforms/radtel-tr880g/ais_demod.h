#ifndef RT_AIS_DEMOD_H
#define RT_AIS_DEMOD_H
#include "ais_bits.h"
#include "../../triple/ais_settings.h"
#define RT_AIS_SAMPLE_RATE 48000u
#define RT_AIS_SYMBOL_RATE 9600u
#define RT_AIS_PHASES 5u
#define RT_AIS_HISTORY 128u
#define RT_AIS_AGILE_HISTORY 16u
typedef struct {
 RtAisBits level_bits,delta_bits;
 int32_t symbol[RT_AIS_AGILE_HISTORY],upper,lower,prior;
 uint32_t next_q8;int32_t period_q16,noise;
 uint16_t count;uint8_t seed_symbols;bool active,flag,delta_level,level_live,delta_live;
} RtAisAgile;
/* ADC-only baseline remains live alongside preamble-locked adaptive receiver.
 * All indices are relative to the current uninterrupted ADC capture. */
typedef struct {
 TrAisBandSettings settings;uint8_t noise_value;bool noise_valid;
 RtAisBitStats bit_stats;
 RtAisBits phase[RT_AIS_PHASES],locked_bits;RtAisAgile agile;
 int32_t hist[3],sum,dc_q8;
 uint8_t index,phase_index,filled;
 uint32_t samples,frames,bad;
 int16_t pcm[RT_AIS_HISTORY];
 int32_t tone_i,tone_q,tone_sum,tone_sq;
 int32_t short_i,short_q,short_sum,short_sq;
 uint8_t tone_phase,tone_filled;
 uint16_t corr; /* normalized squared 2400 Hz correlation, permille */
 uint32_t candidates,preambles,short_preambles,assisted_preambles,adaptive_frames,baseline_frames,modem_hints;
 uint32_t hint_sample,lock_sample,next_q8,agile_frames,delta_frames,slow_frames;
 uint8_t last_path; /* 1 legacy, 2 slow, 3 agile level, 4 agile delta */
 int32_t period_q16,track_dc_q8,track_amp_q8;
 uint16_t track_symbols;
 bool candidate_short,candidate_assisted,candidate_confirmed,tone_latched;
 bool hint_valid,locked,track_flag,track_prev,baseline_disabled,adaptive_disabled,agile_disabled,slow_disabled,short_disabled; /* host A/B switches; defaults false */
 int32_t prev_level;
} RtAisDemod;
void rt_ais_demod_reset(RtAisDemod *);
/* A modem rising edge is only a timing hint, never a packet or hard gate.
 * sample is the captured ADC write cursor at the status read. */
void rt_ais_demod_hint(RtAisDemod *,uint32_t sample);
int rt_ais_demod_sample(RtAisDemod *,int16_t,uint32_t,RtAisMessage *);
void rt_ais_demod_reject(RtAisDemod *);
bool rt_ais_demod_busy(const RtAisDemod *);
#endif

