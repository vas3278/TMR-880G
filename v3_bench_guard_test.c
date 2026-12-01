#include "../platforms/uvk6-v3/bench_guard.h"
#include "runtime.h"
#include <assert.h>
static unsigned tunes,starts;
static void mute(void *c,bool m){(void)c;(void)m;}
static bool tune(void *c,uint32_t hz,TrMod m){(void)c;(void)hz;(void)m;tunes++;return true;}
static bool sample(void *c,TrProbeSample *p){(void)c;*p=(TrProbeSample){0};return true;}
static bool start(void *c,unsigned i,TrPower p){(void)c;(void)i;(void)p;starts++;return false;}
static bool active(void *c){(void)c;return false;}
static void stop(void *c){(void)c;}
int main(void){
 static TrState s;static TrRuntime r;tr_init(&s);tr_runtime_init(&r);
 s.slot[0].mode=TR_DIRECT;s.slot[0].profile[TR_DIRECT]=(TrProfile){145620000,145620000,true};
 s.slot[1].rx_enabled=s.slot[2].rx_enabled=false;
 TrRxIO rx={mute,tune,sample,0,0};TrTxIO tx={0,start,active,stop};
 for(uint32_t ms=0;ms<100;ms++)tr_runtime_tick_tx(&r,&s,&rx,&tx,ms*1000,ms,KNONE,0,tr_v3_runtime_inhibit(true,0,r.tx.phase));
 assert(r.tx.phase==TX_RX&&tunes>0&&starts==0);
 for(uint32_t ms=100;ms<150;ms++)tr_runtime_tick_tx(&r,&s,&rx,&tx,ms*1000,ms,K2,0,tr_v3_runtime_inhibit(true,0,r.tx.phase));
 for(uint32_t ms=150;ms<200;ms++)tr_runtime_tick_tx(&r,&s,&rx,&tx,ms*1000,ms,KNONE,0,tr_v3_runtime_inhibit(true,0,r.tx.phase));
 assert(s.selected==1);
 for(uint32_t ms=200;ms<250;ms++)tr_runtime_tick_tx(&r,&s,&rx,&tx,ms*1000,ms,KNONE,1,tr_v3_runtime_inhibit(true,1,r.tx.phase));
 assert(starts==0);
 for(uint32_t ms=250;ms<350;ms++)tr_runtime_tick_tx(&r,&s,&rx,&tx,ms*1000,ms,KNONE,0,tr_v3_runtime_inhibit(true,0,r.tx.phase));
 assert(r.tx.phase==TX_RX&&!r.key_release_required&&starts==0);
 return 0;
}
