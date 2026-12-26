#ifndef RT_BSP_GUARD_H
#define RT_BSP_GUARD_H
#include <stdint.h>
typedef struct {uint32_t pid,series,flash_kib,ipsr,control,lexten,locks_a,locks_b,locks_c,locks_f;} bsp_identity;
typedef enum {BSP_OK,BSP_CONTEXT,BSP_IDENTITY,BSP_LEXT,BSP_LOCK,BSP_IO,BSP_RF} bsp_result;
typedef struct {
 void *ctx;
 int (*stop_masters)(void *);
 int (*low_outputs)(void *,unsigned,uint16_t);
 int (*check_low)(void *,unsigned,uint16_t);
 int (*rf_read)(void *,unsigned,uint8_t,uint16_t *);
 int (*rf_write)(void *,unsigned,uint8_t,uint16_t);
} bsp_io;
bsp_result bsp_guard(const bsp_identity *);
bsp_result bsp_rf_verify_off(const bsp_io *);
bsp_result bsp_quiesce(const bsp_identity *,const bsp_io *);
#endif
