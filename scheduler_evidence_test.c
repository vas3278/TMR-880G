#include "scheduler.h"
#include <assert.h>
#include <string.h>
typedef struct {uint32_t hz;bool muted,signal;unsigned tunes;} Mock;
static void mute(void *p,bool m){((Mock*)p)->muted=m;}
static bool tune(void *p,uint32_t hz,TrMod mod){(void)mod;Mock *m=p;m->hz=hz;m->tunes++;return true;}
static bool sample(void *p,TrProbeSample *a){
 Mock *m=p;bool signal=m->signal&&m->hz==145000000u;
 *a=signal?(TrProbeSample){150,5,20,0}:(TrProbeSample){100,5,75,85};
 return true;
}
static void step(TrScheduler *r,TrState *s,TrSquelch q[3],TrRxIO *io,uint32_t base,unsigned t,bool tx){
 tr_sched_tick(r,s,q,io,base+t*1000u,t,-1,tx);
}
static void exercise(unsigned enabled,uint32_t base){
 TrState s;tr_init(&s);TrScheduler r;tr_sched_init(&r);TrSquelch q[3]={0};
 Mock m={0};TrRxIO io={mute,tune,sample,&m,0};
 for(unsigned i=0;i<3;i++){assert(tr_select(&s,i));assert(tr_direct_commit(&s,145000000u+i*25000u));s.slot[i].rx_enabled=i<enabled;}
 unsigned t=0;
 for(;t<900;t++)step(&r,&s,q,&io,base,t,false);
 assert(r.phase!=TR_ACTIVE&&m.muted);
 for(unsigned j=0;j<enabled;j++)assert(r.sql082[j].used==s.evidence&&!r.sql082[j].copied);
 m.signal=true;
 for(;t<1300&&r.phase!=TR_ACTIVE;t++)step(&r,&s,q,&io,base,t,false);
 assert(r.phase==TR_ACTIVE&&r.slot==0&&!m.muted&&r.sql082[0].used==s.evidence);
 unsigned tunes=m.tunes;uint32_t active_seen=r.evidence_seen[0];
 bool copied[3]={0},cleared[3]={0};
 uint32_t seen[3];int8_t last[3]={0};
 for(unsigned j=1;j<enabled;j++){assert(r.sql082[j].used);seen[j]=r.evidence_seen[j];last[j]=r.sql082[j].evidence[r.sql082[j].used-1];}
 for(unsigned end=t+250;t<end;t++){
  step(&r,&s,q,&io,base,t,false);
  assert(r.phase==TR_ACTIVE&&r.slot==0&&!m.muted&&m.tunes==tunes);
  for(unsigned j=1;j<enabled;j++){
   TrSql082 *a=&r.sql082[j];
   if(a->copied){
    assert(!cleared[j]&&a->used==s.evidence&&r.evidence_seen[j]==seen[j]);
    assert(a->evidence[a->used-1]==last[j]);copied[j]=true;
   }
   if(!a->used){assert(copied[j]);cleared[j]=true;assert(!r.evidence_seen_valid[j]);}
  }
 }
 assert(r.evidence_seen[0]!=active_seen&&r.sql082[0].used==s.evidence&&!r.sql082[0].copied);
 for(unsigned j=1;j<enabled;j++)assert(copied[j]&&cleared[j]);
 m.signal=false;
 for(unsigned end=t+80;t<end;t++)step(&r,&s,q,&io,base,t,false);
 assert(r.phase!=TR_ACTIVE&&m.muted);
 for(unsigned end=t+250;t<end;t++)step(&r,&s,q,&io,base,t,false);
 for(unsigned j=0;j<enabled;j++)assert(r.sql082[j].used>0&&!r.sql082[j].copied);
 step(&r,&s,q,&io,base,t++,true);assert(r.phase==TR_IDLE&&m.muted);
 step(&r,&s,q,&io,base,t++,false);
 for(unsigned j=0;j<3;j++)assert(!r.sql082[j].used&&!r.evidence_seen_valid[j]);
}
static void configuration_reset(void){
 TrState s;tr_init(&s);TrScheduler r;tr_sched_init(&r);TrSquelch q[3]={0};Mock m={0};TrRxIO io={mute,tune,sample,&m,0};
 for(unsigned i=0;i<3;i++){tr_select(&s,i);assert(tr_direct_commit(&s,145000000u+i*25000u));}
 unsigned t=0;for(;t<900;t++)step(&r,&s,q,&io,0,t,false);
 assert(r.sql082[0].used&&r.sql082[1].used&&r.sql082[2].used);
 s.slot[1].sql++;step(&r,&s,q,&io,0,t++,false);
 assert(!r.sql082[1].used&&!r.evidence_seen_valid[1]);assert(r.sql082[0].used&&r.sql082[2].used);
 s.slot[2].rx_enabled=false;step(&r,&s,q,&io,0,t++,false);assert(!r.sql082[2].used&&!r.evidence_seen_valid[2]);
 s.light_time+=5;unsigned before=r.sql082[0].used;step(&r,&s,q,&io,0,t++,false);assert(r.sql082[0].used>=before);
 s.window_ms+=5;step(&r,&s,q,&io,0,t++,false);for(unsigned i=0;i<3;i++)assert(!r.sql082[i].used&&!r.evidence_seen_valid[i]);
}
int main(void){
 configuration_reset();
 for(unsigned n=1;n<=3;n++){exercise(n,0);exercise(n,UINT32_MAX-1000000u);}
 return 0;
}
