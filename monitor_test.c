#include "runtime.h"
#include <assert.h>
static void mute(void *p,bool m){*(bool*)p=m;}
static bool tune(void *p,uint32_t h,TrMod mod){(void)p;(void)mod;return h!=0;}
static bool sample(void *p,TrProbeSample *s){(void)p;*s=(TrProbeSample){.rssi=100,.voice=5,.noise=75,.glitch=85};return true;}
static bool start(void *p,unsigned i,TrPower power){(void)p;(void)i;(void)power;return false;}
static bool active(void *p){(void)p;return false;}
static void stop(void *p){(void)p;}
int main(void){
 for(unsigned syl=0;syl<2;syl++){
 TrState s;tr_init(&s);TrRuntime r;tr_runtime_init(&r);bool muted=true;
 TrRxIO io={mute,tune,sample,&muted,0};TrTxIO tx={0,start,active,stop};
 for(unsigned i=0;i<3;i++){tr_select(&s,i);assert(tr_direct_commit(&s,145000000+i*25000));}
 s.syl=syl;s.sql_level=3;
 /* Startup PTT filter is intentionally invalid until stable release.
  * Establish released keyboard/PTT before starting a monitor gesture. */
 for(unsigned t=0;t<50;t++)tr_runtime_tick_tx(&r,&s,&io,&tx,t*1000,t,KNONE,0,false);
 for(unsigned t=50;t<700;t++)tr_runtime_tick_tx(&r,&s,&io,&tx,t*1000,t,K0,0,false);
 assert(r.rx.phase==TR_MONITOR&&r.rx.slot==s.selected&&!muted);
 TrDisplayView v;tr_runtime_view(&r,&s,700,4,&v);assert(v.rx==s.selected);
 for(unsigned t=700;t<900;t++)tr_runtime_tick_tx(&r,&s,&io,&tx,t*1000,t,KNONE,0,false);
 assert(muted&&s.sql_level==3&&s.syl==syl);
 s.slot[s.selected].sql=0;
 for(unsigned t=900;t<1200;t++)tr_runtime_tick_tx(&r,&s,&io,&tx,t*1000,t,KNONE,0,false);
 assert(r.rx.phase==TR_ZERO&&!muted);
 tr_runtime_tick_tx(&r,&s,&io,&tx,1200000,1200,KNONE,1,false);
 assert(muted);
 }
 return 0;
}
