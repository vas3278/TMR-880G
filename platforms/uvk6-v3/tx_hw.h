#ifndef TR_V3_TX_HW_H
#define TR_V3_TX_HW_H
#include "triple/runtime.h"
bool tr_v3_tx_inhibit(void *);
void tr_v3_tx_bind(TrState *,TrTxIO *);
void tr_v3_tx_tone(void *,unsigned);
void tr_v3_led(void *,uint8_t);
#endif
