#ifndef RT_TMR_INPUT_H
#define RT_TMR_INPUT_H
#include <stdint.h>
#include <stdbool.h>
/* An invalid PTT observation must stop TX, NOT freeze the shared UI/RX
 * scheduler in TX_FAULT. Convert it to release for the core, but independently
 * disarm the hardware PTT adapter until 20 ms of valid all-key release.
 * This also handles boot-held PTT and disabled/unavailable TX. */
typedef struct {uint32_t since;bool tracking,armed;} RtTmrPttGate;
static inline uint8_t rt_tmr_ptt_gate(RtTmrPttGate *g,uint8_t physical,bool available,uint32_t now_us){
 if(!available||physical>7u){g->tracking=false;g->armed=false;return 0;}
 if(!physical){
  if(!g->tracking){g->tracking=true;g->since=now_us;}
  if(now_us-g->since>=20000u)g->armed=true;
  return 0;
 }
 g->tracking=false;
 return g->armed?physical:0;
}
#endif
