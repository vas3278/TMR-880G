#ifndef RT_BSP_CMX868_H
#define RT_BSP_CMX868_H
#include "bsp_mmio.h"
#include <stdbool.h>
typedef enum {CMX_OFF,CMX_STARTING,CMX_WATCH,CMX_FAILED} bsp_cmx_state;
typedef enum {CMX_TONES,CMX_BELL202,CMX_V23} bsp_cmx_mode;
typedef struct {
 const bsp_mmio *m;
 void (*delay_us)(void *,unsigned);
 uint32_t saved[2][5],next,deadline,last_poll,max_poll_gap,polls,edges;
 uint16_t status,clock_bit;
 uint8_t step,word,tones;
 bool owned,armed,polled;
 bsp_cmx_state state;
 bsp_cmx_mode mode;
} bsp_cmx868;
/* Experimental related-V2 C-BUS mapping only. No TX, no PB4/PB7 writes.
 * Caller must explicitly enable in exclusive RX bench after board check.
 * 11.0592 MHz = related stock clock; alternate 12.288 MHz explicit. */
int bsp_cmx868_start(bsp_cmx868 *,const bsp_mmio *,void (*)(void *,unsigned),uint32_t,bool);
int bsp_cmx868_start_mode(bsp_cmx868 *,const bsp_mmio *,void (*)(void *,unsigned),uint32_t,bool,bsp_cmx_mode);
void bsp_cmx868_stop(bsp_cmx868 *);
void bsp_cmx868_rearm(bsp_cmx868 *); /* ignore asserted tones across gap/retune */
int bsp_cmx868_service(bsp_cmx868 *,uint32_t); /* +1 fresh rising tone edge, +2 new FSK status, 0 none, -1 failed */
#endif
