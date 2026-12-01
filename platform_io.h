#ifndef TR_PLATFORM_IO_H
#define TR_PLATFORM_IO_H
#include "runtime.h"
#include <stddef.h>
/* Hardware callbacks must be nonblocking except explicit storage operations.
 * Display pages retain the existing 128x64 logical canvas.
 * Storage offsets are logical, never physical calibration addresses. */
typedef struct {
 void *ctx;
 uint32_t (*clock_us)(void *);
 TrKey (*poll_keys)(void *,uint8_t *raw_ptt);
 unsigned (*battery_level)(void *);
 bool (*tx_inhibit)(void *);
 void (*backlight)(void *,uint8_t);
 void (*led)(void *,uint8_t);
 bool (*display_page)(void *,unsigned,const uint8_t[128]);
 bool (*storage_read)(void *,uint32_t,uint8_t *,size_t);
 bool (*storage_write)(void *,uint32_t,const uint8_t *,size_t);
 bool (*uart_config)(void *,uint32_t);
 size_t (*uart_write)(void *,const uint8_t *,size_t);
 TrRxIO rx;
 TrTxIO tx;
} TrPlatformIO;
static inline bool tr_platform_ready(const TrPlatformIO *p){
 return p && p->clock_us && p->poll_keys && p->battery_level &&
 p->tx_inhibit && p->backlight && p->led && p->display_page &&
 p->storage_read && p->storage_write &&
 p->rx.mute && p->rx.tune && p->rx.sample &&
 p->tx.start && p->tx.active && p->tx.stop;
}
#endif
