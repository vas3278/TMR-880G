#ifndef TR_V3_RX_HW_H
#define TR_V3_RX_HW_H
#include "triple/runtime.h"
/* Caller must initialize board and BK4819 and guarantee PA is off. */
void tr_v3_rx_bind(TrRuntime *,TrRxIO *);
void tr_v3_rx_invalidate(void);
#endif
