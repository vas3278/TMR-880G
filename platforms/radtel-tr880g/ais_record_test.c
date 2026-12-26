#include "tmr_ais.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static RtTmrAis a;
static size_t wr(void*ctx,const uint8_t*p,size_t n){if(n>7)n=7;return fwrite(p,1,n,ctx);}
int main(int argc,char**argv){
 assert(argc==3);FILE*f=fopen(argv[1],"wb");assert(f);
 RtPa5Record*r=&a.record;r->profile=2;r->wide=1;
 unsigned cap=rt_rec_capacity(sizeof a.record_mem);assert(cap>=4096&&cap%256==0);
 for(unsigned frame=0;frame<RT_REC_BATCH;frame++){
  rt_rec_begin(r,a.record_mem,sizeof a.record_mem,123+frame);
  uint16_t x[RT_REC_BLOCK];
  unsigned blocks=frame?1:cap/256;
  for(unsigned b=0;b<blocks;b++){for(unsigned i=0;i<256;i++)x[i]=(uint16_t)((b*256+i)%4096);assert(rt_rec_block(r,a.record_mem,x));}
  rt_rec_bk(r,a.record_mem,0,0,1,0x1234);
  rt_rec_bk(r,a.record_mem,0,1,9,0x4321);
  rt_rec_bk(r,a.record_mem,0,2,17,0x1111);
  rt_rec_bk(r,a.record_mem,0,3,25,0x2222);
  if(frame)rt_rec_bk(r,a.record_mem,5,0,260,0x5555); /* outside partial capture */
  rt_rec_seal(r,frame?RT_REC_GAP:0);
  while(r->state==RT_REC_EXPORT)(void)rt_rec_drain(r,a.record_mem,wr,f);
  assert(r->sent==frame+1&&r->seq==frame+1);
  assert(r->state==(frame+1==RT_REC_BATCH?RT_REC_DONE:RT_REC_WAIT));
 }
 fclose(f);
 /* Wrapped prehistory over several memory laps: no event on background,
    no sequence consumed, chronological ADC and BK export after trigger. */
 memset(r,0,sizeof *r);r->profile=2;r->wide=1;
 rt_rec_arm(r,a.record_mem,sizeof a.record_mem,1000);
 assert(r->state==RT_REC_SEARCH&&r->seq==0);
 unsigned trigger_at=cap*2u+1200u;
 unsigned next_slot=0;uint16_t x[RT_REC_BLOCK];
 while(!r->triggered||r->count<cap){
  unsigned at=r->consumed;
  for(unsigned i=0;i<RT_REC_BLOCK;i++)x[i]=(uint16_t)((at+i)%4096);
  assert(rt_rec_block(r,a.record_mem,x));
  while(next_slot*RT_REC_STEP<r->consumed){
   unsigned t=next_slot*RT_REC_STEP;
   if(r->triggered&&t>=r->start+r->capacity)break;
   bool sig=t>=trigger_at&&t<trigger_at+1800u;
   uint16_t rr=sig?144u:142u,nn=sig?78u:80u,gg=190u;
   rt_rec_slot(r,a.record_mem,next_slot);
   /* Deliberately omit a complete BK row each 11 slots, including wraps. */
   if(next_slot%11u!=0u){
    rt_rec_bk(r,a.record_mem,next_slot,0,t,rr);
    rt_rec_bk(r,a.record_mem,next_slot,1,t+1,nn);
    rt_rec_bk(r,a.record_mem,next_slot,2,t+2,gg);
    rt_rec_bk(r,a.record_mem,next_slot,3,t+3,4);
    (void)rt_rec_event(r,t,rr,nn,gg);
   }
   next_slot++;
  }
  assert(r->consumed<5u*cap);
 }
 assert(r->seq==1&&r->start< trigger_at&&trigger_at-r->start>=RT_REC_PRE-96u&&trigger_at-r->start<2u*RT_REC_PRE);
 assert(r->count==cap&&!r->active);
 f=fopen(argv[2],"wb");assert(f);rt_rec_seal(r,0);
 while(r->state==RT_REC_EXPORT)(void)rt_rec_drain(r,a.record_mem,wr,f);
 fclose(f);
 printf("PASS: wrapped event capture start=%lu; ",(unsigned long)r->start);
 printf("PASS: %u ADC samples, packed raw and four timestamped BK registers\n",cap);
}
