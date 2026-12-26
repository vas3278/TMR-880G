#include "ais_dma_stream.h"
#include <assert.h>
#include <stdio.h>
static uint16_t quiet(void*ctx,unsigned i){(void)ctx;(void)i;return 2048;}
static bool stop(void*ctx){(void)ctx;return true;}
static void event(void*ctx,const RtPayloadStream*r){
 unsigned*n=ctx;(*n)++;assert(r->status!=RT_PS_VALID);
}
int main(void){
 RtMlInput in={.sample=quiet,.count=256,.coarse_phase=true,.pre_fast=true};
 RtAisDmaStream s;rt_as_init(&s);unsigned events=0;
 assert(rt_as_push(&s,&in,0,false,event,&events));
 assert(rt_as_push(&s,&in,1000,false,event,&events));assert(s.gaps==1);
 assert(rt_as_push(&s,&in,1000,true,event,&events));assert(!s.active&&!events);
 rt_as_init(&s);in.cancel=stop;
 assert(!rt_as_push(&s,&in,0,false,event,&events));assert(!s.active);
 in.cancel=0;RtMlCandidate c={.start_q16=0,.gain_q10=8000,.polarity=1};
 RtPayloadStream r;assert(rt_ps_start(&r,0,&c,true));
 in.count=160;assert(rt_ps_push(&r,&in,0,false)==RT_PS_ACTIVE);
 assert(rt_ps_push(&r,&in,500,false)==RT_PS_GAP);
 assert(rt_ps_push(&r,&in,0,true)==RT_PS_GAP); /* sticky */
 /* A normal uint32_t DMA sample-counter wrap is not a gap. */
 uint32_t base=UINT32_MAX-128u;
 assert(rt_ps_start(&r,base,&c,true));in.count=160;
 assert(rt_ps_push(&r,&in,base,false)==RT_PS_ACTIVE);
 assert(rt_ps_push(&r,&in,base,true)==RT_PS_TRUNCATED);
 puts("DMA stream discontinuity, cancellation, terminal state and counter wrap: PASS");
}
