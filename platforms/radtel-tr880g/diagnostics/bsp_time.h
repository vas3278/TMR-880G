#ifndef RT_BSP_TIME_H
#define RT_BSP_TIME_H
#include "bsp_mmio.h"
#include <stdbool.h>
bool bsp_time_start(const bsp_mmio*,uint32_t);
uint32_t bsp_time_read(const bsp_mmio*);
bool bsp_time_watchdog(const bsp_mmio*);
#endif
