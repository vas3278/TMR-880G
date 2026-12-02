#ifndef TR_LCD_DIRTY_H
#define TR_LCD_DIRTY_H
#include "display.h"
#include <string.h>
/* Exact page comparisons, no hashes or CRC collisions. Existing framebuffer
 * is the last fully transferred image whenever pending==0. */
typedef struct {TrDisplayView view;uint8_t pending;bool valid;} TrLcdDirty;
static inline bool tr_lcd_view_changed(TrLcdDirty *d, const TrDisplayView *v){
 if(d->valid&&!memcmp(&d->view,v,sizeof *v))return false;
 memcpy(&d->view,v,sizeof *v);d->valid=true;return true;
}
static inline uint8_t tr_lcd_diff(const uint8_t status[128],const uint8_t frame[7][128],const uint8_t old_status[128],const uint8_t old_frame[7][128]){
 uint8_t m=memcmp(status,old_status,128)?1:0;
 for(unsigned i=0;i<7;i++)if(memcmp(frame[i],old_frame[i],128))m|=1u<<(i+1);
 return m;
}
static inline unsigned tr_lcd_next(uint8_t pending){for(unsigned i=0;i<8;i++)if(pending&(1u<<i))return i;return 8;}
#endif
