#ifndef RT_TMR_TX_H
#define RT_TMR_TX_H
#include "tmr_radio.h"
#define RT_CAL_BYTES (32u+9u*112u)
typedef struct {uint8_t data[RT_CAL_BYTES];bool valid;} RtTmrCal;
typedef struct {uint32_t code;uint16_t deviation,pa,filter3k,filter300a,filter300b;uint8_t gate;} RtTmrTxPlan;
typedef struct {RtTmrRadio *radio;const TrState *state;const RtTmrCal *cal;RtTmrTxPlan plan;uint32_t since;unsigned owner;bool pending,active,dirty,waiting,link_ready,fault,inhibited;} RtTmrTx;
bool rt_tmr_tx_plan(const RtTmrCal *,uint32_t,TrMod,TrPower,RtTmrTxPlan *);
void rt_tmr_tx_init(RtTmrTx *,RtTmrRadio *,const TrState *,const RtTmrCal *);
TrTxIO rt_tmr_tx_io(RtTmrTx *);
void rt_tmr_tx_service(RtTmrTx *,uint32_t now_us,uint8_t raw);
#endif
