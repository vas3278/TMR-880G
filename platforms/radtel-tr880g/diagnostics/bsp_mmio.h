#ifndef RT_BSP_MMIO_H
#define RT_BSP_MMIO_H
#include <stdint.h>
#include "bsp_guard.h"
typedef struct {
 void *ctx;
 uint32_t (*read)(void *,uint32_t);
 void (*write)(void *,uint32_t,uint32_t);
} bsp_mmio;
int bsp_mmio_low(const bsp_mmio *,unsigned,uint16_t);
int bsp_mmio_check_low(const bsp_mmio *,unsigned,uint16_t);
int bsp_mmio_stop_masters(const bsp_mmio *);
#endif
