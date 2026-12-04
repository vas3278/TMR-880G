#include "scheduler.h"
#include <assert.h>
typedef struct {unsigned tunes;uint32_t hz;bool muted,speech,fail;unsigned reads;} Mock;
static void mute(void *p,bool m){((Mock*)p)->muted=m;}
static bool tune(void *p,uint32_t h,TrMod mod){(void)mod;Mock *m=p;m->hz=h;m->tunes++;return true;}
static bool sample(void *p,TrProbeSample *a){Mock *m=p;if(m->fail)return false;*a=(TrProbeSample){m->speech?220:200,m->speech?(m->reads++%2?800:300):5,m->speech?10:75,m->speech?0:85};return true;}
static bool carrier(void *p,const TrProbeSample *a,uint8_t *s){(void)p;*s=70;return a->rssi>100;}
static void tick(TrScheduler *r,TrState *s,TrSquelch *q,TrRxIO *io,unsigned t,int mon,bool tx){tr_sched_tick(r,s,q,io,t*1000,t,mon,tx);}
static void invalid_active_window(void){
 TrState s;tr_init(&s);s.window_ms=20;TrScheduler r;tr_sched_init(&r);TrSquelch q[3]={0};Mock m={.speech=true};TrRxIO io={mute,tune,sample,&m,carrier};
 assert(tr_direct_commit(&s,145000000));s.slot[1].rx_enabled=s.slot[2].rx_enabled=false;
 unsigned t=0;for(;t<200&&r.phase!=TR_ACTIVE;t++)tick(&r,&s,q,&io,t,-1,false);
 assert(r.phase==TR_ACTIVE&&r.sql082[0].active&&!m.muted);
 int score=r.sql082[0].score;uint32_t peak_time=r.sql082[0].peak_time;
 m.fail=true;for(;t<200&&t*1000u-r.window.start<20000u;t++)tick(&r,&s,q,&io,t,-1,false);
 tick(&r,&s,q,&io,t++,-1,false);
 assert(r.phase==TR_ACTIVE&&r.sql082[0].active&&!m.muted);
 assert(r.sql082[0].score==score&&r.sql082[0].peak_time==peak_time);
 m.fail=false;for(unsigned end=t+25;t<end;t++)tick(&r,&s,q,&io,t,-1,false);
 assert(r.phase==TR_ACTIVE&&r.sql082[0].active&&!m.muted);
 m.fail=true;for(unsigned end=t+40;t<end;t++)tick(&r,&s,q,&io,t,-1,false);
 assert(r.phase!=TR_ACTIVE&&m.muted);
}
static void intermittent_invalid_windows(void){
 TrState s;tr_init(&s);s.window_ms=20;TrScheduler r;tr_sched_init(&r);TrSquelch q[3]={0};Mock m={.speech=true};TrRxIO io={mute,tune,sample,&m,carrier};
 assert(tr_direct_commit(&s,145000000));s.slot[1].rx_enabled=s.slot[2].rx_enabled=false;
 unsigned t=0;for(;t<200&&r.phase!=TR_ACTIVE;t++)tick(&r,&s,q,&io,t,-1,false);
 assert(r.phase==TR_ACTIVE);
 bool closed=false;
 for(unsigned end=t+60;t<end;t++){
  m.fail=(t%10)!=0;tick(&r,&s,q,&io,t,-1,false);
  if(r.phase!=TR_ACTIVE){closed=true;break;}
 }
 assert(closed&&m.muted);
}
static void diagnostic_equivalence(void){
 TrState a,b;tr_init(&a);tr_init(&b);b.diag_mode=TR_DIAG_LEGACY;
 TrScheduler x,y;tr_sched_init(&x);tr_sched_init(&y);
 TrSquelch q[3]={0},p[3]={0};Mock m={0},n={0};
 TrRxIO io={mute,tune,sample,&m,carrier},jo={mute,tune,sample,&n,carrier};
 for(unsigned i=0;i<3;i++){tr_select(&a,i);tr_select(&b,i);assert(tr_direct_commit(&a,145000000+i*25000));assert(tr_direct_commit(&b,145000000+i*25000));}
 for(unsigned t=0;t<2000;t++){
  m.speech=n.speech=(t/170)%2!=0;
  a.syl=b.syl=t>=1000;
  b.diag_mode=(t/250)%4;
  tick(&x,&a,q,&io,t,-1,false);tick(&y,&b,p,&jo,t,-1,false);
  assert(x.phase==y.phase&&x.slot==y.slot&&m.muted==n.muted&&m.tunes==n.tunes);
  for(unsigned i=0;i<3;i++){assert(q[i].open==p[i].open);assert(x.sql082[i].used==y.sql082[i].used);assert(x.sql082[i].score==y.sql082[i].score);}
  #if TR_FEATURE_LEGACY
  assert(x.trace_seq==0);
  for(unsigned i=0;i<3;i++)assert(x.detector[i].history.count==0);
#endif
 }
}
static void window_events(void){
 TrState s;tr_init(&s);s.diag_mode=TR_DIAG_WINDOWS;s.window_ms=20;
 TrScheduler r;tr_sched_init(&r);TrSquelch q[3]={0};Mock m={.speech=true};TrRxIO io={mute,tune,sample,&m,carrier};
 assert(tr_direct_commit(&s,145000000));s.slot[1].rx_enabled=s.slot[2].rx_enabled=false;
 unsigned events=0;
 for(unsigned t=0;t<250;t++){
  tick(&r,&s,q,&io,t,-1,t>=150&&t<180);
  TrWindowDiag *d=&r.wd;
  while(d->tail!=d->head){
   unsigned pos=d->tail;assert(d->ring[pos]==0x57);assert(d->ring[(pos+1)&511]==0x83);
   unsigned type=d->ring[(pos+2)&511],len=d->ring[(pos+3)&511];
   if(type==4){unsigned ev=d->ring[(pos+13)&511];if(ev<32)events|=1u<<ev;}
   d->tail=(pos+len+10)&511;
  }
  assert(!d->drops);
 }
 assert(events&(1u<<WD_TUNE));assert(events&(1u<<WD_OPEN));assert(events&(1u<<WD_CLOSE));assert(events&(1u<<WD_TX_REQUEST));assert(events&(1u<<WD_TX_RELEASE));assert(events&(1u<<WD_RESET));
}
int main(void){intermittent_invalid_windows();window_events();diagnostic_equivalence();invalid_active_window();TrState s;tr_init(&s);s.diag_mode=TR_DIAG_LEGACY;s.window_ms=10;s.syl_window_ms=50;TrScheduler r;tr_sched_init(&r);TrSquelch q[3]={0};Mock m={0};TrRxIO io={mute,tune,sample,&m,carrier};for(unsigned i=0;i<3;i++){tr_select(&s,i);assert(tr_direct_commit(&s,145000000+i*25000));}for(unsigned t=0;t<600;t++)tick(&r,&s,q,&io,t,-1,false);assert(m.tunes>=20&&q[0].signal&&!q[0].history&&m.muted);/* Legacy histories exist only in the archival profile. */
#if TR_FEATURE_LEGACY
for(unsigned i=0;i<3;i++){assert(r.detector[i].history.count>=5);}
#endif
s.syl=true;m.speech=true;for(unsigned t=600;t<850;t++)tick(&r,&s,q,&io,t,-1,false);assert(r.phase==TR_ACTIVE&&!m.muted);int i=r.slot;
#if TR_FEATURE_LEGACY
unsigned n=r.detector[i].history.count;assert(n>0);
#endif
tick(&r,&s,q,&io,850,-1,false);assert(r.slot==i);tick(&r,&s,q,&io,851,-1,true);s.syl=false;assert(m.muted&&q[i].history);tick(&r,&s,q,&io,860,1,false);tick(&r,&s,q,&io,870,1,false);assert(r.phase==TR_MONITOR&&!m.muted);uint32_t old=q[1].last_rx_end_ms;tick(&r,&s,q,&io,871,-1,false);assert(m.muted&&q[1].last_rx_end_ms==old);for(unsigned t=872;t<1000;t++)tick(&r,&s,q,&io,t,-1,false);assert(r.phase==TR_ACTIVE);m.fail=true;for(unsigned t=1000;t<1040;t++)tick(&r,&s,q,&io,t,-1,false);assert(m.muted);m.fail=false;m.speech=false;s.slot[2].sql=0;s.auto_zero_s=1;unsigned t=1040;for(;t<1300&&r.phase!=TR_ZERO;t++)tick(&r,&s,q,&io,t,-1,false);assert(r.phase==TR_ZERO&&!m.muted&&r.slot==2);unsigned opened=r.since/1000;for(;t<opened+1000;t++)tick(&r,&s,q,&io,t,-1,false);assert(r.phase==TR_ZERO&&!m.muted);tick(&r,&s,q,&io,t++,-1,false);assert(m.muted&&r.phase!=TR_ZERO);for(;t<opened+1300&&r.phase!=TR_ZERO;t++)tick(&r,&s,q,&io,t,-1,false);assert(r.phase==TR_ZERO&&!m.muted);s.slot[2].sql=3;tick(&r,&s,q,&io,t,-1,false);assert(m.muted);return 0;}
