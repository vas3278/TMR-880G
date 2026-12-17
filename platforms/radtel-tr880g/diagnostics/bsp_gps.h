#ifndef BSP_GPS_H
#define BSP_GPS_H
#include "bsp_mmio.h"
#include "diag_stream.h"
#include "diag_events.h"
typedef struct {
 const bsp_mmio *m;diag_stream *stream;diag_log *log;
 uint32_t pclk,baud,started,bytes,errors,raw_lost,raw_at,report_at;
 uint32_t offset;unsigned candidate,locked,raw_n,rate_index;
 uint8_t raw[48];
} bsp_gps;
/* log may be NULL in production: receive/parse only, no research capture. */
int bsp_gps_init(bsp_gps *,const bsp_mmio *,diag_stream *,diag_log *,uint32_t,uint32_t);
int bsp_gps_poll(bsp_gps *,uint32_t);
#endif
