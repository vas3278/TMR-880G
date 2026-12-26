#include "ais_trace.h"
#include <string.h>
/* Export only real ADC12 samples, never a synthetic/decoded waveform.
 * A single pending event is immutable while UART drains it. */
void rt_ais_trace_gap(RtAisTrace*t){
 if(t->ready)return;
 t->pos=t->have=t->left=t->window=t->changed=0;
 t->baseline_q8=t->quiet=0;t->lo=4095;t->hi=0;
 /* a completed record may continue to drain, but no partial event survives */
 if(!t->ready)t->offset=0;
}
void rt_ais_trace_arm(RtAisTrace*t,bool enable){
 t->ready=false;t->armed=enable;t->error=false;t->sent=t->seq=0;rt_ais_trace_gap(t);
}
void rt_ais_trace_sample(RtAisTrace*t,uint16_t x,uint32_t sample,uint32_t ms,uint8_t ch,uint8_t profile,bool preamble){
 if(!t->armed||t->ready)return;
 t->raw[t->pos]=x;t->pos=(uint16_t)((t->pos+1u)%RT_AIS_TRACE_N);
 if(t->have<RT_AIS_TRACE_N)t->have++;
 if(t->left){
  if(!--t->left){t->ready=true;t->offset=0;t->crc=0xffffu;t->seq++;}
  return;
 }
 if(x<t->lo)t->lo=x;
 if(x>t->hi)t->hi=x;
 bool activity=false;
 if(++t->window==32u){
  uint32_t span=t->hi-t->lo;t->spread=(uint16_t)span;
  if(t->have<=RT_AIS_TRACE_PRE)t->baseline_q8=span*256u;
  else{
   uint32_t b=t->baseline_q8/256u,delta=span>b?span-b:b-span;
   bool changed=delta>=8u&&(span*2u>3u*b||span*3u<2u*b);
   if(changed){if(t->changed<2u)t->changed++;}else t->changed=0;
   activity=t->changed>=2u;
   int32_t d=(int32_t)(span*256u)-(int32_t)t->baseline_q8;
   t->baseline_q8=(uint32_t)((int32_t)t->baseline_q8+d/64);
  }
  t->window=0;t->lo=4095;t->hi=0;
 }
 /* Periodic 32 ms reference, including when no event passes either trigger. */
 if(t->quiet<1440000u)t->quiet++;
 if(t->have<RT_AIS_TRACE_PRE||(!preamble&&!activity&&t->quiet<1440000u))return;
 t->reason=preamble?1u:activity?2u:3u;t->channel=ch;t->profile=profile;t->ms=ms;
 t->first=sample+1u-RT_AIS_TRACE_PRE;t->left=RT_AIS_TRACE_POST;
}
static uint8_t le(uint32_t v,unsigned n){return (uint8_t)(v>>(8u*n));}
static uint8_t byte(const RtAisTrace*t,unsigned i){
 static const uint8_t magic[8]={'A','I','S','R','A','W','1','\n'};
 if(i<8u)return magic[i];
 if(i<12u)return le(t->seq,i-8u);
 if(i<16u)return le(t->first,i-12u);
 if(i<20u)return le(t->ms,i-16u);
 if(i<22u)return le(RT_AIS_TRACE_N,i-20u);
 if(i<24u)return le(47985u,i-22u);
 if(i<26u)return le(RT_AIS_TRACE_PRE,i-24u);
 if(i==26u)return t->channel;
 if(i==27u)return t->profile;
 if(i==28u)return t->reason;
 if(i==29u)return 0;
 if(i<32u)return le(t->spread,i-30u);
 unsigned j=i-RT_AIS_TRACE_HEADER;
 return le(t->raw[(t->pos+j/2u)%RT_AIS_TRACE_N],j&1u);
}
static uint16_t crc_byte(uint16_t crc,uint8_t x){
 crc^=(uint16_t)x<<8;
 for(unsigned j=0;j<8u;j++)crc=(uint16_t)((crc<<1)^((crc&0x8000u)?0x1021u:0u));
 return crc;
}
void rt_ais_trace_drain(RtAisTrace*t,RtAisTraceWrite write,void*ctx){
 if(!t->ready||!write)return;
 enum { PAYLOAD=RT_AIS_TRACE_HEADER+RT_AIS_TRACE_N*2u, TOTAL=PAYLOAD+2u };
 uint8_t b[16];unsigned n=t->offset<PAYLOAD?PAYLOAD-t->offset:TOTAL-t->offset;
 if(n>sizeof b)n=sizeof b;
 for(unsigned j=0;j<n;j++)b[j]=t->offset<PAYLOAD?byte(t,t->offset+j):le(t->crc,t->offset+j-PAYLOAD);
 size_t sent=write(ctx,b,n);if(sent>n){t->error=true;t->ready=false;return;}
 if(t->offset<PAYLOAD)for(unsigned j=0;j<sent;j++)t->crc=crc_byte(t->crc,b[j]);
 t->offset+=(uint16_t)sent;
 if(t->offset==TOTAL){t->sent++;t->ready=false;rt_ais_trace_gap(t);}
}
