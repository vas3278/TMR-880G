#ifndef TR_TIMING_H
#define TR_TIMING_H
#include <stdint.h>
typedef struct {uint32_t count,min,max;} TrTiming;
static inline void tr_timing_add(volatile TrTiming *s,uint32_t n){if(!s->count||n<s->min)s->min=n;if(n>s->max)s->max=n;if(s->count!=UINT32_MAX)s->count++;}
#endif
