#ifndef BSP_TARGET_H
#define BSP_TARGET_H
#include "bsp_boot.h"
extern const bsp_mmio bsp_target_mmio;
bsp_result bsp_target_prepare(bsp_identity *);
int bsp_target_boot(void);
int bsp_target_service(void);
#endif
