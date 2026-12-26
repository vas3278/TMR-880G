#ifndef BSP_LCD_DMA_H
#define BSP_LCD_DMA_H
#include "lcd_queue.h"
#include "bsp_mmio.h"
typedef struct {
 const bsp_mmio *m;const uint8_t *source;uint16_t bytes;
 uint32_t started;uint8_t header[11],pos,state;
 int fault;
} bsp_lcd_dma;
int bsp_lcd_dma_init(bsp_lcd_dma *,const bsp_mmio *);
int bsp_lcd_dma_start(void *,lcdq_rect,const uint8_t *,size_t,uint32_t);
int bsp_lcd_dma_poll(void *,uint32_t);
int bsp_lcd_dma_suspend(bsp_lcd_dma *);
int bsp_lcd_dma_divider(bsp_lcd_dma *,unsigned);
#endif
