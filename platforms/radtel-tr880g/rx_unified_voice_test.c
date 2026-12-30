/* Exercise production voice scoring and dispatcher together. RF timing is
 * explicitly simulated: warm tuning 4 ms, default 10+10 ms, AIS grants
 * 60–172 ms + 8 ms restore. No claim about measured hardware speed. */
#include "../../triple/scheduler.h"
#include "rx_unified.h"
#include <assert.h>
#include <stdio.h>
typedef struct {uint32_t hz,target,ms,onset;bool muted;} Mock;
static void mute(void*p,bool m){((Mock*)p)->muted=m;}
static bool tune(void*p,uint32_t h,TrMod m){(void)m;((Mock*)p)->hz=h;return true;}
static bool sample(void*p,TrProbeSample*a){Mock*m=p;bool sig=m->ms>=m->onset&&m->hz==m->target;*a=(TrProbeSample){150,100,sig?30:75,0};return true;}
static bool carrier(void*p,const TrProbeSample*a,uint8_t*s){(void)p;(void)a;*s=0;return false;}
static unsigned run(unsigned count,unsigned channel,unsigned onset,bool combined,unsigned cap_ms){
 TrState s;tr_init(&s);s.syl=combined; /* saved SYL, shared AUTO override */
 for(unsigned i=0;i<3;i++){tr_select(&s,i);assert(tr_direct_commit(&s,145000000+i*25000));s.slot[i].rx_enabled=i<count;s.slot[i].sql=3;}
 TrScheduler r;tr_sched_init(&r);r.shared_auto=combined;TrSquelch q[3]={0};Mock m={.target=145000000+25000*channel,.onset=onset,.muted=true};TrRxIO io={mute,tune,sample,&m,carrier};
 RtRxUnified d;rt_rx_unified_init(&d,0);unsigned mask=(1u<<count)-1;
 for(unsigned t=0;t<onset+1000;t++){
  m.ms=t;TrRxPhase phase=r.phase;tr_sched_tick(&r,&s,q,&io,t*1000,t,-1,false);
  if(r.phase==TR_SETTLE&&phase!=TR_SETTLE){t+=4;r.since=t*1000;rt_rx_unified_switch_sample(&d,RT_RX_SW_WARM,4000u);}
  unsigned valid=0;for(unsigned j=0;j<count;j++)if(r.window_valid[j])valid|=1u<<j;
  bool exclusive=r.phase==TR_ACTIVE||r.phase==TR_MONITOR||r.phase==TR_ZERO||r.tone_wait;
  rt_rx_unified_observe(&d,t*1000,mask,valid,r.window_last,exclusive);
  if(r.phase==TR_ACTIVE){assert(!m.muted&&r.slot==(int)channel&&s.syl==combined);return t-onset;}
  if(!combined||r.slot>=0||exclusive)continue;
  uint32_t budget=rt_rx_unified_budget(&d,t*1000,rt_rx_unified_restore_cost(&d)+rt_rx_unified_voice_cost(&d,s.settle_ms,s.window_ms)*count);
  if(budget){unsigned grant=budget/1000u;if(grant>cap_ms)grant=cap_ms;if(grant>172u)grant=172u;assert(rt_rx_unified_start(&d,t*1000,grant*1000u,0));t+=grant;rt_rx_unified_end(&d,false);t+=RT_RX_RESTORE_US/1000u;rt_rx_unified_switch_sample(&d,RT_RX_SW_AIS_BACK,RT_RX_RESTORE_US);}
 }
 assert(!"weak AUTO signal failed to open");return 9999;
}
/* An ordinary idle-channel visit uses the common defaults irrespective
 * of AUTO/SYL selection or unified receive mode. Model an explicit 5 ms
 * measured warm retune, not a production constant. */
static unsigned base_frame(bool shared,bool syl){
 TrState s;tr_init(&s);s.syl=syl;tr_select(&s,0);assert(tr_direct_commit(&s,145000000));
 for(unsigned i=1;i<3;i++)s.slot[i].rx_enabled=false;
 assert(s.settle_ms==TR_RX_DEFAULT_SETTLE_MS&&s.syl_settle_ms==s.settle_ms);
 assert(s.window_ms==TR_RX_DEFAULT_WINDOW_MS&&s.syl_window_ms==s.window_ms);
 TrScheduler r;tr_sched_init(&r);r.shared_auto=shared;TrSquelch q[3]={0};
 Mock m={.onset=UINT32_MAX,.muted=true};TrRxIO io={mute,tune,sample,&m,carrier};
 tr_sched_tick(&r,&s,q,&io,0,0,-1,false);assert(r.phase==TR_SETTLE);
 uint32_t tune_ms=5u;r.since=tune_ms*1000u;
 for(unsigned t=tune_ms;t<100;t++){
  m.ms=t;tr_sched_tick(&r,&s,q,&io,t*1000u,t,-1,false);
  if(r.slot<0){assert(r.window_valid[0]&&m.muted);return t;}
 }
 assert(!"ordinary voice frame did not finish");return 9999;
}
int main(void){
 unsigned frame=base_frame(true,false);
 assert(frame==base_frame(true,true)&&frame==base_frame(false,false)&&frame==base_frame(false,true));
 RtRxUnified r;rt_rx_unified_init(&r,0);rt_rx_unified_switch_sample(&r,RT_RX_SW_WARM,5000u);
 assert(frame*1000u==rt_rx_unified_voice_cost(&r,TR_RX_DEFAULT_SETTLE_MS,TR_RX_DEFAULT_WINDOW_MS));
 assert(frame*1000u<RT_RX_AIS_SLOT_US);
 printf("Common TMR base frame: %u ms (all four mode/detector combinations) < AIS slot\n",frame);
 for(unsigned n=1;n<=3;n++){
  unsigned worst=0,base=0;
  for(unsigned q=0;q<n;q++)for(unsigned on=0;on<360;on++){
   unsigned d=run(n,q,on,true,60),b=run(n,q,on,false,60);if(d>worst)worst=d;if(b>base)base=b;
  }
  printf("%u VRS, weak FM, %u onset/channel cases: TMR max %u ms, shared max %u ms\n",n,n*360,base,worst);assert(worst<=300);
  unsigned long_worst=0;
  for(unsigned cap=60;cap<=172;cap+=16)for(unsigned q=0;q<n;q++)for(unsigned on=0;on<360;on++){
   unsigned d=run(n,q,on,true,cap);if(d>long_worst)long_worst=d;
  }
  printf("%u VRS, 60..172 ms capped grants, worst weak FM opening %u ms\n",n,long_worst);
  assert(long_worst<=300);
 }
 puts("PASS: real AUTO scoring, immediate confirmation, saved SYL unchanged, phase sweep");
}
