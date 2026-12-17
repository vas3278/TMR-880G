#ifndef RT_TMR_UI_H
#define RT_TMR_UI_H
#include "../../triple/display.h"
typedef struct {int scene;} RtTmrUi;
int rt_tmr_ui_update(RtTmrUi *,const TrDisplayView *,bool rf_fault,bool tx_available);
#endif
