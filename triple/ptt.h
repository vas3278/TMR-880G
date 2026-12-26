#ifndef TR_PTT_H
#define TR_PTT_H
#include "controls.h"
/* Input: independent debounced mask A=1 B=2 C=4. No RF operations here. */
typedef struct { bool armed; int8_t owner; } TrPtt;
void tr_ptt_init(TrPtt *p);
/* Returns requested owner or -1. Inhibit cancels and requires full release. */
int tr_ptt_tick(TrPtt *p, TrControls *c, TrState *s, uint8_t mask, bool inhibit);
#endif
