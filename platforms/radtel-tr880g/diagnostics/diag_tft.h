#ifndef DIAG_TFT_H
#define DIAG_TFT_H
#include <stdint.h>
#include <stddef.h>
typedef int (*diag_tft_cmd)(void *,uint8_t,const uint8_t *,size_t);
typedef int (*diag_tft_pixels)(void *,const uint8_t *,size_t);
/* Portrait MADCTL 0x08: CASET=X (240), RASET=Y (320), row-major pixels. */
int diag_tft_window(diag_tft_cmd,void *,unsigned,unsigned,unsigned,unsigned);
int diag_tft_solid(diag_tft_cmd,diag_tft_pixels,void *,unsigned,unsigned,unsigned,unsigned,uint16_t);
#endif
