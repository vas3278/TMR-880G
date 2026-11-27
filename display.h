#ifndef TR_DISPLAY_H
#define TR_DISPLAY_H
#include <stdint.h>
#include <stdbool.h>
#include "triple.h"
#include "squelch.h"
#include "probe.h"
typedef struct { TrMode mode; TrMod mod; uint16_t channel; uint32_t hz; uint8_t sql_level; bool enabled; int8_t age; bool signal; uint8_t strength; } TrDisplayRow;
typedef struct { TrDisplayRow row[3]; bool diagnostic,diag_valid; TrProbeSample diag_raw; int32_t diag_cum[4]; uint8_t diag_count; uint32_t diag_age,diag_seq; uint16_t norm_gain[4]; int16_t norm_offset[4]; uint8_t norm_item,diag_phase; uint8_t selected,sql_default; int8_t rx, tx; uint8_t battery; bool syl; TrPower power,default_power; uint8_t edit,n,menu,submenu; uint32_t step_hz; uint16_t settle_ms,window_ms,syl_settle_ms,syl_window_ms,auto_hang_ms,syl_hang_ms,tot_s,auto_zero_s,syl_zero_s; uint32_t digits; bool locked; uint8_t notice; } TrDisplayView;
/* Page-major, bit 0 at top; page zero is status line. */
void tr_display(uint8_t out[8][128], const TrDisplayView *v);
void tr_display_split(uint8_t status[128],uint8_t frame[7][128],const TrDisplayView *v);
void tr_display_view(TrDisplayView *v, const TrState *s, const TrSquelch q[3], uint32_t now, int rx, int tx, unsigned battery);
#endif
