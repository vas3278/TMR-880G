#ifndef RT_TMR_UI_H
#define RT_TMR_UI_H
#include "../../triple/display.h"
#include "tmr_ais.h"
typedef struct {int scene;bool tx_known,tx_active;} RtTmrUi;
int rt_tmr_ui_tx_status(RtTmrUi *,bool active);
int rt_tmr_ui_update(RtTmrUi *,const TrDisplayView *,bool rf_fault,bool tx_available);
int rt_tmr_ui_ais(RtTmrUi *,const RtTmrAis *,unsigned first);
#endif
