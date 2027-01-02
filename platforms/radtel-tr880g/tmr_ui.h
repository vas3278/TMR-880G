#ifndef RT_TMR_UI_H
#define RT_TMR_UI_H
#include "../../triple/display.h"
#include "tmr_ais.h"
#ifdef RT_AIS_UNIFIED
#include "rx_unified.h"
#include "tmr_status.h"
typedef struct {uint64_t total;uint32_t min,count;} RtSettleFree;
/* Remaining guard after one foreground service pass; not idle-clock accounting. */
static inline void rt_settle_free(RtSettleFree*s,uint32_t now,uint32_t until){
 int32_t left=(int32_t)(until-now);uint32_t us=left>0?(uint32_t)left:0u;
 if(s->count==UINT32_MAX)return;
 if(!s->count||us<s->min)s->min=us;
 s->total+=us;s->count++;
}
#endif
typedef struct {
#ifdef RT_AIS_UNIFIED
#ifdef RT_AIS_MONO
 RtAisRate ais_rate;
#endif
 const RtStatus *status;bool time_qualified,timing_valid,stack_guard_ok;uint8_t gps_fifo_peak;
 RtSettleFree settle_free[2]; /* VRS, AIS; average/minimum remaining us */
 uint32_t gps_cap_max_us,gps_parse_max_us,settle_max_us,switch_max_us;uint32_t gps_uart_errors,gps_stage_overruns; /* aggregate, software subset */void (*work_service)(void);
 const RtRxUnified *rx_shared;bool tmr_rx_off,ais_rx_off,ais_paused,ais_diag,ais_fault;uint32_t ais_selection_mmsi;unsigned ais_selection_index;
#endif
 int scene;bool tx_known,tx_active,battery_valid;uint8_t gps_state,ais_saved,battery_dv;
#ifdef RT_AIS_LIVE
 RtTmrAis *ais_store;const TrDisplayView *radio_view;uint32_t now;bool ais_drawn;
#endif
} RtTmrUi;
/* GPS: 0 no verified data, 1 recent valid NMEA sentence (not a fix), 2 RX error.
 * AIS saved count is historical, not simultaneous reception. */
int rt_tmr_ui_tx_status(RtTmrUi *,bool active);
int rt_tmr_ui_update(RtTmrUi *,const TrDisplayView *,bool rf_fault,bool tx_available);
#ifdef RT_AIS_LIVE
int rt_tmr_ui_ais(RtTmrUi *,RtTmrAis *,unsigned first);
#else
int rt_tmr_ui_ais(RtTmrUi *,const RtTmrAis *,unsigned first);
#endif
#endif

