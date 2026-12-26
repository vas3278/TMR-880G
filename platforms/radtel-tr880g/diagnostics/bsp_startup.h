#ifndef BSP_STARTUP_H
#define BSP_STARTUP_H
#include "bsp_mmio.h"
typedef struct {uint32_t pid,series,flash_kib,ipsr,control;} bsp_cpu_identity;
/* CPU registers and flash size supplied by the target binding. */
bsp_result bsp_startup_prepare(const bsp_mmio *,const bsp_cpu_identity *,bsp_identity *);
#endif
