#ifndef RT_BSP_CMX868_H
#define RT_BSP_CMX868_H
#include "bsp_mmio.h"
#include <stdbool.h>
typedef enum {CMX_OFF,CMX_STARTING,CMX_WATCH,CMX_FAILED} bsp_cmx_state;
typedef enum {CMX_TONES,CMX_BELL202,CMX_V23,CMX_GPIO_RX} bsp_cmx_mode;
/* Stable diagnostic codes shown on the radio. Do not relax hardware gates. */
typedef enum {CMX_E_NONE,CMX_E_CLOCK,CMX_E_PB4_MODE,CMX_E_PB4_HIGH,
 CMX_E_LOCK,CMX_E_MUX,CMX_E_NO_REPLY,CMX_E_READY_TIMEOUT,
 CMX_E_READY_LOST,CMX_E_FSK_STATUS,CMX_E_STATE,CMX_E_PB4_LOW} bsp_cmx_error;
typedef struct {
 const bsp_mmio *m;
 void (*delay_us)(void *,unsigned);
 uint32_t saved[2][5],next,deadline,last_poll,max_poll_gap,polls,edges;
 uint16_t status,clock_bit;
 uint8_t step,word,tones,pb4_config; /* mode[7:6], AF[5:2], pull[1:0] */
 bool owned,armed,polled,status_valid,pb4_changed;
 bsp_cmx_error error;
 bsp_cmx_state state;
 bsp_cmx_mode mode;
} bsp_cmx868;
/* Experimental related-V2 C-BUS / stock 1.16 alternate GPIO RX.
 * GPIO RX only enables PA0 and reads PA2, no TMR3, PF1, PC3 or PA1 changes.
 * No TX, no PB4 output drive, no PB7 writes.
 * Only exact reset-like PB4 AF0/pull-up may be temporarily set to input.
 * Caller must explicitly enable in exclusive RX bench after board check.
 * 11.0592 MHz = related stock clock; alternate 12.288 MHz explicit. */
uint8_t bsp_cmx868_next_selection(uint8_t selection,bsp_cmx_error error);
int bsp_cmx868_start(bsp_cmx868 *,const bsp_mmio *,void (*)(void *,unsigned),uint32_t,bool);
int bsp_cmx868_start_mode(bsp_cmx868 *,const bsp_mmio *,void (*)(void *,unsigned),uint32_t,bool,bsp_cmx_mode);
void bsp_cmx868_stop(bsp_cmx868 *);
void bsp_cmx868_rearm(bsp_cmx868 *); /* ignore asserted tones across gap/retune */
int bsp_cmx868_service(bsp_cmx868 *,uint32_t); /* +1 fresh rising tone edge, +2 new FSK/GPIO level, 0 none, -1 failed */
#endif

