#ifndef BSP_BOOT_H
#define BSP_BOOT_H
#include "diag_app.h"
#include "bsp_startup.h"
#include "bsp_clock.h"
#include "bsp_rf.h"
#include "bsp_uart.h"
typedef enum {BOOT_CPU,BOOT_LOW,BOOT_CLOCK,BOOT_RF_BUS,BOOT_RF_OFF,BOOT_UART,BOOT_READY,BOOT_STAGE_COUNT} bsp_boot_stage;
typedef struct {diag_app app;bsp_identity identity;bsp_clock_profile clock;bsp_rf rf;bsp_uart uart;int result[BOOT_STAGE_COUNT];unsigned stage;uint8_t ready;} bsp_boot;
typedef struct {
 void *ctx;
 int (*cpu)(void *,bsp_identity *);
 int (*low)(void *);
 int (*clock)(void *,bsp_clock_profile *);
 int (*rf_bus)(void *,bsp_rf *);
 int (*rf_off)(void *,bsp_rf *);
 int (*uart)(void *,bsp_uart *,const bsp_clock_profile *);
} bsp_boot_ops;
/* Model of the post-RAM startup. No stage runs following a failed prerequisite. */
int bsp_boot_run(bsp_boot *,const bsp_boot_ops *);
#endif
