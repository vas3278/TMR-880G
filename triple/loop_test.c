#include "loop.h"
#include <assert.h>
int main(void){
 TrLoop l;tr_loop_init(&l,UINT32_MAX-499u);assert(tr_loop_clock(&l,500u)==1000u&&l.ms==1);
 tr_loop_key(&l,KUP,0);assert(l.key==KNONE);l.ms+=20;tr_loop_key(&l,KUP,0);assert(l.key==KUP);
 static TrState s;static TrRuntime r;s.light_time=20;
 assert(tr_loop_light(&l,&s,&r,EV_LIGHT,false)==8);
 l.key=KNONE;l.ms+=120000;assert(tr_loop_light(&l,&s,&r,EV_LIGHT,false)==8);
 l.ms+=120000;assert(tr_loop_light(&l,&s,&r,EV_SAVE,false)==0);
 /* RX on every VRS wakes a dark screen without carrier callback;
    hold during reception, timeout after close, OFF and TX inhibit. */
 for(unsigned i=0;i<3;i++){
  l.ms+=21000u;s.signal_light=true;s.slot[i].rx_enabled=true;r.q[i].signal=false;
  assert(!tr_loop_light(&l,&s,&r,EV_NONE,false));
  r.q[i].open=true;assert(tr_loop_light(&l,&s,&r,EV_NONE,false)==8);
  l.ms+=30000u;assert(tr_loop_light(&l,&s,&r,EV_NONE,false)==8);
  r.q[i].open=false;l.ms+=19999u;assert(tr_loop_light(&l,&s,&r,EV_NONE,false)==8);
  l.ms++;assert(!tr_loop_light(&l,&s,&r,EV_NONE,false));
  r.q[i].open=true;s.signal_light=false;assert(!tr_loop_light(&l,&s,&r,EV_NONE,false));
  s.signal_light=true;assert(!tr_loop_light(&l,&s,&r,EV_NONE,true));
  r.q[i].open=false;s.slot[i].rx_enabled=false;
 }
 r.rx.phase=TR_SETTLE;r.rx.since=100;assert(tr_loop_display_due(&r,2099,0));assert(!tr_loop_display_due(&r,2100,0));return 0;
}
