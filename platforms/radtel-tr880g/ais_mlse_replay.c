/* Host replay driver, no dependency on radio or test/UI firmware. */
#include "ais_mlse_packet.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
static RtMlPacketWork w;
static uint16_t pcm[32000];
static uint16_t sample(void*c,unsigned i){return ((const uint16_t*)c)[i];}
int main(int argc,char**argv){
 bool reference=argc==2&&!strcmp(argv[1],"--reference");if(argc>2||(argc==2&&!reference))return 2;
 uint16_t h[2];
 while(fread(h,2,2,stdin)==2){
  unsigned n=h[1];assert(n<=32000&&fread(pcm,2,n,stdin)==n);
  RtMlInput in={.sample=sample,.ctx=pcm,.count=n};unsigned pos=0;RtMlCandidate c;
  while(rt_ml_next(&in,&pos,n,&c)){
   RtMlPacket out;
   if((reference?rt_ml_packet_reference:rt_ml_packet)(&w,&in,c.start_q16,c.polarity,&out)){
    printf("%u,%ld,%u,%d,%u,",h[0],(long)c.start_q16,c.correlation,c.polarity,out.iterations);
    for(unsigned j=0;j<out.bytes;j++)printf("%02x",out.raw[j]);
    puts("");
   }
  }
 }
 return ferror(stdin)?1:0;
}
