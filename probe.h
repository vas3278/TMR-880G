#ifndef TR_PROBE_H
#define TR_PROBE_H
#include <stdint.h>
#include <stdbool.h>
#define TR_PROBE_MAX 64
typedef struct {uint16_t rssi,voice; uint8_t noise,glitch;} TrProbeSample;
typedef struct {uint32_t hz, elapsed_us; TrProbeSample sample;} TrProbeRow;
typedef struct {void *ctx; bool (*tune_rx)(void *,uint32_t); bool (*read)(void *,TrProbeSample *); uint32_t (*clock_us)(void *);} TrProbeIO;
typedef struct {TrProbeRow rows[TR_PROBE_MAX]; uint32_t hz,start,next,period,tune_us; unsigned count,target; bool running,failed;} TrProbe;
bool tr_probe_start(TrProbe *,const TrProbeIO *,uint32_t hz,uint32_t period_us,unsigned count);
void tr_probe_tick(TrProbe *,const TrProbeIO *);
#endif
