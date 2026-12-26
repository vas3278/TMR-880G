#include "ais_preamble.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
static uint16_t pcm[32000];
static uint16_t sample(void*c,unsigned i){return ((const uint16_t*)c)[i];}
int main(int argc,char **argv){
 unsigned block=argc>1?(unsigned)atoi(argv[1]):256;assert(block>=1&&block<=512);
 uint16_t h[2];
 while(fread(h,2,2,stdin)==2){
  assert(h[1]&&h[1]<=32000&&fread(pcm,2,h[1],stdin)==h[1]);
  RtMlInput in={.sample=sample,.ctx=pcm,.coarse_phase=true,.pre_fast=true};unsigned pos=0;RtMlCandidate c;
  for(unsigned end=block;;end+=block){
   in.count=end>h[1]?h[1]:end;
   if(in.count>=RT_ML_PRE_N){
    unsigned limit=in.count-RT_ML_PRE_N,look=limit;
    if(in.count<h[1]){unsigned guard=(128u*RT_ML_SPS+4u)/5u;if(limit>guard)limit-=guard;else limit=0;}
    while(pos<limit&&rt_ml_next_range(&in,&pos,limit,look,&c))
     printf("%u,%d,%u,%d,%u,%u,%u,%d,%d,%u,%d,%u,%d,%u\n",h[0],c.start_q16,c.correlation,c.polarity,in.count,c.coarse_score,c.sync_quality,c.training,c.flag,c.gain_q10,c.dc_q4,c.strong,c.continuation,c.coarse_pos);
   }
   if(in.count==h[1])break;
  }
 }
#ifdef RT_PRE_PROFILE
 fprintf(stderr,"positions=%llu rejected=%llu exact=%llu fits=%llu low_peaks=%llu tone_rejected=%llu early_tone_rejected=%llu\n",(unsigned long long)rt_pre_profile.positions,(unsigned long long)rt_pre_profile.rejected,(unsigned long long)rt_pre_profile.exact,(unsigned long long)rt_pre_profile.fits,(unsigned long long)rt_pre_profile.low_peaks,(unsigned long long)rt_pre_profile.tone_rejected,(unsigned long long)rt_pre_profile.early_tone_rejected);
#endif
}
