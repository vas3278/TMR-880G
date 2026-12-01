#include "loop.h"
#include <assert.h>
int main(void){
 TrLoop l;tr_loop_init(&l,UINT32_MAX-499u);assert(tr_loop_clock(&l,500u)==1000u&&l.ms==1);
 tr_loop_key(&l,KUP,0);assert(l.key==KNONE);l.ms+=20;tr_loop_key(&l,KUP,0);assert(l.key==KUP);
 static TrState s;static TrRuntime r;s.light_time=20;
 assert(tr_loop_light(&l,&s,&r,EV_LIGHT,false)==8);
 l.key=KNONE;l.ms+=120000;assert(tr_loop_light(&l,&s,&r,EV_LIGHT,false)==8);
 l.ms+=120000;assert(tr_loop_light(&l,&s,&r,EV_SAVE,false)==0);
 r.rx.phase=TR_SETTLE;r.rx.since=100;assert(tr_loop_display_due(&r,2099,0));assert(!tr_loop_display_due(&r,2100,0));return 0;
}
