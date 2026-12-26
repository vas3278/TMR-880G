#ifndef TMR_LCD_QUEUE_H
#define TMR_LCD_QUEUE_H
#include <stdint.h>
#include <stddef.h>
#define LCDQ_W 240u
#define LCDQ_H 320u
#define LCDQ_ROWS 16u /* maximum height; actual height also depends on width */
#define LCDQ_ZONES 32u
#ifndef LCDQ_MODEL
#define LCDQ_MODEL 32u
#endif
#ifndef LCDQ_BYTES
/* Preserve the previous two 1920-byte buffers until SRAM headroom is
 * demonstrated: narrow zones <=60 px still get a full 16-row transfer. */
#define LCDQ_BYTES (LCDQ_W*4u*2u)
#endif
_Static_assert(LCDQ_BYTES >= LCDQ_W*2u, "one full display row must fit");
static inline unsigned lcdq_strip_rows(unsigned w){
 unsigned h=LCDQ_BYTES/(2u*w);return h>LCDQ_ROWS?LCDQ_ROWS:h;
}
typedef struct {uint16_t x,y,w,h;} lcdq_rect;
/* render writes exactly 2*w bytes, RGB565 MSB first, for one logical row.
 * Model is a private immutable snapshot. No blocking IO in render. */
typedef void (*lcdq_render)(void *,unsigned,const uint8_t *,lcdq_rect,unsigned,uint8_t *);
typedef struct {
 void *ctx;
 int (*start)(void *,lcdq_rect,const uint8_t *,size_t,uint32_t);
 int (*poll)(void *,uint32_t); /* 0 pending, 1 complete, <0 fatal; no wait */
} lcdq_bus;
typedef struct {lcdq_rect rect;uint32_t gen,work_gen;uint16_t next;uint8_t model[LCDQ_MODEL];
#ifndef RT_AIS_LIVE
 uint8_t work_model[LCDQ_MODEL];
#endif
} lcdq_zone;
typedef struct {
 lcdq_rect rect;uint32_t gen;unsigned zone,rows,state;
 uint8_t model[LCDQ_MODEL];
 _Alignas(4) uint8_t pixels[LCDQ_BYTES];
} lcdq_slot;
typedef struct {
 lcdq_zone zone[LCDQ_ZONES];lcdq_slot slot[2];
#ifdef RT_AIS_LIVE
 /* Whole-zone revision for one ordinary zone and one preemptive zone.
    DMA slots still own their full model and pixel buffers. */
 int work_id[2];uint8_t work_model[2][LCDQ_MODEL];
#endif
 lcdq_bus bus;lcdq_render render;void *ctx;
 uint32_t dirty,bytes,strips,coalesced;unsigned rr;
 int active,fault,priority;
} lcdq;
void lcdq_init(lcdq *,lcdq_bus,lcdq_render,void *);
int lcdq_submit(lcdq *,unsigned,lcdq_rect,const void *,size_t);
int lcdq_service(lcdq *,uint32_t);
unsigned lcdq_pending(const lcdq *);
void lcdq_priority(lcdq *,unsigned id);
#endif

