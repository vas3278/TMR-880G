#include "../platforms/uvk6-v3/bench_guard.h"
#include "runtime.h"
#include "loop.h"
#include <assert.h>

static unsigned tunes,starts,stops,visited;
static TrState s;
static TrRuntime r;
static TrLoop loop;
static uint32_t ms;
static TrEvent last_event;
static void mute(void *c,bool m){(void)c;(void)m;}
static bool tune(void *c,uint32_t hz,TrMod m){
 (void)c;(void)m;tunes++;
 if(hz>=145000000u&&hz<=145050000u)visited|=1u<<((hz-145000000u)/25000u);
 return true;
}
static bool sample(void *c,TrProbeSample *p){(void)c;/* Idle RF input: valid noisy sample, not a clean zero-cost carrier. */ *p=(TrProbeSample){.rssi=80,.noise=75,.glitch=85};return true;}
static bool start(void *c,unsigned i,TrPower p){(void)c;(void)i;(void)p;starts++;return false;}
static bool active(void *c){(void)c;return false;}
static void stop(void *c){(void)c;stops++;}
static const TrRxIO rx={mute,tune,sample,0,0};
static const TrTxIO tx={0,start,active,stop};
static void run(TrKey key,uint8_t raw,unsigned duration){
 for(unsigned i=0;i<duration;i++){
  uint32_t us=++ms*1000u;tr_loop_clock(&loop,us);
  if(tr_loop_keys_due(&loop,us))tr_loop_key(&loop,key,raw);
  TrEvent ev=tr_runtime_tick_tx(&r,&s,&rx,&tx,us,loop.ms,loop.key,loop.raw,
    tr_v3_runtime_inhibit(true,loop.raw,r.tx.phase));
  if(ev!=EV_NONE)last_event=ev;
 }
}
static void press(TrKey key,unsigned duration){
 last_event=EV_NONE;run(key,0,duration);run(KNONE,0,80);
}
int main(void){
 tr_init(&s);tr_runtime_init(&r);tr_loop_init(&loop,0);
 for(unsigned i=0;i<TR_COUNT;i++){assert(tr_select(&s,i));assert(tr_direct_commit(&s,145000000u+i*25000u));}
 assert(tr_select(&s,0));
 r.key_release_required=true;
 /* Boot with PTT held, as after a firmware upload. */
 run(KNONE,1,100);assert(starts==0&&r.tx.phase==TX_FAULT);
 run(KNONE,0,400);assert(r.tx.phase==TX_RX&&!r.key_release_required&&visited==7&&starts==0);
 unsigned before=tunes;
 /* Match the established controls contract: 1..3 reserved, arrows select. */
 press(K2,80);assert(s.selected==0);
 press(KDOWN,80);assert(s.selected==1);
 press(KDOWN,80);assert(s.selected==2);
 press(KUP,80);assert(s.selected==1);
 press(KM,750);assert(last_event==EV_MENU&&r.keys.menu==9);
 press(KEXIT,80);assert(!r.keys.menu);
 assert(tunes>before);
 /* Held keys during inhibited PTT must not execute upon PTT release. */
 run(KDOWN,1,100);assert(starts==0&&r.tx.phase==TX_FAULT);
 run(KDOWN,0,100);assert(s.selected==1&&r.key_release_required);
 run(KNONE,0,100);assert(!r.key_release_required&&r.tx.phase==TX_RX);
 press(KDOWN,80);assert(s.selected==2&&starts==0);
 /* A safety inhibit must still cut an in-progress transmission. */
 assert(tr_v3_runtime_inhibit(true,0,TX_REQUEST));
 assert(tr_v3_runtime_inhibit(true,0,TX_ACTIVE));
 assert(tr_v3_runtime_inhibit(true,0,TX_ROGER));
 assert(!tr_v3_runtime_inhibit(true,0,TX_RX));
 assert(!tr_v3_runtime_inhibit(false,1,TX_ACTIVE));
 assert(stops>0);
 return 0;
}
