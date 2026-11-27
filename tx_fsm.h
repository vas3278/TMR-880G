#ifndef TR_TX_FSM_H
#define TR_TX_FSM_H
#include "triple.h"
typedef enum { TX_RX, TX_REQUEST, TX_ACTIVE, TX_RETURN, TX_FAULT } TrTxPhase;
typedef struct { TrTxPhase phase; int owner; uint32_t since; uint16_t tot_s; } TrTx;
typedef struct { void *ctx; bool (*start)(void *,unsigned,TrPower); bool (*active)(void *); void (*stop)(void *); } TrTxIO;
void tr_tx_init(TrTx *t);
void tr_tx_tick(TrTx *t,const TrTxIO *io,int request,TrPower power,bool inhibit,uint32_t now);
#endif
