#ifndef BSP_NOR_ID_H
#define BSP_NOR_ID_H
#include "bsp_mmio.h"
#include <stddef.h>
int bsp_nor_id(const bsp_mmio *,void (*delay)(void *,unsigned),uint8_t id[3]);
/* Read-only calibration region, bounded 32 bytes per transaction. */
int bsp_nor_read_cal(const bsp_mmio *,void (*delay)(void *,unsigned),uint32_t,uint8_t *,size_t);
#endif
