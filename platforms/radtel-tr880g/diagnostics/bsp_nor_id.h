#ifndef BSP_NOR_ID_H
#define BSP_NOR_ID_H
#include "bsp_mmio.h"
int bsp_nor_id(const bsp_mmio *,void (*delay)(void *,unsigned),uint8_t id[3]);
#endif
