#include "tx_fsm.h"
#include <assert.h>
typedef struct {bool on,allow;unsigned starts,stops;} Mock;
static bool start(void *p,unsigned i,TrPower power){Mock*m=p;assert(i<3&&power<=TR_HIGH);m->starts++;if(m->allow)m->on=true;return m->allow;}
static bool active(void*p){return ((Mock*)p)->on;}
static void stop(void*p){Mock*m=p;m->on=false;m->stops++;}
int main(void){TrTx t;Mock m={.allow=true};TrTxIO io={&m,start,active,stop};tr_tx_init(&t);tr_tx_tick(&t,&io,0,TR_LOW,false,0);assert(t.phase==TX_REQUEST);m.on=true;tr_tx_tick(&t,&io,0,TR_LOW,false,1);assert(t.phase==TX_ACTIVE);tr_tx_tick(&t,&io,1,TR_LOW,false,2);assert(t.phase==TX_RETURN&&!m.on);tr_tx_tick(&t,&io,1,TR_LOW,false,3);assert(m.starts==1);tr_tx_tick(&t,&io,-1,TR_LOW,false,4);assert(t.phase==TX_RX);tr_tx_tick(&t,&io,2,TR_LOW,false,5);tr_tx_tick(&t,&io,2,TR_LOW,false,105);assert(t.phase==TX_FAULT);tr_tx_tick(&t,&io,-1,TR_LOW,false,106);m.allow=false;tr_tx_tick(&t,&io,0,TR_LOW,false,107);assert(t.phase==TX_FAULT);
 /* Invalid power must never reach the RF start callback. */
 tr_tx_tick(&t,&io,-1,TR_LOW,false,108);
 assert(t.phase==TX_RX);
 unsigned before=m.starts;
 tr_tx_tick(&t,&io,0,(TrPower)(TR_HIGH+1),false,109);
 assert(t.phase==TX_FAULT&&m.starts==before&&!m.on);
 tr_tx_tick(&t,&io,-1,TR_LOW,false,110);
 assert(t.phase==TX_RX);
 /* A transmitter already keyed while the FSM believes RX is a fault. */
 m.on=true;
 tr_tx_tick(&t,&io,-1,TR_LOW,false,111);
 assert(t.phase==TX_FAULT&&!m.on&&m.starts==before);
 tr_tx_tick(&t,&io,-1,TR_LOW,false,112);
 assert(t.phase==TX_RX);
 return 0;}

