#include "air_record.h"
#include "tmr_ais_live.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static RtTmrAis a;
static size_t write_some(void*ctx,const uint8_t*p,size_t n){
 static unsigned counter=0;unsigned max=counter++%17u;
 if(n>max)n=max;
 return fwrite(p,1,n,ctx);
}
int main(int argc,char**argv){
 assert(argc==2);FILE*f=fopen(argv[1],"wb");assert(f);
 RtAirRecord r={0};TrAirSettings c=tr_air_defaults();c.count=2;
 uint16_t regs[RT_AIR_REGS]={0x740,0,0x7e28,0xb2e8,0x7120,0x1236,0x9009,0x31a9,0xf50b,0x6140,0xbef1,0x10};
 a.store.records[0].mmsi=123456789u;
 a.noise[0].sample=0x12345678u;
 for(unsigned sps=1;sps<=5;sps++){
  memset(&r,0,sizeof r);c.rate=sps;c.hz=161975000u+sps*10000u;
  unsigned div=(75000000u+4800u*sps)/(9600u*sps);
  for(unsigned packet=0;packet<2;packet++){
   rt_air_begin(&r,a.record_mem,sizeof a.record_mem,&c,(uint16_t)div,regs,1000+packet);
   assert(r.state==AIR_CAPTURE&&r.capacity%128==0);
   assert(r.capacity*3u/2u+((r.capacity+r.step-1u)/r.step)*16u<=sizeof a.record_mem);
   assert((r.capacity+128u)*3u/2u+((r.capacity+128u+r.step-1u)/r.step)*16u>sizeof a.record_mem);
   printf("SPS=%u capacity=%u rate=%u duration_ms=%u\n",sps,r.capacity,r.rate,r.capacity*1000u/r.rate);
   unsigned len=packet?r.capacity-128u:r.capacity;
   uint16_t v[128];
   for(unsigned i=0;i<len;i+=128){
    for(unsigned j=0;j<128;j++)v[j]=(uint16_t)((i+j+sps*11u)%4096u);
    assert(rt_air_block(&r,a.record_mem,v));
   }
   for(unsigned j=0;j<r.rows;j++)for(unsigned k=0;k<4;k++)rt_air_reg(&r,a.record_mem,j,k,j*r.step+k,0x1000u+j*4u+k);
   if(packet)r.stop=true;else assert(!rt_air_block(&r,a.record_mem,v));
   rt_air_seal(&r,packet?AIR_STOP:0);
   while(r.state==AIR_EXPORT)rt_air_drain(&r,a.record_mem,write_some,f);
   assert(r.state==(packet?AIR_DONE:AIR_WAIT)&&r.sent==packet+1u);
   assert(a.store.records[0].mmsi==123456789u&&a.noise[0].sample==0x12345678u);
  }
 }
 assert(!fclose(f));puts("PASS: maximum packed records, all ADC rates, partial UART writes, overlay preserves targets");
}
