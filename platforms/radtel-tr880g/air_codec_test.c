/* Stream little-endian 4096-sample windows (u16 id, u16 count, u16 ADC[]).
 * Register timestamps and values are fixtures, not measured data. */
#include "air_record.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static size_t emit(void*ctx,const uint8_t*p,size_t n){
 unsigned *i=ctx;
 unsigned limit=(*i)++%33;
 return fwrite(p,1,n<limit?n:limit,stdout);
}
int main(void){
 static uint8_t mem[14000];
 uint16_t hdr[2],v[128],regs[12]={0x740,0,0x7e28,0xb2e8,0x7120,65535,65535,65535,65535,0x6140,0xbef1,16};
 unsigned iter=0;
 while(fread(hdr,2,2,stdin)==2){
  RtAirRecord r={0};TrAirSettings c=tr_air_defaults();c.count=1;
  rt_air_begin(&r,mem,sizeof mem,&c,1953,regs,hdr[0]);
  assert(hdr[1]<=r.capacity&&hdr[1]%128==0);
  for(unsigned i=0;i<hdr[1];i+=128){
   assert(fread(v,2,128,stdin)==128);
   assert(rt_air_block(&r,mem,v));
  }
  for(unsigned j=0;j<r.rows;j++)for(unsigned k=0;k<4;k++){
   if(hdr[0]==2&&k==1)continue;
   unsigned pos=hdr[0]==3&&j==0?300:j*r.step+k;
   rt_air_reg(&r,mem,j,k,pos,(uint16_t)(0x1000+j*4+k));
  }
  rt_air_seal(&r,hdr[1]==r.capacity?0:AIR_STOP);
  while(r.state==AIR_EXPORT)rt_air_drain(&r,mem,emit,&iter);
  assert(r.state==AIR_DONE);
 }
 return ferror(stdin)||fflush(stdout);
}
