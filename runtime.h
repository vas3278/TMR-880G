#ifndef TR_RUNTIME_H
#define TR_RUNTIME_H
#include "scheduler.h"
#include "controls.h"
#include "display.h"
#include "ptt.h"
#include "ptt_input.h"
#include "tx_fsm.h"
typedef struct {TrScheduler rx; TrControls keys; TrSquelch q[3]; int monitor; TrPtt ptt; TrPttInput input; TrTx tx; bool key_release_required; uint8_t notice; uint32_t notice_since; } TrRuntime;
void tr_runtime_init(TrRuntime *r);
/* RX-only: PTT never requests RF transmission. */
TrEvent tr_runtime_tick(TrRuntime *,TrState *,const TrRxIO *,uint32_t us,uint32_t ms,TrKey key,uint8_t raw_ptt);
TrEvent tr_runtime_tick_tx(TrRuntime *,TrState *,const TrRxIO *,const TrTxIO *,uint32_t us,uint32_t ms,TrKey,uint8_t raw,bool inhibit);
void tr_runtime_view(TrRuntime *,const TrState *,uint32_t ms,unsigned battery,TrDisplayView *);
#endif
