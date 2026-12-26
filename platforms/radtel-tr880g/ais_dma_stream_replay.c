/* Host validation of the real, bounded multi-lane DMA handoff.
 * No ADC sample beyond head is ever made visible to either decoder. */
#include "ais_dma_stream.h"
#include "ais_mlse_packet.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
static uint16_t pcm[32000];
static RtMlPacketWork slow;
static uint16_t sample(void*c,unsigned i){return ((const uint16_t*)c)[i];}
typedef struct {uint32_t start;uint16_t frac;int8_t polarity;bool pending;} Job;
typedef struct {
 unsigned id,head,n,base,used,attempts,quick,valid,missed;
 bool fallback,full;
 Job jobs[512];
} Replay;
static long long coord(uint32_t p,uint16_t frac){return (long long)(int32_t)p*65536+frac;}
static void row(Replay*r,uint32_t start,uint16_t frac,unsigned st,char mode,unsigned t,const uint8_t*raw,unsigned bytes){
 printf("%u,%lld,%u,%c,%u,%u,",r->id,coord(start,frac),st,mode,r->head,t);
 for(unsigned j=0;j<bytes;j++)printf("%02x",raw[j]);
 puts("");
}
static void terminal(void*ctx,const RtPayloadStream*s){
 Replay*r=ctx;
 row(r,s->start_sample,s->start_frac,s->status,'S',s->t,s->raw,s->status==RT_PS_VALID?s->bytes:0);
 if(!r->fallback||s->status==RT_PS_VALID||s->status==RT_PS_GAP||s->status==RT_PS_CANCELED)return;
 assert(r->used<sizeof r->jobs/sizeof r->jobs[0]);
 r->jobs[r->used++]=(Job){s->start_sample,s->start_frac,s->polarity,true};
}
static uint32_t pin(const Replay*r,uint32_t p){
 /* Keep the fallback recording from the same epoch. The whole host epoch
  * is separately available for comparison with the published oracle. */
 for(unsigned i=0;i<r->used;i++)if(r->jobs[i].pending){
  int32_t q=(int32_t)r->jobs[i].start;
  if(q<0)q=0;
  if((uint32_t)q<p)p=(uint32_t)q;
 }
 return p;
}
static void deferred(Replay*r,bool final){
 if(!r->fallback)return;
 for(unsigned i=0;i<r->used;i++){
  Job*j=r->jobs+i;if(!j->pending)continue;
  if(!final&&(int64_t)r->head-(int32_t)j->start<2440)continue;
  j->pending=false;r->attempts++;
  /* Replay of the raw recording, not executed inside DMA callback.
   * Using the current head, never r->n unless this is the final block. */
  unsigned base=r->full?0:r->base;
  int64_t st=coord(j->start,j->frac)-(int64_t)base*65536;
  if(st<-40LL*65536||st>INT32_MAX){r->missed++;continue;}
  RtMlInput in={.sample=sample,.ctx=pcm+base,.count=r->head-base};
  RtMlPacket p;
  bool ok=rt_ml_packet(&slow,&in,(int32_t)st,j->polarity,&p);
  bool q=ok&&p.iterations<=2;
  if(ok){r->valid++;r->quick+=q;row(r,j->start,j->frac,RT_PS_VALID,'F',p.iterations,p.raw,p.bytes);}
 }
}
int main(int argc,char**argv){
 unsigned block=argc>1?(unsigned)atoi(argv[1]):RT_AIS_DMA_BLOCK;assert(block>=1&&block<=512);
 bool fallback=argc>2&&strchr(argv[2],'f'),full=argc>2&&strchr(argv[2],'w');
 uint16_t h[2];uint64_t total[12]={0};unsigned peak=0,max_history=0,max_view=0;
 while(fread(h,2,2,stdin)==2){
  assert(h[1]&&h[1]<=32000&&fread(pcm,2,h[1],stdin)==h[1]);
  RtAisDmaStream s;rt_as_init(&s);Replay r={.id=h[0],.n=h[1],.fallback=fallback,.full=full};
  for(unsigned end=block;;end+=block){
   r.head=end>r.n?r.n:end;
   RtMlInput in={.sample=sample,.ctx=pcm+r.base,.count=r.head-r.base,.coarse_phase=true,.pre_fast=true};
   if(in.count>max_view)max_view=in.count;
   assert(rt_as_push(&s,&in,r.base,r.head==r.n,terminal,&r));
   deferred(&r,r.head==r.n);
   if(r.head==r.n)break;
   uint32_t p=pin(&r,rt_as_retain_from(&s));
   if(r.head-p>max_history)max_history=r.head-p;
   if(!full&&(int32_t)(p-r.base)>0){assert(p<=r.head);r.base=p;}
  }
  if(s.peak_active>peak)peak=s.peak_active;
  total[0]+=s.candidates;total[1]+=s.valid;total[2]+=s.failed;total[3]+=s.busy;total[4]+=s.gaps;
  total[5]+=s.observations;total[6]+=s.trellis_steps;total[7]+=r.attempts;total[8]+=r.valid;total[9]+=r.quick;total[10]+=r.missed;
 }
 fprintf(stderr,"candidates=%llu stream_ok=%llu stream_failed=%llu busy=%llu gaps=%llu observations=%llu trellis_steps=%llu fallback_attempts=%llu fallback_ok=%llu fallback_iters_le2=%llu fallback_overwritten=%llu peak_lanes=%u max_history=%u max_view=%u lane_bytes=%zu manager_bytes=%zu\n",
 (unsigned long long)total[0],(unsigned long long)total[1],(unsigned long long)total[2],(unsigned long long)total[3],(unsigned long long)total[4],(unsigned long long)total[5],(unsigned long long)total[6],(unsigned long long)total[7],(unsigned long long)total[8],(unsigned long long)total[9],(unsigned long long)total[10],peak,max_history,max_view,sizeof(RtPayloadStream),sizeof(RtAisDmaStream));
 return ferror(stdin)?1:0;
}
