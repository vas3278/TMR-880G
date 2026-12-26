#include "ais_preamble_block.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#ifdef RT_PB_PAYLOAD_REPLAY
#include "ais_mlse_packet.h"
static RtMlPacketWork work;
#endif
static uint16_t pcm[32000];
static uint16_t sample(void*c,unsigned i){return ((const uint16_t*)c)[i];}
typedef struct {unsigned id,head,n;bool decode;} Out;
static void emit(void*ctx,uint32_t base,const RtMlCandidate*c){
 Out*o=ctx;
#ifdef RT_PB_PAYLOAD_REPLAY
 if(o->decode){
  /* Offline validation ONLY. At the real DMA callback the payload may not
   * have arrived; this uses the recorded epoch to test candidate handoff. */
  RtMlInput in={.sample=sample,.ctx=pcm,.count=o->n};RtMlPacket out;
  int32_t st=(int32_t)((int64_t)base*65536+c->start_q16);
  bool quick=rt_ml_packet_quick(&work,&in,st,c->polarity,2,&out);
  if(quick||rt_ml_packet(&work,&in,st,c->polarity,&out)){
   printf("%u,%d,%u,%d,%u,%u,",o->id,st,c->correlation,c->polarity,out.iterations,quick);
   for(unsigned j=0;j<out.bytes;j++)printf("%02x",out.raw[j]);
   puts("");
  }
  return;
 }
#endif
 printf("%u,%lld,%u,%d,%u,%u,%u,%d,%d,%u,%d,%u,%d,%u\n",o->id,(long long)base*65536+c->start_q16,c->correlation,c->polarity,o->head,c->coarse_score,c->sync_quality,c->training,c->flag,c->gain_q10,c->dc_q4,c->strong,c->continuation,base+c->coarse_pos);
}
int main(int argc,char**argv){
 unsigned block=argc>1?(unsigned)atoi(argv[1]):256;
 bool strict=argc>2&&strchr(argv[2],'s'),quality=argc>2&&strchr(argv[2],'q'),moving=argc>2&&strchr(argv[2],'m');
 assert(block>=1&&block<=512);
 bool decode=argc>2&&strchr(argv[2],'d'),old=argc>2&&strchr(argv[2],'o');
#ifndef RT_PB_PAYLOAD_REPLAY
 assert(!decode);
#endif
 uint16_t h[2];uint64_t total[10]={0};unsigned max_history=0,max_view=0;
 while(fread(h,2,2,stdin)==2){
  assert(h[1]&&h[1]<=32000&&fread(pcm,2,h[1],stdin)==h[1]);
  RtPreBlock s;rt_pre_block_init(&s,strict,quality);
  unsigned base=0;Out o={h[0],0,h[1],decode};
  if(old){
   RtMlInput in={.sample=sample,.ctx=pcm,.coarse_phase=true,.pre_fast=true};
   unsigned pos=0;RtMlCandidate c;
   for(unsigned end=block;;end+=block){
    o.head=in.count=end>h[1]?h[1]:end;
    if(in.count>=RT_ML_PRE_N){
     unsigned limit=in.count-RT_ML_PRE_N,look=limit;
     if(in.count<h[1]){unsigned guard=(128u*RT_ML_SPS+4u)/5u;limit=limit>guard?limit-guard:0;}
     while(pos<limit&&rt_ml_next_range(&in,&pos,limit,look,&c))emit(&o,0,&c);
    }
    if(in.count==h[1])break;
   }
   continue;
  }
  for(unsigned end=block;;end+=block){
   o.head=end>h[1]?h[1]:end;
   RtMlInput in={.sample=sample,.ctx=pcm+base,.count=o.head-base,.coarse_phase=true,.pre_fast=true};
   if(in.count>max_view)max_view=in.count;
   assert(rt_pre_block_push(&s,&in,base,o.head==h[1],emit,&o));
   if(o.head==h[1])break;
   unsigned history=o.head-rt_pre_block_retain_from(&s);if(history>max_history)max_history=history;
   if(moving){uint32_t p=rt_pre_block_retain_from(&s);if((int32_t)(p-base)>0){assert(p<=o.head);base=p;}}
  }
  unsigned k=0;
  total[k++]+=s.positions;total[k++]+=s.hints;total[k++]+=s.waits;total[k++]+=s.flag_absent;total[k++]+=s.peaks;total[k++]+=s.fits;total[k++]+=s.quality_reject;total[k++]+=s.confirmed;total[k++]+=s.expired;total[k++]+=s.gaps;
 }
 fprintf(stderr,"positions=%llu hints=%llu waits=%llu flag_absent=%llu peaks=%llu fits=%llu quality_reject=%llu confirmed=%llu expired=%llu gaps=%llu state_bytes=%zu max_history=%u max_view=%u\n", (unsigned long long)total[0],(unsigned long long)total[1],(unsigned long long)total[2],(unsigned long long)total[3],(unsigned long long)total[4],(unsigned long long)total[5],(unsigned long long)total[6],(unsigned long long)total[7],(unsigned long long)total[8],(unsigned long long)total[9],sizeof(RtPreBlock),max_history,max_view);
}
