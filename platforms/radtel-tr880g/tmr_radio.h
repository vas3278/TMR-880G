#ifndef RT_TMR_RADIO_H
#define RT_TMR_RADIO_H
#include "../../triple/runtime.h"
#include "diagnostics/bsp_rf.h"
typedef struct {bsp_rf *rf;uint32_t hz;TrMod mod;bool tuned,fault,muted;uint32_t tunes,samples,errors;} RtTmrRadio;
void rt_tmr_radio_init(RtTmrRadio *,bsp_rf *);
TrRxIO rt_tmr_radio_io(RtTmrRadio *);
void rt_tmr_radio_off(RtTmrRadio *);
TrKey rt_tmr_key(uint16_t matrix);
uint8_t rt_tmr_ptt(unsigned main,unsigned adc);
#endif
