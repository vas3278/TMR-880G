#ifndef RT_AIS_DEMOD_H
#define RT_AIS_DEMOD_H
#include "ais_bits.h"
#define RT_AIS_SAMPLE_RATE 48000u
#define RT_AIS_SYMBOL_RATE 9600u
#define RT_AIS_PHASES 5u
/* Experimental discriminator slicer, exactly 48ksps, signed PCM, first-order adaptive DC removal.
 * Not IQ demodulation or a validated clock/frequency recovery loop. */
typedef struct {RtAisBits phase[RT_AIS_PHASES];int32_t hist[3];int32_t sum,dc_q8;uint8_t index,phase_index,filled;uint32_t samples,frames,bad;} RtAisDemod;
void rt_ais_demod_reset(RtAisDemod *);
int rt_ais_demod_sample(RtAisDemod *,int16_t,uint32_t,RtAisMessage *);
bool rt_ais_demod_busy(const RtAisDemod *);
#endif
