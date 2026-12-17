#ifndef RT_TMR_TELEMETRY_H
#define RT_TMR_TELEMETRY_H
#include "diagnostics/bsp_uart.h"
#include "../../triple/window_diag.h"
typedef struct {uint32_t rejected_baud;} RtTmrTelemetry;
/* Same core W83 bytes and menu state as V3. No ASCII runtime multiplexing. */
void rt_tmr_telemetry(RtTmrTelemetry *,bsp_uart *,TrWindowDiag *,bool,uint32_t,uint32_t);
#endif
