#ifndef RT_AIS_BITS_H
#define RT_AIS_BITS_H
#include "ais_decode.h"
typedef struct {uint8_t raw[160],shift,prev;unsigned n;bool have_prev,in_frame;} RtAisBits;
/* Input is recovered NRZI symbol level at 9600 symbols/s, not audio samples. */
int rt_ais_symbol(RtAisBits *,bool,uint32_t,RtAisMessage *);
#endif
