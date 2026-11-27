#ifndef TR_WINDOW_H
#define TR_WINDOW_H
#include "probe.h"
#define TR_WINDOW_DEPTH 32
#define TR_WINDOW_MAX 101
typedef struct {uint32_t hz,start,end,voice_sum,voice_delta,rssi_sum; uint16_t voice_min,voice_max,rssi_min,rssi_max; uint16_t noise_sum,glitch_sum; uint8_t count;} TrWindow;
typedef struct {uint32_t start,end,voice_sum,voice_delta,rssi_sum; uint16_t voice_min,voice_max,rssi_min,rssi_max,noise_sum,glitch_sum; uint8_t count;} TrStoredWindow;
typedef struct {TrStoredWindow entries[TR_WINDOW_DEPTH]; unsigned next,count; uint32_t hz;} TrWindowHistory;
void tr_window_begin(TrWindow *,uint32_t hz,uint32_t now);
bool tr_window_add(TrWindow *,TrProbeSample,uint32_t now,uint16_t *previous);
void tr_window_reset(TrWindowHistory *,uint32_t hz);
bool tr_window_push(TrWindowHistory *,const TrWindow *);
void tr_window_get(const TrWindowHistory *,unsigned index,TrWindow *);
unsigned tr_window_recent(const TrWindowHistory *,uint32_t now,TrWindow out[TR_WINDOW_DEPTH]);
void tr_window_cum(const TrWindowHistory *,const uint16_t gain[4],const int16_t offset[4],int32_t out[4]);
#endif
