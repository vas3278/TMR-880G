#ifndef BSP_GPS_H
#define BSP_GPS_H
#include "bsp_mmio.h"
#include "diag_stream.h"
#include "diag_events.h"
#define BSP_GPS_STAGE_CAP 24u
#define BSP_GPS_STAGE_HIGH 16u
typedef struct {
 const bsp_mmio *m;diag_stream *stream;diag_log *log;
 uint32_t pclk,baud,started,bytes,errors,raw_lost,raw_at,report_at;
 uint32_t offset;unsigned candidate,locked,raw_n,rate_index;
 uint8_t raw[48];
 diag_sentence_fn sentence;void *sentence_ctx;
 uint32_t (*stamp)(void);uint32_t sentence_raw;
 /* Single foreground owner: RF boundaries capture only; defer NMEA
  * checksum/dispatch until an existing safe window. Stamp '$' on arrival. */
 uint32_t stage_stamp[BSP_GPS_STAGE_CAP];
 uint16_t stage[BSP_GPS_STAGE_CAP];
 uint8_t stage_head,stage_count,stage_gap,stage_peak;
 uint32_t (*timing_clock)(void); /* optional 1 MHz free-running counter */
 uint32_t capture_max_us,parse_max_us,stage_overruns; /* errors includes UART and stage overrun events */
} bsp_gps;
/* log may be NULL in production: receive/parse only, no research capture. */
int bsp_gps_init(bsp_gps *,const bsp_mmio *,diag_stream *,diag_log *,uint32_t,uint32_t);
void bsp_gps_capture(bsp_gps *);
int bsp_gps_poll(bsp_gps *,uint32_t);
#endif

