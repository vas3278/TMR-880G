#ifndef RT_UI_NATIVE_H
#define RT_UI_NATIVE_H
#include "ais_model.h"
#include "../../triple/display.h"
typedef struct {void *ctx;void (*rect)(void*,int,int,int,int,uint16_t);void (*line)(void*,int,int,int,int,uint16_t);void (*text)(void*,int,int,int,int,const char*,uint16_t,unsigned);} RtUiCanvas;
/* Clipped drawing primitives; host preview contract, not DMA adapter. */
void rt_ui_footer(const RtUiCanvas*,const RtAisStore*,const RtAisView*);
void rt_ui_list(const RtUiCanvas*,const RtAisStore*,const RtAisView*,unsigned);
void rt_ui_plot(const RtUiCanvas*,const RtAisStore*,const RtAisView*,float,bool);
void rt_ui_tmr(const RtUiCanvas*,const TrDisplayView*,bool);
#endif
