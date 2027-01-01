/* Bit-exact contracts for optimized wire/grid primitives, bounded math. */
#include "ais_wire.h"
#include "rx_unified.h"
#include "navigation.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static uint32_t rng=0x613a9c5bu;
static uint32_t rnd(void){return rng=rng*1664525u+1013904223u;}
static uint16_t old_crc(uint16_t c,uint8_t v){
 c^=v;for(unsigned i=0;i<8;i++)c=(uint16_t)((c>>1)^((c&1u)?0x8408u:0));return c;
}
static uint32_t old_bits(const uint8_t*p,unsigned at,unsigned n){
 uint32_t v=0;while(n--){v=(v<<1)|((p[at/8u]>>(7u-at%8u))&1u);at++;}return v;
}
static bool old_known(const RtRxUnified*r,unsigned channel,uint64_t slot){
 unsigned k=((unsigned)(slot%2250u)+r->scan_bias)%2250u;
 return (r->scan_map[channel][k>>3]&(1u<<(k&7u)))!=0;
}
static unsigned old_age(const RtRxUnified*r,unsigned q,uint64_t slot){
 unsigned stamp=(r->scan_age[(slot/3u)%750u]>>(4u*q))&15u;
 return (r->age_tick-stamp)&15u;
}
static unsigned old_rank(const RtRxUnified*r,unsigned q,uint64_t slot){
 if(!r->age_valid)return 0;
 unsigned rank=rt_rx_age_rank(old_age(r,q,slot));
 if(r->scan_active&&(!r->scan_rounds||r->scan_clock_ms-r->scan_at_ms>=268435u)){
  uint64_t first=slot-slot%3u;
  for(unsigned k=0;k<3;k++)if(!old_known(r,q,first+k))return 4;
 }
 return rank;
}
int main(void){
 for(unsigned c=0;c<=UINT16_MAX;c++)for(unsigned v=0;v<=UINT8_MAX;v++)
  assert(rt_ais_crc_byte((uint16_t)c,(uint8_t)v)==old_crc((uint16_t)c,(uint8_t)v));
 uint8_t b[128];
 for(unsigned t=0;t<10000;t++){
  for(unsigned i=0;i<sizeof b;i++)b[i]=(uint8_t)rnd();
  for(unsigned j=0;j<20;j++){unsigned at=rnd()%1024u,n=rnd()%33u;if(n>1024u-at)n=1024u-at;
   assert(rt_ais_wire_bits(b,at,n)==old_bits(b,at,n));}
 }
 RtRxUnified r={0};r.age_valid=true;r.scan_active=true;
 for(unsigned t=0;t<100000;t++){
  if(t%1000u==0){for(unsigned i=0;i<sizeof r.scan_map;i++)((uint8_t*)r.scan_map)[i]=(uint8_t)(rnd()>>16);
   for(unsigned i=0;i<sizeof r.scan_age;i++)r.scan_age[i]=(uint8_t)(rnd()>>16);
   r.scan_bias=rnd()%2250u;r.age_tick=rnd()&15u;r.scan_rounds=rnd()&1u;r.scan_at_ms=rnd();r.scan_clock_ms=rnd();}
  uint64_t slot=((uint64_t)(rnd()&0xffffu)<<32)|rnd(); /* includes >32 bit wrap */
  for(unsigned q=0;q<2;q++){
   unsigned local=rt_rx_scan_local(slot);
   for(unsigned n=0;n<6;n++,local=rt_rx_scan_next(local)){
    assert(rt_rx_scan_known_local(&r,q,local)==old_known(&r,q,slot+n));
    unsigned age=rt_rx_zone_age_local(&r,q,local);
    assert(age==old_age(&r,q,slot+n));
    assert(rt_rx_zone_rank_local(&r,q,local,age)==old_rank(&r,q,slot+n));
    uint64_t time=slot/3u*80000u+12345u;
    uint32_t base=(uint32_t)(slot/3u*80000u-time);
    uint32_t a=base+((unsigned)(slot%3u)+n)*80000u/3u; /* floor check */
    assert(a==(uint32_t)((slot+n)/3u*80000u+((slot+n)%3u)*80000u/3u-time));
    uint32_t z=base+(((unsigned)(slot%3u)+n)*80000u+2u)/3u;
    assert(z==(uint32_t)((slot+n)/3u*80000u+(((slot+n)%3u)*80000u+2u)/3u-time));
   }
  }
 }
 float max=0;
 for(unsigned i=0;i<=1000000u;i++){
  float x=-9.424778f+i*(18.849556f/1000000.f),s,c;
  rt_nav_sincos(x,&s,&c);
  float e=fmaxf(fabsf(s-sinf(x)),fabsf(c-cosf(x)));
  if(e>max)max=e;
  assert(e<=3e-7f);
  assert(rt_nav_sin(x)==s&&rt_nav_cos(x)==c);
 }
 printf("PASS 16777216 CRC byte transitions, 200000 bit fields, 1200000 grid cells, 1000001 angles (max %.9g)\n",(double)max);
}
