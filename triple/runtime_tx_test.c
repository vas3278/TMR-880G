#include "runtime.h"
#include <assert.h>
static bool on,muted;static unsigned starts,tunes;
static void mute(void*p,bool m){(void)p;assert(!on||m);muted=m;}
static bool tune(void*p,uint32_t h,TrMod m){(void)p;(void)m;assert(!on);tunes++;return h!=0;}
static bool sample(void*p,TrProbeSample*s){(void)p;assert(!on);*s=(TrProbeSample){200,5,10,0};return true;}
static bool start(void*p,unsigned i,TrPower w){(void)p;(void)w;assert(i==0&&muted);starts++;on=true;return true;}
static bool active(void*p){(void)p;return on;}
static void stop(void*p){(void)p;on=false;}
int main(void){
 TrRuntime r;TrState s;tr_init(&s);tr_runtime_init(&r);
 s.slot[0].profile[0]=(TrProfile){145000000,145000000,true};
 TrRxIO rx={mute,tune,sample,0,0};TrTxIO tx={0,start,active,stop};
 for(unsigned t=0;t<100;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,0,false);
 for(unsigned t=100;t<130;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,1,false);
 assert(on&&starts==1&&r.tx.phase==TX_ACTIVE&&r.rx.phase==TR_IDLE);
 for(unsigned t=130;t<155;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,3,false);
 assert(on&&starts==1&&r.tx.phase==TX_ACTIVE);
 tr_runtime_tick_tx(&r,&s,&rx,&tx,155000,155,KNONE,2,false);
 assert(!on);
 for(unsigned t=156;t<190;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,2,false);
 assert(starts==1&&!on);
 for(unsigned t=190;t<215;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,0,false);
 for(unsigned t=215;t<245;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,1,false);
 assert(starts==2&&on);
 /* Direct A-to-B transition, without a stable overlap or release. */
 s.slot[1].profile[0]=(TrProfile){145000000,145000000,true};
 for(unsigned t=245;t<280;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,2,false);
 assert(!on&&starts==2&&!r.ptt.armed);
 for(unsigned t=280;t<305;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,0,false);
 assert(r.ptt.armed);
 for(unsigned t=305;t<335;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,1,false);
 assert(on&&starts==3);
 /* Inhibit while keyed: no RX access before shutdown; require release. */
 unsigned before=tunes;
 tr_runtime_tick_tx(&r,&s,&rx,&tx,335000,335,KNONE,1,true);
 assert(!on&&r.tx.phase==TX_FAULT&&tunes==before);
 for(unsigned t=336;t<360;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,1,false);
 assert(!on&&starts==3&&tunes==before);
 for(unsigned t=360;t<400;t++)tr_runtime_tick_tx(&r,&s,&rx,&tx,t*1000,t,KNONE,0,false);
 assert(!on&&r.tx.phase==TX_RX&&tunes>before);
 return 0;
}
