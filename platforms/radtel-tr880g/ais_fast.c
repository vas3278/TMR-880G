#include "ais_fast.h"
#include "ais_decode.h"
#include <string.h>
/* Independent implementation of the DPLL + hysteresis architecture in
 * F4HWN AIS RX (UV-K5v3, 4 samples/symbol). Here PA5 runs at 5 samples/symbol,
 * and the two equalized lanes have independent timing.
 * No external source code or assets copied. */
#define TURN 65536
#define STEP 13107
#define EDGE_SLOW 36000
#define EDGE_FAST 48000
static int32_t mag(int32_t x){return x<0?-x:x;}
void rt_fast_reset(RtFastRx*r){memset(r,0,sizeof *r);}
static unsigned close_frame(const RtFastLane*l,RtFastFrame*f){
 if(l->n<8u+56u)return RT_FAST_BAD;
 unsigned n=0,ones=0;uint8_t buf[RT_FAST_BYTES]={0};
 for(unsigned k=0;k<l->n-8u;k++){
  unsigned b=(l->wire[k>>3]>>(k&7u))&1u;
  if(ones==5u){if(b)return RT_FAST_BAD;ones=0;continue;}
  if(n>=8u*sizeof buf)return RT_FAST_BAD;
  buf[n>>3]|=(uint8_t)(b<<(n&7u));n++;ones=b?ones+1u:0;
 }
 if(ones==5u||(n&7u)||n<56u||!rt_ais_fcs_ok(buf,n/8u))return RT_FAST_BAD;
 f->bytes=(uint8_t)(n/8u);memcpy(f->raw,buf,f->bytes);return RT_FAST_VALID;
}
static unsigned bit(RtFastLane*l,unsigned b,uint32_t pos,RtFastFrame*f){
 l->bits=(l->bits<<1)|b;if(l->history_n<32u)l->history_n++;
 if(l->collect){
  if(l->n>=sizeof l->wire*8u){l->collect=false;f->start=l->start;f->end=pos;return RT_FAST_BAD;}
  unsigned k=l->n++;if(!(k&7u))l->wire[k>>3]=0;
  l->wire[k>>3]|=(uint8_t)(b<<(k&7u));
 }
 if((uint8_t)l->bits!=0x7eu)return 0;
 if(l->collect){l->collect=false;f->start=l->start;f->end=pos;return close_frame(l,f);}
 const uint32_t sync=l->bits&0xfffffu;
 if(l->history_n>=20u&&(sync==0xaaa7eu||sync==0x5557eu)){
  /* End of 24-bit preamble + flag, preceded by 8 ramp symbols in
     the project timing convention. 2-sample equalizer group delay,
     approximately 2 samples from symbol boundary to center. */
  l->start=pos-199u;l->n=0;l->collect=true;
  f->start=l->start;f->end=pos;return RT_FAST_SYNC;
 }
 return 0;
}
static unsigned lane(RtFastLane*l,int32_t y,unsigned id,uint32_t pos,RtFastFrame*f){
 int32_t a=mag(y);
 /* Q4 envelope: non-sticking release even near zero. */
 if(a*16>l->peak)l->peak+=(a*16-l->peak+3)/4;
 else l->peak-=(l->peak+127)/128;
 int32_t threshold=l->peak>>(id?8:9);
 if(threshold<2)threshold=2;
 bool z=y>threshold?true:y< -threshold?false:l->level;
 int32_t phase=l->phase+STEP;
 if(z!=l->level)phase+=((id?EDGE_FAST:EDGE_SLOW)-phase)/(id?2:4);
 l->level=z;
 if(phase<TURN){l->phase=phase;return 0;}
 l->phase=phase-TURN;
 if(!l->have_prev){l->prev=z;l->have_prev=true;return 0;}
 bool b=z==l->prev;l->prev=z;
 unsigned event=bit(l,b,pos,f);if(event)f->lane=(uint8_t)id;
 return event;
}
unsigned rt_fast_sample(RtFastRx*r,uint16_t raw,uint32_t pos,RtFastFrame*f){
 if(!r->initialized){r->initialized=true;r->dc=(int32_t)raw*256;}
 /* Faster acquisition for the first 64 samples, then slow tracking. */
 int32_t err=(int32_t)raw*256-r->dc;
 r->dc+=err/(r->fill<RT_FAST_GATE_N?32:128);
 int32_t x=(int32_t)raw*8-(r->dc>>5);
 unsigned i=(r->index+1u)&15u;r->index=(uint8_t)i;
 int32_t delayed=r->delay[(i+6u)&15u],center=r->delay[(i+14u)&15u],old4=r->delay[(i+12u)&15u];
 r->delay[i]=(int16_t)x;
 /* AIS training = sign alternation every two symbols, 2.4 kHz.
    Lag 10 samples reverses sign. Leaky L1 anti-periodicity is a cheap
    weak-signal hint only; no packet declared without the normal CRC. */
 uint32_t p=(uint32_t)mag(x+delayed),m=(uint32_t)mag(x-delayed);
 r->sumplus+=p;r->sumplus-=(r->sumplus+32u)>>6;
 r->summinus+=m;r->summinus-=(r->summinus+32u)>>6;
 if(r->fill<RT_FAST_GATE_N)r->fill++;
 bool g=r->fill==RT_FAST_GATE_N&&r->summinus>=RT_FAST_GATE_N*24u&&3u*r->sumplus<2u*r->summinus;
 unsigned event=0;if(g&&!r->gate){event=RT_FAST_GATE;f->start=pos-120u;f->end=pos;}r->gate=g;
 /* Unity DC gain, optional boost to restore discriminator transitions.
    PA5 response differs from the K5 audio path. Use one stronger and
    one milder FIR, with independent hysteresis and clock gains. */
 int32_t eq[2]={9*center-4*(x+old4),3*center-(x+old4)};
 for(unsigned j=0;j<2;j++){
  RtFastFrame tmp;
  unsigned v=lane(&r->lane[j],eq[j],j,pos,&tmp);
  if(v&RT_FAST_VALID){memcpy(f->raw,tmp.raw,tmp.bytes);f->bytes=tmp.bytes;f->start=tmp.start;f->end=tmp.end;f->lane=tmp.lane;
   r->lane[0].collect=r->lane[1].collect=false;return event|v;}
  if((v&RT_FAST_SYNC)||((v&RT_FAST_BAD)&&!(event&RT_FAST_SYNC))){f->start=tmp.start;f->end=tmp.end;f->lane=tmp.lane;event|=v;}
 }
 return event;
}
