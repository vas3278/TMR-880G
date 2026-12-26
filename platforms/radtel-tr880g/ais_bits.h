#ifndef RT_AIS_BITS_H
#define RT_AIS_BITS_H
#include "ais_decode.h"
typedef struct {uint8_t raw[160],shift,prev,history_n;uint16_t history;unsigned n;bool have_prev,in_frame;} RtAisBits;
typedef struct {uint32_t flags,closed,format_bad,fcs_bad,fcs_ok,payload_bad,overflow,no_flag,timeout;} RtAisBitStats;
int rt_ais_symbol_observed(RtAisBits *,bool,uint32_t,RtAisMessage *,RtAisBitStats *);
/* Input is recovered NRZI symbol level at 9600 symbols/s, not audio samples. */
int rt_ais_symbol(RtAisBits *,bool,uint32_t,RtAisMessage *);
#endif

