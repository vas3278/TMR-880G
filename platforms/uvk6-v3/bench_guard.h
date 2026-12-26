#ifndef TR_V3_BENCH_GUARD_H
#define TR_V3_BENCH_GUARD_H
#include "../../triple/tx_fsm.h"
/* A disabled transmitter is not a permanent radio fault. Keep RX/UI alive
 * while idle; still inhibit every physical PTT or live TX phase. */
static inline bool tr_v3_runtime_inhibit(bool inhibit,uint8_t raw,TrTxPhase phase){
 return inhibit&&(raw!=0||phase==TX_REQUEST||phase==TX_ACTIVE||phase==TX_ROGER);
}
#endif
