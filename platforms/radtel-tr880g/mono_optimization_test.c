#include "tmr_ais_live.h"
#include "ais_mlse_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifndef RT_AIS_MONO
#error This regression requires production mono
#endif
static RtTmrAis a;
static uint32_t rng=0x44aa1993u;
static unsigned random_u(void){rng=rng*1664525u+1013904223u;return rng;}
static unsigned unpack(unsigned j){
 unsigned k=j/2u*3u;
 return j&1u?((unsigned)a.ring[k+1]>>4)|((unsigned)a.ring[k+2]<<4):a.ring[k]|((a.ring[k+1]&15u)<<8);
}
static void ring_test(void){
 rt_tmr_ais_enter(&a);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;
 a.samples=a.tail=a.head=a.scan=UINT32_MAX-64u;
 a.ring_offset=RT_AIS_RING-1u;
 uint16_t p[129];
 for(unsigned round=0;round<3000u;round++){
  unsigned n=round%129u+1u;
  for(unsigned j=0;j<n;j++)p[j]=(uint16_t)(random_u()>>20);
  uint32_t head=a.head;unsigned offset=a.ring_offset;
  rt_tmr_ais_block(&a,p,n,round);
  assert(a.head==head+n&&a.head==a.samples&&!a.pressure);
  for(unsigned j=0;j<n;j++)assert(unpack((offset+j)%RT_AIS_RING)==p[j]);
  a.tail=a.head;a.scan=a.head;a.ring_offset=(uint16_t)((offset+n)%RT_AIS_RING);
 }
 p[0]=4096;uint32_t head=a.head;
 rt_tmr_ais_block(&a,p,1,0);assert(a.pressure&&a.head==head&&a.gaps==1);
 rt_tmr_ais_gap(&a);assert(!a.stream.pre.cache_live&&!a.pressure);
 puts("PASS paired ADC packing: odd/even, ring and uint32 wrap, invalid sample");
}
typedef struct {unsigned count;uint64_t sig;} Seen;
static uint16_t signal(void*ctx,unsigned i){return ((const uint16_t*)ctx)[i];}
static void chosen(void*ctx,uint32_t base,const RtMlCandidate*c){
 Seen*s=ctx;s->count++;
 s->sig=s->sig*31u+base*UINT64_C(65536)+(int64_t)c->start_q16;
 s->sig=s->sig*31u+c->correlation;s->sig=s->sig*31u+c->coarse_score;
 s->sig=s->sig*31u+c->sync_quality;s->sig=s->sig*31u+(unsigned)c->polarity;
 s->sig=s->sig*31u+c->gain_q10;s->sig=s->sig*31u+(unsigned)c->dc_q4;
}
static void coarse_test(void){
 uint16_t pcm[4096];
 for(unsigned i=0;i<4096;i++)pcm[i]=(uint16_t)(2020+random_u()%57u);
 for(unsigned i=0;i<RT_ML_PRE_N;i++)pcm[350u+i]=(uint16_t)(2048+3*ml_preamble[i]);
 for(unsigned i=0;i<RT_ML_PRE_N;i++)pcm[1600u+i]=(uint16_t)(2048-3*ml_preamble[i]);
 RtPreBlock legacy,cached;rt_pre_block_init(&legacy,false,true);rt_pre_block_init(&cached,false,true);
 uint32_t origin=UINT32_MAX-400u;unsigned off=0,end=0,n=0;
 Seen x={0},y={0};
 while(end<4096){
  end+=1u+random_u()%257u;if(end>4096)end=4096;
  RtMlInput in={.sample=signal,.ctx=pcm+off,.count=end-off,.coarse_phase=true,.pre_fast=true};
  /* UI is allowed to update analysis without clobbering persistent coarse;
     MLSE owns the whole overlay only after invalidating the cache. */
  memset(&a.analysis,(int)n,sizeof a.analysis);
  if(n%7u==0){cached.cache_live=false;memset(&a.ml,0xa5,sizeof a.ml);}
  assert(rt_pre_block_push(&legacy,&in,origin+off,end==4096,chosen,&x));
  assert(rt_pre_block_push_cached(&cached,&a.coarse,&in,origin+off,end==4096,chosen,&y));
  assert(x.count==y.count&&x.sig==y.sig&&legacy.positions==cached.positions&&legacy.hints==cached.hints);
  assert(rt_pre_block_retain_from(&legacy)==rt_pre_block_retain_from(&cached));
  if(end<4096)off=rt_pre_block_retain_from(&legacy)-origin;
  n++;
 }
 assert(x.count==2&&!cached.cache_live);
 puts("PASS persistent coarse cache: moving base, sample wrap, UI coexistence, MLSE invalidation");
}
static void watch_test(void){
 RtAisStore store={0},ref;RtAisSmart smart={.store=&store},sref;
 for(unsigned i=0;i<RT_NAV_CAP;i++){
  store.records[i].mmsi=200000000u+i;store.records[i].fix.ms=random_u()%10000u;
  rt_ais_monitor_set(&store.records[i],i%3u);
 }
 for(unsigned i=0;i<RT_NAV_CAP;i++)for(unsigned j=0;j<RT_AIS_TARGET_RES;j++)
  rt_ais_smart_reserve(&smart,store.records[i].mmsi,j&1u,1000,0,1u+random_u()%45u);
 for(unsigned q=0;q<2;q++)for(unsigned slot=1001;slot<1045;slot++){
  ref=store;sref=smart;sref.store=&ref;rt_ais_smart_watch_reset(&smart);
  uint8_t owner[2][RT_AIS_WINDOW_SLOTS];rt_ais_smart_project(&sref,slot,owner);
  rt_ais_smart_watch(&smart,q,slot);
  unsigned count=0;
  for(unsigned k=1;k<=5;k++){
   unsigned id=owner[q][k];if(!id||id==RT_AIS_HINT)continue;
   assert(smart.watch[count].slot==slot+k&&smart.watch[count].mmsi==ref.records[id-1u].mmsi);
   assert(smart.watch[count].last_rx_ms==ref.records[id-1u].last_rx_ms);count++;
  }
  for(unsigned i=count;i<RT_AIS_WATCH;i++)assert(!smart.watch[i].mmsi);
  assert(!memcmp(&store,&ref,sizeof store));
 }
 puts("PASS 5-slot mono watch equals full 2-band projection");
}
int main(void){ring_test();coarse_test();watch_test();return 0;}
