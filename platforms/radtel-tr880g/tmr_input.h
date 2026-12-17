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
/* PB6 is independent of PC2. A failed side ADC must never disable PB6.
 * Each group needs its own qualified release; the shared core still owns
 * first-PTT arbitration and prevents a handoff while another PTT is held. */
typedef struct {RtTmrPttGate main,side;} RtTmrPttInputs;
static inline uint8_t rt_tmr_ptt_inputs(RtTmrPttInputs *g,bool main_down,bool main_ok,uint8_t side,bool side_ok,uint32_t now_us){
 uint8_t m=rt_tmr_ptt_gate(&g->main,main_down?1u:0u,main_ok,now_us);
 uint8_t s=rt_tmr_ptt_gate(&g->side,side,side_ok&&(side==0||side==2||side==4),now_us);
 return m|s;
}
#endif
