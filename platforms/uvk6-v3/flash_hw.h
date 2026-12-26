#ifndef TR_V3_FLASH_HW_H
#define TR_V3_FLASH_HW_H
#include "nor_store.h"
/* Read-only by default. No automatic erase or program on initialization. */
bool tr_v3_flash_bind(TrNorIO *);
#endif
