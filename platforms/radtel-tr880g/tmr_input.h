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
typedef struct {RtTmrPttGate main,side;uint8_t side_held;} RtTmrPttInputs;
/* PC2 C nominal = 1310 counts, stateless admission begins at 1300.
 * A fresh, already-qualified C key gets 100 counts of hold hysteresis.
 * This is NOT a new-press window: boot, release, invalid/other keys and
 * lost ADC freshness clear the hold. Known invalid 1080/ALARM stay invalid. */
static inline uint8_t rt_tmr_ptt_hold(const RtTmrPttInputs *g,uint8_t physical,unsigned adc,bool fresh){
 if(fresh&&g->side.armed&&g->side_held==4u&&physical==0xffu&&adc>=1200u&&adc<1300u)return 4u;
 return physical;
}
static inline uint8_t rt_tmr_ptt_inputs(RtTmrPttInputs *g,bool main_down,bool main_ok,uint8_t side,bool side_ok,uint32_t now_us){
 uint8_t m=rt_tmr_ptt_gate(&g->main,main_down?1u:0u,main_ok,now_us);
 uint8_t s=rt_tmr_ptt_gate(&g->side,side,side_ok&&(side==0||side==2||side==4),now_us);
 g->side_held=s;return m|s;
}
/* ALARM is an independent UI gesture, never a PTT value. Require a
 * qualified release and a continuous fresh 600 ms hold, fire once. */
typedef struct {uint32_t since;bool armed,held,fired,idle;} RtAlarmKey;
static inline bool rt_alarm_tick(RtAlarmKey*k,unsigned adc,bool fresh,uint32_t now){
 if(!fresh){*k=(RtAlarmKey){0};return false;}
 if(adc>=4000u&&adc<=4095u){
  if(!k->idle){k->since=now;k->idle=true;k->armed=false;}
  if(now-k->since>=20u)k->armed=true;
  k->held=k->fired=false;return false;
 }
 k->idle=false;
 if(adc<2850u||adc>3100u){*k=(RtAlarmKey){0};return false;}
 if(!k->armed)return false;
 if(!k->held){k->held=true;k->since=now;return false;}
 if(!k->fired&&now-k->since>=600u){k->fired=true;k->armed=false;return true;}
 return false;
}
#endif

