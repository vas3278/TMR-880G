#ifndef TR_LOOP_H
#define TR_LOOP_H
#include "runtime.h"
typedef struct {
 uint32_t last,ms,rem,keys,key_since,light_since,light_manual_since;
 TrKey key,candidate;
 uint8_t raw;
 bool light_manual;
} TrLoop;
void tr_loop_init(TrLoop *,uint32_t);
uint32_t tr_loop_clock(TrLoop *,uint32_t);
bool tr_loop_keys_due(TrLoop *,uint32_t);
void tr_loop_key(TrLoop *,TrKey,uint8_t);
uint8_t tr_loop_light(TrLoop *,const TrState *,const TrRuntime *,TrEvent,bool);
bool tr_loop_display_due(const TrRuntime *,uint32_t,uint32_t);
#endif
