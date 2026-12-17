#ifndef BSP_UART_H
#define BSP_UART_H
#include "bsp_mmio.h"
#include "diag_events.h"
typedef struct {const bsp_mmio *io;uint32_t baud,clock_hz;uint8_t ready;} bsp_uart;
int bsp_uart6_init(bsp_uart *,const bsp_mmio *,uint32_t,uint32_t);
/* Binary TX: no formatting, no waiting, at most 128 bytes per visit. */
size_t bsp_uart6_write(bsp_uart *,const uint8_t *,size_t);
int bsp_uart6_idle(const bsp_uart *);
size_t bsp_uart6_drain(bsp_uart *,diag_log *,size_t);
#endif
