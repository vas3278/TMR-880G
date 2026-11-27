#include "scheduler.h"
#include <assert.h>
typedef struct {unsigned tunes;uint32_t hz;bool muted,speech,fail;unsigned reads;} Mock;
static void mute(void *p,bool m){((Mock*)p)->muted=m;}
static bool tune(void *p,uint32_t h,TrMod mod){(void)mod;Mock *m=p;m->hz=h;m->tunes++;return true;}
static bool sample(void *p,TrProbeSample *a){Mock *m=p;if(m->fail)return false;*a=(TrProbeSample){200,m->speech?(m->reads++%2?200:0):5,10,0};return true;}
static bool carrier(void *p,const TrProbeSample *a,uint8_t *s){(void)p;*s=70;return a->rssi>100;}
static void tick(TrScheduler *r,TrState *s,TrSquelch *q,TrRxIO *io,unsigned t,int mon,bool tx){tr_sched_tick(r,s,q,io,t*1000,t,mon,tx);}
int main(void){TrState s;tr_init(&s);TrScheduler r;tr_sched_init(&r);TrSquelch q[3]={0};Mock m={0};TrRxIO io={mute,tune,sample,&m,carrier};for(unsigned i=0;i<3;i++){tr_select(&s,i);assert(tr_direct_commit(&s,145000000+i*25000));}for(unsigned t=0;t<600;t++)tick(&r,&s,q,&io,t,-1,false);assert(m.tunes>=27&&q[0].signal&&!q[0].history&&m.muted);for(unsigned i=0;i<3;i++)assert(r.detector[i].history.count>=8);s.syl=true;m.speech=true;for(unsigned t=600;t<700;t++)tick(&r,&s,q,&io,t,-1,false);assert(r.phase==TR_ACTIVE&&!m.muted);int i=r.slot;unsigned n=r.detector[i].history.count;s.syl=false;tick(&r,&s,q,&io,700,-1,false);assert(r.detector[i].history.count>=n&&r.slot==i);tick(&r,&s,q,&io,701,-1,true);assert(m.muted&&q[i].history);tick(&r,&s,q,&io,710,1,false);tick(&r,&s,q,&io,720,1,false);assert(r.phase==TR_MONITOR&&!m.muted);uint32_t old=q[1].last_rx_end_ms;tick(&r,&s,q,&io,721,-1,false);assert(m.muted&&q[1].last_rx_end_ms==old);for(unsigned t=722;t<800;t++)tick(&r,&s,q,&io,t,-1,false);assert(r.phase==TR_ACTIVE);m.fail=true;for(unsigned t=800;t<840;t++)tick(&r,&s,q,&io,t,-1,false);assert(m.muted);return 0;}
