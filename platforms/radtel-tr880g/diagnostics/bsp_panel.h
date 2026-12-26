#ifndef BSP_PANEL_H
#define BSP_PANEL_H
#include "diag_app.h"
int bsp_panel_init(void);
int bsp_panel_keys_init(void);
int bsp_panel_ptt_init(void);
unsigned bsp_panel_ptt(void);
int bsp_panel_adc_init(void);
int bsp_panel_adc_init_until(uint32_t (*clock_us)(void),uint32_t deadline);
/* PA7 battery input, shares ADC1 with PC2 side keys. RX-only call, never
 * during AIS. Returns 1 with fresh battery AND restored side conversion. */
int bsp_panel_battery_init(void);
int bsp_panel_battery_adc(uint32_t (*clock_us)(void),unsigned *battery,unsigned *side);
int bsp_panel_scan(uint16_t *matrix,unsigned *ptt);
int bsp_panel_adc(unsigned *raw);
int bsp_panel_draw(unsigned cell,int down,int seen);
int bsp_panel_status(unsigned rf_ok,unsigned keys_ok,unsigned adc_ok);
int bsp_panel_raw(unsigned raw);
int bsp_panel_service(uint32_t now);
/* Each output is optional; NULL means do not return that metric. */
void bsp_panel_metrics(uint32_t *bytes,uint32_t *strips,unsigned *pending);
int bsp_panel_key_step(uint32_t now_cycles,uint16_t *matrix);
int bsp_panel_adc_step(uint32_t now_cycles,unsigned *raw);
/* Discard old pending conversion and acquire fresh data in <=2ms.
 * clock callback returns monotonic microseconds, wrap safe. */
int bsp_panel_adc_fresh(uint32_t (*clock_us)(void),unsigned *raw);
int bsp_panel_set_clock(uint32_t hz);
#include "../ais_rate.h"
#if RT_ML_SPS==4
#define BSP_AIS_BLOCK 128u
#else
#define BSP_AIS_BLOCK 256u
#endif
int bsp_panel_ais_acquire(uint32_t core_hz,uint32_t timer_hz);
int bsp_panel_ais_acquire_until(uint32_t core_hz,uint32_t timer_hz,uint32_t (*clock_us)(void),uint32_t deadline);
int bsp_panel_ais_prepare_until(uint32_t (*clock_us)(void),uint32_t deadline);
int bsp_panel_ais_prepare(void); /* arm ADC/DMA with trigger stopped */
int bsp_panel_ais_start(void);
/* Engineering acquisition only: exact divider returned, timer stopped. */
int bsp_panel_air_rate(unsigned sps,uint16_t *divider);
void bsp_panel_ais_pause(void);
int bsp_panel_ais_read(uint16_t out[BSP_AIS_BLOCK]); /* 1 block, 0 pending, -2 gap, -1 fatal */
/* Snapshot DMA producer cursor in current capture epoch, relative to consumer.
 * False if overflow/ambiguous flags; modem hint must then be discarded. */
int bsp_panel_ais_position(uint32_t consumed,uint32_t *position);
int bsp_panel_ais_release(void);
int bsp_panel_ais_release_until(uint32_t (*clock_us)(void),uint32_t deadline);
int bsp_panel_ais_led_init(void);
int bsp_panel_ais_led(unsigned color); /* 0 off, 1 green, 2 yellow (R+G) */
int bsp_panel_resume(unsigned spi_div);
int bsp_panel_suspend(void);
int bsp_panel_bench(unsigned pattern,unsigned value);
#include "lcd_queue.h"
#include <stdbool.h>
int bsp_panel_scene(lcdq_render,void *);
int bsp_panel_zone(unsigned,lcdq_rect,const void *,size_t);
void bsp_panel_priority(unsigned id);
void bsp_panel_light(bool);
unsigned bsp_panel_glyph(char,unsigned);
int bsp_panel_spi_div(unsigned div);
#endif


