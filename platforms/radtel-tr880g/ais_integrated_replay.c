/* Host replay through the actual packed PA5 ring, decoder and AIS store.
 * No zero padding; independent recordings are separate RF epochs. */
#include "tmr_ais_live.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static RtTmrAis a;
static unsigned id;
static bool stop_once;
static void cancel_pump(void*ctx){RtTmrAis*r=ctx;r->cancel=true;stop_once=true;}
static uint16_t pcm[32000];
void rt_ais_replay_accepted(const uint8_t*p,unsigned n){
 printf("%u,",id);
 for(unsigned i=0;i<n;i++)printf("%02x",p[i]);
 puts("");
}
int main(int argc,char**argv){
 if(argc==2&&!strcmp(argv[1],"--selftest")){
  rt_tmr_ais_enter(&a);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;a.settings.sql=0;
  a.pump=cancel_pump;a.pump_ctx=&a;
  for(unsigned i=0;i<RT_AIS_DMA_BLOCK;i++)pcm[i]=2048;
  for(unsigned i=0;i<4&&!stop_once;i++){rt_tmr_ais_block(&a,pcm,RT_AIS_DMA_BLOCK,i*3);rt_tmr_ais_work_shared(&a,i*3);}
  assert(stop_once&&a.cancel);assert(!a.fast_ok&&!a.fast_attempts);
  rt_tmr_ais_gap(&a);assert(!a.pending&&!a.protected&&!a.head&&!a.scan&&!a.stream.active);
  for(unsigned i=0;i<RT_AIS_FALLBACK_JOBS;i++)assert(!a.fallback[i].pending);
  puts("PASS cancel/gap clears block history and all fallback jobs");return 0;
 }
 bool shared=argc<2||strcmp(argv[1],"exclusive");
 bool wrap=argc>1&&!strcmp(argv[1],"wrap");
 bool finish=argc<3||strcmp(argv[2],"live");
 uint16_t h[2];uint64_t total[10]={0};unsigned peak=0;
 while(fread(h,2,2,stdin)==2){
  assert(h[1]&&h[1]<=32000&&fread(pcm,2,h[1],stdin)==h[1]);id=h[0];
  memset(&a,0,sizeof a);rt_tmr_ais_enter(&a);a.capture=true;a.schedule.phase=RT_AIS_LISTEN;a.settings.sql=0;
  if(wrap)a.samples=a.head=a.tail=a.scan=UINT32_MAX-300u;
  for(unsigned pos=0;pos<h[1];){
   unsigned n=h[1]-pos;if(n>RT_AIS_DMA_BLOCK)n=RT_AIS_DMA_BLOCK;
   rt_tmr_ais_block(&a,pcm+pos,n,pos/38u);pos+=n;
   if(a.head-a.tail>peak)peak=a.head-a.tail;
   if(shared)rt_tmr_ais_work_shared(&a,pos/38u);else rt_tmr_ais_work(&a,pos/38u);
  }
  if(finish)rt_tmr_ais_finish(&a,h[1]/38u);
  total[0]+=a.fast_ok;total[1]+=a.fast_rescued;total[2]+=a.fast_sync;total[3]+=a.fast_bad;total[4]+=a.fast_attempts;total[5]+=a.fast_queue_drop;total[6]+=a.gaps;total[7]+=a.overflow;total[8]+=a.lost_samples;total[9]+=a.sql_ok;
 }
 fprintf(stderr,"stream=%llu fallback=%llu candidates=%llu failed=%llu fallback_attempts=%llu drops=%llu gaps=%llu overflow=%llu lost=%llu accepted=%llu peak_ring=%u state_bytes=%zu\n",
 (unsigned long long)total[0],(unsigned long long)total[1],(unsigned long long)total[2],(unsigned long long)total[3],(unsigned long long)total[4],(unsigned long long)total[5],(unsigned long long)total[6],(unsigned long long)total[7],(unsigned long long)total[8],(unsigned long long)total[9],peak,sizeof a);
 return ferror(stdin)?1:0;
}
