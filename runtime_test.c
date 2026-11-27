#include "runtime.h"
#include <assert.h>
static void mute(void *p,bool m){*(bool*)p=m;}
static bool tune(void *p,uint32_t h,TrMod mod){(void)mod;(void)p;return h!=0;}
static bool sample(void *p,TrProbeSample *s){(void)p;*s=(TrProbeSample){200,5,10,0};return true;}
int main(void){TrState s;tr_init(&s);TrRuntime r;tr_runtime_init(&r);bool muted=true;TrRxIO io={mute,tune,sample,&muted,0};for(unsigned i=0;i<3;i++){tr_select(&s,i);assert(tr_direct_commit(&s,145000000+i*25000));}for(unsigned t=0;t<200;t++)tr_runtime_tick(&r,&s,&io,t*1000,t,KNONE,0);assert(r.rx.detector[0].history.count>0);tr_runtime_tick(&r,&s,&io,200000,200,KNONE,1);assert(muted&&s.tx_owner==-1&&r.rx.phase==TR_IDLE);TrDisplayView v;tr_runtime_view(&r,&s,200,3,&v);assert(v.tx==-1);return 0;}
