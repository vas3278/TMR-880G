#include "runtime.h"
#include <assert.h>
static void mute(void *p,bool m){*(bool*)p=m;}
static bool tune(void *p,uint32_t h,TrMod mod){(void)mod;(void)p;return h!=0;}
static bool sample(void *p,TrProbeSample *s){(void)p;*s=(TrProbeSample){.rssi=100,.voice=5,.noise=75,.glitch=85};return true;}
static bool start(void *p,unsigned i,TrPower power){(void)p;(void)i;(void)power;return false;}
static bool active(void *p){(void)p;return false;}
static void stop(void *p){(void)p;}
int main(void){TrState s;tr_init(&s);s.diag_mode=TR_DIAG_LEGACY;TrRuntime r;tr_runtime_init(&r);bool muted=true;TrRxIO io={mute,tune,sample,&muted,0};TrTxIO tx={0,start,active,stop};for(unsigned i=0;i<3;i++){tr_select(&s,i);assert(tr_direct_commit(&s,145000000+i*25000));}for(unsigned t=0;t<200;t++)tr_runtime_tick_tx(&r,&s,&io,&tx,t*1000,t,KNONE,0,false);
#if TR_FEATURE_LEGACY
assert(r.rx.detector[0].history.count>0);
#else
assert(r.rx.diag_seq[0]>0);
#endif
for(unsigned t=200;t<400;t++){
 tr_runtime_tick_tx(&r,&s,&io,&tx,t*1000,t,KNONE,1,true);
}
assert(s.tx_owner==-1&&muted);
#if TR_FEATURE_LEGACY
for(unsigned i=0;i<3;i++){assert(r.rx.detector[i].history.count>0);}
#endif
TrDisplayView v;tr_runtime_view(&r,&s,200,3,&v);assert(v.tx==-1);return 0;}
