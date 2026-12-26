#ifndef RT_AIS_TRACE_H
#define RT_AIS_TRACE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define RT_AIS_TRACE_PRE 256u
#define RT_AIS_TRACE_POST 1280u
#define RT_AIS_TRACE_N (RT_AIS_TRACE_PRE+RT_AIS_TRACE_POST)
#define RT_AIS_TRACE_HEADER 32u
typedef struct {
 uint16_t raw[RT_AIS_TRACE_N],pos,have,left,offset,crc;
 uint16_t lo,hi,spread;
 uint32_t baseline_q8,seq,sent,first,ms,quiet;
 uint8_t window,changed,channel,profile,reason;
 bool armed,ready,error;
} RtAisTrace;
typedef size_t (*RtAisTraceWrite)(void *,const uint8_t *,size_t);
void rt_ais_trace_arm(RtAisTrace *,bool);
void rt_ais_trace_gap(RtAisTrace *);
void rt_ais_trace_sample(RtAisTrace *,uint16_t,uint32_t,uint32_t,uint8_t,uint8_t,bool);
void rt_ais_trace_drain(RtAisTrace *,RtAisTraceWrite,void *);
#endif
