#ifndef RT_TMR_RADIO_H
#define RT_TMR_RADIO_H
#include "../../triple/runtime.h"
#include "diagnostics/bsp_rf.h"
typedef struct {bsp_rf *rf;uint32_t hz;TrMod mod;bool tuned,fault,muted,fast_rx,last_tune_cold,prequiet_once;uint8_t rx_dac_gain;uint32_t tunes,samples,errors;} RtTmrRadio;
void rt_tmr_radio_init(RtTmrRadio *,bsp_rf *);
TrRxIO rt_tmr_radio_io(RtTmrRadio *);
void rt_tmr_radio_off(RtTmrRadio *);
/* Voice only, never called while AIS/AIR/TX owns RF. */
bool rt_tmr_radio_gain(RtTmrRadio *,unsigned);
/* RX-only handover: audio/link off, PA inhibited, RX power retained. */
void rt_tmr_radio_quiet(RtTmrRadio *);
TrKey rt_tmr_key(uint16_t matrix);
uint8_t rt_tmr_ptt(unsigned main,unsigned adc);
#endif
