#ifndef RT_BSP_NV_H
#define RT_BSP_NV_H
#include "../tmr_store.h"
#include "bsp_guard.h"
/* The verified F423xC application linker owns the journal; no NOR access. */
bool bsp_nv_open(const bsp_identity *,uint32_t core_hz,RtNvIO *);
#endif
